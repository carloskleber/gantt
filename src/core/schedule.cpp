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

// child = aresta da subtarefa para o seu resumo (o resumo só é conhecido depois das filhas).
struct Edge { int pred; int succ; LinkType type; int32_t lag; bool child; };

// Monta as arestas do grafo. Um vínculo com sucessora-resumo vale para cada folha dela; com
// predecessora-resumo, usa o início/término agregado do resumo. Vínculos inválidos viram avisos.
void buildEdges(const Project& p, std::vector<Edge>& edges, std::vector<std::wstring>* warnings) {
    std::unordered_map<int32_t, int> byUid;
    byUid.reserve(p.tasks.size() * 2);
    for (size_t i = 0; i < p.tasks.size(); ++i) byUid[p.tasks[i].uid] = static_cast<int>(i);
    std::vector<int> parents;
    for (int s = 0; s < static_cast<int>(p.tasks.size()); ++s) {
        const Task& t = p.tasks[s];
        parents.resize(static_cast<size_t>(t.level));      // níveis normalizados: sempre existe o pai
        if (!parents.empty()) edges.push_back(Edge{ s, parents.back(), LinkType::FF, 0, true });
        parents.push_back(s);
        for (const Link& l : t.preds) {
            auto it = byUid.find(l.pred);
            if (it == byUid.end()) {
                if (warnings) warnings->push_back(L"Tarefa " + toWString(s + 1ll) + L": predecessora inexistente (uid " + toWString(l.pred) + L") ignorada");
                continue;
            }
            int pi = it->second;
            if (pi == s) continue;
            if (!linkAllowed(p, pi, s, l.type)) {
                if (warnings) warnings->push_back(L"Tarefa " + toWString(s + 1ll) + L": v\u00EDnculo n\u00E3o permitido com tarefa-resumo ignorado");
                continue;
            }
            if (!t.summary) edges.push_back(Edge{ pi, s, l.type, l.lag, false });
            else for (int i = s + 1, end = p.subtreeEnd(s); i < end; ++i)
                if (!p.tasks[i].summary) edges.push_back(Edge{ pi, i, l.type, l.lag, false });
        }
    }
}

// Ordem topológica (Kahn). Retorna false se houver ciclo; restantes recebem inCycle.
bool topoOrder(int n, const std::vector<Edge>& edges,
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
    for (int i = 0; i < n; ++i) if (deg[i] == 0) queue.push_back(i);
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
    return static_cast<int>(order.size()) == n;
}

} // namespace

bool linkAllowed(const Project& p, int pred, int succ, LinkType type) {
    if (pred == succ) return false;
    const Task& t = p.tasks[succ];
    if (t.summary && type != LinkType::FS && type != LinkType::SS) return false;
    if (t.summary && pred > succ && pred < p.subtreeEnd(succ)) return false;
    if (p.tasks[pred].summary && succ > pred && succ < p.subtreeEnd(pred)) return false;
    return true;
}

bool wouldCreateCycle(const Project& p, int idx, const std::vector<Link>& newPreds) {
    Project q = p;
    q.tasks[idx].preds = newPreds;
    q.normalizeLevels();
    std::vector<Edge> edges;
    buildEdges(q, edges, nullptr);
    int n = static_cast<int>(q.tasks.size());
    std::vector<int> order, indeg, ss, sl;
    return !topoOrder(n, edges, order, indeg, ss, sl);
}

