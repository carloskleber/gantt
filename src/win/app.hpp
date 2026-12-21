// Estado global do programa: documento aberto, histórico e preferências de exibição.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "../core/model.hpp"
#include "../core/history.hpp"
#include "../core/schedule.hpp"
#include <string>
#include <vector>

namespace gantt {

struct App {
    HINSTANCE inst = nullptr;
    HWND main = nullptr, grid = nullptr, chart = nullptr, status = nullptr, toolbar = nullptr;

    Project proj;
    History hist;
    ScheduleResult sched;
    std::wstring path;                 // vazio = documento novo

    // Exibição (salvo em config.ini)
    std::vector<Col> cols { Col::Row, Col::Name, Col::Duration, Col::Start, Col::Finish, Col::Preds, Col::Resources, Col::Pct };
    int colWidth[static_cast<int>(Col::Count)] = { 36, 40, 240, 60, 84, 84, 96, 130, 60, 70, 84, 84, 70 };   // px a 96 DPI
    int zoom = 5;                      // índice em kZoomLevels
    bool showCritical = true;
    bool showBaseline = true;
    bool showLinks = true;
    bool showResources = true;
    int splitter = 560;                // largura da grade, px a 96 DPI
    std::vector<std::wstring> recent;

    // Seleção e rolagem (linhas)
    int curRow = 0, curCol = 1;        // curCol = índice em cols
    int anchorRow = 0;                 // início da seleção com Shift
    int topRow = 0;
    int chartScrollDay = 0;            // dia no canto esquerdo do gráfico

    std::wstring lastError;
    bool quiet = false;                // linha de comando: sem mensagens na tela

    int selFirst() const { return curRow < anchorRow ? curRow : anchorRow; }
    int selLast()  const { return curRow > anchorRow ? curRow : anchorRow; }
    int rows() const { return static_cast<int>(proj.tasks.size()); }

    // Grava o estado atual no histórico (chamar antes de alterar o projeto).
    void beginEdit() { hist.push(proj); }
    // Recalcula, atualiza janelas, título e barra de status.
    void changed();
    void recalc() { sched = schedule(proj); }
};

extern App g;

extern const double kZoomLevels[];
extern const int kZoomCount;

// Funções da janela principal usadas pelas outras partes.
void updateTitle();
void updateStatus();
void ensureRowVisible(int row);
void syncScroll();
void showError(const std::wstring& msg);
int  dpiOf(HWND w);
inline int scale(int v96, int dpi) { return MulDiv(v96, dpi, 96); }

} // namespace gantt
