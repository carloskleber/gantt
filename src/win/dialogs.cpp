// Diálogos: propriedades do projeto, informações da tarefa, configurar página.
#include "app.hpp"
#include "views.hpp"
#include "../core/edit.hpp"
#include "../core/resources.hpp"
#include "../core/text.hpp"
#include "../res/resource.h"
#include <algorithm>

namespace gantt {

namespace {

std::wstring getText(HWND dlg, int id) {
    HWND h = GetDlgItem(dlg, id);
    int n = GetWindowTextLengthW(h);
    std::wstring s(static_cast<size_t>(n), L'\0');
    if (n) GetWindowTextW(h, &s[0], n + 1);
    return s;
}

void setText(HWND dlg, int id, const std::wstring& s) { SetDlgItemTextW(dlg, id, s.c_str()); }

bool fail(HWND dlg, int id, const std::wstring& msg) {
    MessageBoxW(dlg, msg.c_str(), L"GanttASAP", MB_ICONWARNING);
    SetFocus(GetDlgItem(dlg, id));
    SendDlgItemMessageW(dlg, id, EM_SETSEL, 0, -1);
    return false;
}

// ------------------------------------------------------------------ projeto

bool applyProject(HWND dlg, Project& p) {
    Day start;
    int year = civilFromDays(today()).y;
    if (!parseBr(getText(dlg, IDC_START), start, year)) return fail(dlg, IDC_START, L"Data de in\u00EDcio inv\u00E1lida (dd/mm/aaaa).");
    std::wstring st = trim(getText(dlg, IDC_STATUS));
    std::optional<Day> status;
    if (!st.empty()) {
        Day d;
        if (!parseBr(st, d, year)) return fail(dlg, IDC_STATUS, L"Data de status inv\u00E1lida (dd/mm/aaaa).");
        status = d;
    }
    p.name = trim(getText(dlg, IDC_NAME));
    p.client = trim(getText(dlg, IDC_CLIENT));
    p.start = start;
    p.statusDate = status;
    return true;
}

INT_PTR CALLBACK projectProc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
    switch (msg) {
    case WM_INITDIALOG:
        setText(dlg, IDC_NAME, g.proj.name);
        setText(dlg, IDC_CLIENT, g.proj.client);
        setText(dlg, IDC_START, formatBr(g.proj.start));
        setText(dlg, IDC_STATUS, g.proj.statusDate ? formatBr(*g.proj.statusDate) : L"");
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            Project test = g.proj;
            if (!applyProject(dlg, test)) return TRUE;
            tryEdit([&](Project& p) { return applyProject(dlg, p); });
            EndDialog(dlg, IDOK);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(dlg, IDCANCEL); return TRUE; }
        break;
    }
    return FALSE;
}

// ------------------------------------------------------------------ tarefa

int s_taskRow = 0;

bool applyTask(HWND dlg, Project& p, int row) {
    std::wstring err;
    Task& t = p.tasks[row];
    t.name = trim(getText(dlg, IDC_NAME));
    std::wstring notes = getText(dlg, IDC_NOTES);
    std::wstring clean;
    for (wchar_t c : notes) if (c != L'\r') clean.push_back(c);
    t.notes = clean;
    if (!t.summary) {
        int d;
        if (!parseDuration(getText(dlg, IDC_DURATION), d)) return fail(dlg, IDC_DURATION, L"Dura\u00E7\u00E3o inv\u00E1lida: use dias, por exemplo 5 (0 = marco).");
        t.duration = d;
        std::wstring pc = trim(getText(dlg, IDC_PCT));
        if (!pc.empty() && pc.back() == L'%') pc.pop_back();
        int v = 0;
        if (!pc.empty() && (!parseInt(pc, v) || v < 0 || v > 100)) return fail(dlg, IDC_PCT, L"% conclu\u00EDdo deve ser de 0 a 100.");
        t.pct = static_cast<uint8_t>(v);
        std::wstring sn = trim(getText(dlg, IDC_SNET));
        if (sn.empty()) t.snet.reset();
        else {
            Day dd;
            if (!parseBr(sn, dd, civilFromDays(t.es).y)) return fail(dlg, IDC_SNET, L"Data inv\u00E1lida (dd/mm/aaaa).");
            t.snet = dd;
        }
    }
    if (!setPredsFromText(p, row, getText(dlg, IDC_PREDS), err)) return fail(dlg, IDC_PREDS, L"Predecessoras: " + err + L".");
    if (!setResourcesFromText(p, row, getText(dlg, IDC_RES), err)) return fail(dlg, IDC_RES, L"Recursos: " + err + L".");
    return true;
}

