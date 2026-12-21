#include "check.hpp"
#include "../src/core/edit.hpp"
#include "../src/core/gantt_file.hpp"
#include "../src/core/mspdi.hpp"
#include "../src/core/resources.hpp"
#include "../src/core/schedule.hpp"
#include "../src/core/text.hpp"
#include "../src/core/xml.hpp"

using namespace gantt;

namespace {
std::string T(int uid, const char* name, int lvl, const char* start, const char* finish, const char* dur, const std::string& more = "") {
    std::string u = std::to_string(uid);
    return "<Task><UID>" + u + "</UID><ID>" + u + "</ID><Name>" + name + "</Name><OutlineLevel>" + std::to_string(lvl) + "</OutlineLevel><Start>" + start +
           "</Start><Finish>" + finish + "</Finish><Duration>" + dur + "</Duration><DurationFormat>7</DurationFormat>" + more + "</Task>";
}
std::string L(int pred, int type = 1, int lag = 0, int fmt = 7) {
    return "<PredecessorLink><PredecessorUID>" + std::to_string(pred) + "</PredecessorUID><Type>" + std::to_string(type) + "</Type><CrossProject>0</CrossProject><LinkLag>" +
           std::to_string(lag) + "</LinkLag><LagFormat>" + std::to_string(fmt) + "</LagFormat></PredecessorLink>";
}
std::string P(const std::string& tasks, const std::string& rest = "", const std::string& head = "") {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Project xmlns=\"http://schemas.microsoft.com/project\"><Name>obra.mpp</Name>"
           "<StartDate>2027-01-04T08:00:00</StartDate>" + head + "<Tasks>" + tasks + "</Tasks>" + rest + "</Project>";
}
bool load(const std::string& xml, Project& p, ImportReport& r) { std::wstring e; return importMspdi(xml, p, r, e); }
bool has(const ImportReport& r, const wchar_t* s) { return r.text().find(s) != std::wstring::npos; }
std::wstring dates(const Project& p, int i) { return formatIso(p.tasks[i].displayStart()) + L" " + formatIso(p.tasks[i].displayFinish()); }
} // namespace

TEST_CASE("XML: entidades, CDATA, comentários, codificação e erros") {
    std::string n;
    XmlReader x("<?xml version=\"1.0\"?><!-- c --><ms:a x='1>2'><b/><c>1 &lt; 2 &amp;&#233;&#xE7;<![CDATA[<z>]]></c><d><e>pula</e></d><f>fim</f></ms:a>");
    REQUIRE(x.nextChild(0, n) && n == "a");
    REQUIRE(x.nextChild(1, n) && n == "b");
    REQUIRE(x.nextChild(1, n) && n == "c");
    CHECK(x.text() == "1 < 2 &\xC3\xA9\xC3\xA7<z>");
    REQUIRE(x.nextChild(1, n) && n == "d");
    REQUIRE(x.nextChild(1, n) && n == "f");
    CHECK(x.text() == "fim");
    CHECK(!x.nextChild(1, n) && !x.failed());
    for (const char* bad : { "<a><b></a>", "<a>", "<a", "texto", "<a><!-- x</a>", "</a>" }) {
        XmlReader y(bad);
        while (y.nextChild(0, n)) while (y.nextChild(1, n)) {}
        CHECK(y.failed());
    }
    std::string u16 = "\xFF\xFE";
    for (char c : std::string("<a>x</a>")) { u16.push_back(c); u16.push_back(0); }
    XmlReader z(u16);
    CHECK(z.nextChild(0, n) && z.text() == "x");
    XmlReader w("<?xml version='1.0' encoding='ISO-8859-1'?><a>\xE7</a>");
    CHECK(w.nextChild(0, n) && w.text() == "\xC3\xA7");
}

