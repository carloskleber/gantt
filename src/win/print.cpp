// Paginação, visualização prévia e impressão (SDD §8). O mesmo Renderer desenha tela e papel.
#include "app.hpp"
#include "views.hpp"
#include "renderer.hpp"
#include "../core/resources.hpp"
#include "../core/text.hpp"
#include "../core/version.hpp"
#include <objbase.h>   // STDMETHOD, necessário para PRINTDLGEX em <commdlg.h>
#include <commctrl.h>
#include <commdlg.h>
#include <winspool.h>
#include <algorithm>
#include <cmath>

namespace gantt {

namespace {

constexpr double kMarginMm = 10.0;
constexpr int kPageHeader96 = 52;
constexpr int kPageFooter96 = 40;   // legenda e página; crédito e data
constexpr int kGap96 = 6;

void paperMm(Paper p, bool landscape, double& w, double& h) {
    switch (p) {
        case Paper::A3: w = 297; h = 420; break;
        case Paper::Letter: w = 215.9; h = 279.4; break;
        default: w = 210; h = 297; break;
    }
    if (landscape) std::swap(w, h);
}

short dmPaper(Paper p) {
    switch (p) {
        case Paper::A3: return DMPAPER_A3;
        case Paper::Letter: return DMPAPER_LETTER;
        default: return DMPAPER_A4;
    }
}

// Paginação em px96 (1 polegada = 96).
struct Pagination {
    double pageW = 0, pageH = 0;     // papel inteiro
    double areaW = 0, areaH = 0;     // área útil (sem margens)
    double bodyH = 0;                // área para tabela + gráfico
    double scale = 1;                // escala do corpo
    double gridW = 0, contentW = 0;
    double stripW = 0;               // largura de conteúdo por página
    int strips = 1, rowsPerPage = 1, vpages = 1;
    Day from = 0, to = 0;
    double ppd = 8;
    std::vector<Col> cols;
    std::vector<int> colW;
    int pages() const { return strips * vpages; }
};

Pagination paginate() {
    const PrintSettings& ps = g.proj.print;
    Pagination pg;
    double wmm, hmm;
    paperMm(ps.paper, ps.landscape, wmm, hmm);
    pg.pageW = wmm / 25.4 * 96;
    pg.pageH = hmm / 25.4 * 96;
    double m = kMarginMm / 25.4 * 96;
    pg.areaW = pg.pageW - 2 * m;
    pg.areaH = pg.pageH - 2 * m;
    pg.bodyH = pg.areaH - kPageHeader96 - kPageFooter96 - 2 * kGap96;

    pg.cols = ps.columns.empty() ? std::vector<Col>{ Col::Name } : ps.columns;
    for (Col c : pg.cols) { pg.colW.push_back(g.colWidth[static_cast<int>(c)]); pg.gridW += pg.colW.back(); }

    // Intervalo de datas
    Day lo = g.proj.start, hi = std::max(g.proj.finish, g.proj.start + 1);
    for (const auto& t : g.proj.tasks) {
        lo = std::min(lo, t.es); hi = std::max(hi, t.ef);
        if (ps.showBaseline && t.blStart) lo = std::min(lo, *t.blStart);
        if (ps.showBaseline && t.blFinish) hi = std::max(hi, *t.blFinish + 1);
    }
    // Espaço para o texto à direita das últimas barras (data do marco ou responsáveis).
    if (!ps.to) {
        Day end = hi + 4;
        for (const auto& t : g.proj.tasks) {
            size_t chars = t.isMilestone() ? 6 : ps.showResources ? displayLength(resourcesText(g.proj, t)) : 0;
            if (chars) end = std::max(end, t.ef + static_cast<Day>(std::ceil((12 + 6.5 * static_cast<double>(chars)) / kZoomLevels[g.zoom])) + 1);
        }
        hi = end - 4;
    }
    pg.from = ps.from ? *ps.from : lo - 2;
    pg.to = ps.to ? *ps.to + 1 : hi + 4;
    if (pg.to <= pg.from) pg.to = pg.from + 1;
    pg.ppd = kZoomLevels[g.zoom];
    pg.contentW = pg.gridW + (pg.to - pg.from) * pg.ppd;
    double contentH = kHeaderH96 + std::max(1, g.rows()) * kRowH96;

    if (ps.pagesWide > 0) pg.scale = std::clamp(ps.pagesWide * pg.areaW / pg.contentW, 0.05, 2.0);
    else pg.scale = 1.0;
    pg.stripW = pg.areaW / pg.scale;
    pg.strips = std::max(1, static_cast<int>(std::ceil(pg.contentW / pg.stripW - 1e-6)));
    double bodyContentH = pg.bodyH / pg.scale;
    pg.rowsPerPage = std::max(1, static_cast<int>((bodyContentH - kHeaderH96) / kRowH96));
    pg.vpages = std::max(1, (g.rows() + pg.rowsPerPage - 1) / pg.rowsPerPage);
    (void)contentH;
    return pg;
}

HFONT font(double k, int px96, bool bold) {
    return CreateFontW(-std::max(1, static_cast<int>(std::lround(px96 * k))), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0,
                       DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Segoe UI");
}

void drawText(HDC dc, const std::wstring& s, RECT r, UINT fmt, HFONT f) {
    HGDIOBJ o = SelectObject(dc, f);
    SetTextColor(dc, RGB(0, 0, 0));
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s.c_str(), static_cast<int>(s.size()), &r, fmt | DT_NOPREFIX | DT_SINGLELINE);
    SelectObject(dc, o);
}

// Desenha a página 'page' com a área útil começando em (ox, oy) e k pixels por px96.
void drawPage(HDC dc, const Pagination& pg, int page, double k, int ox, int oy) {
    const PrintSettings& ps = g.proj.print;
    auto X = [&](double v) { return ox + static_cast<int>(std::lround(v * k)); };
    auto Y = [&](double v) { return oy + static_cast<int>(std::lround(v * k)); };
    int vp = page / pg.strips, strip = page % pg.strips;

    // Cabeçalho
    HFONT big = font(k, 17, true), norm = font(k, 12, false), fontSmall = font(k, 11, false);
    std::wstring title = g.proj.name.empty() ? L"Cronograma" : g.proj.name;
    drawText(dc, title, RECT{ X(0), Y(0), X(pg.areaW * 0.62), Y(26) }, DT_LEFT | DT_BOTTOM | DT_END_ELLIPSIS, big);
    if (!g.proj.client.empty())
        drawText(dc, L"Cliente: " + g.proj.client, RECT{ X(0), Y(28), X(pg.areaW * 0.62), Y(46) }, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS, norm);
    std::wstring r1 = L"In\u00EDcio: " + formatBr(g.proj.start) + L"    T\u00E9rmino: " +
                      formatBr(g.proj.lastDay);
    std::wstring r2 = g.proj.statusDate ? L"Data de status: " + formatBr(*g.proj.statusDate) : std::wstring();
    drawText(dc, r1, RECT{ X(pg.areaW * 0.5), Y(4), X(pg.areaW), Y(24) }, DT_RIGHT | DT_VCENTER, norm);
    drawText(dc, r2, RECT{ X(pg.areaW * 0.5), Y(28), X(pg.areaW), Y(46) }, DT_RIGHT | DT_VCENTER, norm);
    {
        RECT line{ X(0), Y(kPageHeader96 - 2), X(pg.areaW), Y(kPageHeader96 - 2) + std::max(1, static_cast<int>(k)) };
        HBRUSH b = CreateSolidBrush(RGB(80, 80, 80)); FillRect(dc, &line, b); DeleteObject(b);
    }

    // Corpo
    double bodyTop = kPageHeader96 + kGap96;
    int bx0 = X(0), by0 = Y(bodyTop), bx1 = X(pg.areaW), by1 = Y(bodyTop + pg.bodyH);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, bx0, by0, bx1, by1);
    RenderOpts o;
    o.p = &g.proj;
    o.cols = pg.cols;
    o.colW96 = pg.colW;
    o.k = k * pg.scale;
    o.rowH96 = kRowH96;
    o.headerH96 = kHeaderH96;
    o.pxPerDay96 = pg.ppd;
    o.critical = ps.showCritical;
    o.baseline = ps.showBaseline;
    o.links = ps.showLinks;
    o.resources = ps.showResources;
    o.print = true;
    int first = vp * pg.rowsPerPage;
    int count = std::min(pg.rowsPerPage, g.rows() - first);
    double offset = strip * pg.stripW;           // deslocamento horizontal no conteúdo
    {
        Renderer r(dc, o);
        int gx = bx0 + static_cast<int>(std::lround(-offset * o.k));
        int cx = bx0 + static_cast<int>(std::lround((pg.gridW - offset) * o.k));
        int hh = r.px(kHeaderH96);
        int chartW = static_cast<int>(std::lround((pg.contentW - pg.gridW) * o.k));
        if (pg.gridW - offset > 0) {
            r.gridHeader(gx, by0);
            if (count > 0) r.gridRows(gx, by0 + hh, first, count);
        }
        // Gráfico só até o fim do conteúdo
        int saved2 = SaveDC(dc);
        IntersectClipRect(dc, std::max(cx, bx0), by0, std::min(cx + chartW, bx1), by1);
        int rowsH = r.px(kRowH96) * std::max(0, count);
        if (count > 0) r.chartRows(cx, by0 + hh, chartW, first, count, pg.from);
        r.chartHeader(cx, by0, chartW, pg.from);
        RestoreDC(dc, saved2);
        // Moldura do corpo
        int right = std::min(cx + chartW, bx1);
        RECT fr{ bx0, by0, right, by0 + hh + rowsH };
        HBRUSH b = CreateSolidBrush(RGB(150, 150, 150)); FrameRect(dc, &fr, b); DeleteObject(b);
    }
    RestoreDC(dc, saved);

