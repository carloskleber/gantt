// Comandos de edição sobre o projeto. Não gravam histórico nem recalculam: quem chama faz isso.
// Linhas (row) são índices 0-based em Project::tasks; a grade exibe row + 1.
#pragma once
#include "model.hpp"
#include "predtext.hpp"
#include <string>

namespace gantt {

int  insertTask(Project& p, int at, const std::wstring& name);    // retorna o índice inserido
// Exclui as linhas [first, last] e as subtarefas delas. Remove vínculos para as excluídas.
void deleteTasks(Project& p, int first, int last);
int  moveUp(Project& p, int i);       // move a tarefa com suas filhas; retorna novo índice ou -1
int  moveDown(Project& p, int i);
bool canIndent(const Project& p, int first);
bool indent(Project& p, int first, int last);
bool canOutdent(const Project& p, int first, int last);
bool outdent(Project& p, int first, int last);
void setBaseline(Project& p);         // copia início/término calculados para a linha de base
void clearBaseline(Project& p);
// Cor da barra nas linhas [first, last]; vazio volta à automática. false se nada mudou.
bool setColor(Project& p, int first, int last, std::optional<Rgb> color);

bool isReadOnly(const Project& p, int row, Col c);
std::wstring cellText(const Project& p, int row, Col c);
// Interpreta o texto digitado na célula. false + err (português) se inválido; o projeto fica intacto.
bool setCell(Project& p, int row, Col c, const std::wstring& text, std::wstring& err);

// Predecessoras com números de linha, como mostradas na grade.
std::wstring predsText(const Project& p, int row);
bool setPredsFromText(Project& p, int row, const std::wstring& text, std::wstring& err);

// Converte números de linha em vínculos, validando-os (menos ciclos). false + err se inválido.
bool linksFromRefs(const Project& p, int row, const std::vector<PredRef>& refs, std::vector<Link>& links, std::wstring& err);

bool parseDuration(const std::wstring& text, int& days);

} // namespace gantt