INT_PTR CALLBACK taskProc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
    switch (msg) {
    case WM_INITDIALOG: {
        const Task& t = g.proj.tasks[s_taskRow];
        std::wstring info = L"Tarefa " + toWString(s_taskRow + 1) + L" (UID " + toWString(t.uid) + L")   In\u00EDcio " +
                            formatBr(t.displayStart()) + L"   T\u00E9rmino " + formatBr(t.displayFinish()) +
                            L"   Folga total " + toWString(t.totalFloat) + L"d" + (t.critical ? L"   (cr\u00EDtica)" : L"");
        if (t.summary) info += L"\nTarefa-resumo: dura\u00E7\u00E3o, datas e % v\u00EAm das subtarefas.";
        setText(dlg, IDC_INFO, info);
        setText(dlg, IDC_NAME, t.name);
        setText(dlg, IDC_DURATION, toWString(t.summary ? t.displayDuration() : t.duration));
        setText(dlg, IDC_SNET, t.snet ? formatBr(*t.snet) : L"");
        setText(dlg, IDC_PREDS, predsText(g.proj, s_taskRow));
        setText(dlg, IDC_RES, resourcesText(g.proj, t));
        for (const auto& r : g.proj.resources) SendDlgItemMessageW(dlg, IDC_RESPICK, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(r.name.c_str()));
        EnableWindow(GetDlgItem(dlg, IDC_RESPICK), !g.proj.resources.empty());
        setText(dlg, IDC_PCT, toWString(t.summary ? t.pctCalc : t.pct));
        std::wstring notes;
        for (wchar_t c : t.notes) { if (c == L'\n') notes += L"\r\n"; else notes.push_back(c); }
        setText(dlg, IDC_NOTES, notes);
        if (t.summary) {
            for (int id : { IDC_DURATION, IDC_SNET, IDC_PCT }) EnableWindow(GetDlgItem(dlg, id), FALSE);
        }
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_RESPICK && HIWORD(wp) == CBN_SELCHANGE) {      // acrescenta o recurso escolhido
            int sel = static_cast<int>(SendDlgItemMessageW(dlg, IDC_RESPICK, CB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel < static_cast<int>(g.proj.resources.size())) {
                std::wstring cur = trim(getText(dlg, IDC_RES));
                if (!cur.empty() && cur.back() != L';') cur += L";";
                setText(dlg, IDC_RES, cur + g.proj.resources[static_cast<size_t>(sel)].name);
            }
            return TRUE;
        }
        if (LOWORD(wp) == IDOK) {
            Project test = g.proj;
            if (!applyTask(dlg, test, s_taskRow)) return TRUE;
            tryEdit([&](Project& p) { p = std::move(test); return true; });
            EndDialog(dlg, IDOK);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(dlg, IDCANCEL); return TRUE; }
        break;
    }
    return FALSE;
}

// ------------------------------------------------------------------ recursos

Project* s_resProj = nullptr;      // cópia em edição