    // Rodapé
    double fy = pg.areaH - kPageFooter96, mid = fy + kPageFooter96 / 2.0;
    {
        RenderOpts lo; lo.p = &g.proj; lo.k = k; lo.critical = ps.showCritical; lo.baseline = ps.showBaseline; lo.print = true;
        Renderer r(dc, lo);
        r.legend(X(0), Y(fy + kPageFooter96 / 4.0));
    }
    drawText(dc, fromUtf8(GANTT_CREDIT GANTT_URL), RECT{ X(0), Y(mid), X(pg.areaW * 0.7), Y(pg.areaH) }, DT_LEFT | DT_VCENTER, fontSmall);
    std::wstring pgTxt = L"P\u00E1gina " + toWString(page + 1) + L" de " + toWString(pg.pages());
    drawText(dc, pgTxt, RECT{ X(pg.areaW * 0.6), Y(fy), X(pg.areaW), Y(mid) }, DT_RIGHT | DT_VCENTER, fontSmall);
    drawText(dc, L"Impresso em " + formatBr(today()), RECT{ X(pg.areaW * 0.7), Y(mid), X(pg.areaW), Y(pg.areaH) }, DT_RIGHT | DT_VCENTER, fontSmall);
    DeleteObject(big); DeleteObject(norm); DeleteObject(fontSmall);
}

// ------------------------------------------------------------------ visualização prévia

HWND s_preview = nullptr;
int s_page = 0;
HWND s_btn[5] = {};
HWND s_label = nullptr;
HFONT s_uiFont = nullptr;
enum { BTN_PREV = 3001, BTN_NEXT, BTN_SETUP, BTN_PRINT, BTN_CLOSE };

int toolbarH(HWND w) { return scale(40, dpiOf(w)); }

void updateLabel() {
    Pagination pg = paginate();
    if (s_page >= pg.pages()) s_page = pg.pages() - 1;
    if (s_page < 0) s_page = 0;
    std::wstring s = L"P\u00E1gina " + toWString(s_page + 1) + L" de " + toWString(pg.pages()) +
                     L"   (" + toWString(pg.strips) + L" de largura \u00D7 " + toWString(pg.vpages) + L" de altura, escala " +
                     toWString(static_cast<long long>(std::lround(pg.scale * 100))) + L"%)";
    SetWindowTextW(s_label, s.c_str());
    EnableWindow(s_btn[0], s_page > 0);
    EnableWindow(s_btn[1], s_page + 1 < pg.pages());
}

void layoutPreview(HWND hwnd) {
    int dpi = dpiOf(hwnd);
    if (s_uiFont) DeleteObject(s_uiFont);
    NONCLIENTMETRICSW ncm{ sizeof(ncm) };
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, static_cast<UINT>(dpi));
    s_uiFont = CreateFontIndirectW(&ncm.lfMessageFont);
    int x = scale(8, dpi), y = scale(7, dpi), h = scale(26, dpi);
    const int widths[5] = { 90, 90, 150, 100, 80 };
    for (int i = 0; i < 5; ++i) {
        int w = scale(widths[i], dpi);
        MoveWindow(s_btn[i], x, y, w, h, TRUE);
        SendMessageW(s_btn[i], WM_SETFONT, reinterpret_cast<WPARAM>(s_uiFont), TRUE);
        x += w + scale(6, dpi);
    }
    MoveWindow(s_label, x + scale(10, dpi), y + scale(5, dpi), scale(520, dpi), h, TRUE);
    SendMessageW(s_label, WM_SETFONT, reinterpret_cast<WPARAM>(s_uiFont), TRUE);
}

