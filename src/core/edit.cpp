#include "edit.hpp"
#include "predtext.hpp"
#include "resources.hpp"
#include "schedule.hpp"
#include "text.hpp"
#include <algorithm>

namespace gantt {

int insertTask(Project& p, int at, const std::wstring& name) {
    int n = static_cast<int>(p.tasks.size());
    if (at < 0) at = 0;
    if (at > n) at = n;
    Task t;
    t.uid = p.nextUid();
    t.name = name;
    t.duration = 1;
    if (at < n) t.level = p.tasks[at].level;
    else if (n > 0) t.level = p.tasks[n - 1].level;
    p.tasks.insert(p.tasks.begin() + at, std::move(t));
    p.normalizeLevels();
    return at;
}

void deleteTasks(Project& p, int first, int last) {
    int n = static_cast<int>(p.tasks.size());
    if (n == 0) return;
    first = std::clamp(first, 0, n - 1);
    last = std::clamp(last, first, n - 1);
    int end = last + 1;
    for (int i = first; i <= last; ++i) end = std::max(end, p.subtreeEnd(i));
    std::vector<int32_t> gone;
    for (int i = first; i < end; ++i) gone.push_back(p.tasks[i].uid);
    p.tasks.erase(p.tasks.begin() + first, p.tasks.begin() + end);
    for (auto& t : p.tasks) {
        t.preds.erase(std::remove_if(t.preds.begin(), t.preds.end(), [&](const Link& l) {
            return std::find(gone.begin(), gone.end(), l.pred) != gone.end();
        }), t.preds.end());
    }
    p.normalizeLevels();
}

int moveUp(Project& p, int i) {
    int n = static_cast<int>(p.tasks.size());
    if (i <= 0 || i >= n) return -1;
    int e = p.subtreeEnd(i);
    int j = i - 1;
    while (j >= 0 && p.tasks[j].level > p.tasks[i].level) --j;
    if (j < 0 || p.tasks[j].level < p.tasks[i].level) return -1;
    std::rotate(p.tasks.begin() + j, p.tasks.begin() + i, p.tasks.begin() + e);
    p.normalizeLevels();
    return j;
}

int moveDown(Project& p, int i) {
    int n = static_cast<int>(p.tasks.size());
    if (i < 0 || i >= n) return -1;
    int e = p.subtreeEnd(i);
    if (e >= n || p.tasks[e].level != p.tasks[i].level) return -1;
    int e2 = p.subtreeEnd(e);
    std::rotate(p.tasks.begin() + i, p.tasks.begin() + e, p.tasks.begin() + e2);
    p.normalizeLevels();
    return i + (e2 - e);
}

bool canIndent(const Project& p, int first) {
    int n = static_cast<int>(p.tasks.size());
    return first > 0 && first < n && p.tasks[first].level <= p.tasks[first - 1].level;
}

bool indent(Project& p, int first, int last) {
    if (!canIndent(p, first)) return false;
    int n = static_cast<int>(p.tasks.size());
    last = std::clamp(last, first, n - 1);
    int end = p.subtreeEnd(last);
    for (int i = first; i < end; ++i) ++p.tasks[i].level;
    p.normalizeLevels();
    return true;
}

bool canOutdent(const Project& p, int first, int last) {
    int n = static_cast<int>(p.tasks.size());
    if (first < 0 || first >= n) return false;
    last = std::clamp(last, first, n - 1);
    for (int i = first; i <= last; ++i) if (p.tasks[i].level == 0) return false;
    return true;
}

bool outdent(Project& p, int first, int last) {
    if (!canOutdent(p, first, last)) return false;
    int n = static_cast<int>(p.tasks.size());
    last = std::clamp(last, first, n - 1);
    int end = p.subtreeEnd(last);
    for (int i = first; i < end; ++i) if (p.tasks[i].level > 0) --p.tasks[i].level;
    p.normalizeLevels();
    return true;
}

void setBaseline(Project& p) {
    for (auto& t : p.tasks) { t.blStart = t.displayStart(); t.blFinish = t.displayFinish(); }
}

void clearBaseline(Project& p) {
    for (auto& t : p.tasks) { t.blStart.reset(); t.blFinish.reset(); }
}

bool setColor(Project& p, int first, int last, std::optional<Rgb> color) {
    bool any = false;
    last = std::min(last, static_cast<int>(p.tasks.size()) - 1);
    for (int i = std::max(first, 0); i <= last; ++i)
        if (p.tasks[i].color != color) { p.tasks[i].color = color; any = true; }
    return any;
}

bool isReadOnly(const Project& p, int row, Col c) {
    const Task& t = p.tasks[row];
    switch (c) {
        case Col::Row: case Col::Uid: case Col::Float: case Col::Variance: return true;
        case Col::Duration: case Col::Start: case Col::Finish: case Col::Pct: return t.summary;
        default: return false;
    }
}

static std::wstring days(int d) { return toWString(d) + L"d"; }

std::wstring predsText(const Project& p, int row) {
    std::vector<PredRef> refs;
    for (const auto& l : p.tasks[row].preds) {
        int idx = p.indexOfUid(l.pred);
        if (idx >= 0) refs.push_back(PredRef{ idx + 1, l.type, l.lag });
    }
    return formatPreds(refs);
}

std::wstring cellText(const Project& p, int row, Col c) {
    const Task& t = p.tasks[row];
    switch (c) {
        case Col::Row:      return toWString(row + 1);
        case Col::Uid:      return toWString(t.uid);
        case Col::Name:     return t.name;
        case Col::Duration: return days(t.displayDuration());
        case Col::Start:    return formatBr(t.displayStart());
        case Col::Finish:   return formatBr(t.displayFinish());
        case Col::Preds:    return predsText(p, row);
        case Col::Resources: return resourcesText(p, t);
        case Col::Pct:      return toWString(t.summary ? t.pctCalc : t.pct) + L"%";
        case Col::Float:    return days(t.totalFloat);
        case Col::BlStart:  return t.blStart ? formatBr(*t.blStart) : L"";
        case Col::BlFinish: return t.blFinish ? formatBr(*t.blFinish) : L"";
        case Col::Variance: {
            if (!t.blFinish) return L"";
            int v = t.displayFinish() - *t.blFinish;
            return (v > 0 ? L"+" : L"") + days(v);
        }
        default: return L"";
    }
}

bool parseDuration(const std::wstring& text, int& d) {
    std::wstring s = lower(trim(text));
    for (const wchar_t* suf : { L"dias", L"dia", L"days", L"day", L"ed", L"d" }) {
        std::wstring sf(suf);
        if (s.size() > sf.size() && s.compare(s.size() - sf.size(), sf.size(), sf) == 0) { s = trim(s.substr(0, s.size() - sf.size())); break; }
    }
    return parseInt(s, d) && d >= 0 && d <= 100000;
}

bool linksFromRefs(const Project& p, int row, const std::vector<PredRef>& refs, std::vector<Link>& links, std::wstring& err) {
    int n = static_cast<int>(p.tasks.size());
    links.clear();
    for (const auto& r : refs) {
        if (r.ref < 1 || r.ref > n) { err = L"n\u00E3o existe a tarefa " + toWString(r.ref); return false; }
        if (r.ref - 1 == row) { err = L"a tarefa n\u00E3o pode depender de si mesma"; return false; }
        if (!linkAllowed(p, r.ref - 1, row, r.type)) {
            err = p.tasks[row].summary && r.type != LinkType::FS && r.type != LinkType::SS
                ? L"tarefa-resumo s\u00F3 aceita predecessoras TI ou II"
                : L"n\u00E3o \u00E9 poss\u00EDvel vincular um resumo \u00E0s pr\u00F3prias subtarefas";
            return false;
        }
        links.push_back(Link{ p.tasks[r.ref - 1].uid, r.type, r.lag });
    }
    return true;
}

bool setPredsFromText(Project& p, int row, const std::wstring& text, std::wstring& err) {
    std::vector<PredRef> refs;
    std::vector<Link> links;
    if (!parsePreds(text, refs, err) || !linksFromRefs(p, row, refs, links, err)) return false;
    if (wouldCreateCycle(p, row, links)) { err = L"esse v\u00EDnculo cria um ciclo de depend\u00EAncias"; return false; }
    p.tasks[row].preds = std::move(links);
    return true;
}

bool setCell(Project& p, int row, Col c, const std::wstring& textIn, std::wstring& err) {
    if (row < 0 || row >= static_cast<int>(p.tasks.size())) { err = L"linha inv\u00E1lida"; return false; }
    Task& t = p.tasks[row];
    std::wstring text = trim(textIn);
    if (isReadOnly(p, row, c)) {
        err = t.summary ? L"valor calculado a partir das subtarefas" : L"coluna calculada, n\u00E3o edit\u00E1vel";
        return false;
    }
    int refYear = civilFromDays(t.es).y;
    switch (c) {
    case Col::Name:
        t.name = text;
        return true;
    case Col::Duration: {
        int d;
        if (!parseDuration(text, d)) { err = L"dura\u00E7\u00E3o inv\u00E1lida: use dias, por exemplo 5 ou 5d (0 = marco)"; return false; }
        t.duration = d;
        return true;
    }
    case Col::Start: {
        if (text.empty()) { t.snet.reset(); return true; }
        Day d;
        if (!parseBr(text, d, refYear)) { err = L"data inv\u00E1lida: use dd/mm/aaaa"; return false; }
        t.snet = d;   // como no MS Project: digitar o início cria a restrição "não iniciar antes de"
        return true;
    }
    case Col::Finish: {
        Day d;
        if (!parseBr(text, d, refYear)) { err = L"data inv\u00E1lida: use dd/mm/aaaa"; return false; }
        if (d < t.es) { err = L"o t\u00E9rmino n\u00E3o pode ser antes do in\u00EDcio (" + formatBr(t.es) + L")"; return false; }
        t.duration = d - t.es + 1;
        return true;
    }
    case Col::Preds:
        return setPredsFromText(p, row, text, err);
    case Col::Resources:
        return setResourcesFromText(p, row, text, err);
    case Col::Pct: {
        std::wstring s = text;
        if (!s.empty() && s.back() == L'%') s.pop_back();
        int v;
        if (s.empty()) v = 0;
        else if (!parseInt(s, v) || v < 0 || v > 100) { err = L"% conclu\u00EDdo deve ser de 0 a 100"; return false; }
        t.pct = static_cast<uint8_t>(v);
        return true;
    }
    case Col::BlStart:
    case Col::BlFinish: {
        std::optional<Day>& tgt = c == Col::BlStart ? t.blStart : t.blFinish;
        if (text.empty()) { tgt.reset(); return true; }
        Day d;
        if (!parseBr(text, d, refYear)) { err = L"data inv\u00E1lida: use dd/mm/aaaa"; return false; }
        tgt = d;
        return true;
    }
    default:
        err = L"coluna n\u00E3o edit\u00E1vel";
        return false;
    }
}

} // namespace gantt