TEST_CASE("MSPDI: datas mantidas através de fins de semana") {
    // Sexta -> segunda: em dias corridos a defasagem precisa cobrir o fim de semana.
    Project p; ImportReport r;
    REQUIRE(load(P(T(1, "Fase", 1, "2027-01-04T08:00:00", "2027-01-19T17:00:00", "PT96H0M0S") +
                   T(2, "A", 2, "2027-01-04T08:00:00", "2027-01-08T17:00:00", "PT40H0M0S") +
                   T(3, "B &amp; C", 2, "2027-01-11T08:00:00", "2027-01-15T17:00:00", "PT40H0M0S", "<PercentComplete>30</PercentComplete>" + L(2)) +
                   T(4, "Marco", 2, "2027-01-15T17:00:00", "2027-01-15T17:00:00", "PT0H0M0S", "<Milestone>1</Milestone>" + L(3)) +
                   T(5, "D", 2, "2027-01-19T08:00:00", "2027-01-19T17:00:00", "PT8H0M0S", L(4, 1, 4800))), p, r));   // +1 dia útil
    REQUIRE(p.tasks.size() == 5);
    CHECK(p.name == L"obra");
    CHECK(p.tasks[0].summary && p.tasks[1].level == 1);
    CHECK(p.tasks[2].name == L"B & C" && p.tasks[2].pct == 30 && p.tasks[2].duration == 5);
    CHECK(p.tasks[2].preds[0].lag == 2);
    CHECK(p.tasks[3].isMilestone() && p.tasks[3].preds[0].lag == 0);
    CHECK(p.tasks[4].preds[0].lag == 3);           // sex 17h + 1 dia útil = seg 17h -> ter
    CHECK(dates(p, 0) == L"2027-01-04 2027-01-19");
    CHECK(dates(p, 2) == L"2027-01-11 2027-01-15");
    CHECK(dates(p, 3) == L"2027-01-15 2027-01-15");
    CHECK(dates(p, 4) == L"2027-01-19 2027-01-19");
    for (const auto& t : p.tasks) CHECK(!t.snet && t.critical);
    CHECK(!has(r, L"diferente") && !has(r, L"ajustad"));
    // Sobrevive ao formato nativo.
    Project q; ParseError e;
    REQUIRE(readGantt(writeGantt(p), q, e));
    CHECK(schedule(q).ok && dates(q, 4) == dates(p, 4));
}

TEST_CASE("MSPDI: tipos de vínculo, meio período, dias decorridos e antecipação") {
    Project p; ImportReport r;
    REQUIRE(load(P(T(1, "A", 1, "2027-01-04T08:00:00", "2027-01-06T12:00:00", "PT20H0M0S") +
                   T(2, "FS meio dia", 1, "2027-01-06T13:00:00", "2027-01-07T17:00:00", "PT12H0M0S", L(1)) +
                   T(3, "SS+2d", 1, "2027-01-06T08:00:00", "2027-01-08T17:00:00", "PT24H0M0S", L(1, 3, 9600)) +
                   T(4, "FF", 1, "2027-01-07T08:00:00", "2027-01-08T17:00:00", "PT16H0M0S", L(3, 0)) +
                   T(5, "SF", 1, "2027-01-04T08:00:00", "2027-01-05T17:00:00", "PT16H0M0S", L(3, 2)) +
                   T(6, "FS+3ed", 1, "2027-01-12T08:00:00", "2027-01-12T17:00:00", "PT8H0M0S", L(4, 1, 43200, 8)) +
                   T(7, "FS-1d", 1, "2027-01-08T08:00:00", "2027-01-11T17:00:00", "PT16H0M0S", L(3, 1, -4800)) +
                   T(8, "FS+50%", 1, "2027-01-11T08:00:00", "2027-01-11T17:00:00", "PT8H0M0S", L(2, 1, 50, 19))), p, r));
    const wchar_t* want[] = { L"2027-01-04 2027-01-06", L"2027-01-06 2027-01-07", L"2027-01-06 2027-01-08", L"2027-01-07 2027-01-08",
                              L"2027-01-04 2027-01-05", L"2027-01-12 2027-01-12", L"2027-01-08 2027-01-11", L"2027-01-11 2027-01-11" };
    for (int i = 0; i < 8; ++i) CHECK(dates(p, i) == want[i]);
    CHECK(p.tasks[1].preds[0].lag == -1 && p.tasks[1].preds[0].type == LinkType::FS);
    CHECK(p.tasks[2].preds[0].type == LinkType::SS && p.tasks[2].preds[0].lag == 2);
    CHECK(p.tasks[3].preds[0].type == LinkType::FF && p.tasks[3].preds[0].lag == 0);
    CHECK(p.tasks[4].preds[0].type == LinkType::SF);
    CHECK(p.tasks[5].preds[0].lag == 3);
    CHECK(!has(r, L"diferente") && !has(r, L"ajustad"));
    for (int i = 0; i < 7; ++i) CHECK(!p.tasks[i].snet);
}