void paintPreview(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc; GetClientRect(hwnd, &rc);
    int top = toolbarH(hwnd);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, std::max<LONG>(1, rc.right), std::max<LONG>(1, rc.bottom));
    HGDIOBJ ob = SelectObject(mem, bmp);
    FillRect(mem, &rc, GetSysColorBrush(COLOR_BTNFACE));
    RECT area{ 0, top, rc.right, rc.bottom };
    HBRUSH bg = CreateSolidBrush(RGB(128, 128, 128));
    FillRect(mem, &area, bg);
    DeleteObject(bg);

    Pagination pg = paginate();
    int pad = scale(16, dpiOf(hwnd));
    double availW = rc.right - 2.0 * pad, availH = rc.bottom - top - 2.0 * pad;
    if (availW > 10 && availH > 10) {
        double k = std::min(availW / pg.pageW, availH / pg.pageH);
        int pw = static_cast<int>(pg.pageW * k), ph = static_cast<int>(pg.pageH * k);
        int px = (rc.right - pw) / 2, py = top + pad + static_cast<int>((availH - ph) / 2);
        RECT shadow{ px + 4, py + 4, px + pw + 4, py + ph + 4 };
        HBRUSH sb = CreateSolidBrush(RGB(70, 70, 70)); FillRect(mem, &shadow, sb); DeleteObject(sb);
        RECT page{ px, py, px + pw, py + ph };
        FillRect(mem, &page, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        double m = kMarginMm / 25.4 * 96;
        int saved = SaveDC(mem);
        IntersectClipRect(mem, px, py, px + pw, py + ph);
        drawPage(mem, pg, s_page, k, px + static_cast<int>(m * k), py + static_cast<int>(m * k));
        RestoreDC(mem, saved);
    }
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

void gotoPage(int p) {
    s_page = p;
    updateLabel();
    InvalidateRect(s_preview, nullptr, FALSE);
}

LRESULT CALLBACK previewProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        const wchar_t* labels[5] = { L"\u25C0 Anterior", L"Pr\u00F3xima \u25B6", L"Configurar p\u00E1gina...", L"Imprimir...", L"Fechar" };
        for (int i = 0; i < 5; ++i)
            s_btn[i] = CreateWindowExW(0, L"BUTTON", labels[i], WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                       0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(BTN_PREV + i)), g.inst, nullptr);
        s_label = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd, nullptr, g.inst, nullptr);
        layoutPreview(hwnd);
        updateLabel();
        return 0;
    }
    case WM_DPICHANGED: {
        RECT* r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layoutPreview(hwnd);
        return 0;
    }
    case WM_SIZE: InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: paintPreview(hwnd); return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
            case BTN_PREV: gotoPage(s_page - 1); break;
            case BTN_NEXT: gotoPage(s_page + 1); break;
            case BTN_SETUP: if (pageSetupDialog(hwnd)) gotoPage(s_page); break;
            case BTN_PRINT: printProject(hwnd); break;
            case BTN_CLOSE: DestroyWindow(hwnd); break;
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        else if (wp == VK_NEXT || wp == VK_RIGHT || wp == VK_DOWN) gotoPage(std::min(s_page + 1, paginate().pages() - 1));
        else if (wp == VK_PRIOR || wp == VK_LEFT || wp == VK_UP) gotoPage(std::max(0, s_page - 1));
        else if (wp == VK_HOME) gotoPage(0);
        else if (wp == VK_END) gotoPage(paginate().pages() - 1);
        return 0;
    case WM_MOUSEWHEEL:
        if (GET_WHEEL_DELTA_WPARAM(wp) < 0) gotoPage(std::min(s_page + 1, paginate().pages() - 1));
        else gotoPage(std::max(0, s_page - 1));
        return 0;
    case WM_DESTROY:
        s_preview = nullptr;
        EnableWindow(g.main, TRUE);
        SetActiveWindow(g.main);
        if (s_uiFont) { DeleteObject(s_uiFont); s_uiFont = nullptr; }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool registerPreviewClass(HINSTANCE inst) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = previewProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"GanttPreview";
    return RegisterClassExW(&wc) != 0;
}

