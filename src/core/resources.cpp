#include "resources.hpp"
#include "text.hpp"
#include <algorithm>

namespace gantt {

std::wstring cleanResourceName(const std::wstring& name) {
    std::wstring s;
    for (wchar_t c : name) {
        if (c == L';') c = L',';
        else if (c == L'[') c = L'(';
        else if (c == L']') c = L')';
        else if (c < 32) c = L' ';
        s.push_back(c);
    }
    s = trim(s);
    while (!s.empty() && s[0] == L'#') s = trim(s.substr(1));   // '#' inicia comentário no arquivo
    return s;
}

int findResource(const Project& p, const std::wstring& name) {
    std::wstring k = lower(name);
    for (size_t i = 0; i < p.resources.size(); ++i) if (lower(p.resources[i].name) == k) return static_cast<int>(i);
    return -1;
}

int32_t addResource(Project& p, const std::wstring& name) {
    int i = findResource(p, name);
    if (i >= 0) return p.resources[static_cast<size_t>(i)].uid;
    int32_t uid = 0;
    for (const auto& r : p.resources) uid = std::max(uid, r.uid);
    p.resources.push_back(Resource{ ++uid, name, {} });
    return uid;
}

bool renameResource(Project& p, int32_t uid, const std::wstring& nameIn, std::wstring& err) {
    std::wstring name = cleanResourceName(nameIn);
    if (name.empty()) { err = L"informe o nome do recurso"; return false; }
    int other = findResource(p, name);
    if (other >= 0 && p.resources[static_cast<size_t>(other)].uid != uid) { err = L"j\u00E1 existe o recurso \"" + name + L"\""; return false; }
    for (auto& r : p.resources) if (r.uid == uid) r.name = name;
    return true;
}

void removeResource(Project& p, int32_t uid) {
    std::erase_if(p.resources, [&](const Resource& r) { return r.uid == uid; });
    for (auto& t : p.tasks) std::erase_if(t.assigned, [&](const Assignment& a) { return a.res == uid; });
}

void assignResource(Task& t, int32_t uid, int units) {
    for (auto& a : t.assigned) if (a.res == uid) { a.units = units; return; }
    t.assigned.push_back(Assignment{ uid, units });
}

std::wstring resourcesText(const Project& p, const Task& t) {
    std::wstring s;
    for (const auto& a : t.assigned) {
        for (const auto& r : p.resources) {
            if (r.uid != a.res) continue;
            if (!s.empty()) s += L";";
            s += r.name;
            if (a.units != 100) s += L"[" + toWString(a.units) + L"%]";
        }
    }
    return s;
}

bool setResourcesFromText(Project& p, int row, const std::wstring& text, std::wstring& err) {
    struct Item { std::wstring name; int units; };
    std::vector<Item> items;
    size_t a = 0;
    while (a <= text.size()) {
        size_t b = std::min(text.find(L';', a), text.size());
        std::wstring s = trim(text.substr(a, b - a));
        a = b + 1;
        if (s.empty()) continue;
        int units = 100;
        size_t br = s.find(L'[');
        if (br != std::wstring::npos) {
            std::wstring u = s.back() == L']' ? trim(s.substr(br + 1, s.size() - br - 2)) : std::wstring();
            if (!u.empty() && u.back() == L'%') u.pop_back();
            if (!parseInt(u, units) || units < 0 || units > 100000) { err = L"unidades inv\u00E1lidas em \"" + s + L"\": use, por exemplo, Ana[50%]"; return false; }
            s = s.substr(0, br);
        }
        s = cleanResourceName(s);
        if (s.empty()) { err = L"falta o nome do recurso"; return false; }
        items.push_back(Item{ s, units });
    }
    p.tasks[static_cast<size_t>(row)].assigned.clear();
    for (const auto& it : items) assignResource(p.tasks[static_cast<size_t>(row)], addResource(p, it.name), it.units);
    return true;
}

} // namespace gantt
