#include "gantt_file.hpp"
#include "predtext.hpp"
#include "resources.hpp"
#include "text.hpp"
#include <algorithm>

namespace gantt {

std::wstring ParseError::text() const {
    return L"linha " + toWString(line) + L", coluna " + toWString(column) + L": " + message;
}

namespace {

enum class Sec { None, Project, Resources, Tasks, Print, Unknown };

// Separa por '|' respeitando "\|" e "\\". Guarda a coluna (1-based) do início de cada campo.
void splitFields(const std::wstring& line, std::vector<std::wstring>& fields, std::vector<int>& cols) {
    fields.clear(); cols.clear();
    std::wstring cur; int start = 1;
    for (size_t i = 0; i < line.size(); ++i) {
        wchar_t c = line[i];
        if (c == L'\\' && i + 1 < line.size() && (line[i + 1] == L'|' || line[i + 1] == L'\\')) {
            cur.push_back(line[i + 1]); ++i;
        } else if (c == L'\\' && i + 1 < line.size() && line[i + 1] == L'n') {
            cur.push_back(L'\n'); ++i;
        } else if (c == L'|') {
            fields.push_back(cur); cols.push_back(start);
            cur.clear(); start = static_cast<int>(i) + 2;
        } else cur.push_back(c);
    }
    fields.push_back(cur); cols.push_back(start);
}

std::wstring escapeField(const std::wstring& s) {
    std::wstring r;
    for (wchar_t c : s) {
        if (c == L'|') r += L"\\|";
        else if (c == L'\\') r += L"\\\\";
        else if (c == L'\n') r += L"\\n";
        else if (c == L'\r') {}
        else r.push_back(c);
    }
    return r;
}

int leadingSpaces(const std::wstring& s) {
    int n = 0;
    for (wchar_t c : s) {
        if (c == L' ') ++n;
        else if (c == L'\t') n += 2;
        else break;
    }
    return n;
}

bool splitKeyValue(const std::wstring& line, std::wstring& k, std::wstring& v) {
    size_t eq = line.find(L'=');
    if (eq == std::wstring::npos) return false;
    k = lower(trim(line.substr(0, eq)));
    v = trim(line.substr(eq + 1));
    return true;
}

struct PendingTask { Task t; std::wstring resources; int resCol; int nameIndent; std::vector<PredRef> refs; int line; int predCol; };

} // namespace

bool readGantt(const std::string& utf8In, Project& out, ParseError& err) {
    std::string utf8 = utf8In;
    if (utf8.size() >= 3 && static_cast<unsigned char>(utf8[0]) == 0xEF &&
        static_cast<unsigned char>(utf8[1]) == 0xBB && static_cast<unsigned char>(utf8[2]) == 0xBF)
        utf8.erase(0, 3);
    std::wstring all = fromUtf8(utf8);

    Project p;
    p.start = today();
    bool haveStart = false;
    bool sawPrintCols = false;
    std::vector<PendingTask> pend;
    Sec sec = Sec::None;
    int lineNo = 0;
    std::vector<std::wstring> fields;
    std::vector<int> cols;

    auto fail = [&](int col, const std::wstring& msg) {
        err.line = lineNo; err.column = col; err.message = msg;
        return false;
    };

    size_t pos = 0;
    while (pos <= all.size()) {
        size_t nl = all.find(L'\n', pos);
        if (nl == std::wstring::npos) nl = all.size();
        std::wstring line = all.substr(pos, nl - pos);
        pos = nl + 1;
        ++lineNo;
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        std::wstring tl = trim(line);
        if (tl.empty() || tl[0] == L'#') {
            if (sec == Sec::Unknown) p.extraSections.back().lines.push_back(line);
            if (nl == all.size()) break;
            continue;
        }
        if (tl[0] == L'[') {
            if (tl.back() != L']') return fail(1, L"cabe\u00E7alho de se\u00E7\u00E3o sem ']'");
            std::wstring name = lower(trim(tl.substr(1, tl.size() - 2)));
            if (name == L"projeto") sec = Sec::Project;
            else if (name == L"tarefas") sec = Sec::Tasks;
            else if (name == L"recursos") sec = Sec::Resources;
            else if (name == L"impressao" || name == L"impress\u00E3o") sec = Sec::Print;
            else { sec = Sec::Unknown; p.extraSections.push_back(RawSection{ trim(tl.substr(1, tl.size() - 2)), {} }); }
            if (nl == all.size()) break;
            continue;
        }
        int indentCol = static_cast<int>(line.find_first_not_of(L" \t")) + 1;
        switch (sec) {
        case Sec::None:
            return fail(indentCol, L"conte\u00FAdo fora de se\u00E7\u00E3o (esperado [projeto] ou [tarefas])");
        case Sec::Unknown:
            p.extraSections.back().lines.push_back(line);
            break;
        case Sec::Project: {
            std::wstring k, v;
            if (!splitKeyValue(line, k, v)) return fail(indentCol, L"esperado 'chave = valor'");
            int vcol = static_cast<int>(line.find(L'=')) + 2;
            if (k == L"nome") p.name = v;
            else if (k == L"cliente") p.client = v;
            else if (k == L"inicio" || k == L"in\u00EDcio") {
                if (!parseIso(v, p.start)) return fail(vcol, L"data inv\u00E1lida (use aaaa-mm-dd)");
                haveStart = true;
            } else if (k == L"status") {
                if (v.empty()) p.statusDate.reset();
                else { Day d; if (!parseIso(v, d)) return fail(vcol, L"data inv\u00E1lida (use aaaa-mm-dd)"); p.statusDate = d; }
            } else p.extraProject.emplace_back(trim(line.substr(0, line.find(L'='))), v);
            break;
        }
        case Sec::Resources: {
            splitFields(line, fields, cols);
            std::wstring name = cleanResourceName(fields[0]);
            if (name.empty()) return fail(indentCol, L"falta o nome do recurso");
            if (findResource(p, name) >= 0) return fail(indentCol, L"recurso \"" + name + L"\" repetido");
            addResource(p, name);
            for (size_t i = 1; i < fields.size(); ++i) p.resources.back().extra.push_back(trim(fields[i]));
            break;
        }
        case Sec::Print: {
            std::wstring k, v;
            if (!splitKeyValue(line, k, v)) return fail(indentCol, L"esperado 'chave = valor'");
            int vcol = static_cast<int>(line.find(L'=')) + 2;
            std::wstring lv = lower(v);
            auto parseBool = [&](bool& b) -> bool {
                if (lv == L"sim" || lv == L"1" || lv == L"s") b = true;
                else if (lv == L"nao" || lv == L"n\u00E3o" || lv == L"0" || lv == L"n") b = false;
                else return false;
                return true;
            };
            if (k == L"papel") {
                if (lv == L"a4") p.print.paper = Paper::A4;
                else if (lv == L"a3") p.print.paper = Paper::A3;
                else if (lv == L"carta" || lv == L"letter") p.print.paper = Paper::Letter;
                else return fail(vcol, L"papel desconhecido (use A4, A3 ou carta)");
            } else if (k == L"orientacao" || k == L"orienta\u00E7\u00E3o") {
                if (lv == L"paisagem") p.print.landscape = true;
                else if (lv == L"retrato") p.print.landscape = false;
                else return fail(vcol, L"orienta\u00E7\u00E3o desconhecida (use paisagem ou retrato)");
            } else if (k == L"colunas") {
                p.print.columns.clear();
                sawPrintCols = true;
                size_t a = 0;
                while (a <= v.size()) {
                    size_t b = v.find(L',', a);
                    if (b == std::wstring::npos) b = v.size();
                    std::wstring key = trim(v.substr(a, b - a));
                    if (!key.empty()) {
                        Col c;
                        if (!colFromKey(key, c)) return fail(vcol, L"coluna desconhecida \"" + key + L"\"");
                        p.print.columns.push_back(c);
                    }
                    a = b + 1;
                }
            } else if (k == L"paginas_larg" || k == L"p\u00E1ginas_larg") {
                int n;
                if (!parseInt(v, n) || n < 0 || n > 50) return fail(vcol, L"n\u00FAmero de p\u00E1ginas inv\u00E1lido");
                p.print.pagesWide = n;
            } else if (k == L"de" || k == L"ate" || k == L"at\u00E9") {
                std::optional<Day>& tgt = (k == L"de") ? p.print.from : p.print.to;
                if (v.empty()) tgt.reset();
                else { Day d; if (!parseIso(v, d)) return fail(vcol, L"data inv\u00E1lida (use aaaa-mm-dd)"); tgt = d; }
            } else if (k == L"critico" || k == L"cr\u00EDtico") {
                if (!parseBool(p.print.showCritical)) return fail(vcol, L"use sim ou n\u00E3o");
            } else if (k == L"linha_base") {
                if (!parseBool(p.print.showBaseline)) return fail(vcol, L"use sim ou n\u00E3o");
            } else if (k == L"vinculos" || k == L"v\u00EDnculos") {
                if (!parseBool(p.print.showLinks)) return fail(vcol, L"use sim ou n\u00E3o");
            } else if (k == L"recursos") {
                if (!parseBool(p.print.showResources)) return fail(vcol, L"use sim ou n\u00E3o");
            } else p.print.extra.emplace_back(trim(line.substr(0, line.find(L'='))), v);
            break;
        }
        case Sec::Tasks: {
            splitFields(line, fields, cols);
            if (fields.size() < 2) return fail(indentCol, L"tarefa precisa de pelo menos uid e nome");
            PendingTask pt;
            pt.line = lineNo;
            for (size_t i = 0; i < fields.size(); ++i) cols[i] += leadingSpaces(fields[i]);
            Task& t = pt.t;
            int uid;
            if (!parseInt(fields[0], uid) || uid <= 0) return fail(cols[0], L"uid inv\u00E1lido (inteiro positivo)");
            t.uid = uid;
            // Nome: recuo relativo define o nível. Um espaço após '|' é separador.
            std::wstring rawName = fields[1];
            int ls = leadingSpaces(rawName);
            pt.nameIndent = ls;
            t.name = trim(rawName);
            auto field = [&](size_t i) -> std::wstring { return i < fields.size() ? trim(fields[i]) : std::wstring(); };
            auto col = [&](size_t i) { return i < cols.size() ? cols[i] : 1; };
            std::wstring dur = field(2);
            if (!dur.empty()) {
                if (!dur.empty() && (dur.back() == L'd' || dur.back() == L'D')) dur.pop_back();
                int d;
                if (!parseInt(dur, d) || d < 0) return fail(col(2), L"dura\u00E7\u00E3o inv\u00E1lida (dias, inteiro >= 0)");
                t.duration = d;
            } else t.duration = -1;   // marca "vazio": resumo ou padrão
            std::wstring perr;
            if (!parsePreds(field(3), pt.refs, perr)) return fail(col(3), perr);
            pt.predCol = col(3);
            std::wstring pc = field(4);
            if (!pc.empty()) {
                if (pc.back() == L'%') pc.pop_back();
                int v;
                if (!parseInt(pc, v) || v < 0 || v > 100) return fail(col(4), L"% conclu\u00EDdo inv\u00E1lido (0 a 100)");
                t.pct = static_cast<uint8_t>(v);
            }
            Day d;
            if (!field(5).empty()) { if (!parseIso(field(5), d)) return fail(col(5), L"data de restri\u00E7\u00E3o inv\u00E1lida (aaaa-mm-dd)"); t.snet = d; }
            if (!field(6).empty()) { if (!parseIso(field(6), d)) return fail(col(6), L"in\u00EDcio da linha de base inv\u00E1lido (aaaa-mm-dd)"); t.blStart = d; }
            if (!field(7).empty()) { if (!parseIso(field(7), d)) return fail(col(7), L"t\u00E9rmino da linha de base inv\u00E1lido (aaaa-mm-dd)"); t.blFinish = d; }
            if (fields.size() > 8) t.notes = trim(fields[8]);
            pt.resources = field(9);
            pt.resCol = col(9);
            if (!field(10).empty()) {
                Rgb c;
                if (!parseColor(field(10), c)) return fail(col(10), L"cor inv\u00E1lida (use #rrggbb)");
                t.color = c;
            }
            for (size_t i = 11; i < fields.size(); ++i) t.extra.push_back(trim(fields[i]));
            for (const auto& o : pend) if (o.t.uid == uid) return fail(cols[0], L"uid " + toWString(uid) + L" repetido");
            pend.push_back(std::move(pt));
            break;
        }
        }
        if (nl == all.size()) break;
    }

    for (auto& sec2 : p.extraSections)
        while (!sec2.lines.empty() && trim(sec2.lines.back()).empty()) sec2.lines.pop_back();

    // Níveis a partir do recuo relativo (o menor recuo é o nível 0; cada 2 espaços, um nível).
    int minIndent = INT32_MAX;
    for (const auto& pt : pend) minIndent = std::min(minIndent, pt.nameIndent);
    for (auto& pt : pend) pt.t.level = static_cast<int16_t>((pt.nameIndent - minIndent + 1) / 2);

    // Predecessoras: refs são uids.
    for (auto& pt : pend) {
        for (const auto& r : pt.refs) {
            bool found = false;
            for (const auto& o : pend) if (o.t.uid == r.ref) { found = true; break; }
            if (!found) { err.line = pt.line; err.column = pt.predCol; err.message = L"predecessora com uid " + toWString(r.ref) + L" n\u00E3o existe"; return false; }
            if (r.ref == pt.t.uid) { err.line = pt.line; err.column = pt.predCol; err.message = L"tarefa n\u00E3o pode ser predecessora de si mesma"; return false; }
            pt.t.preds.push_back(Link{ r.ref, r.type, r.lag });
        }
        p.tasks.push_back(std::move(pt.t));
        std::wstring rerr;
        if (!setResourcesFromText(p, static_cast<int>(p.tasks.size()) - 1, pt.resources, rerr)) { err.line = pt.line; err.column = pt.resCol; err.message = rerr; return false; }
    }
    p.normalizeLevels();
    for (auto& t : p.tasks) if (t.duration < 0) t.duration = 1;
    (void)haveStart; (void)sawPrintCols;
    out = std::move(p);
    return true;
}

namespace {
void padTo(std::wstring& s, size_t width) {
    size_t n = displayLength(s);
    while (n < width) { s.push_back(L' '); ++n; }
}
} // namespace

std::string writeGantt(const Project& p, bool crlf) {
    const wchar_t* eol = crlf ? L"\r\n" : L"\n";
    std::wstring o;
    o += L"# Gantt 1"; o += eol;
    o += L"[projeto]"; o += eol;
    o += L"nome      = " + p.name + eol;
    o += L"cliente   = " + p.client + eol;
    o += L"inicio    = " + formatIso(p.start) + eol;
    o += L"status    = " + (p.statusDate ? formatIso(*p.statusDate) : std::wstring()) + eol;
    for (const auto& kv : p.extraProject) o += kv.first + L" = " + kv.second + eol;
    o += eol;

    if (!p.resources.empty()) {
        o += L"[recursos]"; o += eol;
        for (const auto& r : p.resources) {
            o += escapeField(r.name);
            for (const auto& e : r.extra) o += L" | " + escapeField(e);
            o += eol;
        }
        o += eol;
    }

    // Tabela de tarefas com colunas alinhadas.
    const size_t nf = 11;
    std::vector<std::vector<std::wstring>> rows;
    rows.push_back({ L"# uid", L"nome", L"dur", L"pred", L"%", L"restr", L"LB in\u00EDcio", L"LB t\u00E9rmino", L"notas", L"recursos", L"cor" });
    size_t maxExtra = 0;
    for (const auto& t : p.tasks) {
        std::vector<std::wstring> r(nf);
        r[0] = toWString(t.uid);
        r[1] = std::wstring(static_cast<size_t>(t.level) * 2, L' ') + escapeField(t.name);
        r[2] = t.summary ? L"" : toWString(t.duration);
        std::vector<PredRef> refs;
        for (const auto& l : t.preds) refs.push_back(PredRef{ l.pred, l.type, l.lag });
        r[3] = formatPreds(refs);
        r[4] = t.pct ? toWString(t.pct) : L"";
        r[5] = t.snet ? formatIso(*t.snet) : L"";
        r[6] = t.blStart ? formatIso(*t.blStart) : L"";
        r[7] = t.blFinish ? formatIso(*t.blFinish) : L"";
        r[8] = escapeField(t.notes);
        r[9] = escapeField(resourcesText(p, t));
        r[10] = t.color ? colorText(*t.color) : L"";
        for (const auto& e : t.extra) r.push_back(escapeField(e));
        maxExtra = std::max(maxExtra, t.extra.size());
        rows.push_back(std::move(r));
    }
    size_t ncols = nf + maxExtra;
    std::vector<size_t> w(ncols, 0);
    for (const auto& r : rows) for (size_t i = 0; i < r.size(); ++i) w[i] = std::max(w[i], displayLength(r[i]));
    o += L"[tarefas]"; o += eol;
    for (const auto& r : rows) {
        // Último campo não vazio define até onde escrever.
        size_t last = 7;   // até a linha de base; notas, recursos e cor só se houver
        for (size_t i = r.size(); i-- > 8;) if (!r[i].empty()) { last = i; break; }
        std::wstring line;
        for (size_t i = 0; i <= last; ++i) {
            std::wstring f = i < r.size() ? r[i] : L"";
            if (i) line += L" | ";
            if (i < last) padTo(f, w[i]);
            line += f;
        }
        while (!line.empty() && line.back() == L' ') line.pop_back();
        o += line + eol;
    }
    o += eol;

    const PrintSettings& ps = p.print;
    o += L"[impressao]"; o += eol;
    o += std::wstring(L"papel        = ") + (ps.paper == Paper::A3 ? L"A3" : ps.paper == Paper::Letter ? L"carta" : L"A4") + eol;
    o += std::wstring(L"orientacao   = ") + (ps.landscape ? L"paisagem" : L"retrato") + eol;
    std::wstring cs;
    for (size_t i = 0; i < ps.columns.size(); ++i) { if (i) cs += L","; cs += colKey(ps.columns[i]); }
    o += L"colunas      = " + cs + eol;
    o += L"paginas_larg = " + toWString(ps.pagesWide) + eol;
    if (ps.from) o += L"de           = " + formatIso(*ps.from) + eol;
    if (ps.to)   o += L"ate          = " + formatIso(*ps.to) + eol;
    o += std::wstring(L"critico      = ") + (ps.showCritical ? L"sim" : L"nao") + eol;
    o += std::wstring(L"linha_base   = ") + (ps.showBaseline ? L"sim" : L"nao") + eol;
    o += std::wstring(L"vinculos     = ") + (ps.showLinks ? L"sim" : L"nao") + eol;
    o += std::wstring(L"recursos     = ") + (ps.showResources ? L"sim" : L"nao") + eol;
    for (const auto& kv : ps.extra) o += kv.first + L" = " + kv.second + eol;

    for (const auto& s : p.extraSections) {
        o += eol;
        o += L"[" + s.name + L"]" + eol;
        size_t n = s.lines.size();
        while (n > 0 && trim(s.lines[n - 1]).empty()) --n;
        for (size_t i = 0; i < n; ++i) o += s.lines[i] + eol;
    }
    return toUtf8(o);
}

} // namespace gantt