void showPreview(HWND owner) {
    gridCommitEdit();
    if (s_preview) { SetForegroundWindow(s_preview); return; }
    s_page = 0;
    RECT r; GetWindowRect(g.main, &r);
    s_preview = CreateWindowExW(0, L"GanttPreview", L"Visualizar impress\u00E3o - GanttASAP", WS_OVERLAPPEDWINDOW,
                                r.left + 30, r.top + 30, std::max(600L, (r.right - r.left) - 60), std::max(400L, (r.bottom - r.top) - 60),
                                owner, nullptr, g.inst, nullptr);
    if (!s_preview) return;
    EnableWindow(g.main, FALSE);   // modal em relação à janela principal
    ShowWindow(s_preview, SW_SHOW);
    SetFocus(s_preview);
}

// Imprime as páginas [first, last]. output = arquivo de saída (nullptr: quem decide é a impressora).
static bool printPages(HDC dc, const Pagination& pg, int first, int last, const wchar_t* output) {
    int dpiX = GetDeviceCaps(dc, LOGPIXELSX);
    int offX = GetDeviceCaps(dc, PHYSICALOFFSETX), offY = GetDeviceCaps(dc, PHYSICALOFFSETY);
    double k = dpiX / 96.0;
    int m = static_cast<int>(kMarginMm / 25.4 * dpiX);
    std::wstring docName = g.proj.name.empty() ? std::wstring(L"Cronograma") : g.proj.name;
    DOCINFOW di{ sizeof(di) };
    di.lpszDocName = docName.c_str();
    di.lpszOutput = output;
    if (StartDocW(dc, &di) <= 0) return GetLastError() == ERROR_CANCELLED;   // "Salvar como" cancelado
    bool ok = true;
    for (int p = first; p <= last && ok; ++p) {
        ok = StartPage(dc) > 0;
        if (!ok) break;
        drawPage(dc, pg, p, k, m - offX, m - offY);
        ok = EndPage(dc) > 0;
    }
    if (!ok) { AbortDoc(dc); return false; }
    return EndDoc(dc) > 0;
}

