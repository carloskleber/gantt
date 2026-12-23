// WinMain, janela principal, menu, barra de ferramentas, divisor, arquivos.
#include "app.hpp"
#include "views.hpp"
#include "../core/edit.hpp"
#include "../core/gantt_file.hpp"
#include "../core/html.hpp"
#include "../core/mspdi.hpp"
#include "../core/text.hpp"
#include "../core/version.hpp"
#include "../res/resource.h"
#include <objbase.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <algorithm>

namespace gantt {

App g;
const double kZoomLevels[] = { 0.25, 0.5, 1, 2, 3, 5, 8, 12, 18, 26, 36 };
const int kZoomCount = sizeof(kZoomLevels) / sizeof(kZoomLevels[0]);

static bool s_dragSplit = false;

int dpiOf(HWND w) {
    UINT d = w ? GetDpiForWindow(w) : 0;
    return d ? static_cast<int>(d) : 96;
}

void App::changed() {
    recalc();
    if (curRow > rows()) curRow = rows();
    if (anchorRow > rows()) anchorRow = rows();
    if (curRow < 0) curRow = 0;
    syncScroll();
    InvalidateRect(grid, nullptr, FALSE);
    InvalidateRect(chart, nullptr, FALSE);
    updateTitle();
    updateStatus();
}

bool tryEdit(const std::function<bool(Project&)>& fn) {
    Project copy = g.proj;
    if (!fn(copy)) return false;
    g.hist.push(g.proj);
    g.proj = std::move(copy);
    g.lastError.clear();
    g.changed();
    return true;
}

void showError(const std::wstring& msg) {
    g.lastError = msg;
    MessageBeep(MB_ICONWARNING);
    updateStatus();
}

static std::wstring fileTitle() {
    if (g.path.empty()) return L"Sem t\u00EDtulo";
    size_t s = g.path.find_last_of(L"\\/");
    return s == std::wstring::npos ? g.path : g.path.substr(s + 1);
}

void updateTitle() {
    std::wstring t = fileTitle() + (g.hist.isDirty() ? L"*" : L"") + L" - GanttASAP";
    SetWindowTextW(g.main, t.c_str());
}

void updateStatus() {
    if (!g.status) return;
    std::wstring a = L"T\u00E9rmino: " + (g.proj.tasks.empty() ? std::wstring(L"-") : formatBr(g.proj.lastDay));
    std::wstring b = toWString(g.rows()) + (g.rows() == 1 ? L" tarefa" : L" tarefas");
    std::wstring c = !g.lastError.empty() ? g.lastError : g.sched.message();
    SendMessageW(g.status, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(a.c_str()));
    SendMessageW(g.status, SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(b.c_str()));
    SendMessageW(g.status, SB_SETTEXTW, 2, reinterpret_cast<LPARAM>(c.c_str()));
}

void ensureRowVisible(int row) {
    int vis = std::max(1, visibleRows());
    if (row < g.topRow) scrollRowsTo(row);
    else if (row >= g.topRow + vis) scrollRowsTo(row - vis + 1);
}

// ------------------------------------------------------------------ arquivos

static bool readAll(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart < (64ll << 20);
    if (ok) {
        out.resize(static_cast<size_t>(sz.QuadPart));
        DWORD got = 0;
        ok = out.empty() || (ReadFile(h, &out[0], static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size());
    }
    CloseHandle(h);
    return ok;
}

static bool writeAll(const std::wstring& path, const std::string& data) {
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = data.empty() || (WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &put, nullptr) && put == data.size());
    ok = FlushFileBuffers(h) && ok;
    CloseHandle(h);
    if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}

static void resetView() {
    g.hist.clear();
    g.curRow = g.anchorRow = 0;
    g.curCol = std::min<int>(1, static_cast<int>(g.cols.size()) - 1);
    g.topRow = 0;
    g.lastError.clear();
    g.recalc();
    g.chartScrollDay = g.proj.start - 2;
    g.changed();
}

static void newProject() {
    g.proj = Project();
    g.proj.name = L"Novo projeto";
    g.proj.start = today();
    g.path.clear();
    resetView();
}

static void message(const std::wstring& text, UINT icon, const wchar_t* title = L"GanttASAP") {
    if (!g.quiet) MessageBoxW(g.main, text.c_str(), title, icon);
}

// Vira um documento novo, ainda não salvo; o .xml original não é alterado.
static bool importXml(const std::wstring& path, const std::string& data) {
    Project p; ImportReport rep; std::wstring err;
    if (!importMspdi(data, p, rep, err)) {
        message(L"N\u00E3o foi poss\u00EDvel importar " + path + L"\n\n" + err + L".", MB_ICONERROR);
        return false;
    }
    g.proj = std::move(p);
    g.path.clear();
    resetView();
    g.hist.markDirty();
    updateTitle();
    message(rep.text(), MB_ICONINFORMATION, L"Importar do MS Project");
    return true;
}

bool openFile(const std::wstring& path) {
    std::string data;
    if (!readAll(path, data)) {
        message(L"N\u00E3o foi poss\u00EDvel abrir o arquivo:\n" + path, MB_ICONERROR);
        return false;
    }
    if (looksLikeXml(data)) return importXml(path, data);
    if (looksLikeMpp(data)) {
        message(L"Este \u00E9 um arquivo bin\u00E1rio do MS Project (.mpp), que o GanttASAP n\u00E3o l\u00EA.\n\n"
                            L"No MS Project, use Arquivo > Salvar como e escolha \"Formato XML (*.xml)\"; depois importe o .xml aqui.", MB_ICONINFORMATION);
        return false;
    }
    Project p; ParseError err;
    if (!readGantt(data, p, err)) {
        message(L"Erro ao ler " + path + L"\n\n" + err.text(), MB_ICONERROR);
        return false;
    }
    g.proj = std::move(p);
    wchar_t full[MAX_PATH * 2];
    DWORD n = GetFullPathNameW(path.c_str(), MAX_PATH * 2, full, nullptr);
    g.path = (n > 0 && n < MAX_PATH * 2) ? std::wstring(full) : path;
    if (!g.quiet) addRecent(g.path);
    resetView();
    return true;
}

static bool saveTo(const std::wstring& path) {
    gridCommitEdit();
    if (!writeAll(path, writeGantt(g.proj, true))) {
        MessageBoxW(g.main, (L"N\u00E3o foi poss\u00EDvel salvar em:\n" + path).c_str(), L"GanttASAP", MB_ICONERROR);
        return false;
    }
    g.path = path;
    g.hist.markSaved();
    addRecent(path);
    updateTitle();
    return true;
}

enum class FileKind { Gantt, Xml, Html };

static bool fileDialog(bool save, std::wstring& path, FileKind kind = FileKind::Gantt) {
    wchar_t buf[MAX_PATH * 2] = L"";
    if (save) {
        std::wstring def = g.path.empty() ? g.proj.name : path;
        for (auto& c : def) if (wcschr(L"\\/:*?\"<>|", c)) c = L'_';
        lstrcpynW(buf, def.c_str(), MAX_PATH);
    }
    OPENFILENAMEW of{};
    of.lStructSize = sizeof(of);
    of.hwndOwner = g.main;
    of.lpstrFilter = L"Cronogramas GanttASAP (*.gantt)\0*.gantt\0XML do MS Project (*.xml)\0*.xml\0Todos os arquivos (*.*)\0*.*\0";
    if (kind == FileKind::Xml) of.lpstrFilter = L"XML do MS Project (*.xml)\0*.xml\0Todos os arquivos (*.*)\0*.*\0";
    if (kind == FileKind::Html) of.lpstrFilter = L"P\u00E1gina HTML (*.html)\0*.html\0";
    of.lpstrFile = buf;
    of.nMaxFile = MAX_PATH * 2;
    of.lpstrDefExt = kind == FileKind::Html ? L"html" : L"gantt";
    of.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    BOOL ok = save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of);
    if (!ok) return false;
    path = buf;
    return true;
}

