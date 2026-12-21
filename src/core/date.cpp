#include "date.hpp"
#include "text.hpp"
#include <ctime>

namespace gantt {

// Algoritmos de Howard Hinnant: https://howardhinnant.github.io/date_algorithms.html
Day daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153u * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2u) / 5u + static_cast<unsigned>(d) - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + static_cast<int>(doe) - 719468;
}

Civil civilFromDays(Day z) {
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int y = static_cast<int>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    return Civil{ y + (m <= 2), static_cast<int>(m), static_cast<int>(d) };
}

int weekday(Day z) {
    return z >= -4 ? (z + 4) % 7 : (z + 5) % 7 + 6;
}

int daysInMonth(int y, int m) {
    static const int t[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (m == 2) return ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : 28;
    return t[m - 1];
}

bool isValidCivil(int y, int m, int d) {
    return y >= 1 && y <= 9999 && m >= 1 && m <= 12 && d >= 1 && d <= daysInMonth(y, m);
}

namespace {
// Lê inteiro sem sinal a partir de s[i]; avança i. Retorna número de dígitos lidos.
int readUInt(const std::wstring& s, size_t& i, int& v) {
    int n = 0; v = 0;
    while (i < s.size() && s[i] >= L'0' && s[i] <= L'9' && n < 9) {
        v = v * 10 + (s[i] - L'0'); ++i; ++n;
    }
    return n;
}
} // namespace

bool parseIso(const std::wstring& in, Day& out) {
    std::wstring s = trim(in);
    size_t i = 0; int y, m, d;
    if (readUInt(s, i, y) != 4 || i >= s.size() || s[i++] != L'-') return false;
    if (readUInt(s, i, m) < 1 || i >= s.size() || s[i++] != L'-') return false;
    if (readUInt(s, i, d) < 1 || i != s.size()) return false;
    if (!isValidCivil(y, m, d)) return false;
    out = daysFromCivil(y, m, d);
    return true;
}

bool parseBr(const std::wstring& in, Day& out, int refYear) {
    std::wstring s = trim(in);
    size_t i = 0; int d, m, y = refYear;
    auto isSep = [&](wchar_t c) { return c == L'/' || c == L'-' || c == L'.'; };
    if (readUInt(s, i, d) < 1 || i >= s.size() || !isSep(s[i++])) return false;
    if (readUInt(s, i, m) < 1) return false;
    if (i < s.size()) {
        if (!isSep(s[i++])) return false;
        int n = readUInt(s, i, y);
        if (n == 2) y += 2000;
        else if (n != 4) return false;
        if (i != s.size()) return false;
    }
    if (!isValidCivil(y, m, d)) return false;
    out = daysFromCivil(y, m, d);
    return true;
}

static std::wstring pad(int v, int w) {
    std::wstring r = toWString(v);
    while (static_cast<int>(r.size()) < w) r.insert(r.begin(), L'0');
    return r;
}

std::wstring formatIso(Day d) {
    Civil c = civilFromDays(d);
    return pad(c.y, 4) + L"-" + pad(c.m, 2) + L"-" + pad(c.d, 2);
}

std::wstring formatBr(Day d) {
    Civil c = civilFromDays(d);
    return pad(c.d, 2) + L"/" + pad(c.m, 2) + L"/" + pad(c.y, 4);
}

std::wstring formatBrShort(Day d) {
    Civil c = civilFromDays(d);
    return pad(c.d, 2) + L"/" + pad(c.m, 2) + L"/" + pad(c.y % 100, 2);
}

Day today() {
    std::time_t t = std::time(nullptr);
    return static_cast<Day>(t / 86400);
}

} // namespace gantt