TEST_CASE("MSPDI: calendário com feriado e base herdada") {
    std::string cal = "<CalendarUID>3</CalendarUID><Calendars><Calendar><UID>1</UID><WeekDays>";
    for (int d = 1; d <= 7; ++d)
        cal += "<WeekDay><DayType>" + std::to_string(d) + "</DayType><DayWorking>" + (d == 1 || d == 7 ? "0" : "1") + "</DayWorking>" +
               (d == 1 || d == 7 ? "" : "<WorkingTimes><WorkingTime><FromTime>08:00:00</FromTime><ToTime>17:00:00</ToTime></WorkingTime></WorkingTimes>") + "</WeekDay>";
    cal += "</WeekDays></Calendar><Calendar><UID>3</UID><BaseCalendarUID>1</BaseCalendarUID><Exceptions><Exception><TimePeriod><FromDate>2027-01-11T00:00:00</FromDate>"
           "<ToDate>2027-01-12T23:59:00</ToDate></TimePeriod><Type>1</Type><DayWorking>0</DayWorking></Exception></Exceptions></Calendar></Calendars>";
    Project p; ImportReport r;
    REQUIRE(load(P(T(1, "A", 1, "2027-01-04T08:00:00", "2027-01-08T17:00:00", "PT40H0M0S") +
                   T(2, "B", 1, "2027-01-13T08:00:00", "2027-01-13T17:00:00", "PT8H0M0S", L(1)), "", cal), p, r));
    CHECK(p.tasks[1].preds[0].lag == 4 && !p.tasks[1].snet && dates(p, 1) == L"2027-01-13 2027-01-13");
}

