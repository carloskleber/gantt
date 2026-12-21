#include "predtext.hpp"
#include "text.hpp"

namespace gantt {

const wchar_t* linkTypeCode(LinkType t) {
    switch (t) {
        case LinkType::FS: return L"TI";
        case LinkType::SS: return L"II";
        case LinkType::FF: return L"TT";
        case LinkType::SF: return L"IT";
    }
    return L"TI";
}

static bool typeFromCode(const std::wstring& code, LinkType& t) {
    std::wstring c = lower(code);
    if (c == L"ti" || c == L"fs") { t = LinkType::FS; return true; }
    if (c == L"ii" || c == L"ss") { t = LinkType::SS; return true; }
    if (c == L"tt" || c == L"ff") { t = LinkType::FF; return true; }
    if (c == L"it" || c == L"sf") { t = LinkType::SF; return true; }
    return false;
}

static bool isDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }
static bool isAlpha(wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z'); }

static bool parseOne(const std::wstring& item, PredRef& r, std::wstring& err) {
    std::wstring s;
    for (wchar_t c : item) if (c != L' ' && c != L'\t') s.push_back(c);
    size_t i = 0;
    long long ref = 0; size_t nd = 0;
    while (i < s.size() && isDigit(s[i])) { ref = ref * 10 + (s[i] - L'0'); ++i; ++nd; if (ref > 100000000) break; }
    if (nd == 0) { err = L"esperado o n\u00FAmero da predecessora em \"" + trim(item) + L"\""; return false; }
    r.ref = static_cast<int32_t>(ref);
    r.type = LinkType::FS;
    r.lag = 0;
    size_t a = i;
    while (i < s.size() && isAlpha(s[i])) ++i;
    if (i > a) {
        if (!typeFromCode(s.substr(a, i - a), r.type)) {
            err = L"tipo de v\u00EDnculo desconhecido \"" + s.substr(a, i - a) + L"\" (use TI, II, TT ou IT)";
            return false;
        }
    }
    if (i < s.size()) {
        if (s[i] != L'+' && s[i] != L'-') { err = L"esperado + ou - na defasagem de \"" + trim(item) + L"\""; return false; }
        bool neg = s[i] == L'-'; ++i;
        long long lag = 0; nd = 0;
        while (i < s.size() && isDigit(s[i])) { lag = lag * 10 + (s[i] - L'0'); ++i; ++nd; if (lag > 100000) break; }
        if (nd == 0) { err = L"defasagem sem n\u00FAmero em \"" + trim(item) + L"\""; return false; }
        std::wstring unit = lower(s.substr(i));
        if (!(unit.empty() || unit == L"d" || unit == L"dia" || unit == L"dias" || unit == L"ed" || unit == L"dd")) {
            err = L"unidade de defasagem desconhecida \"" + s.substr(i) + L"\" (use d)";
            return false;
        }
        r.lag = static_cast<int32_t>(neg ? -lag : lag);
    }
    return true;
}

bool parsePreds(const std::wstring& text, std::vector<PredRef>& out, std::wstring& err) {
    out.clear();
    std::wstring cur;
    auto flush = [&]() -> bool {
        std::wstring t = trim(cur);
        cur.clear();
        if (t.empty()) return true;
        PredRef r;
        if (!parseOne(t, r, err)) return false;
        for (const auto& o : out) if (o.ref == r.ref) { err = L"predecessora " + toWString(r.ref) + L" repetida"; return false; }
        out.push_back(r);
        return true;
    };
    for (wchar_t c : text) {
        if (c == L';' || c == L',') { if (!flush()) return false; }
        else cur.push_back(c);
    }
    return flush();
}

std::wstring formatPreds(const std::vector<PredRef>& refs) {
    std::wstring s;
    for (size_t k = 0; k < refs.size(); ++k) {
        const auto& r = refs[k];
        if (k) s += L";";
        s += toWString(r.ref);
        if (r.type != LinkType::FS || r.lag != 0) s += linkTypeCode(r.type);
        if (r.lag > 0) s += L"+" + toWString(r.lag) + L"d";
        else if (r.lag < 0) s += toWString(r.lag) + L"d";
    }
    return s;
}

} // namespace gantt
