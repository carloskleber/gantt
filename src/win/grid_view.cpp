// Grade tipo planilha: desenho, seleção, navegação por teclado e edição na célula.
#include "app.hpp"
#include "views.hpp"
#include "renderer.hpp"
#include "../core/clip.hpp"
#include "../core/edit.hpp"
#include "../core/text.hpp"
#include "../res/resource.h"
#include <commctrl.h>
#include <algorithm>

namespace gantt {

namespace {
HWND s_edit = nullptr;
int s_editRow = -1;
Col s_editCol = Col::Name;
std::wstring s_editOrig;
HFONT s_editFont = nullptr;
int s_resizeCol = -1;          // índice em g.cols sendo redimensionado
int s_resizeStartX = 0, s_resizeStartW = 0;
bool s_dragSel = false;
std::wstring s_reeditText;
const UINT WM_APP_REEDIT = WM_APP + 1;
const UINT WM_APP_COMMIT = WM_APP + 2;

int k96(int v) { return scale(v, dpiOf(g.grid)); }
int rowH() { return k96(kRowH96); }
int headerH() { return k96(kHeaderH96); }

int colLeft(int idx) {
    int x = 0;
    for (int i = 0; i < idx; ++i) x += k96(g.colWidth[static_cast<int>(g.cols[i])]);
    return x;
}

RECT cellRect(int row, int idx) {
    int x = colLeft(idx);
    int y = headerH() + (row - g.topRow) * rowH();
    return RECT{ x, y, x + k96(g.colWidth[static_cast<int>(g.cols[idx])]), y + rowH() };
}

int colAt(int x) {
    int cx = 0;
    for (int i = 0; i < static_cast<int>(g.cols.size()); ++i) {
        int w = k96(g.colWidth[static_cast<int>(g.cols[i])]);
        if (x < cx + w) return i;
        cx += w;
    }
    return static_cast<int>(g.cols.size()) - 1;
}

// Borda direita de coluna perto de x no cabeçalho (para redimensionar).
int resizeBorderAt(int x) {
    int cx = 0, tol = k96(4);
    for (int i = 0; i < static_cast<int>(g.cols.size()); ++i) {
        cx += k96(g.colWidth[static_cast<int>(g.cols[i])]);
        if (x >= cx - tol && x <= cx + tol) return i;
    }
    return -1;
}

void moveTo(int row, int col, bool extend) {
    row = std::clamp(row, 0, g.rows());
    col = std::clamp(col, 0, static_cast<int>(g.cols.size()) - 1);
    g.curRow = row;
    g.curCol = col;
    if (!extend) g.anchorRow = row;
    ensureRowVisible(row);
    InvalidateRect(g.grid, nullptr, FALSE);
    InvalidateRect(g.chart, nullptr, FALSE);
}

void commitEdit(int dRow, int dCol);

// O Excel pode segurar a área de transferência por um instante.
bool openClip() {
    for (int i = 0; i < 10; ++i) {
        if (OpenClipboard(g.main)) return true;
        Sleep(20);
    }
    return false;
}

bool readClip(std::wstring& text) {
    text.clear();
    if (!openClip()) return false;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const wchar_t* s = h ? static_cast<const wchar_t*>(GlobalLock(h)) : nullptr;
    if (s) {
        size_t max = GlobalSize(h) / sizeof(wchar_t), n = 0;
        while (n < max && s[n]) ++n;
        text.assign(s, n);
        GlobalUnlock(h);
    }
    CloseClipboard();
    return s != nullptr;
}

bool writeClip(const std::wstring& text) {
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    void* dst = h ? GlobalLock(h) : nullptr;
    if (!dst) { if (h) GlobalFree(h); return false; }
    CopyMemory(dst, text.c_str(), bytes);
    GlobalUnlock(h);
    bool ok = false;
    if (openClip()) {
        EmptyClipboard();
        ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr;   // daqui em diante a memória é do sistema
        CloseClipboard();
    }
    if (!ok) GlobalFree(h);
    return ok;
}

LRESULT CALLBACK editProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    switch (msg) {
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
    case WM_KEYDOWN:
        switch (wp) {
            case VK_RETURN: commitEdit(1, 0); return 0;
            case VK_ESCAPE: gridCancelEdit(); return 0;
            case VK_TAB: commitEdit(0, (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1); return 0;
            case VK_UP: commitEdit(-1, 0); return 0;
            case VK_DOWN: commitEdit(1, 0); return 0;
        }
        break;
    case WM_CHAR:
        if (wp == VK_RETURN || wp == VK_ESCAPE || wp == VK_TAB) return 0;
        break;
    case WM_PASTE: {
        // Tabela colada com a célula aberta: vai para a grade, em vez de só a primeira linha entrar no texto.
        std::wstring t;
        if (readClip(t)) {
            auto rows = parseClip(t);
            if (rows.size() > 1 || (rows.size() == 1 && rows[0].size() > 1)) {
                gridCancelEdit();
                PostMessageW(g.main, WM_COMMAND, ID_EDIT_PASTE, 0);
                return 0;
            }
        }
        break;
    }
    case WM_KILLFOCUS:
        // Não destrói a janela dentro do próprio WM_KILLFOCUS: confirma logo depois.
        if (s_edit == hwnd) PostMessageW(g.grid, WM_APP_COMMIT, 0, 0);
        break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void destroyEdit() {
    HWND e = s_edit;
    s_edit = nullptr;
    if (e) { RemoveWindowSubclass(e, editProc, 1); DestroyWindow(e); }
}

void commitEdit(int dRow, int dCol) {
    if (!s_edit) return;
    int len = GetWindowTextLengthW(s_edit);
    std::wstring text(static_cast<size_t>(len), L'\0');
    if (len) GetWindowTextW(s_edit, &text[0], len + 1);
    int row = s_editRow;
    Col col = s_editCol;
    bool hadFocus = GetFocus() == s_edit;
    destroyEdit();
    if (hadFocus) SetFocus(g.grid);
    bool ok = true;
    std::wstring err;
    if (text != s_editOrig) {
        if (row >= g.rows()) {
            if (!text.empty())
                ok = tryEdit([&](Project& p) {
                    int at = insertTask(p, static_cast<int>(p.tasks.size()), col == Col::Name ? text : L"Nova tarefa");
                    return col == Col::Name || setCell(p, at, col, text, err);
                });
        } else {
            ok = tryEdit([&](Project& p) { return setCell(p, row, col, text, err); });
        }
    }
    if (!ok) {
        showError(err);
        // Reabre a célula com o texto digitado para correção.
        g.curRow = g.anchorRow = row;
        s_reeditText = text;
        PostMessageW(g.grid, WM_APP_REEDIT, 0, 0);
        return;
    }
    if (dRow || dCol) moveTo(g.curRow + dRow, g.curCol + dCol, false);
    InvalidateRect(g.grid, nullptr, FALSE);
}

void paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc; GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, std::max<LONG>(1, rc.right), std::max<LONG>(1, rc.bottom));
    HGDIOBJ ob = SelectObject(mem, bmp);
    FillRect(mem, &rc, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

    RenderOpts o;
    o.p = &g.proj;
    o.cols = g.cols;
    for (Col c : g.cols) o.colW96.push_back(g.colWidth[static_cast<int>(c)]);
    o.k = dpiOf(hwnd) / 96.0;
    o.rowH96 = kRowH96;
    o.headerH96 = kHeaderH96;
    o.selFirst = g.selFirst();
    o.selLast = g.selLast();
    o.curRow = g.curRow;
    o.curCol = g.curCol;
    o.focus = GetFocus() == hwnd;
    {
        Renderer r(mem, o);
        r.gridHeader(0, 0);
        int vis = (rc.bottom - headerH()) / std::max(1, rowH()) + 1;
        r.gridRows(0, headerH(), g.topRow, vis);
        // Linha em branco para nova tarefa
        int nr = g.rows();
        if (nr >= g.topRow && nr < g.topRow + vis) {
            int y = headerH() + (nr - g.topRow) * rowH();
            HBRUSH line = CreateSolidBrush(RGB(218, 220, 224));
            int x = 0;
            for (size_t i = 0; i < g.cols.size(); ++i) {
                int w = k96(g.colWidth[static_cast<int>(g.cols[i])]);
                RECT v{ x + w - 1, y, x + w, y + rowH() };
                FillRect(mem, &v, line);
                if (o.focus && nr == g.curRow && static_cast<int>(i) == g.curCol) {
                    RECT fr{ x, y, x + w, y + rowH() };
                    HBRUSH b = CreateSolidBrush(RGB(0, 100, 190));
                    for (int t = 0; t < std::max(2, k96(2)); ++t) { FrameRect(mem, &fr, b); InflateRect(&fr, -1, -1); }
                    DeleteObject(b);
                }
                x += w;
            }
            RECT h{ 0, y + rowH() - 1, x, y + rowH() };
            FillRect(mem, &h, line);
            DeleteObject(line);
        }
    }
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

void onKey(WPARAM vk) {
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    int vis = std::max(1, visibleRows());
    switch (vk) {
        case VK_UP: moveTo(g.curRow - 1, g.curCol, shift); break;
        case VK_DOWN: moveTo(g.curRow + 1, g.curCol, shift); break;
        case VK_LEFT: moveTo(g.curRow, g.curCol - 1, false); break;
        case VK_RIGHT: moveTo(g.curRow, g.curCol + 1, false); break;
        case VK_PRIOR: moveTo(g.curRow - vis, g.curCol, shift); break;
        case VK_NEXT: moveTo(g.curRow + vis, g.curCol, shift); break;
        case VK_HOME: moveTo(ctrl ? 0 : g.curRow, ctrl ? g.curCol : 0, shift && ctrl); break;
        case VK_END: moveTo(ctrl ? g.rows() : g.curRow, ctrl ? g.curCol : static_cast<int>(g.cols.size()) - 1, shift && ctrl); break;
        case VK_TAB: moveTo(g.curRow, g.curCol + (shift ? -1 : 1), false); break;
        case VK_RETURN: moveTo(g.curRow + 1, g.curCol, false); break;
        default: break;
    }
}

LRESULT CALLBACK gridProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: paint(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS | DLGC_WANTCHARS;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_SIZE:
        syncScroll();
        return 0;
    case WM_KEYDOWN: onKey(wp); return 0;
    case WM_CHAR:
        if (wp >= 32 && !(GetKeyState(VK_CONTROL) & 0x8000)) {
            wchar_t s[2] = { static_cast<wchar_t>(wp), 0 };
            gridBeginEdit(s);
        }
        return 0;
    case WM_APP_COMMIT:
        if (s_edit && GetFocus() != s_edit) commitEdit(0, 0);
        return 0;
    case WM_APP_REEDIT: {
        std::wstring t = s_reeditText;
        gridBeginEdit(L"");
        if (s_edit) { SetWindowTextW(s_edit, t.c_str()); SendMessageW(s_edit, EM_SETSEL, 0, -1); }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int d = GET_WHEEL_DELTA_WPARAM(wp);
        gridCommitEdit();
        scrollRowsTo(g.topRow - d * 3 / WHEEL_DELTA);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
        gridCommitEdit();
        SetFocus(hwnd);
        int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
        if (y < headerH()) {
            int b = resizeBorderAt(x);
            if (b >= 0) {
                s_resizeCol = b;
                s_resizeStartX = x;
                s_resizeStartW = g.colWidth[static_cast<int>(g.cols[b])];
                SetCapture(hwnd);
            }
            return 0;
        }
        int row = std::min(g.topRow + (y - headerH()) / std::max(1, rowH()), g.rows());
        int col = colAt(x);
        if (msg == WM_LBUTTONDBLCLK) {
            if (g.cols[col] == Col::Row && row < g.rows()) taskDialog(GetParent(hwnd), row);
            else { moveTo(row, col, false); gridBeginEdit(nullptr); }
            return 0;
        }
        moveTo(row, col, (wp & MK_SHIFT) != 0);
        s_dragSel = true;
        SetCapture(hwnd);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
        if (s_resizeCol >= 0) {
            int w = s_resizeStartW + MulDiv(x - s_resizeStartX, 96, dpiOf(hwnd));
            g.colWidth[static_cast<int>(g.cols[s_resizeCol])] = std::clamp(w, 20, 800);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (s_dragSel) {
            int row = std::clamp(g.topRow + (y - headerH()) / std::max(1, rowH()), 0, g.rows());
            if (row != g.curRow) { g.curRow = row; ensureRowVisible(row); InvalidateRect(hwnd, nullptr, FALSE); InvalidateRect(g.chart, nullptr, FALSE); }
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (s_resizeCol >= 0) { s_resizeCol = -1; saveConfig(); }
        s_dragSel = false;
        ReleaseCapture();
        return 0;
    case WM_SETCURSOR: {
        POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
        if (LOWORD(lp) == HTCLIENT && pt.y < headerH() && resizeBorderAt(pt.x) >= 0) {
            SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
            return TRUE;
        }
        break;
    }
    case WM_DPICHANGED_AFTERPARENT:
        if (s_editFont) { DeleteObject(s_editFont); s_editFont = nullptr; }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
} // namespace

bool gridIsEditing() { return s_edit != nullptr; }

void gridCommitEdit() { if (s_edit) commitEdit(0, 0); }

void gridCancelEdit() {
    if (!s_edit) return;
    bool hadFocus = GetFocus() == s_edit;
    destroyEdit();
    if (hadFocus) SetFocus(g.grid);
    InvalidateRect(g.grid, nullptr, FALSE);
}

void gridBeginEdit(const wchar_t* initial) {
    if (s_edit || g.cols.empty()) return;
    int row = g.curRow;
    Col col = g.cols[g.curCol];
    if (row < g.rows() && isReadOnly(g.proj, row, col)) {
        showError(g.proj.tasks[row].summary ? L"Valor calculado a partir das subtarefas" : L"Coluna calculada, n\u00E3o edit\u00E1vel");
        return;
    }
    if (row >= g.rows() && (col == Col::Row || col == Col::Uid || col == Col::Float || col == Col::Variance)) return;
    ensureRowVisible(row);
    s_editRow = row;
    s_editCol = col;
    s_editOrig = row < g.rows() ? (col == Col::Duration ? toWString(g.proj.tasks[row].duration) : cellText(g.proj, row, col)) : L"";
    if (col == Col::Pct && row < g.rows()) s_editOrig = toWString(g.proj.tasks[row].pct);
    RECT r = cellRect(row, g.curCol);
    if (!s_editFont) {
        s_editFont = CreateFontW(-k96(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Segoe UI");
    }
    s_edit = CreateWindowExW(0, L"EDIT", nullptr, WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                             r.left, r.top, r.right - r.left, r.bottom - r.top, g.grid, nullptr, g.inst, nullptr);
    SendMessageW(s_edit, WM_SETFONT, reinterpret_cast<WPARAM>(s_editFont), TRUE);
    SendMessageW(s_edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(k96(3), k96(3)));
    SetWindowSubclass(s_edit, editProc, 1, 0);
    if (initial && *initial) {
        SetWindowTextW(s_edit, initial);
        int n = lstrlenW(initial);
        SendMessageW(s_edit, EM_SETSEL, n, n);
    } else {
        SetWindowTextW(s_edit, s_editOrig.c_str());
        SendMessageW(s_edit, EM_SETSEL, 0, -1);
    }
    SetFocus(s_edit);
}

bool gridCanPaste() { return IsClipboardFormatAvailable(CF_UNICODETEXT) != 0; }

void gridCopy() {
    if (g.selFirst() >= g.rows() || g.cols.empty()) return;   // só a linha em branco
    Col c = g.cols[g.curCol];
    std::wstring text = g.curRow == g.anchorRow && c != Col::Row ? cellText(g.proj, g.curRow, c)
                                                                 : copyRows(g.proj, g.selFirst(), g.selLast(), g.cols);
    if (!writeClip(text)) showError(L"N\u00E3o foi poss\u00EDvel copiar: a \u00E1rea de transfer\u00EAncia est\u00E1 em uso");
}

void gridPaste() {
    gridCommitEdit();
    std::wstring text, err;
    if (!readClip(text)) { showError(L"N\u00E3o h\u00E1 texto para colar"); return; }
    PasteReport rep;
    // Com várias linhas selecionadas, a colagem começa na primeira.
    if (!tryEdit([&](Project& p) { return pasteClip(p, g.selFirst(), g.cols, g.curCol, text, rep, err); })) { showError(err); return; }
    if (rep.updated == 0 && rep.added == g.rows()) {          // primeiras tarefas: mostra o começo delas
        g.chartScrollDay = g.proj.start - 2;
        syncScroll();
    }
    moveTo(rep.last, g.curCol, false);
    g.anchorRow = rep.first;
    SetFocus(g.grid);
    g.lastError = rep.summary();
    updateStatus();
    if (rep.needsAttention()) MessageBoxW(g.main, rep.text().c_str(), L"Colar", MB_ICONINFORMATION);
}

int visibleRows() {
    RECT a{}, b{};
    if (g.grid) GetClientRect(g.grid, &a);
    if (g.chart) GetClientRect(g.chart, &b);
    int h = std::min(a.bottom, b.bottom);
    int rh = scale(kRowH96, dpiOf(g.grid));
    return std::max(1, (h - scale(kHeaderH96, dpiOf(g.grid))) / std::max(1, rh));
}

void scrollRowsTo(int top) {
    int maxTop = std::max(0, g.rows() + 1 - visibleRows());
    top = std::clamp(top, 0, maxTop);
    if (top == g.topRow) return;
    gridCommitEdit();
    g.topRow = top;
    syncScroll();
    InvalidateRect(g.grid, nullptr, FALSE);
    InvalidateRect(g.chart, nullptr, FALSE);
}

bool registerGridClass(HINSTANCE inst) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = gridProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"GanttGrid";
    return RegisterClassExW(&wc) != 0;
}

} // namespace gantt
