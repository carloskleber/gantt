#include "check.hpp"
#include "../src/core/date.hpp"
#include "../src/core/edit.hpp"
#include "../src/core/gantt_file.hpp"
#include "../src/core/history.hpp"
#include "../src/core/predtext.hpp"
#include "../src/core/schedule.hpp"
#include "../src/core/text.hpp"
#include <chrono>

using namespace gantt;

static Task mk(int uid, int dur, std::vector<Link> preds = {}, int level = 0) {
    Task t; t.uid = uid; t.duration = dur; t.preds = std::move(preds); t.level = static_cast<int16_t>(level);
    t.name = L"T" + toWString(uid);
    return t;
}

static Project proj(std::vector<Task> ts) {
    Project p; p.start = daysFromCivil(2027, 1, 4); p.tasks = std::move(ts); return p;
}

// ---------------- datas ----------------
TEST_CASE("datas: ida e volta e bissextos") {
    CHECK(daysFromCivil(1970, 1, 1) == 0);
    CHECK(daysFromCivil(2000, 3, 1) - daysFromCivil(2000, 2, 28) == 2);   // 2000 é bissexto
    CHECK(daysFromCivil(1900, 3, 1) - daysFromCivil(1900, 2, 28) == 1);   // 1900 não é
    CHECK(daysFromCivil(2024, 3, 1) - daysFromCivil(2024, 2, 28) == 2);
    for (Day d = daysFromCivil(1999, 1, 1); d < daysFromCivil(2101, 1, 1); ++d) {
        Civil c = civilFromDays(d);
        if (daysFromCivil(c.y, c.m, c.d) != d) { CHECK(false); break; }
    }
    CHECK(weekday(0) == 4);                                  // 1970-01-01 foi quinta
    CHECK(weekday(daysFromCivil(2027, 1, 4)) == 1);          // segunda
    Day d;
    CHECK(parseIso(L"2024-02-29", d) && formatIso(d) == L"2024-02-29");
    CHECK(!parseIso(L"2023-02-29", d));
    CHECK(!parseIso(L"2023-13-01", d));
    CHECK(!parseIso(L"23-01-01", d));
    CHECK(parseBr(L"29/02/2024", d, 2000) && formatBr(d) == L"29/02/2024");
    CHECK(parseBr(L"5/3/27", d, 2000) && formatIso(d) == L"2027-03-05");
    CHECK(parseBr(L"05/03", d, 2028) && formatIso(d) == L"2028-03-05");
    CHECK(!parseBr(L"31/04/2027", d, 2000));
    CHECK(!parseBr(L"abc", d, 2000));
}

TEST_CASE("texto: UTF-8") {
    std::wstring w = L"A\u00E7\u00E3o \u20AC";
    CHECK(fromUtf8(toUtf8(w)) == w);
    CHECK(toUtf8(L"\u00E7") == std::string("\xC3\xA7"));
    CHECK(fromUtf8(std::string("\xF0\x9F\x98\x80")).size() == (sizeof(wchar_t) == 2 ? 2u : 1u));
    CHECK(toUtf8(fromUtf8(std::string("\xF0\x9F\x98\x80"))) == std::string("\xF0\x9F\x98\x80"));
    CHECK(fromUtf8(std::string("a\xFF" "b")) == L"a\uFFFDb");
    CHECK(fromUtf8(std::string("a\xC3")) == L"a\uFFFD");
}

