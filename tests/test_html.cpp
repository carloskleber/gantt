#include "check.hpp"
#include "../src/core/edit.hpp"
#include "../src/core/html.hpp"
#include "../src/core/resources.hpp"
#include "../src/core/schedule.hpp"
#include "../src/core/version.hpp"

using namespace gantt;

namespace {
HtmlOptions options() {
    HtmlOptions o;
    o.cols = { Col::Row, Col::Name, Col::Start };
    o.colWidths = { 36, 240, 84 };
    o.zoomLevels = { 0.25, 0.5, 8 };
    o.zoom = 2;
    return o;
}
Project sample() {
    Project p;
    p.name = L"Obra <A> & \"B\"";
    p.start = daysFromCivil(2027, 1, 4);
    insertTask(p, 0, L"</script><b>x");
    insertTask(p, 1, L"Montagem \u00E7\\");
    insertTask(p, 2, L"Entrega");
    p.tasks[0].duration = 5;
    p.tasks[1].duration = 3;
    p.tasks[2].duration = 0;
    p.tasks[0].notes = L"nota interna";
    std::wstring err;
    setPredsFromText(p, 1, L"1", err);
    setPredsFromText(p, 2, L"2", err);
    setResourcesFromText(p, 1, L"Ana", err);
    schedule(p);
    return p;
}
bool has(const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; }
size_t count(const std::string& s, const std::string& what) {
    size_t n = 0;
    for (size_t i = s.find(what); i != std::string::npos; i = s.find(what, i + 1)) ++n;
    return n;
}
} // namespace

TEST_CASE("HTML: textos do projeto são escapados na grade e no script") {
    std::string s = writeHtml(sample(), options());
    CHECK(has(s, "<title>Obra &lt;A&gt; &amp; &quot;B&quot;</title>"));
    CHECK(has(s, "&lt;/script&gt;&lt;b&gt;x</td>"));
    CHECK(has(s, "\"\\u003c/script>\\u003cb>x\\u000a04/01/2027 a 08/01/2027 (0%)\""));
    CHECK(has(s, "Montagem \xC3\xA7\\\\"));
    CHECK(count(s, "</script>") == 1);
}

TEST_CASE("HTML: arquivo sem referências externas") {
    std::string s = writeHtml(sample(), options());
    // A única exceção é o link do rodapé, que só abre se clicado.
    size_t a = s.find("<footer>"), b = s.find("</footer>");
    REQUIRE(a != std::string::npos && b != std::string::npos);
    std::string foot = s.substr(a, b - a);
    CHECK(has(foot, GANTT_CREDIT "<a") && has(foot, ">https://github.com/carloskleber/gantt</a>"));
    s.erase(a, b - a);
    for (const char* bad : { "http:", "https:", "src=", "href=", "@import", "url(" }) CHECK(!has(s, bad));
}

TEST_CASE("HTML: colunas, vínculos, zoom e intervalo") {
    Project p = sample();
    std::string s = writeHtml(p, options());
    CHECK(count(s, "<th>") == 3 && count(s, "<tr>") == 4);
    CHECK(has(s, "const L=[[0,1,1,1],[1,2,1,1],];"));
    CHECK(has(s, "const Z=[0.25,0.50,8,];"));
    CHECK(has(s, "lo:" + std::to_string(p.start - 2) + ","));
}

TEST_CASE("HTML: o que está desligado na tela e as notas não vão para o arquivo") {
    Project p = sample();
    setBaseline(p);
    HtmlOptions o = options();
    std::string on = writeHtml(p, o);
    o.baseline = o.links = o.resources = o.critical = false;
    std::string off = writeHtml(p, o);
    CHECK(has(on, "Ana") && !has(off, "Ana"));
    CHECK(has(on, "Linha de base") && !has(off, "Linha de base"));
    CHECK(has(off, "const L=[];") && has(off, ",null,null,"));
    CHECK(!has(on, "nota interna"));
}

TEST_CASE("HTML: cor escolhida vai só na tarefa que a tem") {
    Project p = sample();
    p.tasks[1].color = 0x00AA64;
    std::string s = writeHtml(p, options());
    CHECK(count(s, "\"#00aa64\",\"#00663c\"],") == 1);
}

TEST_CASE("HTML: projeto vazio") {
    Project p;
    p.start = daysFromCivil(2027, 1, 4);
    schedule(p);
    std::string s = writeHtml(p, options());
    CHECK(has(s, "<title>Cronograma</title>") && has(s, "const D=[\n];"));
}
