#include "model.hpp"
#include "text.hpp"

namespace gantt {

int32_t Project::nextUid() const {
    int32_t m = 0;
    for (const auto& t : tasks) if (t.uid > m) m = t.uid;
    return m + 1;
}

int Project::indexOfUid(int32_t uid) const {
    for (size_t i = 0; i < tasks.size(); ++i) if (tasks[i].uid == uid) return static_cast<int>(i);
    return -1;
}

int Project::subtreeEnd(int i) const {
    int n = static_cast<int>(tasks.size());
    int j = i + 1;
    while (j < n && tasks[j].level > tasks[i].level) ++j;
    return j;
}

void Project::normalizeLevels() {
    int prev = -1;
    for (auto& t : tasks) {
        if (t.level < 0) t.level = 0;
        if (t.level > prev + 1) t.level = static_cast<int16_t>(prev + 1);
        prev = t.level;
    }
    for (size_t i = 0; i < tasks.size(); ++i)
        tasks[i].summary = i + 1 < tasks.size() && tasks[i + 1].level > tasks[i].level;
}

namespace {
struct ColInfo { const wchar_t* key; const wchar_t* title; };
const ColInfo kCols[] = {
    { L"num",      L"N\u00BA" },
    { L"uid",      L"UID" },
    { L"nome",     L"Nome da tarefa" },
    { L"dur",      L"Dura\u00E7\u00E3o" },
    { L"inicio",   L"In\u00EDcio" },
    { L"termino",  L"T\u00E9rmino" },
    { L"pred",     L"Predecessoras" },
    { L"recursos", L"Nomes dos recursos" },
    { L"pct",      L"% concl." },
    { L"folga",    L"Folga total" },
    { L"lb_inicio",  L"In\u00EDcio LB" },
    { L"lb_termino", L"T\u00E9rmino LB" },
    { L"variacao", L"Varia\u00E7\u00E3o" },
};
} // namespace

const wchar_t* colKey(Col c)   { return kCols[static_cast<int>(c)].key; }
const wchar_t* colTitle(Col c) { return kCols[static_cast<int>(c)].title; }

bool colFromKey(const std::wstring& key, Col& out) {
    std::wstring k = lower(trim(key));
    for (int i = 0; i < static_cast<int>(Col::Count); ++i)
        if (k == kCols[i].key) { out = static_cast<Col>(i); return true; }
    return false;
}

} // namespace gantt
