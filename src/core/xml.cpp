#include "xml.hpp"
#include "text.hpp"
#include <algorithm>
#include <cstdint>

namespace gantt {

namespace {

void putUtf8(std::string& out, uint32_t cp) {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    else {
        if (cp < 0x10000) out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); }
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string toUtf8Bytes(std::string s) {
    auto b = [&](size_t i) { return static_cast<unsigned char>(s[i]); };
    if (s.size() >= 3 && b(0) == 0xEF && b(1) == 0xBB && b(2) == 0xBF) return s.substr(3);
    if (s.size() >= 2 && ((b(0) == 0xFF && b(1) == 0xFE) || (b(0) == 0xFE && b(1) == 0xFF))) {
        size_t lo = b(0) == 0xFF ? 0 : 1, hi = 1 - lo;
        std::string out;
        auto unit = [&](size_t i) { return static_cast<uint32_t>(b(i + lo) | (b(i + hi) << 8)); };
        for (size_t i = 2; i + 1 < s.size(); i += 2) {
            uint32_t u = unit(i);
            if (u >= 0xD800 && u < 0xDC00 && i + 3 < s.size()) {
                uint32_t v = unit(i + 2);
                if (v >= 0xDC00 && v < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00); i += 2; }
            }
            putUtf8(out, u);
        }
        return out;
    }
    std::string head = s.substr(0, s.compare(0, 5, "<?xml") == 0 ? std::min(s.find("?>"), s.size()) : 0);
    for (auto& c : head) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    if (head.find("8859-1") != std::string::npos || head.find("windows-1252") != std::string::npos) {
        std::string out;
        for (char c : s) putUtf8(out, static_cast<unsigned char>(c));
        return out;
    }
    return s;
}

bool isWs(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

std::string localName(const std::string& s) {
    size_t c = s.find(':');
    return c == std::string::npos ? s : s.substr(c + 1);
}

} // namespace

XmlReader::XmlReader(std::string bytes) : s_(toUtf8Bytes(std::move(bytes))) {}

int XmlReader::line() const {
    return 1 + static_cast<int>(std::count(s_.begin(), s_.begin() + static_cast<std::ptrdiff_t>(std::min(pos_, s_.size())), '\n'));
}

void XmlReader::decode(size_t a, size_t b) {
    chunk_.clear();
    while (a < b) {
        char c = s_[a];
        if (c != '&') { if (c != '\r') chunk_.push_back(c); ++a; continue; }
        size_t e = s_.find(';', a);
        if (e == std::string::npos || e >= b || e - a > 10) { chunk_.push_back(c); ++a; continue; }
        std::string n = s_.substr(a + 1, e - a - 1);
        if (n == "lt") chunk_.push_back('<');
        else if (n == "gt") chunk_.push_back('>');
        else if (n == "amp") chunk_.push_back('&');
        else if (n == "quot") chunk_.push_back('"');
        else if (n == "apos") chunk_.push_back('\'');
        else if (n.size() > 1 && n[0] == '#') {
            bool hex = n[1] == 'x' || n[1] == 'X';
            uint32_t v = 0;
            bool ok = n.size() > (hex ? 2u : 1u);
            for (size_t i = hex ? 2 : 1; i < n.size(); ++i) {
                char d = n[i];
                uint32_t x = d >= '0' && d <= '9' ? d - '0' : d >= 'a' && d <= 'f' ? d - 'a' + 10 : d >= 'A' && d <= 'F' ? d - 'A' + 10 : 99;
                if (x >= (hex ? 16u : 10u) || v > 0x10FFFF) { ok = false; break; }
                v = v * (hex ? 16 : 10) + x;
            }
            if (ok && v) putUtf8(chunk_, v);
        } else { chunk_.push_back(c); ++a; continue; }   // entidade desconhecida: mantém o texto
        a = e + 1;
    }
}

XmlReader::Ev XmlReader::next() {
    if (failed_) return Ev::Eof;
    if (selfClose_) { selfClose_ = false; open_.pop_back(); return Ev::End; }
    while (pos_ < s_.size()) {
        if (s_[pos_] != '<') {
            size_t e = std::min(s_.find('<', pos_), s_.size());
            if (open_.empty()) {      // fora do elemento raiz só pode haver espaço
                for (size_t i = pos_; i < e; ++i) if (!isWs(s_[i])) return fail();
                pos_ = e;
                continue;
            }
            decode(pos_, e);
            pos_ = e;
            return Ev::Text;
        }
        auto skipTo = [&](const char* end, size_t len) {
            size_t e = s_.find(end, pos_);
            if (e == std::string::npos) return false;
            pos_ = e + len;
            return true;
        };
        if (s_.compare(pos_, 4, "<!--") == 0) { if (!skipTo("-->", 3)) return fail(); continue; }
        if (s_.compare(pos_, 9, "<![CDATA[") == 0) {
            size_t a = pos_ + 9;
            if (open_.empty() || !skipTo("]]>", 3)) return fail();
            chunk_ = s_.substr(a, pos_ - 3 - a);
            return Ev::Text;
        }
        if (s_.compare(pos_, 2, "<?") == 0) { if (!skipTo("?>", 2)) return fail(); continue; }
        if (s_.compare(pos_, 2, "<!") == 0) { if (!skipTo(">", 1)) return fail(); continue; }
        // Marca de abertura ou fechamento; '>' dentro de aspas não termina a marca.
        size_t e = pos_ + 1;
        char q = 0;
        for (; e < s_.size(); ++e) {
            char c = s_[e];
            if (q) { if (c == q) q = 0; }
            else if (c == '"' || c == '\'') q = c;
            else if (c == '>') break;
        }
        if (e >= s_.size()) return fail();
        bool closing = s_[pos_ + 1] == '/';
        size_t a = pos_ + (closing ? 2 : 1), b = a;
        while (b < e && !isWs(s_[b]) && s_[b] != '/') ++b;
        if (b == a) return fail();
        std::string nm = localName(s_.substr(a, b - a));
        if (closing) {
            if (open_.empty() || open_.back() != nm) return fail();
            open_.pop_back();
            pos_ = e + 1;
            return Ev::End;
        }
        selfClose_ = s_[e - 1] == '/';
        open_.push_back(std::move(nm));
        pos_ = e + 1;
        return Ev::Start;
    }
    if (!open_.empty()) return fail();
    return Ev::Eof;
}

bool XmlReader::nextChild(int depth, std::string& name) {
    if (this->depth() < depth) return false;
    for (;;) {
        switch (next()) {
            case Ev::Start:
                if (this->depth() == depth + 1) { name = open_.back(); return true; }
                break;
            case Ev::End:
                if (this->depth() < depth) return false;
                break;
            case Ev::Text: break;
            case Ev::Eof: return false;
        }
    }
}

std::string XmlReader::text() {
    std::string out;
    int d = depth();
    for (;;) {
        switch (next()) {
            case Ev::Text: if (depth() == d) out += chunk_; break;
            case Ev::End: if (depth() < d) return out; break;
            case Ev::Start: break;
            case Ev::Eof: return out;
        }
    }
}

} // namespace gantt