// Gera um PDF sem diálogos, pela impressora do Windows (linha de comando: gantt.exe arquivo /pdf saida.pdf).
bool printToPdf(const std::wstring& output) {
    wchar_t printer[] = L"Microsoft Print to PDF";
    HANDLE hp = nullptr;
    if (!OpenPrinterW(printer, &hp, nullptr)) return false;
    bool ok = false;
    LONG n = DocumentPropertiesW(nullptr, hp, printer, nullptr, nullptr, 0);
    if (n > 0) {
        std::vector<BYTE> buf(static_cast<size_t>(n));
        DEVMODEW* dm = reinterpret_cast<DEVMODEW*>(buf.data());
        if (DocumentPropertiesW(nullptr, hp, printer, dm, nullptr, DM_OUT_BUFFER) == IDOK) {
            const PrintSettings& ps = g.proj.print;
            dm->dmFields |= DM_PAPERSIZE | DM_ORIENTATION;
            dm->dmPaperSize = dmPaper(ps.paper);
            dm->dmOrientation = ps.landscape ? DMORIENT_LANDSCAPE : DMORIENT_PORTRAIT;
            DocumentPropertiesW(nullptr, hp, printer, dm, dm, DM_IN_BUFFER | DM_OUT_BUFFER);
            if (HDC dc = CreateDCW(L"WINSPOOL", printer, nullptr, dm)) {
                Pagination pg = paginate();
                ok = printPages(dc, pg, 0, pg.pages() - 1, output.c_str());
                DeleteDC(dc);
            }
        }
    }
    ClosePrinter(hp);
    return ok;
}

