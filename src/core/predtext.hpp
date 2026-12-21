// Texto de predecessoras no estilo do MS Project: "3", "3TI", "5II+2d", "7TT-1d", separados por ';'.
// Aceita também os códigos em inglês (FS, SS, FF, SF) e ',' como separador.
#pragma once
#include "model.hpp"
#include <string>
#include <vector>

namespace gantt {

// ref = número de linha (grade) ou uid (arquivo), conforme quem chama.
struct PredRef {
    int32_t  ref = 0;
    LinkType type = LinkType::FS;
    int32_t  lag = 0;
};

// Retorna false e preenche err (mensagem em português) se houver erro.
bool parsePreds(const std::wstring& text, std::vector<PredRef>& out, std::wstring& err);
std::wstring formatPreds(const std::vector<PredRef>& refs);
const wchar_t* linkTypeCode(LinkType t);   // "TI", "II", "TT", "IT"

} // namespace gantt