ScheduleResult schedule(Project& p) {
    ScheduleResult res;
    p.normalizeLevels();
    const int n = static_cast<int>(p.tasks.size());
    for (auto& t : p.tasks) { t.inCycle = false; t.critical = false; if (t.duration < 0) t.duration = 0; }

    std::vector<Edge> edges;
    buildEdges(p, edges, &res.warnings);

    std::vector<int> order, rest, succStart, succList;
    if (!topoOrder(n, edges, order, rest, succStart, succList)) {
        res.ok = false;
        // Tarefas no ciclo: as que sobraram e ainda alcançam a si mesmas. Aproximação: grau restante > 0
        // e pertencentes a uma componente fechada. Remove "caudas" (sucessoras do ciclo) repetidamente.
        std::vector<bool> left(n, false);
        for (int i = 0; i < n; ++i) left[i] = rest[i] > 0;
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
        for (int i = 0; i < n; ++i) if (!inOrder[i]) order.push_back(i);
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
        done[s] = true;
        if (t.summary) {                   // agrega as filhas já calculadas
            t.es = INT32_MAX; t.ef = INT32_MIN; t.msEnd = false;
            for (int k = predStart[s]; k < predStart[s + 1]; ++k) {
                const Task& c = p.tasks[edges[predList[k]].pred];
                if (!done[edges[predList[k]].pred]) continue;   // só acontece em ciclo
                t.es = std::min(t.es, c.es); t.ef = std::max(t.ef, c.ef);
            }
            if (t.es > t.ef) t.es = t.ef = p.start;
            continue;
        }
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
        // Restrição na mesma data do vínculo: vale o início do dia escolhido pelo usuário.
        t.msEnd = fromFinish && !(t.snet && *t.snet == es);
        t.es = es;
        t.ef = es + d;
    }

    // Término do projeto.
    Day finish = p.start;
    for (int i = 0; i < n; ++i) if (!p.tasks[i].summary && p.tasks[i].ef > finish) finish = p.tasks[i].ef;
    p.finish = finish;

    // Passe para trás. limF/limS: limites de término e de início impostos pelas sucessoras.
    std::vector<Day> limF(n, finish), limS(n, INT32_MAX);
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        int s = *it;
        Task& t = p.tasks[s];
        if (!t.summary) {
            t.lf = limS[s] == INT32_MAX ? limF[s] : std::min(limF[s], limS[s] + t.duration);
            t.ls = t.lf - t.duration;
        }
        for (int k = predStart[s]; k < predStart[s + 1]; ++k) {
            const Edge& e = edges[predList[k]];
            if (e.child) {                 // resumo repassa os limites; o de início, só a quem o define
                limF[e.pred] = std::min(limF[e.pred], limF[s]);
                if (p.tasks[e.pred].es == t.es) limS[e.pred] = std::min(limS[e.pred], limS[s]);
                continue;
            }
            switch (e.type) {
                case LinkType::FS: limF[e.pred] = std::min(limF[e.pred], t.ls - e.lag); break;
                case LinkType::SS: limS[e.pred] = std::min(limS[e.pred], t.ls - e.lag); break;
                case LinkType::FF: limF[e.pred] = std::min(limF[e.pred], t.lf - e.lag); break;
                case LinkType::SF: limS[e.pred] = std::min(limS[e.pred], t.lf - e.lag); break;
            }
        }
    }
    for (int i = 0; i < n; ++i) {
        Task& t = p.tasks[i];
        if (t.summary) continue;
        t.totalFloat = t.ls - t.es;
        t.critical = res.ok && t.totalFloat <= 0;
        t.pctCalc = t.pct > 100 ? 100 : t.pct;
    }

    // Resumos, de baixo para cima: cada resumo agrega as filhas diretas (já agregadas).
    struct Acc { Day es, ef, ls, lf, d0, d1; int32_t fl; bool crit; bool cyc; double wsum; double w; double psum; int cnt; };
    for (int i = n - 1; i >= 0; --i) {
        Task& t = p.tasks[i];
        if (!t.summary) continue;
        Acc a{ INT32_MAX, INT32_MIN, INT32_MAX, INT32_MIN, INT32_MAX, INT32_MIN, INT32_MAX, false, false, 0, 0, 0, 0 };
        int end = p.subtreeEnd(i);
        for (int j = i + 1; j < end; ++j) {
            const Task& c = p.tasks[j];
            if (c.level != t.level + 1) continue;
            a.es = std::min(a.es, c.es); a.ef = std::max(a.ef, c.ef);
            a.ls = std::min(a.ls, c.ls); a.lf = std::max(a.lf, c.lf);
            a.d0 = std::min(a.d0, c.displayStart()); a.d1 = std::max(a.d1, c.displayFinish());
            a.fl = std::min(a.fl, c.totalFloat);
            a.crit = a.crit || c.critical;
            a.cyc = a.cyc || c.inCycle;
            double w = c.displayDuration();
            a.wsum += w * c.pctCalc; a.w += w; a.psum += c.pctCalc; ++a.cnt;
        }
        t.es = a.es; t.ef = a.ef; t.ls = a.ls; t.lf = a.lf;
        t.sumStart = a.d0; t.sumFinish = a.d1;
        t.totalFloat = a.fl; t.critical = a.crit;
        double pc = a.w > 0 ? a.wsum / a.w : (a.cnt ? a.psum / a.cnt : 0);
        t.pctCalc = static_cast<uint8_t>(pc + 0.5);
    }
    p.lastDay = p.start;
    for (const auto& t : p.tasks) p.lastDay = std::max(p.lastDay, t.displayFinish());
    return res;
}

} // namespace gantt
