#include "schedule.hpp"
#include "text.hpp"
#include <algorithm>
#include <unordered_map>

namespace gantt {

std::wstring ScheduleResult::message() const {
    if (!ok) {
        std::wstring s = L"Ciclo de depend\u00EAncias nas tarefas ";
        for (size_t k = 0; k < cycle.size() && k < 10; ++k) {
            if (k) s += L", ";
            s += toWString(cycle[k] + 1);
        }
        if (cycle.size() > 10) s += L"...";
        return s;
    }
    if (!warnings.empty()) return warnings.front();
    return L"";
}

namespace {

struct Edge { int pred; int succ; LinkType type; int32_t lag; };

// Monta as arestas entre tarefas folha. Vínculos com resumos ou uids inexistentes viram avisos.
void buildEdges(const Project& p, std::vector<Edge>& edges, std::vector<std::wstring>* warnings) {
    std::unordered_map<int32_t, int> byUid;
    byUid.reserve(p.tasks.size() * 2);
    for (size_t i = 0; i < p.tasks.size(); ++i) byUid[p.tasks[i].uid] = static_cast<int>(i);
    for (size_t s = 0; s < p.tasks.size(); ++s) {
        const Task& t = p.tasks[s];
        for (const Link& l : t.preds) {
            auto it = byUid.find(l.pred);
            if (it == byUid.end()) {
                if (warnings) warnings->push_back(L"Tarefa " + toWString(static_cast<long long>(s) + 1) + L": predecessora inexistente (uid " + toWString(l.pred) + L") ignorada");
                continue;
            }
            int pi = it->second;
            if (pi == static_cast<int>(s)) continue;
            if (t.summary || p.tasks[pi].summary) {
                if (warnings) warnings->push_back(L"Tarefa " + toWString(static_cast<long long>(s) + 1) + L": v\u00EDnculo com tarefa-resumo ignorado (n\u00E3o suportado nesta vers\u00E3o)");
                continue;
            }
            edges.push_back(Edge{ pi, static_cast<int>(s), l.type, l.lag });
        }
    }
}

// Ordem topológica (Kahn). Retorna false se houver ciclo; restantes recebem inCycle.
bool topoOrder(int n, const std::vector<Edge>& edges, const std::vector<bool>& active,
               std::vector<int>& order, std::vector<int>& indeg,
               std::vector<int>& succStart, std::vector<int>& succList) {
    indeg.assign(n, 0);
    succStart.assign(n + 1, 0);
    for (const auto& e : edges) { ++indeg[e.succ]; ++succStart[e.pred + 1]; }
    for (int i = 0; i < n; ++i) succStart[i + 1] += succStart[i];
    succList.assign(edges.size(), 0);
    std::vector<int> fill(succStart.begin(), succStart.end() - 1);
    for (size_t k = 0; k < edges.size(); ++k) succList[fill[edges[k].pred]++] = static_cast<int>(k);
    order.clear();
    std::vector<int> deg = indeg;
    std::vector<int> queue;
    int nActive = 0;
    for (int i = 0; i < n; ++i) if (active[i]) { ++nActive; if (deg[i] == 0) queue.push_back(i); }
    size_t head = 0;
    while (head < queue.size()) {
        int u = queue[head++];
        order.push_back(u);
        for (int k = succStart[u]; k < succStart[u + 1]; ++k) {
            int v = edges[succList[k]].succ;
            if (--deg[v] == 0) queue.push_back(v);
        }
    }
    indeg = deg;   // devolve graus restantes (>0 = no ciclo ou depois dele)
    return static_cast<int>(order.size()) == nActive;
}

} // namespace

bool wouldCreateCycle(const Project& p, int idx, const std::vector<Link>& newPreds) {
    Project q = p;
    q.tasks[idx].preds = newPreds;
    q.normalizeLevels();
    std::vector<Edge> edges;
    buildEdges(q, edges, nullptr);
    int n = static_cast<int>(q.tasks.size());
    std::vector<bool> active(n);
    for (int i = 0; i < n; ++i) active[i] = !q.tasks[i].summary;
    std::vector<int> order, indeg, ss, sl;
    return !topoOrder(n, edges, active, order, indeg, ss, sl);
}

ScheduleResult schedule(Project& p) {
    ScheduleResult res;
    p.normalizeLevels();
    const int n = static_cast<int>(p.tasks.size());
    for (auto& t : p.tasks) { t.inCycle = false; t.critical = false; if (t.duration < 0) t.duration = 0; }

    std::vector<Edge> edges;
    buildEdges(p, edges, &res.warnings);

    std::vector<bool> active(n);
    for (int i = 0; i < n; ++i) active[i] = !p.tasks[i].summary;

    std::vector<int> order, rest, succStart, succList;
    if (!topoOrder(n, edges, active, order, rest, succStart, succList)) {
        res.ok = false;
        // Tarefas no ciclo: as que sobraram e ainda alcançam a si mesmas. Aproximação: grau restante > 0
        // e pertencentes a uma componente fechada. Remove "caudas" (sucessoras do ciclo) repetidamente.
        std::vector<bool> left(n, false);
        for (int i = 0; i < n; ++i) left[i] = active[i] && rest[i] > 0;
        bool changed = true;
        while (changed) {
            changed = false;
            for (int i = 0; i < n; ++i) {
                if (!left[i]) continue;
                bool hasLeftSucc = false;
                for (int k = succStart[i]; k < succStart[i + 1]; ++k)
                    if (left[edges[succList[k]].succ]) { hasLeftSucc = true; break; }
                if (!hasLeftSucc) { left[i] = false; changed = true; }
            }
        }
        for (int i = 0; i < n; ++i) if (left[i]) { p.tasks[i].inCycle = true; res.cycle.push_back(i); }
        // Completa a ordem com as restantes, sem respeitar o ciclo, para ainda desenhar algo.
        std::vector<bool> inOrder(n, false);
        for (int i : order) inOrder[i] = true;
        for (int i = 0; i < n; ++i) if (active[i] && !inOrder[i]) order.push_back(i);
    }

    // Arestas de entrada por sucessora, na ordem dada.
    std::vector<int> predStart(n + 1, 0), predList(edges.size());
    for (const auto& e : edges) ++predStart[e.succ + 1];
    for (int i = 0; i < n; ++i) predStart[i + 1] += predStart[i];
    {
        std::vector<int> fill(predStart.begin(), predStart.end() - 1);
        for (size_t k = 0; k < edges.size(); ++k) predList[fill[edges[k].succ]++] = static_cast<int>(k);
    }

    // Passe para frente.
    std::vector<bool> done(n, false);
    for (int s : order) {
        Task& t = p.tasks[s];
        const int d = t.duration;
        Day es = p.start;
        bool fromFinish = false;
        if (t.snet && *t.snet > es) es = *t.snet;
        for (int k = predStart[s]; k < predStart[s + 1]; ++k) {
            const Edge& e = edges[predList[k]];
            if (!done[e.pred]) continue;   // só acontece em ciclo
            const Task& pt = p.tasks[e.pred];
            Day c = 0;
            switch (e.type) {
                case LinkType::FS: c = pt.ef + e.lag; break;
                case LinkType::SS: c = pt.es + e.lag; break;
                case LinkType::FF: c = pt.ef + e.lag - d; break;
                case LinkType::SF: c = pt.es + e.lag - d; break;
            }
            if (c > es || (c == es && !fromFinish && (e.type == LinkType::FS || e.type == LinkType::FF))) {
                fromFinish = e.type == LinkType::FS || e.type == LinkType::FF;
                es = c;
            }
        }
        t.msEnd = fromFinish;
        t.es = es;
        t.ef = es + d;
        done[s] = true;
    }

    // Término do projeto.
    Day finish = p.start;
    for (int i = 0; i < n; ++i) if (active[i] && p.tasks[i].ef > finish) finish = p.tasks[i].ef;
    p.finish = finish;

    // Passe para trás.
    for (int i = 0; i < n; ++i) if (active[i]) p.tasks[i].lf = finish;
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        int s = *it;
        Task& t = p.tasks[s];
        t.ls = t.lf - t.duration;
        for (int k = predStart[s]; k < predStart[s + 1]; ++k) {
            const Edge& e = edges[predList[k]];
            Task& pt = p.tasks[e.pred];
            Day c = 0;
            switch (e.type) {
                case LinkType::FS: c = t.ls - e.lag; break;
                case LinkType::SS: c = t.ls - e.lag + pt.duration; break;
                case LinkType::FF: c = t.lf - e.lag; break;
                case LinkType::SF: c = t.lf - e.lag + pt.duration; break;
            }
            if (c < pt.lf) pt.lf = c;
        }
    }
    for (int i = 0; i < n; ++i) {
        if (!active[i]) continue;
        Task& t = p.tasks[i];
        t.ls = t.lf - t.duration;
        t.totalFloat = t.ls - t.es;
        t.critical = res.ok && t.totalFloat <= 0;
        t.pctCalc = t.pct > 100 ? 100 : t.pct;
    }

