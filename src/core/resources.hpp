// Recursos (responsáveis) e atribuições, com a mesma notação do MS Project: "Ana;Pedro[50%]".
#pragma once
#include "model.hpp"
#include <string>

namespace gantt {

// Troca os caracteres reservados pela notação (; [ ]) e quebras de linha.
std::wstring cleanResourceName(const std::wstring& name);
int findResource(const Project& p, const std::wstring& name);        // índice (sem diferenciar maiúsculas) ou -1
int32_t addResource(Project& p, const std::wstring& name);           // uid do existente ou do novo
bool renameResource(Project& p, int32_t uid, const std::wstring& name, std::wstring& err);
void removeResource(Project& p, int32_t uid);                        // remove também das tarefas
void assignResource(Task& t, int32_t uid, int units);                // sem duplicar

std::wstring resourcesText(const Project& p, const Task& t);
// Recursos ainda não cadastrados são criados, como no MS Project.
bool setResourcesFromText(Project& p, int row, const std::wstring& text, std::wstring& err);

} // namespace gantt
