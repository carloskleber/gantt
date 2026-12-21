// Importação do XML do MS Project (MSPDI). Mapeamento e regras no SDD §9.
#pragma once
#include "model.hpp"
#include <string>
#include <vector>

namespace gantt {

struct ImportReport {
    int tasks = 0, resources = 0, links = 0;
    std::vector<std::wstring> notes;    // o que foi convertido, ajustado ou ignorado
    std::wstring text() const;
};

bool looksLikeXml(const std::string& bytes);
bool looksLikeMpp(const std::string& bytes);     // arquivo OLE composto (.mpp binário)

// Lê o conteúdo do .xml. As datas de cada tarefa são mantidas; a duração passa a dias corridos.
bool importMspdi(const std::string& bytes, Project& out, ImportReport& rep, std::wstring& err);

} // namespace gantt
