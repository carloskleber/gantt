#include "check.hpp"
#include "../src/core/clip.hpp"
#include "../src/core/edit.hpp"
#include "../src/core/resources.hpp"
#include "../src/core/schedule.hpp"
#include "../src/core/text.hpp"
#include <chrono>

using namespace gantt;

namespace {
const std::vector<Col> kGrid { Col::Row, Col::Name, Col::Duration, Col::Start, Col::Finish, Col::Preds, Col::Resources, Col::Pct };

Project empty() { Project p; p.start = daysFromCivil(2027, 1, 4); return p; }

struct Paste {
    PasteReport rep; std::wstring err; bool ok;
    Paste(Project& p, int row, int col, const std::wstring& s) { ok = pasteClip(p, row, kGrid, col, s, rep, err); }
};
Day day(int m, int d) { return daysFromCivil(2027, m, d); }
} // namespace

TEST_CASE("colar: texto do Excel em células") {
    auto r = parseClip(L"a\tb\r\nc\t\r\n\r\n");
    CHECK(r.size() == 2 && r[0].size() == 2 && r[1][0] == L"c" && r[1][1].empty());
    r = parseClip(L"\"linha 1\nlinha \"\"2\"\"\"\tx\r\n\"Fase A\" piloto\ty\r\n\"B\"\tz");
    REQUIRE(r.size() == 3);
    CHECK(r[0][0] == L"linha 1 linha \"2\"" && r[0][1] == L"x");
    CHECK(r[1][0] == L"\"Fase A\" piloto");            // aspas que são do texto
    CHECK(r[2][0] == L"\"B\"" && r[2][1] == L"z");
    CHECK(parseClip(L"").empty() && parseClip(L"\r\n\t\r\n").empty());
}

TEST_CASE("colar: datas como o Excel mostra") {
    Day d;
    for (const wchar_t* s : { L"04/01/2027", L"4/1/27", L"04/01", L"2027-01-04", L"seg 04/01/27", L"04/01/2027 08:00",
                              L"4-jan-27", L"04/jan", L"4 de janeiro de 2027", L"segunda-feira, 4 de janeiro de 2027", L"46391" })
        CHECK(parseSheetDate(s, d, 2027) && d == day(1, 4));
    CHECK(parseSheetDate(L"1-set-27", d, 2027) && d == day(9, 1));
    for (const wchar_t* s : { L"", L"abc", L"31/02/2027", L"5", L"4-xyz-27", L"seg", L"123456" }) CHECK(!parseSheetDate(s, d, 2027));
}

TEST_CASE("colar: coluna de nomes") {
    Project p = empty();
    Paste a(p, 0, 1, L"Projeto b\u00E1sico\r\nIn\u00EDcio\r\n\r\nMontagem\r\n");
    REQUIRE(a.ok && p.tasks.size() == 3);               // a linha em branco não vira tarefa
    CHECK(p.tasks[1].name == L"In\u00EDcio" && p.tasks[2].name == L"Montagem" && p.tasks[2].duration == 1);
    CHECK(a.rep.added == 3 && a.rep.first == 0 && a.rep.last == 2 && !a.rep.needsAttention());
    // Com o cursor na coluna Nº e com cabeçalho
    Paste b(p, 3, 0, L"Atividade\r\nTestes");
    CHECK(b.ok && p.tasks.size() == 4 && p.tasks[3].name == L"Testes");
    // Sobre tarefas existentes: troca o nome e mantém o resto; o excedente vira tarefa
    p.tasks[3].duration = 9;
    Paste c(p, 3, 1, L"Comissionamento\nEntrega");
    CHECK(c.ok && c.rep.updated == 1 && c.rep.added == 1 && p.tasks[3].name == L"Comissionamento" && p.tasks[3].duration == 9);
    Paste e(p, 0, 1, L"");
    CHECK(!e.ok && !e.err.empty() && p.tasks.size() == 5);
}

TEST_CASE("colar: colunas na ordem da grade") {
    Project p = empty();
    Paste a(p, 0, 1, L"A\t5 dias\t04/01/2027\t08/01/2027\t\tAna;Pedro[50%]\t50%\r\n"
                     L"B\t3\t\t\t1TI+2d\t\t\r\n"
                     L"C\t0\t\t\t2\r\n");
    REQUIRE(a.ok && p.tasks.size() == 3);
    CHECK(!a.rep.needsAttention());
    CHECK(p.tasks[0].duration == 5 && p.tasks[0].pct == 50 && resourcesText(p, p.tasks[0]) == L"Ana;Pedro[50%]");
    CHECK(cellText(p, 1, Col::Preds) == L"1TI+2d" && p.tasks[1].displayStart() == day(1, 11));
    CHECK(p.tasks[2].isMilestone());
}

TEST_CASE("colar: cabeçalho em outra ordem, com coluna desconhecida e numeração própria") {
    Project p = empty();
    insertTask(p, 0, L"Existente");
    Paste a(p, 1, 3, L"Item\tRespons\u00E1vel\tPredecessoras\tAtividade\tDura\u00E7\u00E3o (dias)\tCusto\n"
                     L"10\tAna\t\tX\t4,00\t99\n"
                     L"20\t\t10\tY\t2\t\n");
    REQUIRE(a.ok && p.tasks.size() == 3);
    CHECK(p.tasks[1].name == L"X" && p.tasks[1].duration == 4 && resourcesText(p, p.tasks[1]) == L"Ana");
    CHECK(cellText(p, 2, Col::Preds) == L"2");          // 10 da planilha = linha 2 da grade
    CHECK(a.rep.ignoredCols == 1 && a.rep.errors.empty());
}