static bool save(bool as) {
    std::wstring p = g.path;
    if (as || p.empty()) { if (!fileDialog(true, p)) return false; }
    return saveTo(p);
}

// Exporta o que está na tela: colunas, opções de exibição e zoom.
static bool exportHtml(const std::wstring& path) {
    HtmlOptions o;
    o.cols = g.cols;
    for (Col c : g.cols) o.colWidths.push_back(g.colWidth[static_cast<int>(c)]);
    o.gridWidth = g.splitter;
    o.zoomLevels.assign(kZoomLevels, kZoomLevels + kZoomCount);
    o.zoom = g.zoom;
    o.critical = g.showCritical;
    o.baseline = g.showBaseline;
    o.links = g.showLinks;
    o.resources = g.showResources;
    return writeAll(path, writeHtml(g.proj, o));
}

static void exportHtmlDialog(HWND owner) {
    gridCommitEdit();
    std::wstring p = g.path;
    size_t dot = p.find_last_of(L'.');
    if (dot != std::wstring::npos && p.find_first_of(L"\\/", dot) == std::wstring::npos) p.resize(dot);
    if (!p.empty()) p = p.substr(p.find_last_of(L"\\/") + 1) + L".html";
    if (!fileDialog(true, p, FileKind::Html)) return;
    if (!exportHtml(p)) {
        message(L"N\u00E3o foi poss\u00EDvel salvar em:\n" + p, MB_ICONERROR);
        return;
    }
    if (MessageBoxW(owner, (L"Cronograma exportado para:\n" + p + L"\n\nAbrir no navegador?").c_str(), L"Exportar para HTML", MB_YESNO | MB_ICONQUESTION) == IDYES)
        ShellExecuteW(owner, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// true = pode continuar (salvou ou descartou)
static bool confirmDiscard() {
    gridCommitEdit();
    if (!g.hist.isDirty()) return true;
    std::wstring msg = L"Salvar as altera\u00E7\u00F5es em \"" + fileTitle() + L"\"?";
    int r = MessageBoxW(g.main, msg.c_str(), L"GanttASAP", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return false;
    if (r == IDYES) return save(false);
    return true;
}

// ------------------------------------------------------------------ menu e comandos

static void rebuildRecentMenu() {
    HMENU file = GetSubMenu(GetMenu(g.main), 0);
    if (!file) return;
    // Remove itens recentes antigos
    for (int id = ID_FILE_RECENT; id < ID_FILE_RECENT + 10; ++id) DeleteMenu(file, id, MF_BYCOMMAND);
    // Posição: antes do último separador (que antecede "Sair")
    int count = GetMenuItemCount(file);
    int pos = count - 2;
    if (g.recent.empty()) {
        InsertMenuW(file, pos, MF_BYPOSITION | MF_STRING | MF_GRAYED, ID_FILE_RECENT, L"(sem arquivos recentes)");
        return;
    }
    for (size_t i = 0; i < g.recent.size() && i < 9; ++i) {
        std::wstring label = L"&" + toWString(static_cast<long long>(i) + 1) + L" " + g.recent[i];
        InsertMenuW(file, pos + static_cast<int>(i), MF_BYPOSITION | MF_STRING, ID_FILE_RECENT + static_cast<UINT>(i), label.c_str());
    }
}

void addRecent(const std::wstring& path) {
    auto it = std::find_if(g.recent.begin(), g.recent.end(), [&](const std::wstring& s) { return lstrcmpiW(s.c_str(), path.c_str()) == 0; });
    if (it != g.recent.end()) g.recent.erase(it);
    g.recent.insert(g.recent.begin(), path);
    if (g.recent.size() > 8) g.recent.resize(8);
    if (g.main) rebuildRecentMenu();
    saveConfig();
}

static void updateMenus(HMENU m) {
    auto en = [&](UINT id, bool on) { EnableMenuItem(m, id, MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED)); };
    auto ck = [&](UINT id, bool on) { CheckMenuItem(m, id, MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED)); };
    bool hasTask = g.curRow < g.rows();
    en(ID_EDIT_UNDO, g.hist.canUndo());
    en(ID_EDIT_REDO, g.hist.canRedo());
    en(ID_EDIT_COPY, g.selFirst() < g.rows());
    en(ID_EDIT_PASTE, gridCanPaste());
    en(ID_TASK_DELETE, hasTask);
    en(ID_TASK_INDENT, hasTask && canIndent(g.proj, g.selFirst()));
    en(ID_TASK_OUTDENT, hasTask && g.selLast() < g.rows() && canOutdent(g.proj, g.selFirst(), g.selLast()));
    en(ID_TASK_UP, hasTask);
    en(ID_TASK_DOWN, hasTask);
    en(ID_TASK_INFO, hasTask);
    en(ID_TASK_GOTO, hasTask);
    bool colored = false;
    for (int i = g.selFirst(); i <= g.selLast() && i < g.rows(); ++i) colored = colored || g.proj.tasks[i].color;
    en(ID_TASK_COLOR, g.selFirst() < g.rows());
    en(ID_TASK_AUTOCOLOR, colored);
    en(ID_VIEW_ZOOMIN, g.zoom < kZoomCount - 1);
    en(ID_VIEW_ZOOMOUT, g.zoom > 0);
    ck(ID_VIEW_CRITICAL, g.showCritical);
    ck(ID_VIEW_BASELINE, g.showBaseline);
    ck(ID_VIEW_LINKS, g.showLinks);
    ck(ID_VIEW_RESOURCES, g.showResources);
    for (int c = 0; c < static_cast<int>(Col::Count); ++c)
        ck(ID_VIEW_COL + c, std::find(g.cols.begin(), g.cols.end(), static_cast<Col>(c)) != g.cols.end());
}

static void toggleColumn(Col c) {
    auto it = std::find(g.cols.begin(), g.cols.end(), c);
    if (it != g.cols.end()) g.cols.erase(it);
    else {
        // Insere na ordem natural das colunas
        auto pos = std::find_if(g.cols.begin(), g.cols.end(), [&](Col x) { return static_cast<int>(x) > static_cast<int>(c); });
        g.cols.insert(pos, c);
    }
    if (g.curCol >= static_cast<int>(g.cols.size())) g.curCol = static_cast<int>(g.cols.size()) - 1;
    saveConfig();
    InvalidateRect(g.grid, nullptr, FALSE);
}

static void setZoom(int z, int anchorX) {
    z = std::clamp(z, 0, kZoomCount - 1);
    if (z == g.zoom) return;
    // Mantém o dia sob anchorX (px do gráfico) no mesmo lugar.
    double k = dpiOf(g.chart) / 96.0;
    double oldPpd = kZoomLevels[g.zoom] * k, newPpd = kZoomLevels[z] * k;
    double dayAt = g.chartScrollDay + anchorX / oldPpd;
    g.zoom = z;
    g.chartScrollDay = static_cast<int>(dayAt - anchorX / newPpd);
    saveConfig();
    syncScroll();
    InvalidateRect(g.chart, nullptr, FALSE);
}

static void selectRow(int r) {
    g.curRow = g.anchorRow = std::clamp(r, 0, g.rows());
    ensureRowVisible(g.curRow);
    InvalidateRect(g.grid, nullptr, FALSE);
    InvalidateRect(g.chart, nullptr, FALSE);
}

// Escolhe a cor das barras selecionadas. As cores já usadas no projeto aparecem em "Cores personalizadas".
static void colorDialog(HWND owner, int first, int last) {
    gridCommitEdit();
    if (first >= g.rows()) return;
    COLORREF used[16];
    std::fill(used, used + 16, RGB(255, 255, 255));
    int n = 0;
    auto ref = [](Rgb c) { return RGB(c >> 16 & 255, c >> 8 & 255, c & 255); };
    for (const auto& t : g.proj.tasks)
        if (t.color && n < 16 && std::find(used, used + n, ref(*t.color)) == used + n) used[n++] = ref(*t.color);
    const std::optional<Rgb>& cur = g.proj.tasks[first].color;
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = owner;
    cc.rgbResult = cur ? ref(*cur) : RGB(91, 141, 214);
    cc.lpCustColors = used;
    cc.Flags = CC_RGBINIT | CC_ANYCOLOR;
    if (!ChooseColorW(&cc)) return;
    Rgb c = static_cast<Rgb>(GetRValue(cc.rgbResult)) << 16 | static_cast<Rgb>(GetGValue(cc.rgbResult)) << 8 | GetBValue(cc.rgbResult);
    tryEdit([&](Project& p) { return setColor(p, first, last, c); });
}

static void onCommand(HWND hwnd, int id) {
    if (id >= ID_FILE_RECENT && id < ID_FILE_RECENT + 10) {
        size_t i = static_cast<size_t>(id - ID_FILE_RECENT);
        if (i < g.recent.size() && confirmDiscard()) {
            std::wstring p = g.recent[i];
            if (!openFile(p)) { g.recent.erase(g.recent.begin() + static_cast<long>(i)); rebuildRecentMenu(); saveConfig(); }
        }
        return;
    }
    if (id >= ID_VIEW_COL && id < ID_VIEW_COL + static_cast<int>(Col::Count)) { toggleColumn(static_cast<Col>(id - ID_VIEW_COL)); return; }
    int first = g.selFirst(), last = std::min(g.selLast(), g.rows() - 1);
    switch (id) {
    case ID_FILE_NEW: if (confirmDiscard()) newProject(); break;
    case ID_FILE_OPEN: {
        if (!confirmDiscard()) break;
        std::wstring p;
        if (fileDialog(false, p)) openFile(p);
        break;
    }
    case ID_FILE_IMPORT: {
        if (!confirmDiscard()) break;
        std::wstring p;
        if (fileDialog(false, p, FileKind::Xml)) openFile(p);
        break;
    }
    case ID_FILE_HTML: exportHtmlDialog(hwnd); break;
    case ID_FILE_SAVE: save(false); break;
    case ID_FILE_SAVEAS: save(true); break;
    case ID_FILE_PAGESETUP: pageSetupDialog(hwnd); break;
    case ID_FILE_PREVIEW: showPreview(hwnd); break;
    case ID_FILE_PRINT: printProject(hwnd); break;
    case ID_FILE_EXIT: SendMessageW(hwnd, WM_CLOSE, 0, 0); break;
    case ID_EDIT_UNDO:
        gridCancelEdit();
        if (g.hist.undo(g.proj)) { g.lastError.clear(); g.changed(); }
        break;
    case ID_EDIT_REDO:
        gridCancelEdit();
        if (g.hist.redo(g.proj)) { g.lastError.clear(); g.changed(); }
        break;
    case ID_EDIT_CELL: SetFocus(g.grid); gridBeginEdit(nullptr); break;
    case ID_EDIT_COPY: gridCopy(); break;
    case ID_EDIT_PASTE: gridPaste(); break;
    case ID_TASK_INSERT: {
        int at = std::min(g.curRow, g.rows());
        if (tryEdit([&](Project& p) { insertTask(p, at, L""); return true; })) { selectRow(at); SetFocus(g.grid); }
        break;
    }
    case ID_TASK_DELETE:
        if (first < g.rows() && tryEdit([&](Project& p) { deleteTasks(p, first, last); return true; })) selectRow(first);
        break;
    case ID_TASK_INDENT:
        if (first < g.rows() && !tryEdit([&](Project& p) { return indent(p, first, last); })) showError(L"N\u00E3o \u00E9 poss\u00EDvel recuar: a tarefa acima precisa estar no mesmo n\u00EDvel ou abaixo");
        break;
    case ID_TASK_OUTDENT:
        if (first < g.rows() && !tryEdit([&](Project& p) { return outdent(p, first, last); })) showError(L"A tarefa j\u00E1 est\u00E1 no primeiro n\u00EDvel");
        break;
    case ID_TASK_UP: {
        int r = -1;
        if (first < g.rows() && tryEdit([&](Project& p) { r = moveUp(p, first); return r >= 0; })) selectRow(r);
        break;
    }
    case ID_TASK_DOWN: {
        int r = -1;
        if (first < g.rows() && tryEdit([&](Project& p) { r = moveDown(p, first); return r >= 0; })) selectRow(r);
        break;
    }
    case ID_TASK_INFO: if (g.curRow < g.rows()) taskDialog(hwnd, g.curRow); break;
    case ID_TASK_COLOR: colorDialog(hwnd, first, last); break;
    case ID_TASK_AUTOCOLOR: tryEdit([&](Project& p) { return setColor(p, first, last, std::nullopt); }); break;
    case ID_TASK_GOTO: if (g.curRow < g.rows()) chartScrollToRow(g.curRow); break;
    case ID_VIEW_CRITICAL: g.showCritical = !g.showCritical; saveConfig(); InvalidateRect(g.chart, nullptr, FALSE); break;
    case ID_VIEW_BASELINE: g.showBaseline = !g.showBaseline; saveConfig(); InvalidateRect(g.chart, nullptr, FALSE); break;
    case ID_VIEW_LINKS: g.showLinks = !g.showLinks; saveConfig(); InvalidateRect(g.chart, nullptr, FALSE); break;
    case ID_VIEW_RESOURCES: g.showResources = !g.showResources; saveConfig(); InvalidateRect(g.chart, nullptr, FALSE); break;
    case ID_VIEW_ZOOMIN: { RECT rc; GetClientRect(g.chart, &rc); setZoom(g.zoom + 1, rc.right / 2); break; }
    case ID_VIEW_ZOOMOUT: { RECT rc; GetClientRect(g.chart, &rc); setZoom(g.zoom - 1, rc.right / 2); break; }
    case ID_PROJ_PROPS: projectDialog(hwnd); break;
    case ID_PROJ_RESOURCES: resourcesDialog(hwnd); break;
    case ID_PROJ_SETBL:
        if (g.proj.tasks.empty()) break;
        if (MessageBoxW(hwnd, L"Copiar o in\u00EDcio e o t\u00E9rmino atuais de todas as tarefas para a linha de base?\nA linha de base anterior ser\u00E1 substitu\u00EDda.",
                        L"Definir linha de base", MB_OKCANCEL | MB_ICONQUESTION) == IDOK)
            tryEdit([](Project& p) { setBaseline(p); return true; });
        break;
    case ID_PROJ_CLEARBL: tryEdit([](Project& p) { clearBaseline(p); return true; }); break;
    case ID_HELP_ABOUT:
        MessageBoxW(hwnd, L"GanttASAP " GANTT_VERSION "\nGantt, As Simple As Possible\n\nCronogramas pelo m\u00E9todo do caminho cr\u00EDtico, em dias corridos.\n"
                          L"Licen\u00E7a MIT.\n" GANTT_URL, L"Sobre o GanttASAP", MB_ICONINFORMATION);
        break;
    }
}

// ------------------------------------------------------------------ layout

static HWND makeToolbar(HWND parent) {
    HWND tb = CreateWindowExW(0, TOOLBARCLASSNAMEW, nullptr,
        WS_CHILD | WS_VISIBLE | TBSTYLE_FLAT | TBSTYLE_LIST | TBSTYLE_TOOLTIPS | CCS_NODIVIDER | CCS_TOP,
        0, 0, 0, 0, parent, nullptr, g.inst, nullptr);
    SendMessageW(tb, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessageW(tb, TB_SETEXTENDEDSTYLE, 0, TBSTYLE_EX_MIXEDBUTTONS);
    struct B { int id; const wchar_t* text; };
    const B bs[] = {
        { ID_FILE_NEW, L"Novo" }, { ID_FILE_OPEN, L"Abrir" }, { ID_FILE_SAVE, L"Salvar" }, { 0, nullptr },
        { ID_EDIT_UNDO, L"Desfazer" }, { ID_EDIT_REDO, L"Refazer" }, { 0, nullptr },
        { ID_TASK_INSERT, L"Inserir" }, { ID_TASK_DELETE, L"Excluir" },
        { ID_TASK_OUTDENT, L"\u2190 Elevar" }, { ID_TASK_INDENT, L"Rebaixar \u2192" },
        { ID_TASK_UP, L"\u2191" }, { ID_TASK_DOWN, L"\u2193" }, { ID_TASK_COLOR, L"Cor" }, { 0, nullptr },
        { ID_VIEW_ZOOMOUT, L"Zoom \u2212" }, { ID_VIEW_ZOOMIN, L"Zoom +" }, { 0, nullptr },
        { ID_FILE_PREVIEW, L"Visualizar" }, { ID_FILE_PRINT, L"Imprimir" },
    };
    std::vector<TBBUTTON> v;
    for (const auto& b : bs) {
        TBBUTTON t{};
        if (!b.text) { t.fsStyle = BTNS_SEP; t.iBitmap = 6; }
        else {
            t.iBitmap = I_IMAGENONE;
            t.idCommand = b.id;
            t.fsState = TBSTATE_ENABLED;
            t.fsStyle = BTNS_BUTTON | BTNS_AUTOSIZE | BTNS_SHOWTEXT;
            t.iString = reinterpret_cast<INT_PTR>(b.text);
        }
        v.push_back(t);
    }
    SendMessageW(tb, TB_SETBITMAPSIZE, 0, MAKELPARAM(0, 0));
    SendMessageW(tb, TB_ADDBUTTONSW, v.size(), reinterpret_cast<LPARAM>(v.data()));
    SendMessageW(tb, TB_AUTOSIZE, 0, 0);
    return tb;
}

static void layout(HWND hwnd) {
    RECT rc; GetClientRect(hwnd, &rc);
    SendMessageW(g.toolbar, TB_AUTOSIZE, 0, 0);
    SendMessageW(g.status, WM_SIZE, 0, 0);
    RECT tr, sr;
    GetWindowRect(g.toolbar, &tr);
    GetWindowRect(g.status, &sr);
    int top = tr.bottom - tr.top;
    int bottom = rc.bottom - (sr.bottom - sr.top);
    int dpi = dpiOf(hwnd);
    int split = std::clamp(scale(g.splitter, dpi), scale(80, dpi), std::max(scale(80, dpi), static_cast<int>(rc.right) - scale(80, dpi)));
    int bar = scale(5, dpi);
    MoveWindow(g.grid, 0, top, split, bottom - top, TRUE);
    MoveWindow(g.chart, split + bar, top, std::max(0, static_cast<int>(rc.right) - split - bar), bottom - top, TRUE);
    int parts[3] = { scale(170, dpi), scale(290, dpi), -1 };
    SendMessageW(g.status, SB_SETPARTS, 3, reinterpret_cast<LPARAM>(parts));
    InvalidateRect(hwnd, nullptr, TRUE);
}

static LRESULT CALLBACK mainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g.main = hwnd;
        g.toolbar = makeToolbar(hwnd);
        g.status = CreateWindowExW(0, STATUSCLASSNAMEW, nullptr, WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0, hwnd, nullptr, g.inst, nullptr);
        g.grid = CreateWindowExW(0, L"GanttGrid", nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_TABSTOP, 0, 0, 0, 0, hwnd, nullptr, g.inst, nullptr);
        g.chart = CreateWindowExW(0, L"GanttChart", nullptr, WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL, 0, 0, 0, 0, hwnd, nullptr, g.inst, nullptr);
        DragAcceptFiles(hwnd, TRUE);
        rebuildRecentMenu();
        return 0;
    }
    case WM_SIZE: layout(hwnd); return 0;
    case WM_SETFOCUS: SetFocus(g.grid); return 0;
    case WM_DPICHANGED: {
        RECT* r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout(hwnd);
        return 0;
    }
    case WM_SETCURSOR: {
        POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
        RECT gr; GetWindowRect(g.grid, &gr); MapWindowPoints(nullptr, hwnd, reinterpret_cast<POINT*>(&gr), 2);
        RECT cr; GetWindowRect(g.chart, &cr); MapWindowPoints(nullptr, hwnd, reinterpret_cast<POINT*>(&cr), 2);
        if (LOWORD(lp) == HTCLIENT && pt.x >= gr.right && pt.x < cr.left && pt.y >= gr.top && pt.y < gr.bottom) {
            SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
            return TRUE;
        }
        break;
    }
    case WM_LBUTTONDOWN: s_dragSplit = true; SetCapture(hwnd); return 0;
    case WM_MOUSEMOVE:
        if (s_dragSplit) {
            int x = static_cast<short>(LOWORD(lp));
            g.splitter = std::max(80, MulDiv(x, 96, dpiOf(hwnd)));
            layout(hwnd);
        }
        return 0;
    case WM_LBUTTONUP:
        if (s_dragSplit) { s_dragSplit = false; ReleaseCapture(); saveConfig(); }
        return 0;
    case WM_COMMAND:
        onCommand(hwnd, LOWORD(wp));
        return 0;
    case WM_INITMENUPOPUP:
        updateMenus(GetMenu(hwnd));
        return 0;
    case WM_NOTIFY: {
        NMHDR* nh = reinterpret_cast<NMHDR*>(lp);
        if (nh->code == TTN_GETDISPINFOW) {
            NMTTDISPINFOW* di = reinterpret_cast<NMTTDISPINFOW*>(lp);
            switch (di->hdr.idFrom) {
                case ID_TASK_UP: di->lpszText = const_cast<wchar_t*>(L"Mover para cima (Alt+Shift+\u2191)"); break;
                case ID_TASK_DOWN: di->lpszText = const_cast<wchar_t*>(L"Mover para baixo (Alt+Shift+\u2193)"); break;
                case ID_TASK_INDENT: di->lpszText = const_cast<wchar_t*>(L"Rebaixar n\u00EDvel (Alt+Shift+\u2192)"); break;
                case ID_TASK_OUTDENT: di->lpszText = const_cast<wchar_t*>(L"Elevar n\u00EDvel (Alt+Shift+\u2190)"); break;
                case ID_TASK_COLOR: di->lpszText = const_cast<wchar_t*>(L"Cor da barra das tarefas selecionadas"); break;
                default: break;
            }
        }
        break;
    }
    case WM_DROPFILES: {
        HDROP d = reinterpret_cast<HDROP>(wp);
        wchar_t buf[MAX_PATH * 2];
        if (DragQueryFileW(d, 0, buf, MAX_PATH * 2) && confirmDiscard()) openFile(buf);
        DragFinish(d);
        return 0;
    }
    case WM_CLOSE:
        if (confirmDiscard()) {
            saveConfig();
            DestroyWindow(hwnd);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace gantt

using namespace gantt;

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    g.inst = inst;
    // COM em apartamento único: exigido pelos diálogos comuns (arquivo, impressão).
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    loadConfig();

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = mainProc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszMenuName = MAKEINTRESOURCEW(IDM_MAIN);
    wc.lpszClassName = L"GanttMain";
    if (!RegisterClassExW(&wc) || !registerGridClass(inst) || !registerChartClass(inst) || !registerPreviewClass(inst)) return 1;

    HWND hwnd = CreateWindowExW(0, L"GanttMain", L"GanttASAP", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, inst, nullptr);
    if (!hwnd) return 1;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool opened = false;
    // "gantt.exe arquivo /pdf saida.pdf": gera o PDF e sai, sem janela nem diálogos.
    bool pdf = argv && argc > 3 && lstrcmpiW(argv[2], L"/pdf") == 0;
    // "gantt.exe arquivo /html saida.html": exporta e sai, também sem janela.
    bool html = argv && argc > 3 && lstrcmpiW(argv[2], L"/html") == 0;
    g.quiet = pdf || html;
    if (argv && argc > 1) opened = openFile(argv[1]);
    if (html) return opened && exportHtml(argv[3]) ? 0 : 2;
    if (pdf) {
        wchar_t full[MAX_PATH * 2];   // o spooler não usa a pasta atual do programa
        DWORD n = GetFullPathNameW(argv[3], MAX_PATH * 2, full, nullptr);
        return opened && n > 0 && n < MAX_PATH * 2 && printToPdf(full) ? 0 : 2;
    }
    if (argv) LocalFree(argv);
    if (!opened) {
        g.proj = Project();
        g.proj.name = L"Novo projeto";
        g.proj.start = today();
        g.recalc();
        g.chartScrollDay = g.proj.start - 2;
        g.changed();
    }
    ShowWindow(hwnd, show == SW_SHOWDEFAULT || show == SW_SHOWNORMAL ? SW_SHOWMAXIMIZED : show);
    UpdateWindow(hwnd);

    HACCEL acc = LoadAcceleratorsW(inst, MAKEINTRESOURCEW(IDA_MAIN));
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        // Com a célula em edição, as teclas vão para o EDIT (Del, Ins, Ctrl+Z...), exceto Ctrl+S/Ctrl+P.
        bool editing = gridIsEditing();
        bool pass = !editing || (m.message == WM_KEYDOWN && (GetKeyState(VK_CONTROL) & 0x8000) && (m.wParam == 'S' || m.wParam == 'P'));
        if (pass && GetAncestor(m.hwnd, GA_ROOT) == hwnd && TranslateAcceleratorW(hwnd, acc, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    CoUninitialize();
    return 0;
}
