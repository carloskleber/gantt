// Desenho da grade e do gráfico num HDC qualquer (tela, visualização prévia ou impressora).
// Todas as medidas são dadas em "px96" (pixels a 96 DPI) e multiplicadas por k no dispositivo.
#pragma once
#include "app.hpp"

namespace gantt {

struct RenderOpts {
    const Project* p = nullptr;
    std::vector<Col> cols;
    std::vector<int> colW96;
    double k = 1.0;              // pixels do dispositivo por px96
    int rowH96 = 22;
    int headerH96 = 40;
    double pxPerDay96 = 8;
    bool critical = true, baseline = true, links = true, resources = true;
    bool print = false;          // sem seleção nem foco
    int selFirst = -1, selLast = -1, curRow = -1, curCol = -1;
    bool focus = false;
};

class Renderer {
public:
    Renderer(HDC dc, const RenderOpts& o);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    int px(double v96) const;
    int gridWidth96() const;

    void gridHeader(int x, int y);
    void gridRows(int x, int y, int first, int count);
    // Gráfico: dayAtX = dia no ponto x (pode ser fracionário via deslocamento em px).
    void chartHeader(int x, int y, int width, Day dayAtX);
    void chartRows(int x, int y, int width, int first, int count, Day dayAtX);

    // Legenda horizontal (rodapé da impressão). Retorna a largura usada.
    int legend(int x, int y);

private:
    HDC dc_;
    const RenderOpts& o_;
    HFONT font_, bold_, small_;
    HGDIOBJ oldFont_;
    int rowH_, headerH_;
    std::vector<std::pair<COLORREF, HBRUSH>> brushes_;

    int dayX(int x, Day dayAtX, Day d) const;
    void text(const std::wstring& s, RECT r, UINT fmt, HFONT f, COLORREF c);
    void fill(RECT r, COLORREF c);
    void frame(RECT r, COLORREF c);
    HBRUSH brush(COLORREF c);
    void poly(const POINT* pts, int n, COLORREF c);
    void hline(int x0, int x1, int y, COLORREF c);
    void vline(int x, int y0, int y1, COLORREF c);
    void bar(const Task& t, RECT row, int x0, int x1, int xDone);
    void arrowLink(POINT from, bool fromRight, POINT to, bool toLeft, COLORREF c);
};

// Escalas de tempo: nomes de mês em português.
const wchar_t* monthName(int m);
const wchar_t* monthAbbr(int m);

} // namespace gantt