TEST_CASE("colar: datas viram duração corrida e restrição só onde precisa") {
    Project p = empty();
    // Sexta a segunda: 5 dias úteis na planilha, 7 corridos; B começa por vínculo; C, por data; projeto começa antes.
    Paste a(p, 0, 1, L"Nome\tDura\u00E7\u00E3o\tIn\u00EDcio\tT\u00E9rmino\tPred\n"
                     L"A\t5\t01/12/2026\t07/12/2026\t\n"
                     L"B\t2\t08/12/2026\t09/12/2026\t1\n"
                     L"C\t1\t14/12/2026\t14/12/2026\t2\n"
                     L"D\t1\t10/12/2026\t10/12/2026\t3\n"
                     L"M\t0\t15/12/2026\t15/12/2026\t3\n");
    REQUIRE(a.ok && p.tasks.size() == 5);
    CHECK(p.start == daysFromCivil(2026, 12, 1));
    CHECK(p.tasks[0].duration == 7 && a.rep.durationsFromDates == 1);
    CHECK(!p.tasks[0].snet && !p.tasks[1].snet && p.tasks[2].snet == daysFromCivil(2026, 12, 14));
    CHECK(cellText(p, 1, Col::Start) == L"08/12/2026" && cellText(p, 2, Col::Start) == L"14/12/2026");
    CHECK(a.rep.startsMoved == 1 && p.tasks[3].es == daysFromCivil(2026, 12, 15));   // D antes da predecessora
    CHECK(p.tasks[4].isMilestone() && cellText(p, 4, Col::Start) == L"15/12/2026");
}

TEST_CASE("colar: só a coluna Término") {
    Project p = empty();
    Paste a(p, 0, 1, L"A\t2\nB\t2\nC\t2");
    std::wstring err;
    CHECK(setPredsFromText(p, 0, L"2", err) && setPredsFromText(p, 1, L"3", err));   // C -> B -> A
    Paste b(p, 0, 4, L"20/01/2027\n10/01/2027\n06/01/2027");
    REQUIRE(b.ok && b.rep.errors.empty());
    CHECK(p.tasks[2].duration == 3 && p.tasks[1].duration == 4 && p.tasks[0].duration == 10);
    CHECK(cellText(p, 0, Col::Finish) == L"20/01/2027");
    Paste c(p, 1, 4, L"01/01/2027");
    CHECK(c.ok && c.rep.errors.size() == 1);
}

TEST_CASE("colar: células inválidas são puladas e relatadas") {
    Project p = empty();
    Paste a(p, 0, 1, L"A\tcinco\t99/99/2027\t\t7\t\t150\nB\t2\t\t\t1\nC\t2\t\t\t4\nD\t2\t\t\t3");
    REQUIRE(a.ok && p.tasks.size() == 4);
    CHECK(a.rep.errors.size() == 5);                    // duração, data, predecessora 7, 150%, ciclo C-D
    CHECK(p.tasks[0].duration == 1 && p.tasks[1].preds.size() == 1);
    CHECK(p.tasks[2].preds.size() == 1 && p.tasks[3].preds.empty());
    CHECK(schedule(p).ok);
    CHECK(a.rep.text().find(L"linha 1") != std::wstring::npos);
}

TEST_CASE("colar: porcentagem") {
    Project p = empty();
    Paste a(p, 0, 1, L"Nome\t%\nA\t0,5\nB\t1\nC\t0");
    CHECK(a.ok && p.tasks[0].pct == 50 && p.tasks[1].pct == 100 && p.tasks[2].pct == 0);
    Paste b(p, 0, 7, L"1\n33,3%\n100");
    CHECK(b.ok && p.tasks[0].pct == 1 && p.tasks[1].pct == 33 && p.tasks[2].pct == 100);
}

TEST_CASE("copiar e colar de volta") {
    Project p = empty();
    Paste a(p, 0, 1, L"Fase\nA\t5\nB\t3\t\t\t2\nMarco\t0\t\t\t3");
    REQUIRE(a.ok);
    indent(p, 1, 3);
    schedule(p);
    std::wstring s = copyRows(p, 1, 3, kGrid);
    CHECK(s.find(L"N\u00BA\tNome da tarefa\tDura\u00E7\u00E3o") == 0 && s.find(L"2\tA\t5\t04/01/2027\t08/01/2027") != std::wstring::npos);
    // No fim: cópia ligada entre si, com as mesmas datas e sem restrições
    Paste b(p, 4, 1, s);
    REQUIRE(b.ok && p.tasks.size() == 7 && !b.rep.needsAttention());
    CHECK(cellText(p, 5, Col::Preds) == L"5" && cellText(p, 6, Col::Preds) == L"6" && !p.tasks[5].snet && !p.tasks[6].snet);
    CHECK(cellText(p, 6, Col::Start) == cellText(p, 3, Col::Start));
    // Sobre as mesmas linhas, com o resumo junto: nada muda
    std::wstring all = copyRows(p, 0, 6, kGrid);
    Paste c(p, 0, 1, all);
    CHECK(c.ok && c.rep.updated == 7 && !c.rep.needsAttention() && copyRows(p, 0, 6, kGrid) == all);
}

TEST_CASE("colar: 2.000 linhas em tempo razoável") {
    std::wstring s = L"Nome\tT\u00E9rmino\tPredecessoras\n";
    for (int i = 1; i <= 2000; ++i)
        s += L"T" + toWString(i) + L"\t" + formatBr(day(1, 4) + i) + L"\t" + (i > 1 ? toWString(i - 1) : L"") + L"\n";
    Project p = empty();
    auto t0 = std::chrono::steady_clock::now();
    Paste a(p, 0, 1, s);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  2000 linhas coladas em %lld ms\n", static_cast<long long>(ms));
    CHECK(a.ok && p.tasks.size() == 2000 && a.rep.errors.empty() && ms < 5000);
}
