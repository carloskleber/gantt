// Janela do gráfico de Gantt: escala de tempo, barras, rolagem e zoom.
#include "app.hpp"
#include "views.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <cmath>

namespace gantt {

namespace {
int k96(int v) { return scale(v, dpiOf(g.chart)); }
double ppd() { return kZoomLevels[g.zoom] * dpiOf(g.chart) / 96.0; }

void dayRange(Day& lo, Day& hi) {
    lo = g.proj.start; hi = std::max(g.proj.finish, g.proj.start + 1);
    for (const auto& t : g.proj.tasks) {
        lo = std::min(lo, t.es); hi = std::max(hi, t.ef);
        if (t.blStart) lo = std::min(lo, *t.blStart);
        if (t.blFinish) hi = std::max(hi, *t.blFinish + 1);
    }
    if (g.proj.statusDate) { lo = std::min(lo, *g.proj.statusDate); hi = std::max(hi, *g.proj.statusDate + 1); }
    lo -= 30; hi += 60;
}

void paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc; GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, std::max<LONG>(1, rc.right), std::max<LONG>(1, rc.bottom));
    HGDIOBJ ob = SelectObject(mem, bmp);
    FillRect(mem, &rc, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    RenderOpts o;
    o.p = &g.proj;
    o.k = dpiOf(hwnd) / 96.0;
    o.rowH96 = kRowH96;
    o.headerH96 = kHeaderH96;
    o.pxPerDay96 = kZoomLevels[g.zoom];
    o.critical = g.showCritical;
    o.baseline = g.showBaseline;
    o.links = g.showLinks;
    o.resources = g.showResources;
    o.selFirst = g.selFirst();
    o.selLast = g.selLast();
    {
        Renderer r(mem, o);
        int hh = k96(kHeaderH96), rh = k96(kRowH96);
        int vis = (rc.bottom - hh) / std::max(1, rh) + 2;
        r.chartRows(0, hh, rc.right, g.topRow, vis, g.chartScrollDay);
        r.chartHeader(0, 0, rc.right, g.chartScrollDay);
    }
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

void hscrollTo(int day) {
    Day lo, hi; dayRange(lo, hi);
    RECT rc; GetClientRect(g.chart, &rc);
    int page = static_cast<int>(rc.right / ppd());
    day = std::clamp(day, static_cast<int>(lo), std::max(static_cast<int>(lo), static_cast<int>(hi) - page));
    if (day == g.chartScrollDay) return;
    g.chartScrollDay = day;
    syncScroll();
    InvalidateRect(g.chart, nullptr, FALSE);
}

int rowAtY(int y) {
    return g.topRow + (y - k96(kHeaderH96)) / std::max(1, k96(kRowH96));
}

LRESULT CALLBACK chartProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: paint(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: syncScroll(); InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_VSCROLL: {
        SCROLLINFO si{ sizeof(si), SIF_ALL };
        GetScrollInfo(hwnd, SB_VERT, &si);
        int top = g.topRow;
        switch (LOWORD(wp)) {
            case SB_LINEUP: --top; break;
            case SB_LINEDOWN: ++top; break;
            case SB_PAGEUP: top -= static_cast<int>(si.nPage); break;
            case SB_PAGEDOWN: top += static_cast<int>(si.nPage); break;
            case SB_THUMBTRACK: case SB_THUMBPOSITION: top = si.nTrackPos; break;
            case SB_TOP: top = 0; break;
            case SB_BOTTOM: top = g.rows(); break;
        }
        scrollRowsTo(top);
        return 0;
    }
    case WM_HSCROLL: {
        SCROLLINFO si{ sizeof(si), SIF_ALL };
        GetScrollInfo(hwnd, SB_HORZ, &si);
        int d = g.chartScrollDay;
        int step = std::max(1, static_cast<int>(k96(40) / ppd()));
        switch (LOWORD(wp)) {
            case SB_LINELEFT: d -= step; break;
            case SB_LINERIGHT: d += step; break;
            case SB_PAGELEFT: d -= static_cast<int>(si.nPage); break;
            case SB_PAGERIGHT: d += static_cast<int>(si.nPage); break;
            case SB_THUMBTRACK: case SB_THUMBPOSITION: d = si.nTrackPos; break;
        }
        hscrollTo(d);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (LOWORD(wp) & MK_CONTROL) {
            POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            ScreenToClient(hwnd, &pt);
            SendMessageW(g.main, WM_COMMAND, delta > 0 ? 1304 /*ID_VIEW_ZOOMIN*/ : 1305, 0);
        } else if (LOWORD(wp) & MK_SHIFT) {
            hscrollTo(g.chartScrollDay - static_cast<int>(delta / WHEEL_DELTA * k96(80) / ppd()));
        } else {
            scrollRowsTo(g.topRow - delta * 3 / WHEEL_DELTA);
        }
        return 0;
    }
    case WM_MOUSEHWHEEL:
        hscrollTo(g.chartScrollDay + static_cast<int>(GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * k96(80) / ppd()));
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
        int y = static_cast<short>(HIWORD(lp));
        SetFocus(g.grid);
        if (y < k96(kHeaderH96)) return 0;
        int row = std::clamp(rowAtY(y), 0, g.rows());
        g.curRow = g.anchorRow = row;
        InvalidateRect(g.grid, nullptr, FALSE);
        InvalidateRect(hwnd, nullptr, FALSE);
        if (msg == WM_LBUTTONDBLCLK && row < g.rows()) taskDialog(g.main, row);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
} // namespace

void syncScroll() {
    if (!g.chart) return;
    int vis = visibleRows();
    int maxTop = std::max(0, g.rows() + 1 - vis);
    if (g.topRow > maxTop) g.topRow = maxTop;
    SCROLLINFO si{ sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL };
    si.nMin = 0;
    si.nMax = g.rows();
    si.nPage = static_cast<UINT>(vis);
    si.nPos = g.topRow;
    SetScrollInfo(g.chart, SB_VERT, &si, TRUE);

    Day lo, hi; dayRange(lo, hi);
    RECT rc; GetClientRect(g.chart, &rc);
    int page = std::max(1, static_cast<int>(rc.right / ppd()));
    lo = std::min<Day>(lo, g.chartScrollDay);
    hi = std::max<Day>(hi, g.chartScrollDay + page);
    SCROLLINFO h{ sizeof(h), SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL };
    h.nMin = lo;
    h.nMax = hi;
    h.nPage = static_cast<UINT>(page);
    h.nPos = g.chartScrollDay;
    SetScrollInfo(g.chart, SB_HORZ, &h, TRUE);
}

void chartScrollToRow(int row) {
    if (row < 0 || row >= g.rows()) return;
    ensureRowVisible(row);
    hscrollTo(g.proj.tasks[row].es - 2);
}

bool registerChartClass(HINSTANCE inst) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = chartProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"GanttChart";
    return RegisterClassExW(&wc) != 0;
}

} // namespace gantt
