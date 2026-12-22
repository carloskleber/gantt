// Copiar e colar tabelas (texto separado por tabulações, como o Excel põe na área de transferência).
#pragma once
#include "model.hpp"
#include <string>
#include <vector>

namespace gantt {

using ClipRow = std::vector<std::wstring>;

// Separa linhas e células. Aceita célula entre aspas com quebra de linha ou tabulação (vira espaço).
// Linhas em branco no fim são descartadas.
std::vector<ClipRow> parseClip(const std::wstring& text);

// Linhas [first, last] com cabeçalho e as colunas dadas. Dias e % saem como número, para o Excel calcular.
std::wstring copyRows(const Project& p, int first, int last, const std::vector<Col>& cols);

struct PasteReport {
    int first = 0, last = -1;          // linhas afetadas
    int added = 0, updated = 0;
    int durationsFromDates = 0;        // duração da planilha diferente das datas: valem as datas
    int startsMoved = 0;               // início diferente do pedido (predecessora ou início do projeto)
    int blankRows = 0;
    int ignoredCols = 0;               // colunas com dados sem correspondente na grade
    std::vector<std::wstring> errors;  // células não aproveitadas
    bool needsAttention() const { return !errors.empty() || durationsFromDates || startsMoved || ignoredCols; }
    std::wstring summary() const;      // uma linha, para a barra de status
    std::wstring text() const;         // completo
};

// Cola a partir da linha 'row' e da coluna cols[col], sobrescrevendo; o que passar do fim vira tarefa nova.
// Se a primeira linha for um cabeçalho reconhecido, cada coluna vai para a sua, em qualquer ordem.
// Células inválidas são puladas e relatadas. Retorna false + err se não houver nada a colar (projeto intacto).
// Deixa o projeto calculado.
bool pasteClip(Project& p, int row, const std::vector<Col>& cols, int col, const std::wstring& text,
               PasteReport& rep, std::wstring& err);

// Datas como o Excel as mostra: dd/mm/aaaa, 5-jan-27, "seg 04/01/27", aaaa-mm-dd, com hora, ou número de série.
bool parseSheetDate(const std::wstring& text, Day& out, int refYear);

} // namespace gantt