    // Resumos, de baixo para cima: cada resumo agrega as filhas diretas (já agregadas).
    struct Acc { Day es, ef, ls, lf; int32_t fl; bool crit; bool cyc; double wsum; double w; double psum; int cnt; };
    for (int i = n - 1; i >= 0; --i) {
        Task& t = p.tasks[i];
        if (!t.summary) continue;
        Acc a{ INT32_MAX, INT32_MIN, INT32_MAX, INT32_MIN, INT32_MAX, false, false, 0, 0, 0, 0 };
        int end = p.subtreeEnd(i);
        for (int j = i + 1; j < end; ++j) {
            const Task& c = p.tasks[j];
            if (c.level != t.level + 1) continue;
            a.es = std::min(a.es, c.es); a.ef = std::max(a.ef, c.ef);
            a.ls = std::min(a.ls, c.ls); a.lf = std::max(a.lf, c.lf);
            a.fl = std::min(a.fl, c.totalFloat);
            a.crit = a.crit || c.critical;
            a.cyc = a.cyc || c.inCycle;
            double w = c.displayDuration();
            a.wsum += w * c.pctCalc; a.w += w; a.psum += c.pctCalc; ++a.cnt;
        }
        t.es = a.es; t.ef = a.ef; t.ls = a.ls; t.lf = a.lf;
        t.totalFloat = a.fl; t.critical = a.crit;
        double pc = a.w > 0 ? a.wsum / a.w : (a.cnt ? a.psum / a.cnt : 0);
        t.pctCalc = static_cast<uint8_t>(pc + 0.5);
    }
    return res;
}

} // namespace gantt
