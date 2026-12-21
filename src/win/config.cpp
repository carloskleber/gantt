// Preferências em %APPDATA%\GanttASAP\config.ini (nunca no registro, para o programa continuar portátil).
#include "app.hpp"
#include "views.hpp"
#include "../core/text.hpp"
#include <algorithm>

namespace gantt {

namespace {
std::wstring iniPath() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    std::wstring dir = std::wstring(buf) + L"\\GanttASAP";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring path = dir + L"\\config.ini";
    // Até a versão 0.1 a pasta se chamava "Gantt": aproveita as preferências uma única vez.
    CopyFileW((std::wstring(buf) + L"\\Gantt\\config.ini").c_str(), path.c_str(), TRUE);
    // Cria o arquivo em UTF-16 (com BOM) para o WritePrivateProfileStringW gravar acentos corretamente.
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD w; const unsigned char bom[2] = { 0xFF, 0xFE };
        WriteFile(h, bom, 2, &w, nullptr);
        CloseHandle(h);
    }
    return path;
}

int getInt(const std::wstring& ini, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(L"exibicao", key, def, ini.c_str()));
}

std::wstring getStr(const std::wstring& ini, const wchar_t* sec, const wchar_t* key) {
    wchar_t buf[2048];
    GetPrivateProfileStringW(sec, key, L"", buf, 2048, ini.c_str());
    return buf;
}

void putStr(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, const std::wstring& v) {
    WritePrivateProfileStringW(sec, key, v.c_str(), ini.c_str());
}
} // namespace

void loadConfig() {
    std::wstring ini = iniPath();
    if (ini.empty()) return;
    g.zoom = std::clamp(getInt(ini, L"zoom", g.zoom), 0, kZoomCount - 1);
    g.showCritical = getInt(ini, L"critico", 1) != 0;
    g.showBaseline = getInt(ini, L"linha_base", 1) != 0;
    g.showLinks = getInt(ini, L"vinculos", 1) != 0;
    g.showResources = getInt(ini, L"recursos", -1) != 0;
    g.splitter = std::max(80, getInt(ini, L"divisor", g.splitter));
    std::wstring cols = getStr(ini, L"exibicao", L"colunas");
    if (!cols.empty()) {
        std::vector<Col> v;
        size_t a = 0;
        while (a <= cols.size()) {
            size_t b = cols.find(L',', a);
            if (b == std::wstring::npos) b = cols.size();
            Col c;
            if (colFromKey(cols.substr(a, b - a), c) && std::find(v.begin(), v.end(), c) == v.end()) v.push_back(c);
            a = b + 1;
        }
        if (std::find(v.begin(), v.end(), Col::Name) == v.end()) v.insert(v.begin(), Col::Name);
        // Preferências da 0.1 ainda não conheciam a coluna de recursos.
        if (getInt(ini, L"recursos", -1) < 0 && std::find(v.begin(), v.end(), Col::Resources) == v.end()) {
            auto at = std::find(v.begin(), v.end(), Col::Preds);
            v.insert(at == v.end() ? at : at + 1, Col::Resources);
        }
        g.cols = v;
    }
    for (int c = 0; c < static_cast<int>(Col::Count); ++c) {
        std::wstring key = std::wstring(L"largura_") + colKey(static_cast<Col>(c));
        g.colWidth[c] = std::clamp(getInt(ini, key.c_str(), g.colWidth[c]), 20, 800);
    }
    g.recent.clear();
    for (int i = 1; i <= 8; ++i) {
        std::wstring k = L"arquivo" + toWString(i);
        std::wstring v = getStr(ini, L"recentes", k.c_str());
        if (!v.empty()) g.recent.push_back(v);
    }
}

void saveConfig() {
    std::wstring ini = iniPath();
    if (ini.empty()) return;
    putStr(ini, L"exibicao", L"zoom", toWString(g.zoom));
    putStr(ini, L"exibicao", L"critico", g.showCritical ? L"1" : L"0");
    putStr(ini, L"exibicao", L"linha_base", g.showBaseline ? L"1" : L"0");
    putStr(ini, L"exibicao", L"vinculos", g.showLinks ? L"1" : L"0");
    putStr(ini, L"exibicao", L"recursos", g.showResources ? L"1" : L"0");
    putStr(ini, L"exibicao", L"divisor", toWString(g.splitter));
    std::wstring cols;
    for (size_t i = 0; i < g.cols.size(); ++i) { if (i) cols += L","; cols += colKey(g.cols[i]); }
    putStr(ini, L"exibicao", L"colunas", cols);
    for (int c = 0; c < static_cast<int>(Col::Count); ++c) {
        std::wstring key = std::wstring(L"largura_") + colKey(static_cast<Col>(c));
        putStr(ini, L"exibicao", key.c_str(), toWString(g.colWidth[c]));
    }
    for (int i = 1; i <= 8; ++i) {
        std::wstring k = L"arquivo" + toWString(i);
        putStr(ini, L"recentes", k.c_str(), static_cast<size_t>(i) <= g.recent.size() ? g.recent[static_cast<size_t>(i) - 1] : L"");
    }
}

} // namespace gantt
