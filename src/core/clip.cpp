#include "clip.hpp"
#include "edit.hpp"
#include "predtext.hpp"
#include "schedule.hpp"
#include "text.hpp"
#include <algorithm>
#include <unordered_map>

namespace gantt {

namespace {

const size_t kMaxRows = 10000;

bool isDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

std::wstring oneLine(const std::wstring& s) {
    std::wstring r;
    for (wchar_t c : s) {
        if (c < 32) c = L' ';
        if (c == L' ' && !r.empty() && r.back() == L' ') continue;
        r.push_back(c);
    }
    return trim(r);
}

// Lê uma célula entre aspas a partir de s[i] (s[i] == '"'). Só vale se as aspas fecharem logo antes de um
// separador e protegerem uma quebra ou tabulação; senão as aspas fazem parte do texto.
bool quotedCell(const std::wstring& s, size_t& i, std::wstring& out) {
    std::wstring v;
    bool special = false;
    for (size_t k = i + 1; k < s.size(); ++k) {
        if (s[k] == L'"') {
            if (k + 1 < s.size() && s[k + 1] == L'"') { v.push_back(L'"'); ++k; continue; }
            bool end = k + 1 == s.size() || s[k + 1] == L'\t' || s[k + 1] == L'\r' || s[k + 1] == L'\n';
            if (!end || !special) return false;
            out = v;
            i = k + 1;
            return true;
        }
        if (s[k] == L'\t' || s[k] == L'\n' || s[k] == L'\r') special = true;
        v.push_back(s[k]);
    }
    return false;
}

bool blank(const ClipRow& r) {
    return std::all_of(r.begin(), r.end(), [](const std::wstring& c) { return c.empty(); });
}

// Minúsculas, sem acentos, sem pontuação e sem o que estiver entre parênteses: "Duração (dias)" -> "duracao".
std::wstring fold(const std::wstring& s) {
    //                          à á â ã ä å æ ç è é ê ë ì í î ï ð ñ ò ó ô õ ö ÷ ø ù ú û ü ý
    static const wchar_t base[] = L"aaaaaaaceeeeiiiidnooooo ouuuuy";
    std::wstring r;
    for (wchar_t c : lower(s)) {
        if (c == L'(') break;
        if (c >= 0xE0 && c <= 0xFD) c = base[c - 0xE0];
        if ((c >= L'a' && c <= L'z') || isDigit(c) || c == L'%') r.push_back(c);
    }
    return r;
}

bool colFromTitle(const std::wstring& title, Col& out) {
    struct A { Col col; const wchar_t* names; };      // nomes entre espaços
    static const A kAliases[] = {
        { Col::Row,       L" n no num numero id item " },
        { Col::Uid,       L" uid " },
        { Col::Name,      L" nomedatarefa nome tarefa tarefas atividade atividades nomedaatividade descricao descricaodatarefa descricaodaatividade taskname task name " },
        { Col::Duration,  L" duracao dur dias prazo duration " },
        { Col::Start,     L" inicio datadeinicio datainicio datainicial start " },
        { Col::Finish,    L" termino fim datadetermino datatermino datadefim datafim datafinal finish end " },
        { Col::Preds,     L" predecessoras predecessora predecessores pred dependencias dependencia predecessors " },
        { Col::Resources, L" nomesdosrecursos nomedorecurso recursos recurso responsavel responsaveis resourcenames " },
        { Col::Pct,       L" % %concl %concluido %concluida concluido concluida porcentagemconcluida percentualconcluido progresso avanco %complete " },
        { Col::Float,     L" folgatotal folga " },
        { Col::BlStart,   L" iniciolb iniciodalinhadebase baselinestart " },
        { Col::BlFinish,  L" terminolb terminodalinhadebase baselinefinish " },
        { Col::Variance,  L" variacao " },
    };
    std::wstring k = fold(title);
    if (k.empty()) return false;
    k = L" " + k + L" ";
    for (const auto& a : kAliases)
        if (std::wstring(a.names).find(k) != std::wstring::npos) { out = a.col; return true; }
    return false;
}

bool calculated(Col c) { return c == Col::Row || c == Col::Uid || c == Col::Float || c == Col::Variance; }

// Tira os decimais nulos que a formatação do Excel acrescenta: "5,00" -> "5".
std::wstring dropZeroDecimals(const std::wstring& s) {
    size_t c = s.find_last_of(L",.");
    if (c == std::wstring::npos || c == 0 || s.size() - c < 2 || s.size() - c > 3) return s;
    return s.find_first_not_of(L'0', c + 1) == std::wstring::npos ? s.substr(0, c) : s;
}

bool sheetDuration(const std::wstring& text, int& d) {
    std::wstring s = text;
    if (!s.empty() && s.back() == L'?') s = trim(s.substr(0, s.size() - 1));   // duração estimada do MS Project
    size_t n = 0;
    while (n < s.size() && (isDigit(s[n]) || s[n] == L',' || s[n] == L'.')) ++n;
    return parseDuration(dropZeroDecimals(s.substr(0, n)) + s.substr(n), d);
}

// Decimal com vírgula ou ponto, sem sinal, em centésimos de unidade arredondados. false se não for número.
bool parseHundredths(const std::wstring& s, int& v, bool& decimals) {
    size_t i = 0;
    long long whole = 0, frac = 0, unit = 1;
    decimals = false;
    while (i < s.size() && isDigit(s[i])) { whole = whole * 10 + (s[i++] - L'0'); if (whole > 100000) return false; }
    if (i == 0) return false;
    if (i < s.size() && (s[i] == L',' || s[i] == L'.')) {
        decimals = true;
        for (++i; i < s.size() && isDigit(s[i]); ++i)
            if (unit < 1000000) { frac = frac * 10 + (s[i] - L'0'); unit *= 10; }
        if (unit == 1) return false;
    }
    if (i != s.size()) return false;
    v = static_cast<int>(whole * 100 + (frac * 100 + unit / 2) / unit);
    return true;
}

struct RowDates {
    std::optional<Day> start, finish;
    int duration = -1;                 // -1 = não veio na planilha
};

const wchar_t* const kBadDate = L"data inv\u00E1lida";

} // namespace

bool parseSheetDate(const std::wstring& text, Day& out, int refYear) {
    std::wstring s = lower(trim(text));
    // Dia da semana na frente: "seg 04/01/27", "segunda-feira, 4/1/2027".
    size_t i = 0;
    while (i < s.size() && !isDigit(s[i])) ++i;
    if (i > 0 && s[i - 1] != L' ') return false;
    s = s.substr(i);
    // Hora no fim: "04/01/2027 08:00".
    size_t sp = s.find(L' ');
    if (sp != std::wstring::npos && s.find(L':', sp) != std::wstring::npos) s = s.substr(0, sp);
    if (parseBr(s, out, refYear) || parseIso(s, out)) return true;
    // Número de série do Excel (célula sem formato de data): 1955 a 2119.
    int serial;
    if (s.size() == 5 && parseInt(s, serial) && serial >= 20000 && serial < 80000) { out = serial - 25569; return true; }
    // Mês por extenso: "4-jan-27", "4/jan", "4 de janeiro de 2027".
    std::vector<std::wstring> parts(1);
    for (wchar_t c : s) {
        if (c == L' ' || c == L'-' || c == L'/' || c == L'.') { if (!parts.back().empty()) parts.emplace_back(); }
        else parts.back().push_back(c);
    }
    std::erase_if(parts, [](const std::wstring& x) { return x.empty() || x == L"de"; });
    if (parts.size() < 2 || parts.size() > 3 || parts[1].size() < 3) return false;
    static const wchar_t* const kMonths[] = { L"jan", L"fev", L"mar", L"abr", L"mai", L"jun", L"jul", L"ago", L"set", L"out", L"nov", L"dez" };
    static const wchar_t* const kEnglish[] = { L"jan", L"feb", L"mar", L"apr", L"may", L"jun", L"jul", L"aug", L"sep", L"oct", L"nov", L"dec" };
    int m = 0;
    for (int k = 0; k < 12; ++k)
        if (parts[1].compare(0, 3, kMonths[k]) == 0 || parts[1].compare(0, 3, kEnglish[k]) == 0) m = k + 1;
    if (!m) return false;
    std::wstring br = parts[0] + L"/" + toWString(m);
    if (parts.size() == 3) br += L"/" + parts[2];
    return parseBr(br, out, refYear);
}

std::vector<ClipRow> parseClip(const std::wstring& s) {
    std::vector<ClipRow> rows(1, ClipRow(1));
    size_t i = 0;
    bool cellStart = true;
    while (i < s.size() && s[i]) {
        wchar_t c = s[i];
        if (cellStart && c == L'"' && quotedCell(s, i, rows.back().back())) { cellStart = false; continue; }
        cellStart = false;
        ++i;
        if (c == L'\t') { rows.back().emplace_back(); cellStart = true; }
        else if (c == L'\n' || c == L'\r') {
            if (c == L'\r' && i < s.size() && s[i] == L'\n') ++i;
            rows.push_back(ClipRow(1));
            cellStart = true;
        } else rows.back().back().push_back(c);
    }
    for (auto& r : rows) for (auto& c : r) c = oneLine(c);
    while (!rows.empty() && blank(rows.back())) rows.pop_back();
    return rows;
}

std::wstring copyRows(const Project& p, int first, int last, const std::vector<Col>& cols) {
    std::wstring s;
    for (size_t k = 0; k < cols.size(); ++k) { if (k) s += L'\t'; s += colTitle(cols[k]); }
    s += L"\r\n";
    first = std::max(first, 0);
    last = std::min(last, static_cast<int>(p.tasks.size()) - 1);
    for (int r = first; r <= last; ++r) {
        for (size_t k = 0; k < cols.size(); ++k) {
            if (k) s += L'\t';
            std::wstring v = cellText(p, r, cols[k]);
            bool days = cols[k] == Col::Duration || cols[k] == Col::Float || cols[k] == Col::Variance;
            if (days && !v.empty()) v.pop_back();     // sem o "d"
            s += oneLine(v);
        }
        s += L"\r\n";
    }
    return s;
}

std::wstring PasteReport::summary() const {
    auto n = [](int v, const wchar_t* one, const wchar_t* many) { return toWString(v) + (v == 1 ? one : many); };
    std::wstring s = L"Colado: ";
    if (added) s += n(added, L" tarefa nova", L" tarefas novas");
    if (added && updated) s += L", ";
    if (updated) s += n(updated, L" alterada", L" alteradas");
    if (!errors.empty()) s += L"; " + n(static_cast<int>(errors.size()), L" c\u00E9lula ignorada", L" c\u00E9lulas ignoradas");
    return s;
}

std::wstring PasteReport::text() const {
    std::wstring s = summary() + L".";
    if (durationsFromDates)
        s += L"\n\nDura\u00E7\u00E3o recalculada pelas datas, em dias corridos: " + toWString(durationsFromDates) + L" tarefa(s).";
    if (startsMoved)
        s += L"\n\nIn\u00EDcio diferente do da planilha, por causa das predecessoras ou do in\u00EDcio do projeto: " + toWString(startsMoved) + L" tarefa(s).";
    if (ignoredCols)
        s += L"\n\nColunas sem correspondente na grade, ignoradas: " + toWString(ignoredCols) + L".";
    if (!errors.empty()) {
        s += L"\n\nC\u00E9lulas ignoradas:";
        for (size_t i = 0; i < errors.size() && i < 10; ++i) s += L"\n- " + errors[i];
        if (errors.size() > 10) s += L"\n- e mais " + toWString(static_cast<long long>(errors.size()) - 10);
    }
    return s;
}

bool pasteClip(Project& p, int row, const std::vector<Col>& cols, int col, const std::wstring& text,
               PasteReport& rep, std::wstring& err) {
    rep = PasteReport();
    std::vector<ClipRow> data = parseClip(text);
    if (data.empty() || col < 0 || col >= static_cast<int>(cols.size())) { err = L"N\u00E3o h\u00E1 texto para colar"; return false; }
    if (data.size() > kMaxRows) { err = L"Sele\u00E7\u00E3o grande demais: o limite \u00E9 de " + toWString(kMaxRows) + L" linhas"; return false; }
    size_t width = 0;
    for (auto& r : data) width = std::max(width, r.size());
    for (auto& r : data) r.resize(width);

    // Na coluna Nº (ou UID), texto que não é número começa na primeira coluna editável.
    size_t start = static_cast<size_t>(col);
    if (calculated(cols[start])) {
        int dummy;
        bool numbers = width > 1 && std::all_of(data.begin(), data.end(), [&](const ClipRow& r) { return r[0].empty() || parseInt(r[0], dummy); });
        if (!numbers) while (start + 1 < cols.size() && calculated(cols[start])) ++start;
    }

    // Cabeçalho: duas ou mais colunas reconhecidas, ou a primeira igual à coluna de destino. Assim uma
    // tarefa chamada "Início" colada em Nome continua sendo uma tarefa.
    const Col none = Col::Count;
    std::vector<Col> map(width, none);
    int known = 0;
    for (size_t k = 0; k < width; ++k) {
        Col c;
        if (colFromTitle(data[0][k], c) && std::find(map.begin(), map.end(), c) == map.end()) { map[k] = c; ++known; }
    }
    if (known >= 2 || (known == 1 && map[0] == cols[start])) data.erase(data.begin());
    else for (size_t k = 0; k < width; ++k) map[k] = start + k < cols.size() ? cols[start + k] : none;

    for (size_t k = 0; k < width; ++k)
        if (map[k] == none && std::any_of(data.begin(), data.end(), [&](const ClipRow& r) { return !r[k].empty(); })) ++rep.ignoredCols;
    if (std::none_of(map.begin(), map.end(), [](Col c) { return c != Col::Count && !calculated(c); }) ||
        std::all_of(data.begin(), data.end(), blank)) {
        err = L"Nada para colar nas colunas edit\u00E1veis";
        return false;
    }

    schedule(p);
    const int oldRows = static_cast<int>(p.tasks.size());
    const int refYear = civilFromDays(p.start).y;
    row = std::clamp(row, 0, oldRows);
    auto columnOf = [&](Col c) { auto it = std::find(map.begin(), map.end(), c); return it == map.end() ? -1 : static_cast<int>(it - map.begin()); };
    const int kName = columnOf(Col::Name), kNum = columnOf(Col::Row), kPreds = columnOf(Col::Preds), kPct = columnOf(Col::Pct);

    // % sem o sinal, com valores entre 0 e 1: a coluna traz a fração (0,5 = 50%).
    bool fraction = false;
    if (kPct >= 0) {
        bool all = true, dec = false;
        for (const auto& r : data) {
            const std::wstring& s = r[static_cast<size_t>(kPct)];
            int v; bool d;
            if (s.empty()) continue;
            if (!parseHundredths(s, v, d) || v > 100) { all = false; break; }
            dec = dec || d;
        }
        fraction = all && dec;
    }

    // 1ª passada: cria as tarefas e associa cada linha da planilha a uma tarefa. Linha em branco sobre
    // tarefa existente não a altera; depois do fim, é descartada.
    std::vector<int> target(data.size(), -1);
    std::unordered_map<int, int> byNumber;             // Nº da planilha -> linha da grade
    int at = row;
    for (size_t i = 0; i < data.size(); ++i) {
        if (blank(data[i])) { ++rep.blankRows; if (at < oldRows) ++at; continue; }
        if (at >= static_cast<int>(p.tasks.size())) {
            const bool named = kName >= 0 && !data[i][static_cast<size_t>(kName)].empty();
            insertTask(p, at, named ? data[i][static_cast<size_t>(kName)] : L"Nova tarefa");
            p.tasks[static_cast<size_t>(at)].es = p.start;
            ++rep.added;
        } else ++rep.updated;
        target[i] = at;
        int num;
        if (kNum >= 0 && parseInt(data[i][static_cast<size_t>(kNum)], num)) byNumber.emplace(num, at);
        ++at;
    }
    rep.first = row;
    rep.last = at - 1;

    auto fail = [&](size_t i, Col c, const std::wstring& why) {
        rep.errors.push_back(L"linha " + toWString(target[i] + 1) + L", " + colTitle(c) + L" \"" +
                             data[i][static_cast<size_t>(columnOf(c))] + L"\": " + why);
    };

    // 2ª passada: valores que não dependem do cálculo; as datas ficam para depois.
    std::vector<RowDates> dates(data.size());
    for (size_t i = 0; i < data.size(); ++i) {
        if (target[i] < 0) continue;
        const int r = target[i];
        Task& t = p.tasks[static_cast<size_t>(r)];
        for (size_t k = 0; k < width; ++k) {
            const Col c = map[k];
            const std::wstring& s = data[i][k];
            if (c == none || c == Col::Preds || isReadOnly(p, r, c)) continue;
            std::wstring why;
            Day d;
            switch (c) {
            case Col::Name:
                if (r < oldRows) t.name = s;
                break;
            case Col::Duration:
                if (s.empty()) break;
                if (sheetDuration(s, dates[i].duration)) t.duration = dates[i].duration;
                else { dates[i].duration = -1; fail(i, c, L"use dias inteiros"); }
                break;
            case Col::Start:
                if (s.empty()) t.snet.reset();
                else if (parseSheetDate(s, d, refYear)) dates[i].start = d;
                else fail(i, c, kBadDate);
                break;
            case Col::Finish:
                if (s.empty()) break;
                if (parseSheetDate(s, d, refYear)) dates[i].finish = d;
                else fail(i, c, kBadDate);
                break;
            case Col::BlStart:
            case Col::BlFinish: {
                std::optional<Day>& bl = c == Col::BlStart ? t.blStart : t.blFinish;
                if (s.empty()) bl.reset();
                else if (parseSheetDate(s, d, refYear)) bl = d;
                else fail(i, c, kBadDate);
                break;
            }
            case Col::Pct: {
                int v; bool dec;
                std::wstring num = !s.empty() && s.back() == L'%' ? trim(s.substr(0, s.size() - 1)) : s;
                if (num.empty()) t.pct = 0;
                else if (parseHundredths(num, v, dec) && (fraction ? v : (v + 50) / 100) <= 100)
                    t.pct = static_cast<uint8_t>(fraction ? v : (v + 50) / 100);
                else fail(i, c, L"use de 0 a 100");
                break;
            }
            default:
                if (!setCell(p, r, c, s, why)) fail(i, c, why);
                break;
            }
        }
    }

    // Predecessoras: com a coluna Nº na planilha, os números são os dela; senão, os da grade.
    if (kPreds >= 0) {
        std::vector<std::vector<Link>> links(data.size()), before(data.size());
        std::vector<bool> valid(data.size(), false);
        for (size_t i = 0; i < data.size(); ++i) {
            if (target[i] < 0) continue;
            std::vector<PredRef> refs;
            std::wstring why;
            before[i] = p.tasks[static_cast<size_t>(target[i])].preds;
            bool ok = parsePreds(data[i][static_cast<size_t>(kPreds)], refs, why);
            if (ok) {
                for (auto& r : refs) { auto it = byNumber.find(r.ref); if (it != byNumber.end()) r.ref = it->second + 1; }
                ok = linksFromRefs(p, target[i], refs, links[i], why);
            }
            if (ok) valid[i] = true;
            else fail(i, Col::Preds, why);
        }
        for (size_t i = 0; i < data.size(); ++i) if (valid[i]) p.tasks[static_cast<size_t>(target[i])].preds = links[i];
        if (!schedule(p).ok) {
            // Há ciclo: aplica um a um para achar os vínculos culpados.
            for (size_t i = 0; i < data.size(); ++i) if (valid[i]) p.tasks[static_cast<size_t>(target[i])].preds.clear();
            for (size_t i = 0; i < data.size(); ++i) {
                if (!valid[i]) continue;
                if (!wouldCreateCycle(p, target[i], links[i])) { p.tasks[static_cast<size_t>(target[i])].preds = links[i]; continue; }
                fail(i, Col::Preds, L"cria um ciclo de depend\u00EAncias");
                if (!wouldCreateCycle(p, target[i], before[i])) p.tasks[static_cast<size_t>(target[i])].preds = before[i];
            }
        }
    }

    // Datas. Início e término definem a duração em dias corridos (a da planilha pode estar em dias úteis).
    bool finishOnly = false;
    for (size_t i = 0; i < data.size(); ++i) {
        RowDates& rd = dates[i];
        if (target[i] < 0) continue;
        Task& t = p.tasks[static_cast<size_t>(target[i])];
        if (rd.finish) {
            if (!rd.start && rd.duration >= 0) rd.start = *rd.finish - std::max(rd.duration, 1) + 1;
            if (!rd.start) finishOnly = true;
            else if (*rd.finish < *rd.start) fail(i, Col::Finish, L"antes do in\u00EDcio");
            else {
                int d = *rd.finish - *rd.start + 1;
                if (d == 1 && t.duration == 0) d = 0;          // marco
                if (rd.duration >= 0 && rd.duration != d) ++rep.durationsFromDates;
                t.duration = d;
            }
        }
        if (rd.start) {
            t.snet = rd.start;
            // Cronograma novo com datas anteriores ao início do projeto: o projeto começa antes.
            if (oldRows == 0) p.start = std::min(p.start, *rd.start);
        }
    }
    schedule(p);

    // "Não iniciar antes de" só fica onde é necessário: se as predecessoras (ou o início do projeto) já levam à
    // data colada, a tarefa continua livre para acompanhá-las. As datas calculadas não mudam.
    for (size_t i = 0; i < data.size(); ++i) {
        if (target[i] < 0 || !dates[i].start) continue;
        Task& t = p.tasks[static_cast<size_t>(target[i])];
        Day bound = p.start;
        for (const Link& l : t.preds) {
            const int k = p.indexOfUid(l.pred);
            if (k < 0) continue;
            const Task& q = p.tasks[static_cast<size_t>(k)];
            const bool fromFinish = l.type == LinkType::FS || l.type == LinkType::FF;
            const bool toFinish = l.type == LinkType::FF || l.type == LinkType::SF;
            bound = std::max(bound, (fromFinish ? q.ef : q.es) + l.lag - (toFinish ? t.duration : 0));
        }
        // Marco na mesma data do vínculo seria exibido no dia anterior: mantém a restrição.
        if (bound > *dates[i].start || (bound == *dates[i].start && (t.duration != 0 || t.preds.empty()))) t.snet.reset();
    }
    schedule(p);

    // Só término: a duração depende do início calculado, que depende das outras tarefas.
    if (finishOnly) {
        bool changed = true;
        for (size_t pass = 0; changed && pass <= data.size(); ++pass) {
            changed = false;
            for (size_t i = 0; i < data.size(); ++i) {
                if (target[i] < 0 || !dates[i].finish || dates[i].start) continue;
                Task& t = p.tasks[static_cast<size_t>(target[i])];
                int d = std::max(1, *dates[i].finish - t.es + 1);
                if (t.duration == 0 && t.displayFinish() == *dates[i].finish) d = 0;
                if (t.duration != d) { t.duration = d; changed = true; }
            }
            if (changed) schedule(p);
        }
        for (size_t i = 0; i < data.size(); ++i)
            if (target[i] >= 0 && dates[i].finish && !dates[i].start && p.tasks[static_cast<size_t>(target[i])].displayFinish() != *dates[i].finish)
                fail(i, Col::Finish, L"antes do in\u00EDcio calculado");
    }
    for (size_t i = 0; i < data.size(); ++i)
        if (target[i] >= 0 && dates[i].start && p.tasks[static_cast<size_t>(target[i])].displayStart() != *dates[i].start) ++rep.startsMoved;
    return true;
}

} // namespace gantt