// ---------------- predecessoras ----------------
TEST_CASE("predecessoras: formatos do MS Project") {
    std::vector<PredRef> r; std::wstring err;
    REQUIRE(parsePreds(L"3; 3TI;5II+2d ; 7TT-1d", r, err) == false);   // 3 repetida
    REQUIRE(parsePreds(L"3; 4TI;5II+2d ; 7TT-1d; 8it+0", r, err));
    REQUIRE(r.size() == 5);
    CHECK(r[0].ref == 3 && r[0].type == LinkType::FS && r[0].lag == 0);
    CHECK(r[1].ref == 4 && r[1].type == LinkType::FS);
    CHECK(r[2].ref == 5 && r[2].type == LinkType::SS && r[2].lag == 2);
    CHECK(r[3].ref == 7 && r[3].type == LinkType::FF && r[3].lag == -1);
    CHECK(r[4].ref == 8 && r[4].type == LinkType::SF && r[4].lag == 0);
    CHECK(formatPreds(r) == L"3;4;5II+2d;7TT-1d;8IT");
    REQUIRE(parsePreds(L"2 FS + 3 dias, 4ss", r, err));
    CHECK(r.size() == 2 && r[0].lag == 3 && r[1].type == LinkType::SS);
    CHECK(parsePreds(L"", r, err) && r.empty());
    CHECK(!parsePreds(L"x", r, err));
    CHECK(!parsePreds(L"3XX", r, err));
    CHECK(!parsePreds(L"3TI+", r, err));
    CHECK(!parsePreds(L"3TI+2h", r, err));
    CHECK(!parsePreds(L"3TI*2", r, err));
}

// ---------------- CPM ----------------
TEST_CASE("CPM: TI com defasagem e marco") {
    Project p = proj({ mk(1, 5), mk(2, 10, { { 1, LinkType::FS, 2 } }), mk(3, 0, { { 2, LinkType::FS, 0 } }) });
    auto r = schedule(p);
    REQUIRE(r.ok);
    Day S = p.start;
    CHECK(p.tasks[0].es == S && p.tasks[0].ef == S + 5);
    CHECK(p.tasks[1].es == S + 7 && p.tasks[1].ef == S + 17);
    CHECK(p.tasks[2].es == S + 17 && p.tasks[2].isMilestone());
    CHECK(p.finish == S + 17);
    for (auto& t : p.tasks) CHECK(t.critical && t.totalFloat == 0);
    CHECK(p.tasks[1].displayFinish() == S + 16);
    CHECK(p.tasks[2].displayStart() == S + 16);   // marco no fim do dia da predecessora
    CHECK(p.tasks[2].displayFinish() == S + 16);
    Project q = proj({ mk(1, 0), mk(2, 3, { { 1, LinkType::SS, 0 } }) });
    schedule(q);
    CHECK(q.tasks[0].displayStart() == q.start);   // marco sem predecessora: início do dia
}

TEST_CASE("CPM: II, TT, IT e antecipação") {
    Day S = daysFromCivil(2027, 1, 4);
    {   // II+2
        Project p = proj({ mk(1, 5), mk(2, 3, { { 1, LinkType::SS, 2 } }) });
        REQUIRE(schedule(p).ok);
        CHECK(p.tasks[1].es == S + 2 && p.tasks[1].ef == S + 5);
        CHECK(p.tasks[0].totalFloat == 0 && p.tasks[1].totalFloat == 0);
    }
    {   // TT: sucessora mais longa começa no início do projeto
        Project p = proj({ mk(1, 5), mk(2, 10, { { 1, LinkType::FF, 0 } }) });
        REQUIRE(schedule(p).ok);
        CHECK(p.tasks[1].es == S && p.tasks[1].ef == S + 10);
        CHECK(p.tasks[0].lf == S + 10 && p.tasks[0].totalFloat == 5 && !p.tasks[0].critical);
        CHECK(p.tasks[1].critical);
    }
    {   // TT: sucessora curta termina junto
        Project p = proj({ mk(1, 5), mk(2, 3, { { 1, LinkType::FF, 0 } }) });
        REQUIRE(schedule(p).ok);
        CHECK(p.tasks[1].es == S + 2 && p.tasks[1].ef == S + 5);
    }
    {   // IT+3
        Project p = proj({ mk(1, 5), mk(2, 2, { { 1, LinkType::SF, 3 } }) });
        REQUIRE(schedule(p).ok);
        CHECK(p.tasks[1].es == S + 1 && p.tasks[1].ef == S + 3);
        CHECK(p.tasks[1].totalFloat == 2);
        CHECK(p.tasks[0].totalFloat == 0);
    }
    {   // TI-2 (antecipação)
        Project p = proj({ mk(1, 5), mk(2, 3, { { 1, LinkType::FS, -2 } }) });
        REQUIRE(schedule(p).ok);
        CHECK(p.tasks[1].es == S + 3 && p.tasks[1].ef == S + 6);
    }
    {   // folga em ramo paralelo
        Project p = proj({ mk(1, 5), mk(2, 2), mk(3, 1, { { 1, LinkType::FS, 0 }, { 2, LinkType::FS, 0 } }) });
        REQUIRE(schedule(p).ok);
        CHECK(p.tasks[1].totalFloat == 3 && !p.tasks[1].critical);
        CHECK(p.tasks[0].critical && p.tasks[2].critical);
    }
}