TEST_CASE("MSPDI: restrições, violações, vínculos com resumo e itens ignorados") {
    Project p; ImportReport r;
    REQUIRE(load(P("<Task><UID>0</UID><ID>0</ID><Name>Projeto X</Name><OutlineLevel>0</OutlineLevel></Task><Task><UID>90</UID><ID>1</ID><IsNull>1</IsNull></Task>" +
                   T(1, "R1", 1, "2027-01-04T08:00:00", "2027-01-08T17:00:00", "PT40H0M0S") +
                   T(2, "a", 2, "2027-01-04T08:00:00", "2027-01-05T17:00:00", "PT16H0M0S") +
                   T(3, "b", 2, "2027-01-04T08:00:00", "2027-01-08T17:00:00", "PT40H0M0S") +
                   T(4, "R2", 1, "2027-01-11T08:00:00", "2027-01-20T17:00:00", "PT64H0M0S", L(1)) +
                   T(5, "c", 2, "2027-01-11T08:00:00", "2027-01-12T17:00:00", "PT16H0M0S") +
                   T(6, "d fixa", 2, "2027-01-20T08:00:00", "2027-01-20T17:00:00", "PT8H0M0S", "<ConstraintType>4</ConstraintType><ConstraintDate>2027-01-20T08:00:00</ConstraintDate>" + L(5)) +
                   T(7, "e manual cedo", 1, "2027-01-06T08:00:00", "2027-01-07T17:00:00", "PT16H0M0S", "<Manual>1</Manual>" + L(3)) +
                   T(8, "marco fixo", 1, "2027-01-08T08:00:00", "2027-01-08T08:00:00", "PT0H0M0S", L(7)) +
                   T(9, "inativa", 1, "2027-01-08T08:00:00", "2027-01-08T17:00:00", "PT8H0M0S", "<Active>0</Active>") +
                   T(10, "f", 1, "2027-01-08T08:00:00", "2027-01-08T17:00:00", "PT8H0M0S", L(9) + L(7) + L(7)),
                   "<Resources><Resource><UID>0</UID><Name>x</Name></Resource><Resource><UID>1</UID><Name>Ana; Silva</Name><Type>1</Type></Resource>"
                   "<Resource><UID>2</UID><Name>Pedro</Name><Type>1</Type></Resource><Resource><UID>3</UID><Name>Cimento</Name><Type>0</Type></Resource></Resources>"
                   "<Assignments><Assignment><TaskUID>2</TaskUID><ResourceUID>1</ResourceUID><Units>1</Units></Assignment>"
                   "<Assignment><TaskUID>2</TaskUID><ResourceUID>2</ResourceUID><Units>0.5</Units></Assignment>"
                   "<Assignment><TaskUID>3</TaskUID><ResourceUID>3</ResourceUID><Units>10</Units></Assignment>"
                   "<Assignment><TaskUID>3</TaskUID><ResourceUID>-65535</ResourceUID><Units>1</Units></Assignment></Assignments>"), p, r));
    REQUIRE(p.tasks.size() == 9);
    CHECK(p.name == L"Projeto X");
    CHECK(dates(p, 3) == L"2027-01-11 2027-01-20" && p.tasks[3].preds[0].lag == 2);
    CHECK(dates(p, 4) == L"2027-01-11 2027-01-12" && !p.tasks[4].snet);
    CHECK(p.tasks[5].snet && dates(p, 5) == L"2027-01-20 2027-01-20");
    CHECK(dates(p, 6) == L"2027-01-06 2027-01-07" && p.tasks[6].preds[0].lag == -3);
    CHECK(dates(p, 7) == L"2027-01-08 2027-01-08");
    CHECK(p.tasks[8].preds.size() == 1);
    CHECK(cellText(p, 1, Col::Resources) == L"Ana, Silva;Pedro[50%]");
    CHECK(p.tasks[2].assigned.empty() && p.resources.size() == 2);
    CHECK(has(r, L"ajustada (linha 7)") && has(r, L"1 tarefa inativa") && has(r, L"material") && has(r, L"2 v\u00EDnculos ignorados"));
    CHECK(!has(r, L"diferente"));
}

TEST_CASE("MSPDI: erros") {
    Project p; ImportReport r; std::wstring e;
    CHECK(!importMspdi("<Outro/>", p, r, e) && !e.empty());
    CHECK(!importMspdi("<Project><Tasks>", p, r, e));
    CHECK(!importMspdi("<Project><StartDate>2027-01-04T08:00:00</StartDate></Project>", p, r, e));
    std::string ok = P(T(1, "A", 1, "NA", "NA", "PT16H0M0S", L(1) + L(99)) + T(1, "B", 1, "2027-01-04T08:00:00", "2027-01-04T17:00:00", "PT8H0M0S"));
    REQUIRE(importMspdi(ok, p, r, e));
    CHECK(p.tasks.size() == 2 && p.tasks[0].uid != p.tasks[1].uid && dates(p, 0) == L"2027-01-04 2027-01-05");
    // Arquivo truncado em qualquer ponto: erro limpo, nunca falha.
    for (size_t n = 0; n < ok.size(); ++n) CHECK(!importMspdi(ok.substr(0, n), p, r, e));
    CHECK(looksLikeXml("\xEF\xBB\xBF<?xml") && !looksLikeXml("# Gantt 1") && looksLikeMpp("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1zz"));
}

