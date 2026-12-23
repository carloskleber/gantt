#include "color.hpp"

namespace gantt {

std::wstring colorText(Rgb c) {
    std::wstring s = L"#";
    for (int shift = 20; shift >= 0; shift -= 4) s.push_back(L"0123456789abcdef"[(c >> shift) & 15]);
    return s;
}

bool parseColor(const std::wstring& s, Rgb& out) {
    if (s.size() != 7 || s[0] != L'#') return false;
    Rgb v = 0;
    for (size_t i = 1; i < s.size(); ++i) {
        wchar_t c = s[i];
        int d = c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : c >= L'A' && c <= L'F' ? c - L'A' + 10 : -1;
        if (d < 0) return false;
        v = v << 4 | static_cast<Rgb>(d);
    }
    out = v;
    return true;
}

Rgb doneShade(Rgb c) {
    int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    bool dark = (r * 299 + g * 587 + b * 114) / 1000 < 60;
    auto mix = [&](int v) { return static_cast<Rgb>(dark ? v + (255 - v) * 45 / 100 : v * 6 / 10); };
    return mix(r) << 16 | mix(g) << 8 | mix(b);
}

} // namespace gantt