TEST_CASE("CPM: restrição não iniciar antes de") {
    Project p = proj({ mk(1, 5), mk(2, 3, { { 1, LinkType::FS, 0 } }) });
    p.tasks[1].snet = p.start + 10;
    REQUIRE(schedule(p).ok);
    CHECK(p.tasks[1].es == p.start + 10);
    CHECK(p.tasks[0].totalFloat == 5);
}

TEST_CASE("CPM: ciclo detectado e apontado") {
    Project p = proj({ mk(1, 5, { { 2, LinkType::FS, 0 } }), mk(2, 3, { { 1, LinkType::FS, 0 } }), mk(3, 1, { { 1, LinkType::FS, 0 } }) });
    auto r = schedule(p);
    CHECK(!r.ok);
    REQUIRE(r.cycle.size() == 2);
    CHECK(r.cycle[0] == 0 && r.cycle[1] == 1);
    CHECK(p.tasks[0].inCycle && p.tasks[1].inCycle && !p.tasks[2].inCycle);
    CHECK(!r.message().empty());
    Project q = proj({ mk(1, 5), mk(2, 3, { { 1, LinkType::FS, 0 } }) });
    CHECK(wouldCreateCycle(q, 0, { { 2, LinkType::SS, 0 } }));
    CHECK(!wouldCreateCycle(q, 1, { { 1, LinkType::SS, 0 } }));
}

TEST_CASE("CPM: resumos e % ponderado") {
    Project p = proj({ mk(10, 0, {}, 0), mk(1, 5, {}, 1), mk(2, 10, { { 1, LinkType::FS, 0 } }, 1), mk(3, 2, { { 10, LinkType::FS, 0 } }, 0) });
    p.tasks[1].pct = 100; p.tasks[2].pct = 40;
    auto r = schedule(p);
    REQUIRE(p.tasks[0].summary);
    CHECK(p.tasks[0].es == p.start && p.tasks[0].ef == p.start + 15);
    CHECK(p.tasks[0].displayDuration() == 15);
    CHECK(p.tasks[0].pctCalc == 60);
    CHECK(p.tasks[0].critical);
    CHECK(r.warnings.empty());
    CHECK(p.tasks[3].es == p.start + 15);   // depende do resumo
}

TEST_CASE("CPM: 2000 tarefas em menos de 10 ms") {
    Project p; p.start = 0;
    for (int i = 1; i <= 2000; ++i) {
        std::vector<Link> l;
        if (i > 1) l.push_back({ i - 1, LinkType::FS, 0 });
        if (i > 10) l.push_back({ i - 10, LinkType::SS, 1 });
        p.tasks.push_back(mk(i, 1 + i % 7, l, 0));
    }
    auto t0 = std::chrono::steady_clock::now();
    auto r = schedule(p);
    auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  2000 tarefas: %.2f ms\n", ms);
    CHECK(r.ok);
    CHECK(ms < 10.0);
}

