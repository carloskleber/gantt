// Modelo de dados do cronograma (SDD §5.2).
#pragma once
#include "color.hpp"
#include "date.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gantt {

enum class LinkType : uint8_t { FS, SS, FF, SF };   // TI, II, TT, IT

// Vínculo com a predecessora. pred = uid da predecessora (estável quando linhas mudam de lugar).
struct Link {
    int32_t  pred = 0;
    LinkType type = LinkType::FS;
    int32_t  lag  = 0;           // dias; negativo = antecipação
    bool operator==(const Link&) const = default;
};

// Recurso do projeto (quem executa). uid só vale na memória; o arquivo usa o nome.
struct Resource {
    int32_t uid = 0;
    std::wstring name;
    std::vector<std::wstring> extra;   // campos extras do arquivo, preservados
};

struct Assignment {
    int32_t res = 0;             // uid do recurso
    int32_t units = 100;         // % de dedicação, como no MS Project
    bool operator==(const Assignment&) const = default;
};

struct Task {
    int32_t uid = 0;
    std::wstring name;
    int16_t level = 0;                 // 0 = topo
    int32_t duration = 1;              // dias corridos; 0 = marco; ignorado em resumo
    std::optional<Day> snet;           // "não iniciar antes de"
    std::vector<Link> preds;
    std::vector<Assignment> assigned;
    uint8_t pct = 0;                   // 0..100
    std::optional<Day> blStart, blFinish;   // linha de base (término inclusivo, como exibido)
    std::wstring notes;
    std::optional<Rgb> color;          // cor da barra; vazio = automática
    std::vector<std::wstring> extra;   // campos extras do arquivo, preservados

    // Calculados por schedule(). Término exclusivo: ef = es + duração.
    Day es = 0, ef = 0, ls = 0, lf = 0;
    int32_t totalFloat = 0;
    bool critical = false;
    bool summary = false;
    bool inCycle = false;
    uint8_t pctCalc = 0;               // % exibido (média ponderada em resumos)
    bool msEnd = false;                // marco preso ao término de uma predecessora (exibe o dia anterior)

    Day sumStart = 0, sumFinish = 0;   // resumo: menor início e maior término exibidos das subtarefas

    bool isMilestone() const { return !summary && duration == 0; }
    int32_t displayDuration() const { return summary ? ef - es : duration; }
    // Marco após TI/TT fica no fim do dia da predecessora, como no MS Project.
    Day displayStart() const { return summary ? sumStart : (isMilestone() && msEnd) ? es - 1 : es; }
    // Último dia de trabalho (inclusivo), como no MS Project; marco mostra o próprio dia.
    Day displayFinish() const { return summary ? sumFinish : ef > es ? ef - 1 : displayStart(); }
};

enum class Paper : uint8_t { A4, A3, Letter };

// Identificadores de coluna da grade (também usados no arquivo, campo "colunas").
enum class Col : uint8_t { Row, Uid, Name, Duration, Start, Finish, Preds, Resources, Pct, Float, BlStart, BlFinish, Variance, Count };

struct PrintSettings {
    Paper paper = Paper::A4;
    bool landscape = true;
    std::vector<Col> columns { Col::Row, Col::Name, Col::Duration, Col::Start, Col::Finish };
    int pagesWide = 1;                  // 0 = sem ajuste (escala 100%, várias faixas)
    std::optional<Day> from, to;        // intervalo de datas impresso; vazio = projeto inteiro
    bool showCritical = true;
    bool showBaseline = true;
    bool showLinks = true;
    bool showResources = true;          // nomes dos recursos ao lado das barras
    std::vector<std::pair<std::wstring, std::wstring>> extra;   // chaves desconhecidas
};

struct RawSection {
    std::wstring name;
    std::vector<std::wstring> lines;
};

struct Project {
    std::wstring name, client;
    Day start = 0;
    std::optional<Day> statusDate;
    std::vector<Task> tasks;
    std::vector<Resource> resources;
    PrintSettings print;
    std::vector<std::pair<std::wstring, std::wstring>> extraProject;   // chaves desconhecidas em [projeto]
    std::vector<RawSection> extraSections;                              // seções desconhecidas

    // Calculado
    Day finish = 0;          // término exclusivo do projeto
    Day lastDay = 0;         // último dia, como exibido

    int32_t nextUid() const;
    int indexOfUid(int32_t uid) const;     // -1 se não existe
    // Fim (exclusivo) do bloco da tarefa i com suas descendentes.
    int subtreeEnd(int i) const;
    // Recalcula a flag summary a partir dos níveis e normaliza níveis inválidos.
    void normalizeLevels();
};

const wchar_t* colKey(Col c);        // nome no arquivo
const wchar_t* colTitle(Col c);      // título na grade
bool colFromKey(const std::wstring& key, Col& out);

} // namespace gantt
