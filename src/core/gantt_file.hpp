// Formato nativo .gantt (SDD §6): texto UTF-8, uma tarefa por linha, campos separados por '|'.
#pragma once
#include "model.hpp"
#include <string>

namespace gantt {

struct ParseError {
    int line = 0;       // 1-based
    int column = 0;     // 1-based
    std::wstring message;
    std::wstring text() const;   // "linha L, coluna C: mensagem"
};

// Lê o conteúdo (bytes UTF-8, com ou sem BOM). Retorna false e preenche err em caso de erro.
bool readGantt(const std::string& utf8, Project& out, ParseError& err);
// Gera o conteúdo UTF-8 sem BOM, com fim de linha CRLF (crlf = true) ou LF.
std::string writeGantt(const Project& p, bool crlf = true);

} // namespace gantt
