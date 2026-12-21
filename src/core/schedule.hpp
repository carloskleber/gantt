// Cálculo do cronograma pelo método do caminho crítico (SDD §5.3), em dias corridos.
#pragma once
#include "model.hpp"
#include <string>
#include <vector>

namespace gantt {

struct ScheduleResult {
    bool ok = true;                  // false se houver ciclo
    std::vector<int> cycle;          // índices das tarefas envolvidas no ciclo
    std::vector<std::wstring> warnings;   // vínculos ignorados etc.
    std::wstring message() const;    // resumo para a barra de status
};

// Normaliza níveis, calcula ES/EF/LS/LF, folga, caminho crítico e resumos.
// Com ciclo, as tarefas recebem datas aproximadas (sem as restrições do ciclo) e inCycle = true.
ScheduleResult schedule(Project& p);

// Regras do MS Project para vínculos com tarefa-resumo: a sucessora-resumo só aceita TI e II, e um resumo
// não se vincula às próprias subtarefas. Requer a flag summary atualizada (normalizeLevels).
bool linkAllowed(const Project& p, int pred, int succ, LinkType type);

// true se acrescentar os vínculos dados à tarefa idx (substituindo os atuais) criaria um ciclo.
bool wouldCreateCycle(const Project& p, int idx, const std::vector<Link>& newPreds);

} // namespace gantt
