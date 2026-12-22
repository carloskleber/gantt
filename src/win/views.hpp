// Janelas filhas: grade editável e gráfico de Gantt; visualização prévia; diálogos; configuração.
#pragma once
#include "app.hpp"
#include <functional>

namespace gantt {

// Medidas de tela (px96) comuns à grade e ao gráfico.
constexpr int kRowH96 = 22;
constexpr int kHeaderH96 = 40;

bool registerGridClass(HINSTANCE inst);
bool registerChartClass(HINSTANCE inst);
bool registerPreviewClass(HINSTANCE inst);

int  visibleRows();                     // linhas inteiras visíveis abaixo do cabeçalho
void scrollRowsTo(int top);
void gridBeginEdit(const wchar_t* initial);   // F2 (nullptr) ou caractere digitado
void gridCancelEdit();
void gridCommitEdit();               // confirma a célula em edição, se houver
bool gridIsEditing();
void gridCopy();                        // linhas selecionadas, ou só a célula atual se for uma linha
void gridPaste();                       // tabela da área de transferência, a partir da célula atual
bool gridCanPaste();
void chartScrollToRow(int row);         // traz a barra da tarefa para a vista

// Aplica uma alteração numa cópia; se fn retornar true, grava histórico e troca o projeto.
bool tryEdit(const std::function<bool(Project&)>& fn);

// Diálogos (dialogs.cpp)
bool projectDialog(HWND owner);
bool taskDialog(HWND owner, int row);
bool pageSetupDialog(HWND owner);
bool resourcesDialog(HWND owner);

// Impressão (print.cpp)
void showPreview(HWND owner);
void printProject(HWND owner);
bool printToPdf(const std::wstring& output);   // sem diálogos

// Configuração (config.cpp)
void loadConfig();
void saveConfig();
void addRecent(const std::wstring& path);

// Arquivos (main.cpp)
bool openFile(const std::wstring& path);

} // namespace gantt