TEST_CASE("CPM: vínculos com tarefa-resumo") {
    auto mk = [](int uid, int lvl, int dur, std::vector<Link> pr = {}) { Task t; t.uid = uid; t.level = static_cast<int16_t>(lvl); t.duration = dur; t.preds = std::move(pr); return t; };
    Project p; p.start = 100;
    // 1 resumo {2: 5d, 3: 8d}; 4 resumo depende TI do 1 {5: 2d, 6: 3d após 5}; 7 II+1 do resumo 4; 8 folgada depois de 2
    p.tasks = { mk(1, 0, 1), mk(2, 1, 5), mk(3, 1, 8), mk(4, 0, 1, { { 1, LinkType::FS, 0 } }), mk(5, 1, 2), mk(6, 1, 3, { { 5, LinkType::FS, 0 } }),
                mk(7, 0, 4, { { 4, LinkType::SS, 1 } }) };
    auto r = schedule(p);
    REQUIRE(r.ok && r.warnings.empty());
    CHECK(p.tasks[3].es == 108 && p.tasks[4].es == 108 && p.tasks[5].es == 110 && p.tasks[5].ef == 113);
    CHECK(p.tasks[6].es == 109 && p.finish == 113);
    CHECK(p.tasks[1].totalFloat == 3 && p.tasks[2].critical && p.tasks[4].critical && p.tasks[5].critical && p.tasks[6].critical);
    CHECK(wouldCreateCycle(p, 1, { { 6, LinkType::FS, 0 } }));      // 2 depende de 6, que depende do resumo de 2
    CHECK(!wouldCreateCycle(p, 6, { { 1, LinkType::FS, 0 } }));
    CHECK(!linkAllowed(p, 1, 0, LinkType::FS) && !linkAllowed(p, 0, 1, LinkType::FS));
    CHECK(!linkAllowed(p, 0, 3, LinkType::FF) && linkAllowed(p, 0, 3, LinkType::SS));
}

TEST_CASE("recursos: notação do MS Project, renomear, excluir, arquivo") {
    Project p; p.start = 100;
    for (int i = 1; i <= 2; ++i) { Task t; t.uid = i; t.name = L"T"; p.tasks.push_back(t); }
    std::wstring e;
    CHECK(setCell(p, 0, Col::Resources, L"Ana; Pedro [50%];ana", e));
    CHECK(cellText(p, 0, Col::Resources) == L"Ana;Pedro[50%]" && p.resources.size() == 2);
    CHECK(setCell(p, 1, Col::Resources, L"PEDRO[200]", e) && cellText(p, 1, Col::Resources) == L"Pedro[200%]");
    CHECK(!setCell(p, 1, Col::Resources, L"Ana[x]", e) && !setCell(p, 1, Col::Resources, L"[50%]", e) && !setCell(p, 1, Col::Resources, L"Ana[50", e));
    addResource(p, L"Sem tarefa | A");
    Project q; ParseError pe;
    std::string s = writeGantt(p, false);
    REQUIRE(readGantt(s, q, pe));
    CHECK(writeGantt(q, false) == s && q.resources.size() == 3 && cellText(q, 0, Col::Resources) == L"Ana;Pedro[50%]");
    CHECK(renameResource(p, p.resources[1].uid, L"Paulo", e) && cellText(p, 1, Col::Resources) == L"Paulo[200%]");
    CHECK(!renameResource(p, p.resources[1].uid, L"ana", e));
    removeResource(p, p.resources[1].uid);
    CHECK(cellText(p, 0, Col::Resources) == L"Ana" && p.tasks[1].assigned.empty());
    CHECK(!readGantt("[tarefas]\n1 | A | 1 | | | | | | | Ana[z]\n", q, pe) && pe.line == 2 && pe.column == 25);
}