// ---------------- arquivo ----------------
static const char* kExemplo =
    "# Gantt 1\n"
    "[projeto]\n"
    "nome      = Amplia\xC3\xA7\xC3\xA3o da Subesta\xC3\xA7\xC3\xA3o Norte\n"
    "cliente   = Empresa X\n"
    "inicio    = 2027-01-04\n"
    "status    = 2027-02-15\n"
    "\n"
    "[tarefas]\n"
    "# uid | nome                         | dur | pred     | %   | restr      | LB in\xC3\xAD" "cio  | LB t\xC3\xA9rmino\n"
    "1     | Engenharia                   |     |          |     |            |            |\n"
    "2     |   Levantamento de campo      | 5   |          | 100 |            | 2027-01-04 | 2027-01-08\n"
    "3     |   Projeto b\xC3\xA1sico \\| rev A    | 10  | 2TI+2d   | 40  |            | 2027-01-11 | 2027-01-20\n"
    "4     |   Aprova\xC3\xA7\xC3\xA3o do cliente       | 0   | 3        |     |            |            |\n"
    "5     | Obra                         |     |          |     |            |            |\n"
    "6     |   Mobiliza\xC3\xA7\xC3\xA3o                | 7   | 4        |     | 2027-02-01 |            |\n"
    "7     |   Montagem                   | 20  | 6II+3d   |     |            |            |\n"
    "\n"
    "[impressao]\n"
    "papel        = A3\n"
    "orientacao   = paisagem\n"
    "colunas      = uid,nome,dur,inicio,termino\n"
    "paginas_larg = 1\n"
    "\n"
    "[futuro]\n"
    "algo = 1\n";

TEST_CASE("arquivo: leitura do exemplo do SDD") {
    Project p; ParseError e;
    REQUIRE(readGantt(kExemplo, p, e));
    CHECK(p.name == L"Amplia\u00E7\u00E3o da Subesta\u00E7\u00E3o Norte");
    CHECK(p.client == L"Empresa X");
    CHECK(formatIso(p.start) == L"2027-01-04");
    CHECK(p.statusDate && formatIso(*p.statusDate) == L"2027-02-15");
    REQUIRE(p.tasks.size() == 7);
    CHECK(p.tasks[0].level == 0 && p.tasks[0].summary);
    CHECK(p.tasks[1].level == 1 && !p.tasks[1].summary);
    CHECK(p.tasks[2].name == L"Projeto b\u00E1sico | rev A");
    CHECK(p.tasks[2].preds.size() == 1 && p.tasks[2].preds[0].pred == 2 && p.tasks[2].preds[0].lag == 2);
    CHECK(p.tasks[3].duration == 0);
    CHECK(p.tasks[5].snet && formatIso(*p.tasks[5].snet) == L"2027-02-01");
    CHECK(p.tasks[6].preds[0].type == LinkType::SS && p.tasks[6].preds[0].lag == 3);
    CHECK(p.print.paper == Paper::A3 && p.print.landscape && p.print.columns.size() == 5);
    REQUIRE(p.extraSections.size() == 1);
    CHECK(p.extraSections[0].name == L"futuro");
    auto r = schedule(p);
    CHECK(r.ok);
    Day S = p.start;
    CHECK(p.tasks[2].es == S + 7);              // 5 dias + 2 de defasagem
    CHECK(p.tasks[3].es == S + 17);
    CHECK(p.tasks[5].es == daysFromCivil(2027, 2, 1));   // restrição manda
    CHECK(p.tasks[6].es == daysFromCivil(2027, 2, 4));
    CHECK(p.tasks[4].es == p.tasks[5].es && p.tasks[4].ef == p.tasks[6].ef);
}

