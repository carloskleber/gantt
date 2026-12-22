// Exportação para um único arquivo HTML, sem dependências externas: grade e gráfico com rolagem e zoom.
#pragma once
#include "model.hpp"
#include <string>
#include <vector>

namespace gantt {

// O arquivo mostra o que está na tela: o que estiver desligado aqui não é gravado nele.
struct HtmlOptions {
    std::vector<Col> cols;
    std::vector<int> colWidths;        // px, uma por coluna
    int gridWidth = 560;               // posição inicial do divisor, px
    std::vector<double> zoomLevels;    // px por dia
    int zoom = 0;                      // índice inicial em zoomLevels
    bool critical = true, baseline = true, links = true, resources = true;
};

// Requer o projeto já calculado por schedule(). Retorna o documento em UTF-8.
std::string writeHtml(const Project& p, const HtmlOptions& o);

} // namespace gantt