void fillResources(HWND dlg, int sel) {
    HWND lb = GetDlgItem(dlg, IDC_RESLIST);
    SendMessageW(lb, LB_RESETCONTENT, 0, 0);
    for (const auto& r : s_resProj->resources) {
        size_t n = 0;
        for (const auto& t : s_resProj->tasks) for (const auto& a : t.assigned) if (a.res == r.uid) ++n;
        std::wstring s = r.name + L"   (" + toWString(static_cast<long long>(n)) + (n == 1 ? L" tarefa)" : L" tarefas)");
        SendMessageW(lb, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
    }
    int cnt = static_cast<int>(s_resProj->resources.size());
    sel = std::min(sel, cnt - 1);
    SendMessageW(lb, LB_SETCURSEL, static_cast<WPARAM>(sel), 0);
    setText(dlg, IDC_NAME, sel >= 0 ? s_resProj->resources[static_cast<size_t>(sel)].name : L"");
    EnableWindow(GetDlgItem(dlg, IDC_RESREN), sel >= 0);
    EnableWindow(GetDlgItem(dlg, IDC_RESDEL), sel >= 0);
}

INT_PTR CALLBACK resourcesProc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
    if (msg == WM_INITDIALOG) { fillResources(dlg, 0); return TRUE; }
    if (msg != WM_COMMAND) return FALSE;
    int sel = static_cast<int>(SendDlgItemMessageW(dlg, IDC_RESLIST, LB_GETCURSEL, 0, 0));
    bool has = sel >= 0 && sel < static_cast<int>(s_resProj->resources.size());
    std::wstring name = cleanResourceName(getText(dlg, IDC_NAME));
    switch (LOWORD(wp)) {
    case IDC_RESLIST:
        if (HIWORD(wp) == LBN_SELCHANGE && has) setText(dlg, IDC_NAME, s_resProj->resources[static_cast<size_t>(sel)].name);
        return TRUE;
    case IDC_RESADD:
        if (name.empty()) fail(dlg, IDC_NAME, L"Informe o nome do recurso.");
        else if (findResource(*s_resProj, name) >= 0) fail(dlg, IDC_NAME, L"J\u00E1 existe o recurso \"" + name + L"\".");
        else { addResource(*s_resProj, name); fillResources(dlg, static_cast<int>(s_resProj->resources.size()) - 1); }
        return TRUE;
    case IDC_RESREN:
        if (has) {
            std::wstring err;
            if (renameResource(*s_resProj, s_resProj->resources[static_cast<size_t>(sel)].uid, name, err)) fillResources(dlg, sel);
            else fail(dlg, IDC_NAME, L"N\u00E3o foi poss\u00EDvel renomear: " + err + L".");
        }
        return TRUE;
    case IDC_RESDEL:
        if (has) { removeResource(*s_resProj, s_resProj->resources[static_cast<size_t>(sel)].uid); fillResources(dlg, sel); }
        return TRUE;
    case IDOK:
    case IDCANCEL:
        EndDialog(dlg, LOWORD(wp));
        return TRUE;
    }
    return FALSE;
}

// ------------------------------------------------------------------ página