TEST_CASE("arquivo: ida e volta estável") {
    Project p; ParseError e;
    REQUIRE(readGantt(kExemplo, p, e));
    p.tasks[1].notes = L"linha 1\nlinha 2 | com barra \\ e fim";
    std::string a = writeGantt(p, false);
    Project q;
    REQUIRE(readGantt(a, q, e));
    std::string b = writeGantt(q, false);
    CHECK(a == b);
    CHECK(q.tasks[1].notes == p.tasks[1].notes);
    CHECK(q.tasks[2].name == p.tasks[2].name);
    CHECK(q.tasks.size() == p.tasks.size());
    for (size_t i = 0; i < q.tasks.size(); ++i) {
        CHECK(q.tasks[i].level == p.tasks[i].level);
        CHECK(q.tasks[i].preds == p.tasks[i].preds);
    }
    CHECK(q.extraSections.size() == 1 && q.extraSections[0].lines.size() == 1);
    std::string crlf = writeGantt(p, true);
    Project r; CHECK(readGantt(crlf, r, e) && writeGantt(r, false) == a);
    // Com BOM também lê.
    Project s; CHECK(readGantt("\xEF\xBB\xBF" + a, s, e) && s.tasks.size() == 7);
}

TEST_CASE("cores: texto, arquivo e várias tarefas") {
    Rgb c = 0;
    CHECK(parseColor(L"#1E90fF", c) && c == 0x1E90FF && colorText(c) == L"#1e90ff");
    for (const wchar_t* bad : { L"", L"1e90ff", L"#1e90f", L"#1e90fg", L"#1e90ff0" }) CHECK(!parseColor(bad, c));
    CHECK(doneShade(0xC86432) == 0x783C1E);
    CHECK(doneShade(0x000000) > 0);                  // no preto, a parte concluída precisa aparecer

    Project p; ParseError e;
    REQUIRE(readGantt(kExemplo, p, e));
    CHECK(setColor(p, 1, 2, 0x1E90FF) && !setColor(p, 1, 2, 0x1E90FF));
    p.tasks[2].extra = { L"campo futuro" };
    std::string a = writeGantt(p, false);
    Project q;
    REQUIRE(readGantt(a, q, e));
    CHECK(q.tasks[1].color == 0x1E90FFu && q.tasks[2].color == 0x1E90FFu && !q.tasks[0].color && !q.tasks[3].color);
    CHECK(q.tasks[2].extra == p.tasks[2].extra);
    CHECK(writeGantt(q, false) == a);
    CHECK(setColor(q, 0, 99, std::nullopt) && !q.tasks[1].color);
    CHECK(!readGantt("[tarefas]\n1|A|1||||||||azul\n", p, e) && e.line == 2 && e.column == 14);
}

TEST_CASE("arquivo: erros com linha e coluna") {
    Project p; ParseError e;
    CHECK(!readGantt("[tarefas]\n1 | A | x\n", p, e) && e.line == 2 && e.column == 9);
    CHECK(!readGantt("[tarefas]\n1 | A | 1\n1 | B | 1\n", p, e) && e.line == 3);
    CHECK(!readGantt("[tarefas]\n1 | A | 1 | 9\n", p, e) && e.line == 2 && e.message.find(L"9") != std::wstring::npos);
    CHECK(!readGantt("[projeto]\ninicio = 2027-02-30\n", p, e) && e.line == 2);
    CHECK(!readGantt("solto\n", p, e) && e.line == 1);
    CHECK(!e.text().empty());
    CHECK(readGantt("[tarefas]\n1|A|3\n2|  B|2|1\n", p, e) && p.tasks[1].level == 1);
}

// ---------------- edição ----------------
TEST_CASE("edição: inserir, recuar, mover, excluir") {
    Project p = proj({ mk(1, 5), mk(2, 3), mk(3, 2) });
    CHECK(indent(p, 1, 2));                     // 2 e 3 viram filhas de 1
    CHECK(p.tasks[0].summary && p.tasks[1].level == 1 && p.tasks[2].level == 1);
    CHECK(!canIndent(p, 0));
    CHECK(moveDown(p, 1) == 2 && p.tasks[1].uid == 3);
    CHECK(moveUp(p, 2) == 1 && p.tasks[1].uid == 2);
    CHECK(moveUp(p, 1) == -1);                  // não sai do resumo
    CHECK(outdent(p, 2, 2) && p.tasks[2].level == 0);
    int at = insertTask(p, 1, L"Nova");
    CHECK(at == 1 && p.tasks[1].level == 1 && p.tasks[1].uid == 4);
    std::wstring err;
    CHECK(setPredsFromText(p, 3, L"2", err));   // 3 depende da linha 2 (uid 4)
    CHECK(p.tasks[3].preds[0].pred == 4);
    CHECK(predsText(p, 3) == L"2");
    deleteTasks(p, 1, 1);
    CHECK(p.tasks.size() == 3 && p.tasks[2].preds.empty());
    deleteTasks(p, 0, 0);                       // resumo leva as filhas
    CHECK(p.tasks.size() == 1 && p.tasks[0].uid == 3);
}

