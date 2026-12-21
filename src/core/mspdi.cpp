#include "mspdi.hpp"
#include "resources.hpp"
#include "schedule.hpp"
#include "text.hpp"
#include "xml.hpp"
#include <algorithm>
#include <unordered_map>

namespace gantt {

std::wstring ImportReport::text() const {
    std::wstring s = toWString(tasks) + (tasks == 1 ? L" tarefa, " : L" tarefas, ") + toWString(links) + (links == 1 ? L" v\u00EDnculo e " : L" v\u00EDnculos e ") +
                     toWString(resources) + (resources == 1 ? L" recurso importado." : L" recursos importados.");
    for (const auto& n : notes) s += L"\n\n\u2022 " + n;
    return s;
}

bool looksLikeXml(const std::string& b) {
    size_t i = 0;
    if (b.compare(0, 3, "\xEF\xBB\xBF") == 0) i = 3;
    if (b.compare(0, 2, "\xFF\xFE") == 0 || b.compare(0, 2, "\xFE\xFF") == 0) return true;
    while (i < b.size() && (b[i] == ' ' || b[i] == '\r' || b[i] == '\n' || b[i] == '\t')) ++i;
    return i < b.size() && b[i] == '<';
}

bool looksLikeMpp(const std::string& b) { return b.compare(0, 8, "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1") == 0; }

namespace {

// Instante em minutos desde 1970-01-01 00:00.
using Min = int64_t;
constexpr Min kNone = INT64_MIN;
constexpr int kDayMin = 1440;

Day dayOf(Min t) { return static_cast<Day>(t >= 0 ? t / kDayMin : -((-t + kDayMin - 1) / kDayMin)); }
int todOf(Min t) { return static_cast<int>(t - static_cast<Min>(dayOf(t)) * kDayMin); }

bool digits(const std::string& s, size_t a, size_t n, int& v) {
    if (a + n > s.size()) return false;
    v = 0;
    for (size_t i = a; i < a + n; ++i) { if (s[i] < '0' || s[i] > '9') return false; v = v * 10 + (s[i] - '0'); }
    return true;
}

// "08:00:00" -> minutos
int parseTod(const std::string& s, size_t a = 0) {
    int h, m;
    if (!digits(s, a, 2, h) || !digits(s, a + 3, 2, m) || h > 24 || m > 59) return -1;
    return std::min(h * 60 + m, kDayMin);
}

// "2027-01-04T08:00:00"; "NA" ou vazio -> kNone
Min parseDateTime(const std::string& s) {
    Day d;
    if (s.size() < 10 || !parseIso(fromUtf8(s.substr(0, 10)), d)) return kNone;
    int t = s.size() >= 16 ? parseTod(s, 11) : 0;
    return static_cast<Min>(d) * kDayMin + std::max(t, 0);
}

int toInt(const std::string& s, int def = 0) { int v; return parseInt(fromUtf8(s), v) ? v : def; }
bool toBool(const std::string& s) { return s == "1" || s == "true"; }

// Número com casas decimais (ponto) em centésimos: "0.5" -> 50
int toPercent(const std::string& s) {
    double v = 0, f = 1;
    bool dot = false, any = false;
    for (char c : s) {
        if (c == '.') { if (dot) break; dot = true; }
        else if (c >= '0' && c <= '9') { any = true; if (dot) { f /= 10; v += (c - '0') * f; } else v = v * 10 + (c - '0'); }
        else break;
        if (v > 1000) return 100000;
    }
    return any ? static_cast<int>(v * 100 + 0.5) : 100;
}

// ISO 8601: "PT40H30M0S" -> minutos; kNone se inválida
Min parseDurationMin(const std::string& s) {
    Min total = 0, v = 0;
    bool any = false;
    for (char c : s) {
        if (c >= '0' && c <= '9') { v = std::min<Min>(v * 10 + (c - '0'), 1000000000); continue; }
        if (c == 'D') total += v * kDayMin;
        else if (c == 'H') total += v * 60;
        else if (c == 'M') total += v;
        else if (c == '.') { v = 0; continue; }
        if (c != 'P' && c != 'T' && c != '-') any = true;
        v = 0;
    }
    return any ? total : kNone;
}

std::wstring oneLine(const std::string& s) {
    std::wstring w = fromUtf8(s);
    for (auto& c : w) if (c == L'\n' || c == L'\t' || c == L'\r') c = L' ';
    return trim(w);
}

// ------------------------------------------------------------------ calendários

struct Span { int a, b; };                     // minutos do dia
using Spans = std::vector<Span>;
struct CalExc { Day from, to; Spans work; };
struct Calendar {
    int base = -1;
    bool has[7] = {};
    Spans week[7];                             // 0 = domingo
    std::vector<CalExc> exc;
};

class Calendars {
public:
    std::unordered_map<int, Calendar> all;
    int project = -1;