INT_PTR CALLBACK pageProc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
    const PrintSettings& ps = g.proj.print;
    switch (msg) {
    case WM_INITDIALOG: {
        HWND cb = GetDlgItem(dlg, IDC_PAPER);
        SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"A4"));
        SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"A3"));
        SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Carta"));
        SendMessageW(cb, CB_SETCURSEL, ps.paper == Paper::A3 ? 1 : ps.paper == Paper::Letter ? 2 : 0, 0);
        CheckRadioButton(dlg, IDC_LANDSCAPE, IDC_PORTRAIT, ps.landscape ? IDC_LANDSCAPE : IDC_PORTRAIT);
        CheckDlgButton(dlg, IDC_FIT, ps.pagesWide > 0 ? BST_CHECKED : BST_UNCHECKED);
        setText(dlg, IDC_PAGESWIDE, toWString(ps.pagesWide > 0 ? ps.pagesWide : 1));
        setText(dlg, IDC_FROM, ps.from ? formatBr(*ps.from) : L"");
        setText(dlg, IDC_TO, ps.to ? formatBr(*ps.to) : L"");
        for (int c = 0; c < static_cast<int>(Col::Count); ++c)
            CheckDlgButton(dlg, IDC_COL0 + c, std::find(ps.columns.begin(), ps.columns.end(), static_cast<Col>(c)) != ps.columns.end() ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dlg, IDC_SHOWCRIT, ps.showCritical ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dlg, IDC_SHOWBL, ps.showBaseline ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dlg, IDC_SHOWLINKS, ps.showLinks ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dlg, IDC_SHOWRES, ps.showResources ? BST_CHECKED : BST_UNCHECKED);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            PrintSettings n = ps;
            int sel = static_cast<int>(SendDlgItemMessageW(dlg, IDC_PAPER, CB_GETCURSEL, 0, 0));
            n.paper = sel == 1 ? Paper::A3 : sel == 2 ? Paper::Letter : Paper::A4;
            n.landscape = IsDlgButtonChecked(dlg, IDC_LANDSCAPE) == BST_CHECKED;
            if (IsDlgButtonChecked(dlg, IDC_FIT) == BST_CHECKED) {
                int w;
                if (!parseInt(getText(dlg, IDC_PAGESWIDE), w) || w < 1 || w > 50) { fail(dlg, IDC_PAGESWIDE, L"N\u00FAmero de p\u00E1ginas de 1 a 50."); return TRUE; }
                n.pagesWide = w;
            } else n.pagesWide = 0;
            int year = civilFromDays(g.proj.start).y;
            for (int id : { IDC_FROM, IDC_TO }) {
                std::wstring s = trim(getText(dlg, id));
                std::optional<Day>& tgt = id == IDC_FROM ? n.from : n.to;
                if (s.empty()) { tgt.reset(); continue; }
                Day d;
                if (!parseBr(s, d, year)) { fail(dlg, id, L"Data inv\u00E1lida (dd/mm/aaaa)."); return TRUE; }
                tgt = d;
            }
            if (n.from && n.to && *n.to < *n.from) { fail(dlg, IDC_TO, L"A data final \u00E9 anterior \u00E0 inicial."); return TRUE; }
            n.columns.clear();
            for (int c = 0; c < static_cast<int>(Col::Count); ++c)
                if (IsDlgButtonChecked(dlg, IDC_COL0 + c) == BST_CHECKED) n.columns.push_back(static_cast<Col>(c));
            n.showCritical = IsDlgButtonChecked(dlg, IDC_SHOWCRIT) == BST_CHECKED;
            n.showBaseline = IsDlgButtonChecked(dlg, IDC_SHOWBL) == BST_CHECKED;
            n.showLinks = IsDlgButtonChecked(dlg, IDC_SHOWLINKS) == BST_CHECKED;
            n.showResources = IsDlgButtonChecked(dlg, IDC_SHOWRES) == BST_CHECKED;
            tryEdit([&](Project& p) { p.print = n; return true; });
            EndDialog(dlg, IDOK);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(dlg, IDCANCEL); return TRUE; }
        break;
    }
    return FALSE;
}

} // namespace

bool projectDialog(HWND owner) {
    gridCommitEdit();
    return DialogBoxParamW(g.inst, MAKEINTRESOURCEW(IDD_PROJECT), owner, projectProc, 0) == IDOK;
}

bool taskDialog(HWND owner, int row) {
    gridCommitEdit();
    if (row < 0 || row >= g.rows()) return false;
    s_taskRow = row;
    return DialogBoxParamW(g.inst, MAKEINTRESOURCEW(IDD_TASK), owner, taskProc, 0) == IDOK;
}

bool resourcesDialog(HWND owner) {
    gridCommitEdit();
    Project copy = g.proj;
    s_resProj = &copy;
    bool ok = DialogBoxParamW(g.inst, MAKEINTRESOURCEW(IDD_RESOURCES), owner, resourcesProc, 0) == IDOK;
    s_resProj = nullptr;
    return ok && tryEdit([&](Project& p) { p = std::move(copy); return true; });
}

bool pageSetupDialog(HWND owner) {
    gridCommitEdit();
    return DialogBoxParamW(g.inst, MAKEINTRESOURCEW(IDD_PAGESETUP), owner, pageProc, 0) == IDOK;
}

} // namespace gantt