TEST_CASE("edição: células com validação") {
    Project p = proj({ mk(1, 5), mk(2, 3), mk(3, 2) });
    schedule(p);
    std::wstring err;
    CHECK(setCell(p, 1, Col::Duration, L"7 dias", err) && p.tasks[1].duration == 7);
    CHECK(!setCell(p, 1, Col::Duration, L"-2", err));
    CHECK(setCell(p, 1, Col::Preds, L"1TT+1d", err));
    CHECK(!setCell(p, 0, Col::Preds, L"2", err) && err.find(L"ciclo") != std::wstring::npos);
    CHECK(!setCell(p, 0, Col::Preds, L"1", err));
    CHECK(!setCell(p, 0, Col::Preds, L"9", err));
    CHECK(setCell(p, 2, Col::Start, L"20/01/2027", err) && p.tasks[2].snet == daysFromCivil(2027, 1, 20));
    schedule(p);
    CHECK(cellText(p, 2, Col::Start) == L"20/01/2027");
    CHECK(setCell(p, 2, Col::Finish, L"24/01/2027", err) && p.tasks[2].duration == 5);
    CHECK(!setCell(p, 2, Col::Finish, L"10/01/2027", err));
    CHECK(setCell(p, 2, Col::Pct, L"50%", err) && p.tasks[2].pct == 50);
    CHECK(!setCell(p, 2, Col::Pct, L"150", err));
    CHECK(!setCell(p, 2, Col::Float, L"1", err));
    indent(p, 1, 1);
    schedule(p);
    CHECK(!setCell(p, 0, Col::Duration, L"3", err));   // resumo
    CHECK(setCell(p, 2, Col::Preds, L"1", err));       // vínculo com resumo
    CHECK(!setCell(p, 1, Col::Preds, L"1", err));      // com o próprio resumo, não
    setCell(p, 2, Col::Preds, L"", err);
    setBaseline(p);
    CHECK(p.tasks[2].blStart == p.tasks[2].es);
    CHECK(cellText(p, 2, Col::Variance) == L"0d");
    setCell(p, 2, Col::Duration, L"8", err);
    schedule(p);
    CHECK(cellText(p, 2, Col::Variance) == L"+3d");
}

TEST_CASE("histórico: desfazer, refazer, alterado") {
    Project p = proj({ mk(1, 5) });
    History h;
    CHECK(!h.isDirty());
    h.push(p); p.tasks[0].duration = 9;
    CHECK(h.isDirty());
    h.markSaved();
    CHECK(!h.isDirty());
    h.push(p); p.tasks[0].duration = 11;
    CHECK(h.undo(p) && p.tasks[0].duration == 9 && !h.isDirty());
    CHECK(h.undo(p) && p.tasks[0].duration == 5 && h.isDirty());
    CHECK(!h.undo(p));
    CHECK(h.redo(p) && p.tasks[0].duration == 9 && !h.isDirty());
    CHECK(h.redo(p) && p.tasks[0].duration == 11);
    CHECK(!h.redo(p));
    History small(3);
    for (int i = 0; i < 10; ++i) { small.push(p); p.tasks[0].duration = i; }
    int n = 0; while (small.undo(p)) ++n;
    CHECK(n == 3);
}