    const Spans& work(int uid, Day d) const {
        static const Spans kDefault{ { 480, 720 }, { 780, 1020 } }, kOff;
        for (int hop = 0; hop < 8; ++hop) {
            auto it = all.find(uid);
            if (it == all.end()) break;
            const Calendar& c = it->second;
            for (const auto& e : c.exc) if (d >= e.from && d <= e.to) return e.work;
            if (c.has[weekday(d)]) return c.week[weekday(d)];
            uid = c.base;
        }
        int wd = weekday(d);
        return wd == 0 || wd == 6 ? kOff : kDefault;
    }
    // Primeiro instante de trabalho em t ou depois.
    Min nextWork(int cal, Min t) const {
        for (int i = 0; i < kMaxDays; ++i) {
            Day d = dayOf(t) + i;
            Min d0 = static_cast<Min>(d) * kDayMin;
            for (const Span& s : work(cal, d)) if (d0 + s.b > t) return std::max(t, d0 + s.a);
        }
        return t;
    }
    // Último dia com algum trabalho antes de t.
    Day lastWorkDay(int cal, Min t) const {
        Day d = dayOf(t);
        for (int i = 0; i < kMaxDays; ++i, --d) {
            const Spans& w = work(cal, d);
            if (!w.empty() && static_cast<Min>(d) * kDayMin + w.front().a < t) return d;
        }
        return dayOf(t);
    }
    // Soma (ou subtrai) minutos de trabalho.
    Min add(int cal, Min t, Min n) const {
        if (n >= 0) {
            for (int i = 0; n > 0 && i < kMaxDays; ++i) {
                Day d = dayOf(t);
                Min d0 = static_cast<Min>(d) * kDayMin;
                for (const Span& s : work(cal, d)) {
                    if (d0 + s.b <= t) continue;
                    Min a = std::max(t, d0 + s.a), len = d0 + s.b - a;
                    if (n <= len) return a + n;
                    n -= len;
                }
                t = d0 + kDayMin;
            }
            return t;
        }
        n = -n;
        Day d = dayOf(t);
        for (int i = 0; i < kMaxDays; ++i, --d) {
            Min d0 = static_cast<Min>(d) * kDayMin;
            const Spans& w = work(cal, d);
            for (size_t k = w.size(); k-- > 0;) {
                if (d0 + w[k].a >= t) continue;
                Min b = std::min(t, d0 + w[k].b), len = b - (d0 + w[k].a);
                if (n <= len) return b - n;
                n -= len;
            }
        }
        return t;
    }
private:
    static constexpr int kMaxDays = 20000;
};

Spans readWorkingTimes(XmlReader& x) {
    Spans v;
    std::string n, m;
    for (int d = x.depth(); x.nextChild(d, n);) {
        if (n != "WorkingTime") continue;
        Span s{ -1, -1 };
        for (int e = x.depth(); x.nextChild(e, m);) {
            if (m == "FromTime") s.a = parseTod(x.text());
            else if (m == "ToTime") s.b = parseTod(x.text());
        }
        if (s.b == 0) s.b = kDayMin;           // 00:00 = fim do dia
        if (s.a >= 0 && s.b > s.a) v.push_back(s);
    }
    std::sort(v.begin(), v.end(), [](const Span& a, const Span& b) { return a.a < b.a; });
    return v;
}

// WeekDay (calendário semanal ou exceção antiga) e Exception (Project 2007+).
void readCalendarDay(XmlReader& x, Calendar& c, bool isException) {
    std::string n, m;
    int type = isException ? 0 : -1, recur = 1;
    bool working = false;
    Min from = kNone, to = kNone;
    Spans w;
    for (int d = x.depth(); x.nextChild(d, n);) {
        if (n == "DayType") type = toInt(x.text(), -1);
        else if (n == "DayWorking") working = toBool(x.text());
        else if (n == "Type") recur = toInt(x.text(), 1);
        else if (n == "WorkingTimes") w = readWorkingTimes(x);
        else if (n == "TimePeriod")
            for (int e = x.depth(); x.nextChild(e, m);) {
                if (m == "FromDate") from = parseDateTime(x.text());
                else if (m == "ToDate") to = parseDateTime(x.text());
            }
    }
    if (!working) w.clear();
    if (type >= 1 && type <= 7) { c.has[type - 1] = true; c.week[type - 1] = std::move(w); }
    // Exceções recorrentes (semanal, anual...) não são expandidas; as datas do arquivo já as refletem.
    else if (type == 0 && recur == 1 && from != kNone && to != kNone) c.exc.push_back(CalExc{ dayOf(from), dayOf(to), std::move(w) });
}

void readCalendar(XmlReader& x, Calendars& cals) {
    std::string n, m;
    int uid = -1;
    Calendar c;
    for (int d = x.depth(); x.nextChild(d, n);) {
        if (n == "UID") uid = toInt(x.text(), -1);
        else if (n == "BaseCalendarUID") c.base = toInt(x.text(), -1);
        else if (n == "WeekDays" || n == "Exceptions")
            for (int e = x.depth(); x.nextChild(e, m);)
                if (m == "WeekDay" || m == "Exception") readCalendarDay(x, c, m == "Exception");
    }
    cals.all[uid] = std::move(c);
}

// ------------------------------------------------------------------ tarefas

struct RawLink { int pred = 0; int type = 1; Min lag = 0; int format = 7; bool cross = false; };

struct RawTask {
    int uid = -1, id = -1, outline = 1, constraint = 0, cal = -1, durFormat = 7, pct = 0;
    bool null = false, active = true, manual = false, deadline = false;
    std::string name, notes;
    Min start = kNone, finish = kNone, dur = kNone, cdate = kNone, blStart = kNone, blFinish = kNone;
    std::vector<RawLink> links;
};

bool elapsedFormat(int f) { f = f > 32 ? f - 32 : f; return f == 4 || f == 6 || f == 8 || f == 10 || f == 12 || f == 20; }
bool percentFormat(int f) { f = f > 32 ? f - 32 : f; return f == 19 || f == 20; }

RawTask readTask(XmlReader& x) {
    RawTask t;
    std::string n, m;
    for (int d = x.depth(); x.nextChild(d, n);) {
        if (n == "UID") t.uid = toInt(x.text(), -1);
        else if (n == "ID") t.id = toInt(x.text(), -1);
        else if (n == "Name") t.name = x.text();
        else if (n == "IsNull") t.null = toBool(x.text());
        else if (n == "Active") t.active = toBool(x.text());
        else if (n == "Manual") t.manual = toBool(x.text());
        else if (n == "OutlineLevel") t.outline = toInt(x.text(), 1);
        else if (n == "Start") t.start = parseDateTime(x.text());
        else if (n == "Finish") t.finish = parseDateTime(x.text());
        else if (n == "Duration") t.dur = parseDurationMin(x.text());
        else if (n == "DurationFormat") t.durFormat = toInt(x.text(), 7);
        else if (n == "PercentComplete") t.pct = std::clamp(toInt(x.text()), 0, 100);
        else if (n == "ConstraintType") t.constraint = toInt(x.text());
        else if (n == "ConstraintDate") t.cdate = parseDateTime(x.text());
        else if (n == "Deadline") t.deadline = parseDateTime(x.text()) != kNone;
        else if (n == "CalendarUID") t.cal = toInt(x.text(), -1);
        else if (n == "Notes") t.notes = x.text();
        else if (n == "PredecessorLink") {
            RawLink l;
            for (int e = x.depth(); x.nextChild(e, m);) {
                if (m == "PredecessorUID") l.pred = toInt(x.text(), -1);
                else if (m == "Type") l.type = toInt(x.text(), 1);
                else if (m == "LinkLag") l.lag = toInt(x.text());
                else if (m == "LagFormat") l.format = toInt(x.text(), 7);
                else if (m == "CrossProject") l.cross = toBool(x.text());
            }
            t.links.push_back(l);
        } else if (n == "Baseline") {
            int number = 0;
            Min a = kNone, b = kNone;
            for (int e = x.depth(); x.nextChild(e, m);) {
                if (m == "Number") number = toInt(x.text());
                else if (m == "Start") a = parseDateTime(x.text());
                else if (m == "Finish") b = parseDateTime(x.text());
            }
            if (number == 0) { t.blStart = a; t.blFinish = b; }
        }
    }
    return t;
}

struct RawRes { int uid = -1, type = 1; bool cost = false, null = false; std::string name; };
struct RawAssign { int task = -1, res = -1, units = 100; };

// Último dia (inclusivo) de quem termina no instante f tendo começado em s.
Day lastDay(Min s, Min f, bool elapsed) {
    Day d = dayOf(f);
    if (f > s && (todOf(f) == 0 || (elapsed && todOf(f) <= todOf(s)))) --d;
    return std::max(d, dayOf(s));
}

// Vínculo já resolvido entre linhas do projeto importado.
struct Resolved {
    int pred, succ;
    LinkType type;
    int natural = 0;                 // dia imposto pelo vínculo no arquivo (início ou término exclusivo)
    Day day = 0;                     // dia do instante imposto
    std::vector<int> leaves;         // folhas afetadas (a própria sucessora ou as folhas do resumo)
};

std::wstring rowList(const std::vector<int>& rows) {
    std::wstring s;
    for (size_t i = 0; i < rows.size() && i < 15; ++i) s += (i ? L", " : L"") + toWString(rows[i] + 1);
    if (rows.size() > 15) s += L"...";
    return s;
}

std::wstring counted(size_t n, const wchar_t* one, const wchar_t* many) { return toWString(static_cast<long long>(n)) + (n == 1 ? one : many); }

} // namespace

bool importMspdi(const std::string& bytes, Project& out, ImportReport& rep, std::wstring& err) {
    rep = ImportReport();
    XmlReader x(bytes);
    std::string n, m;
    if (!x.nextChild(0, n) || n != "Project") {
        err = x.failed() ? L"XML inv\u00E1lido na linha " + toWString(x.line()) : L"o arquivo n\u00E3o \u00E9 um XML do MS Project (falta o elemento Project)";
        return false;
    }

    Project p;
    Calendars cals;
    std::vector<RawTask> raw;
    std::vector<RawRes> rres;
    std::vector<RawAssign> rasg;
    std::string title, fileName, summaryName;
    Min projStart = kNone;
    for (int d = x.depth(); x.nextChild(d, n);) {
        if (n == "Title") title = x.text();
        else if (n == "Name") fileName = x.text();
        else if (n == "StartDate") projStart = parseDateTime(x.text());
        else if (n == "StatusDate") { Min s = parseDateTime(x.text()); if (s != kNone) p.statusDate = dayOf(s); }
        else if (n == "CalendarUID") cals.project = toInt(x.text(), -1);
        else if (n == "Calendars") { for (int e = x.depth(); x.nextChild(e, m);) if (m == "Calendar") readCalendar(x, cals); }
        else if (n == "Tasks") { for (int e = x.depth(); x.nextChild(e, m);) if (m == "Task") raw.push_back(readTask(x)); }
        else if (n == "Resources") {
            for (int e = x.depth(); x.nextChild(e, m);) {
                if (m != "Resource") continue;
                RawRes r; std::string f;
                for (int h = x.depth(); x.nextChild(h, f);) {
                    if (f == "UID") r.uid = toInt(x.text(), -1);
                    else if (f == "Name") r.name = x.text();
                    else if (f == "Type") r.type = toInt(x.text(), 1);
                    else if (f == "IsCostResource") r.cost = toBool(x.text());
                    else if (f == "IsNull") r.null = toBool(x.text());
                }
                rres.push_back(std::move(r));
            }
        } else if (n == "Assignments") {
            for (int e = x.depth(); x.nextChild(e, m);) {
                if (m != "Assignment") continue;
                RawAssign a; std::string f;
                for (int h = x.depth(); x.nextChild(h, f);) {
                    if (f == "TaskUID") a.task = toInt(x.text(), -1);
                    else if (f == "ResourceUID") a.res = toInt(x.text(), -1);
                    else if (f == "Units") a.units = toPercent(x.text());
                }
                rasg.push_back(a);
            }
        }
    }
    if (x.failed()) { err = L"XML inv\u00E1lido ou incompleto na linha " + toWString(x.line()); return false; }

    // Tarefas válidas. A tarefa 0 (resumo do projeto) só dá o nome.
    std::vector<RawTask> rt;
    std::unordered_map<int, int> byUid;          // UID do arquivo -> linha
    size_t inactive = 0, deadlines = 0;
    for (auto& t : raw) {
        if (t.null) continue;
        if (t.outline <= 0 || (t.uid == 0 && t.id <= 0)) { summaryName = t.name; continue; }
        if (!t.active) { ++inactive; continue; }
        if (t.deadline) ++deadlines;
        byUid.emplace(t.uid, static_cast<int>(rt.size()));
        rt.push_back(std::move(t));
    }
    if (rt.empty()) { err = L"o arquivo n\u00E3o tem tarefas"; return false; }
    const int cnt = static_cast<int>(rt.size());

    p.name = oneLine(title);
    if (p.name.empty()) p.name = oneLine(summaryName);
    if (p.name.empty()) {
        p.name = oneLine(fileName);
        size_t dot = p.name.find_last_of(L'.');
        if (dot != std::wstring::npos && dot > 0) p.name.resize(dot);
    }

    // Datas ausentes (tarefas manuais ainda sem data): usa o início do projeto e a duração.
    if (projStart == kNone) for (const auto& t : rt) if (t.start != kNone && (projStart == kNone || t.start < projStart)) projStart = t.start;
    if (projStart == kNone) { err = L"o arquivo n\u00E3o tem data de in\u00EDcio"; return false; }
    std::vector<int> undated;
    int32_t freeUid = 0;
    for (const auto& t : rt) freeUid = std::max(freeUid, t.uid);
    for (int i = 0; i < cnt; ++i) {
        RawTask& r = rt[static_cast<size_t>(i)];
        if (r.start == kNone || r.finish == kNone) {
            undated.push_back(i);
            Min dur = r.dur == kNone ? 480 : r.dur;
            if (r.start == kNone) r.start = r.finish != kNone ? cals.add(cals.project, r.finish, -dur) : projStart;
            r.finish = elapsedFormat(r.durFormat) ? r.start + dur : cals.add(cals.project, r.start, dur);
        }
        if (r.finish < r.start) r.finish = r.start;
        Task t;
        bool unique = r.uid > 0 && byUid[r.uid] == i;
        t.uid = unique ? r.uid : ++freeUid;
        t.name = oneLine(r.name);
        t.level = static_cast<int16_t>(std::min(r.outline - 1, 1000));
        t.pct = static_cast<uint8_t>(r.pct);
        t.notes = trim(fromUtf8(r.notes));
        if (r.blStart != kNone && r.blFinish != kNone) {
            t.blStart = dayOf(r.blStart);
            t.blFinish = lastDay(r.blStart, r.blFinish, elapsedFormat(r.durFormat));
        }
        p.tasks.push_back(std::move(t));
    }
    p.normalizeLevels();

    // Recursos: só os de trabalho (pessoas e equipamentos).
    std::unordered_map<int, int32_t> resUid;
    size_t otherRes = 0;
    for (const auto& r : rres) {
        std::wstring name = cleanResourceName(fromUtf8(r.name));
        if (r.null || r.uid == 0 || name.empty()) continue;
        if (r.type != 1 || r.cost) { ++otherRes; continue; }
        resUid[r.uid] = addResource(p, name);
    }
    for (const auto& a : rasg) {
        auto t = byUid.find(a.task);
        auto r = resUid.find(a.res);
        if (t != byUid.end() && r != resUid.end()) assignResource(p.tasks[static_cast<size_t>(t->second)], r->second, a.units);
    }

    // Vínculos: calcula, com o calendário do arquivo, a data que cada um impõe à sucessora.
    std::vector<Resolved> links;
    size_t lostLinks = 0;
    for (int s = 0; s < cnt; ++s) {
        const RawTask& rs = rt[static_cast<size_t>(s)];
        std::vector<int> used;
        for (const RawLink& l : rs.links) {
            auto it = byUid.find(l.pred);
            Resolved r;
            r.type = l.type == 0 ? LinkType::FF : l.type == 2 ? LinkType::SF : l.type == 3 ? LinkType::SS : LinkType::FS;
            if (l.cross || it == byUid.end() || !linkAllowed(p, it->second, s, r.type) ||
                std::find(used.begin(), used.end(), it->second) != used.end()) { ++lostLinks; continue; }
            used.push_back(it->second);
            r.pred = it->second;
            r.succ = s;
            const RawTask& rp = rt[static_cast<size_t>(r.pred)];
            int cal = rs.cal >= 0 ? rs.cal : cals.project;
            bool fromFinish = r.type == LinkType::FS || r.type == LinkType::FF;
            Min lag = l.lag / 10;                                    // décimos de minuto
            if (percentFormat(l.format)) lag = rp.dur == kNone ? 0 : rp.dur * l.lag / 100;
            Min base = fromFinish ? rp.finish : rp.start;
            Min e = elapsedFormat(l.format) ? base + lag : cals.add(cal, base, lag);
            if (r.type == LinkType::FS || r.type == LinkType::SS) {
                r.day = dayOf(e);
                r.natural = dayOf(cals.nextWork(cal, e));
            } else if (r.type == LinkType::FF && lag == 0 && rp.finish > rp.start) {
                r.day = lastDay(rp.start, rp.finish, elapsedFormat(rp.durFormat));
                r.natural = r.day + 1;
            } else {                                                 // término: último dia com trabalho antes de e
                r.day = cals.lastWorkDay(cal, e);
                r.natural = r.day + 1;
            }
            int end = p.tasks[static_cast<size_t>(s)].summary ? p.subtreeEnd(s) : s + 1;
            for (int i = s; i < end; ++i) if (!p.tasks[static_cast<size_t>(i)].summary) r.leaves.push_back(i);
            links.push_back(std::move(r));
        }
    }

    // Posição de cada tarefa no modelo de dias corridos, a partir das datas do arquivo.
    std::vector<Day> es(static_cast<size_t>(cnt)), ef(static_cast<size_t>(cnt)), shown(static_cast<size_t>(cnt));
    std::vector<char> driven(static_cast<size_t>(cnt), 0), ms(static_cast<size_t>(cnt), 0);
    for (int i = 0; i < cnt; ++i) {
        const RawTask& r = rt[static_cast<size_t>(i)];
        ms[i] = !p.tasks[i].summary && r.start == r.finish && (r.dur == 0 || r.dur == kNone);
        shown[i] = dayOf(r.start);
        es[i] = shown[i];
        ef[i] = ms[i] ? es[i] : lastDay(r.start, r.finish, elapsedFormat(r.durFormat)) + 1;
    }
    // Marco preso ao término de alguém fica no fim do dia (início exclusivo = dia seguinte).
    // Num resumo, o vínculo só consegue isso se nenhuma outra folha começar antes desse ponto.
    for (const auto& l : links) {
        if (l.type != LinkType::FS && l.type != LinkType::FF) continue;
        Day room = INT32_MAX;
        for (int i : l.leaves) room = std::min(room, ms[i] ? shown[i] + 1 : l.type == LinkType::FF ? ef[i] : es[i]);
        for (int i : l.leaves) if (ms[i] && l.day >= shown[i] && room > shown[i]) { driven[i] = 1; es[i] = ef[i] = shown[i] + 1; }
    }
    for (int i = cnt - 1; i >= 0; --i) {
        if (!p.tasks[i].summary) continue;
        Day a = INT32_MAX, b = INT32_MIN;
        for (int j = i + 1, end = p.subtreeEnd(i); j < end; ++j)
            if (!p.tasks[j].summary) { a = std::min(a, es[j]); b = std::max(b, ef[j]); }
        es[i] = a; ef[i] = b;
    }

    p.start = dayOf(projStart);
    for (int i = 0; i < cnt; ++i) p.start = std::min(p.start, es[i]);

    // Defasagem em dias corridos que reproduz a data imposta; nunca empurra além da data do arquivo.
    std::vector<Day> bound(static_cast<size_t>(cnt), p.start);
    std::vector<char> pin(static_cast<size_t>(cnt), 0);
    std::vector<int> adjusted;
    for (const auto& l : links) {
        bool fromFinish = l.type == LinkType::FS || l.type == LinkType::FF;
        bool toFinish = l.type == LinkType::FF || l.type == LinkType::SF;
        Day natural = l.natural, limit = INT32_MAX;
        if (ms[l.succ] && !toFinish) natural = l.day + (l.type == LinkType::FS ? 1 : 0);   // marco não vai ao próximo dia útil
        bool violated = false;                    // a tarefa realmente começa antes do que o vínculo permite
        for (int i : l.leaves) {
            limit = std::min(limit, toFinish ? ef[i] : es[i]);
            if (driven[i] && l.type == LinkType::FS) natural = std::max(natural, l.day + 1);
            violated = violated || (ms[i] ? l.day > shown[i] : natural > (toFinish ? ef[i] : es[i]));
        }
        if (natural > limit) {
            natural = limit;
            if (violated && (adjusted.empty() || adjusted.back() != l.succ)) adjusted.push_back(l.succ);
        }
        Day base = fromFinish ? ef[l.pred] : es[l.pred];
        p.tasks[l.succ].preds.push_back(Link{ p.tasks[l.pred].uid, l.type, natural - base });
        for (int i : l.leaves) {
            Day c = toFinish ? natural - (ef[i] - es[i]) : natural;
            bound[i] = std::max(bound[i], c);
            // Marco com data própria no dia seguinte ao término da predecessora: fixa para não exibir o dia anterior.
            if (ms[i] && !driven[i] && (l.type == LinkType::FS || l.type == LinkType::FF) && c == es[i]) pin[i] = 1;
        }
    }

    // Tarefas que nenhum vínculo leva até a data do arquivo: "não iniciar antes de".
    size_t pinned = 0;
    for (int i = 0; i < cnt; ++i) {
        Task& t = p.tasks[i];
        const RawTask& r = rt[static_cast<size_t>(i)];
        if (t.summary) continue;
        t.duration = ms[i] ? 0 : ef[i] - es[i];
        if (r.constraint == 4 && r.cdate != kNone && dayOf(r.cdate) <= es[i] && !driven[i]) t.snet = dayOf(r.cdate);
        if (bound[i] < es[i] || pin[i]) {
            if (!(r.constraint == 4 && t.snet == es[i])) ++pinned;
            t.snet = es[i];
        }
    }

    // Confere: recalcula e compara com as datas do arquivo.
    ScheduleResult sr = schedule(p);
    std::vector<int> moved;
    for (int i = 0; i < cnt; ++i) {
        const RawTask& r = rt[static_cast<size_t>(i)];
        const Task& t = p.tasks[i];
        if (t.displayStart() != dayOf(r.start) || t.displayFinish() != lastDay(r.start, r.finish, elapsedFormat(r.durFormat))) moved.push_back(i);
    }

    rep.tasks = cnt;
    rep.links = static_cast<int>(links.size());
    rep.resources = static_cast<int>(p.resources.size());
    rep.notes.push_back(L"As datas do arquivo foram mantidas. Dura\u00E7\u00F5es e defasagens passaram de dias \u00FAteis para dias corridos.");
    if (!sr.ok) rep.notes.push_back(sr.message() + L".");
    if (!moved.empty()) rep.notes.push_back(counted(moved.size(), L" tarefa ficou com data diferente da do arquivo (linha ", L" tarefas ficaram com data diferente da do arquivo (linhas ") + rowList(moved) + L").");
    if (pinned) rep.notes.push_back(counted(pinned, L" tarefa recebeu", L" tarefas receberam") + L" \"n\u00E3o iniciar antes de\" para manter a data (restri\u00E7\u00F5es, agendamento manual ou calend\u00E1rio pr\u00F3prio no original).");
    if (!adjusted.empty()) rep.notes.push_back(counted(adjusted.size(), L" tarefa come\u00E7a antes do que o v\u00EDnculo permitiria; a defasagem foi ajustada (linha ", L" tarefas come\u00E7am antes do que os v\u00EDnculos permitiriam; as defasagens foram ajustadas (linhas ") + rowList(adjusted) + L").");
    if (!undated.empty()) rep.notes.push_back(counted(undated.size(), L" tarefa sem data no arquivo foi posicionada pela dura\u00E7\u00E3o (linha ", L" tarefas sem data no arquivo foram posicionadas pela dura\u00E7\u00E3o (linhas ") + rowList(undated) + L").");
    if (lostLinks) rep.notes.push_back(counted(lostLinks, L" v\u00EDnculo ignorado", L" v\u00EDnculos ignorados") + L" (outro projeto, tarefa inexistente ou inativa, ou tipo n\u00E3o permitido em resumo).");
    if (inactive) rep.notes.push_back(counted(inactive, L" tarefa inativa ignorada.", L" tarefas inativas ignoradas."));
    if (otherRes) rep.notes.push_back(counted(otherRes, L" recurso de material ou custo ignorado.", L" recursos de material ou custo ignorados."));
    if (deadlines) rep.notes.push_back(counted(deadlines, L" prazo final (deadline) ignorado.", L" prazos finais (deadlines) ignorados."));
    out = std::move(p);
    return true;
}

} // namespace gantt