void printProject(HWND owner) {
    gridCommitEdit();
    const PrintSettings& ps = g.proj.print;

    // Pré-configura papel e orientação no DEVMODE da impressora padrão.
    PRINTDLGEXW pd{};
    pd.lStructSize = sizeof(pd);
    pd.hwndOwner = owner;
    pd.Flags = PD_RETURNDEFAULT;
    if (PrintDlgExW(&pd) == S_OK && pd.hDevMode) {
        DEVMODEW* dm = static_cast<DEVMODEW*>(GlobalLock(pd.hDevMode));
        if (dm) {
            dm->dmFields |= DM_PAPERSIZE | DM_ORIENTATION;
            dm->dmPaperSize = dmPaper(ps.paper);
            dm->dmOrientation = ps.landscape ? DMORIENT_LANDSCAPE : DMORIENT_PORTRAIT;
            GlobalUnlock(pd.hDevMode);
        }
    }
    Pagination pg = paginate();
    PRINTPAGERANGE range{ 1, static_cast<DWORD>(pg.pages()) };
    pd.Flags = PD_RETURNDC | PD_NOSELECTION | PD_NOCURRENTPAGE | PD_USEDEVMODECOPIESANDCOLLATE;
    pd.nPageRanges = 1;
    pd.nMaxPageRanges = 1;
    pd.lpPageRanges = &range;
    pd.nMinPage = 1;
    pd.nMaxPage = static_cast<DWORD>(pg.pages());
    pd.nCopies = 1;
    pd.nStartPage = START_PAGE_GENERAL;
    HRESULT hr = PrintDlgExW(&pd);
    if (hr == S_OK && pd.dwResultAction == PD_RESULT_PRINT && pd.hDC) {
        HDC dc = pd.hDC;
        int firstP = 0, lastP = pg.pages() - 1;
        if (pd.Flags & PD_PAGENUMS) {
            firstP = std::max(0, static_cast<int>(range.nFromPage) - 1);
            lastP = std::min(lastP, static_cast<int>(range.nToPage) - 1);
        }
        if (!printPages(dc, pg, firstP, lastP, nullptr))
            MessageBoxW(owner, L"N\u00E3o foi poss\u00EDvel concluir a impress\u00E3o.", L"GanttASAP", MB_ICONERROR);
    }
    if (pd.hDC) DeleteDC(pd.hDC);
    if (pd.hDevMode) GlobalFree(pd.hDevMode);
    if (pd.hDevNames) GlobalFree(pd.hDevNames);
}

} // namespace gantt
