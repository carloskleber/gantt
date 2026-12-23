#include "renderer.hpp"
#include "../core/edit.hpp"
#include "../core/resources.hpp"
#include "../core/text.hpp"
#include <algorithm>
#include <cmath>

namespace gantt {

namespace {
const COLORREF kGridLine   = RGB(218, 220, 224);
const COLORREF kHeaderBg   = RGB(240, 241, 243);
const COLORREF kHeaderLine = RGB(190, 193, 198);
const COLORREF kText       = RGB(20, 20, 20);
const COLORREF kGrayText   = RGB(110, 110, 110);
const COLORREF kSelBg      = RGB(204, 228, 247);
const COLORREF kCurBorder  = RGB(0, 100, 190);
const COLORREF kBar        = RGB(91, 141, 214);
const COLORREF kBarDone    = RGB(38, 82, 150);
const COLORREF kCrit       = RGB(222, 82, 70);
const COLORREF kCritDone   = RGB(150, 30, 25);
const COLORREF kBaseline   = RGB(170, 170, 170);
const COLORREF kSummary    = RGB(30, 30, 30);
const COLORREF kLink       = RGB(70, 70, 70);
const COLORREF kWeekend    = RGB(246, 246, 246);
const COLORREF kStatus     = RGB(0, 150, 80);
const COLORREF kCycle      = RGB(230, 120, 0);

COLORREF colorRef(Rgb c) { return RGB(c >> 16 & 255, c >> 8 & 255, c & 255); }

const wchar_t* kMonths[12] = { L"janeiro", L"fevereiro", L"mar\u00E7o", L"abril", L"maio", L"junho",
                               L"julho", L"agosto", L"setembro", L"outubro", L"novembro", L"dezembro" };
const wchar_t* kMonAbbr[12] = { L"jan", L"fev", L"mar", L"abr", L"mai", L"jun", L"jul", L"ago", L"set", L"out", L"nov", L"dez" };

HFONT makeFont(double k, int px96, bool bold) {
    return CreateFontW(-std::max(1, static_cast<int>(std::lround(px96 * k))), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL,
                       0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       VARIABLE_PITCH | FF_SWISS, L"Segoe UI");
}

enum class Unit { Day, Week, Month, Quarter, Year };

Day unitStart(Unit u, Day d) {
    Civil c = civilFromDays(d);
    switch (u) {
        case Unit::Day: return d;
        case Unit::Week: return d - (weekday(d) + 6) % 7;     // segunda-feira
        case Unit::Month: return daysFromCivil(c.y, c.m, 1);
        case Unit::Quarter: return daysFromCivil(c.y, ((c.m - 1) / 3) * 3 + 1, 1);
        case Unit::Year: return daysFromCivil(c.y, 1, 1);
    }
    return d;
}

Day unitNext(Unit u, Day d) {
    Civil c = civilFromDays(d);
    switch (u) {
        case Unit::Day: return d + 1;
        case Unit::Week: return d + 7;
        case Unit::Month: return c.m == 12 ? daysFromCivil(c.y + 1, 1, 1) : daysFromCivil(c.y, c.m + 1, 1);
        case Unit::Quarter: { int m = c.m + 3; return m > 12 ? daysFromCivil(c.y + 1, m - 12, 1) : daysFromCivil(c.y, m, 1); }
        case Unit::Year: return daysFromCivil(c.y + 1, 1, 1);
    }
    return d + 1;
}

std::wstring unitLabel(Unit u, Day d, bool longForm) {
    Civil c = civilFromDays(d);
    switch (u) {
        case Unit::Day: return toWString(c.d);
        case Unit::Week: return toWString(c.d) + L"/" + toWString(c.m);
        case Unit::Month: return longForm ? std::wstring(kMonths[c.m - 1]) + L" " + toWString(c.y) : std::wstring(kMonAbbr[c.m - 1]);
        case Unit::Quarter: return L"T" + toWString((c.m - 1) / 3 + 1);
        case Unit::Year: return toWString(c.y);
    }
    return L"";
}

void tiersFor(double ppd, Unit& top, Unit& bottom) {
    if (ppd >= 14) { top = Unit::Month; bottom = Unit::Day; }
    else if (ppd >= 3) { top = Unit::Month; bottom = Unit::Week; }
    else if (ppd >= 0.8) { top = Unit::Year; bottom = Unit::Month; }
    else { top = Unit::Year; bottom = Unit::Quarter; }
}
} // namespace

const wchar_t* monthName(int m) { return kMonths[m - 1]; }
const wchar_t* monthAbbr(int m) { return kMonAbbr[m - 1]; }

Renderer::Renderer(HDC dc, const RenderOpts& o) : dc_(dc), o_(o) {
    font_ = makeFont(o.k, 12, false);
    bold_ = makeFont(o.k, 12, true);
    small_ = makeFont(o.k, 11, false);
    oldFont_ = SelectObject(dc_, font_);
    SetBkMode(dc_, TRANSPARENT);
    rowH_ = px(o.rowH96);
    headerH_ = px(o.headerH96);
}

Renderer::~Renderer() {
    SelectObject(dc_, oldFont_);
    DeleteObject(font_); DeleteObject(bold_); DeleteObject(small_);
    for (const auto& b : brushes_) DeleteObject(b.second);
}

int Renderer::px(double v96) const { return static_cast<int>(std::lround(v96 * o_.k)); }

int Renderer::gridWidth96() const {
    int w = 0;
    for (int v : o_.colW96) w += v;
    return w;
}

void Renderer::text(const std::wstring& s, RECT r, UINT fmt, HFONT f, COLORREF c) {
    SelectObject(dc_, f);
    SetTextColor(dc_, c);
    DrawTextW(dc_, s.c_str(), static_cast<int>(s.size()), &r, fmt | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER);
}

void Renderer::fill(RECT r, COLORREF c) {
    FillRect(dc_, &r, brush(c));
}

void Renderer::frame(RECT r, COLORREF c) {
    FrameRect(dc_, &r, brush(c));
}

// Pincéis reais, um por cor. DC_BRUSH/DC_PEN não servem: ao imprimir, a cor de SetDCBrushColor não é
// registrada no spool e tudo sai com a mesma cor (era o "fundo cinza" no PDF).
HBRUSH Renderer::brush(COLORREF c) {
    for (const auto& b : brushes_) if (b.first == c) return b.second;
    brushes_.emplace_back(c, CreateSolidBrush(c));
    return brushes_.back().second;
}

void Renderer::poly(const POINT* pts, int n, COLORREF c) {
    HPEN pen = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ op = SelectObject(dc_, pen);
    HGDIOBJ ob = SelectObject(dc_, brush(c));
    Polygon(dc_, pts, n);
    SelectObject(dc_, ob);
    SelectObject(dc_, op);
    DeleteObject(pen);
}

void Renderer::hline(int x0, int x1, int y, COLORREF c) {
    int t = std::max(1, px(0.75));
    fill(RECT{ x0, y, x1, y + t }, c);
}

void Renderer::vline(int x, int y0, int y1, COLORREF c) {
    int t = std::max(1, px(0.75));
    fill(RECT{ x, y0, x + t, y1 }, c);
}

// ---------------------------------------------------------------- grade

void Renderer::gridHeader(int x, int y) {
    int cx = x;
    for (size_t i = 0; i < o_.cols.size(); ++i) {
        int w = px(o_.colW96[i]);
        RECT r{ cx, y, cx + w, y + headerH_ };
        fill(r, kHeaderBg);
        vline(cx + w - std::max(1, px(0.75)), y, y + headerH_, kHeaderLine);
        RECT tr{ r.left + px(4), r.top, r.right - px(4), r.bottom };
        text(colTitle(o_.cols[i]), tr, DT_CENTER | DT_END_ELLIPSIS, bold_, kText);
        cx += w;
    }
    hline(x, cx, y + headerH_ - std::max(1, px(0.75)), kHeaderLine);
}

void Renderer::gridRows(int x, int y, int first, int count) {
    const Project& p = *o_.p;
    int n = static_cast<int>(p.tasks.size());
    int totalW = px(gridWidth96());
    for (int r = first; r < first + count && r < n; ++r) {
        const Task& t = p.tasks[r];
        int ry = y + (r - first) * rowH_;
        bool sel = !o_.print && r >= o_.selFirst && r <= o_.selLast;
        RECT rowRect{ x, ry, x + totalW, ry + rowH_ };
        fill(rowRect, sel ? kSelBg : RGB(255, 255, 255));
        int cx = x;
        for (size_t i = 0; i < o_.cols.size(); ++i) {
            Col c = o_.cols[i];
            int w = px(o_.colW96[i]);
            RECT cell{ cx, ry, cx + w, ry + rowH_ };
            if (c == Col::Row) fill(cell, sel ? RGB(180, 210, 236) : kHeaderBg);
            std::wstring s = cellText(p, r, c);
            UINT fmt = DT_LEFT;
            switch (c) {
                case Col::Row: case Col::Start: case Col::Finish: case Col::BlStart: case Col::BlFinish: fmt = DT_CENTER; break;
                case Col::Uid: case Col::Duration: case Col::Pct: case Col::Float: case Col::Variance: fmt = DT_RIGHT; break;
                default: break;
            }
            int indent = (c == Col::Name) ? px(14.0 * t.level) : 0;
            RECT tr{ cell.left + px(4) + indent, cell.top, cell.right - px(4), cell.bottom };
            COLORREF col = kText;
            if (t.inCycle && c == Col::Name) col = kCycle;
            else if (c == Col::Row || isReadOnly(p, r, c)) col = (c == Col::Name) ? kText : (t.summary ? kText : kGrayText);
            if (c == Col::Duration || c == Col::Start || c == Col::Finish || c == Col::Pct) col = kText;
            HFONT f = (t.summary && (c == Col::Name || c == Col::Duration || c == Col::Start || c == Col::Finish || c == Col::Pct)) ? bold_ : font_;
            text(s, tr, fmt | DT_END_ELLIPSIS, f, col);
            vline(cx + w - std::max(1, px(0.75)), ry, ry + rowH_, kGridLine);
            if (!o_.print && o_.focus && r == o_.curRow && static_cast<int>(i) == o_.curCol) {
                RECT fr = cell;
                int b = std::max(2, px(2));
                for (int k = 0; k < b; ++k) { frame(fr, kCurBorder); InflateRect(&fr, -1, -1); }
            }
            cx += w;
        }
        hline(x, x + totalW, ry + rowH_ - std::max(1, px(0.75)), kGridLine);
    }
}

// ---------------------------------------------------------------- gráfico

int Renderer::dayX(int x, Day dayAtX, Day d) const {
    return x + static_cast<int>(std::lround((d - dayAtX) * o_.pxPerDay96 * o_.k));
}

void Renderer::chartHeader(int x, int y, int width, Day dayAtX) {
    Unit top, bottom;
    tiersFor(o_.pxPerDay96, top, bottom);
    double ppd = o_.pxPerDay96 * o_.k;
    Day d0 = dayAtX - 1;
    Day d1 = dayAtX + static_cast<Day>(width / std::max(0.01, ppd)) + 2;
    int h2 = headerH_ / 2;
    RECT all{ x, y, x + width, y + headerH_ };
    fill(all, kHeaderBg);
    for (int tier = 0; tier < 2; ++tier) {
        Unit u = tier == 0 ? top : bottom;
        int ty = y + tier * h2;
        int th = tier == 0 ? h2 : headerH_ - h2;
        for (Day d = unitStart(u, d0); d < d1; d = unitNext(u, d)) {
            Day e = unitNext(u, d);
            int xa = dayX(x, dayAtX, d), xb = dayX(x, dayAtX, e);
            RECT cell{ xa, ty, xb, ty + th };
            vline(xa, ty, ty + th, kHeaderLine);
            // Rótulo: forma longa se couber; senão curta; senão nada.
            std::wstring lab = unitLabel(u, d, tier == 0);
            SIZE sz{};
            SelectObject(dc_, tier == 0 ? bold_ : small_);
            GetTextExtentPoint32W(dc_, lab.c_str(), static_cast<int>(lab.size()), &sz);
            if (sz.cx > xb - xa - px(4) && u == Unit::Month && tier == 0) {
                lab = std::wstring(kMonAbbr[civilFromDays(d).m - 1]) + L" " + toWString(civilFromDays(d).y % 100);
                GetTextExtentPoint32W(dc_, lab.c_str(), static_cast<int>(lab.size()), &sz);
            }
            if (sz.cx > xb - xa - px(2) && u == Unit::Month) {
                lab = std::wstring(1, kMonAbbr[civilFromDays(d).m - 1][0] - 32);
                GetTextExtentPoint32W(dc_, lab.c_str(), static_cast<int>(lab.size()), &sz);
            }
            if (sz.cx <= xb - xa - px(2)) {
                // Mantém o rótulo do nível de cima visível quando a célula começa antes da janela.
                RECT tr = cell;
                if (tier == 0) { tr.left = std::max<LONG>(tr.left, x) + px(4); tr.right = std::min<LONG>(tr.right, x + width); }
                text(lab, tr, tier == 0 ? DT_LEFT : DT_CENTER, tier == 0 ? bold_ : small_, kText);
            }
        }
        hline(x, x + width, ty + th - std::max(1, px(0.75)), kHeaderLine);
    }
}

void Renderer::bar(const Task& t, RECT row, int x0, int x1, int xDone) {
    int h = row.bottom - row.top;
    bool crit = o_.critical && t.critical;
    int top = row.top + h * 22 / 100;
    int bot = o_.baseline ? row.top + h * 62 / 100 : row.top + h * 78 / 100;
    if (t.summary) {
        int sb = top + (bot - top) * 45 / 100;
        RECT r{ x0, top, x1, sb };
        COLORREF c = t.color ? colorRef(*t.color) : kSummary;
        fill(r, c);
        // pontas triangulares
        int tw = std::max(3, (sb - top) + px(2));
        POINT a[3] = { { x0, sb }, { x0 + tw, sb }, { x0, sb + tw } };
        POINT b[3] = { { x1, sb }, { x1 - tw, sb }, { x1, sb + tw } };
        poly(a, 3, c);
        poly(b, 3, c);
        return;
    }
    if (t.isMilestone()) {
        int cy = (top + bot) / 2;
        int rad = (bot - top) * 6 / 10 + px(1);
        auto diamond = [&](int q, COLORREF c) {
            POINT d[4] = { { x0, cy - q }, { x0 + q, cy }, { x0, cy + q }, { x0 - q, cy } };
            poly(d, 4, c);
        };
        diamond(rad, crit ? kCrit : t.color ? colorRef(*t.color) : kSummary);
        if (crit && t.color) diamond(rad - px(3), colorRef(*t.color));   // crítica com cor própria: contorno vermelho
        RECT tr{ x0 + rad + px(9), row.top, x0 + px(200), row.bottom };
        text(formatBrShort(t.displayStart()).substr(0, 5), tr, DT_LEFT, small_, kText);
        return;
    }
    if (x1 <= x0) x1 = x0 + 1;
    RECT r{ x0, top, x1, bot };
    COLORREF main = t.color ? colorRef(*t.color) : crit ? kCrit : kBar;
    COLORREF dark = t.color ? colorRef(doneShade(*t.color)) : crit ? kCritDone : kBarDone;
    fill(r, main);
    if (xDone > x0) fill(RECT{ x0, top + (bot - top) / 4, std::min(xDone, x1), bot - (bot - top) / 4 }, dark);
    frame(r, t.inCycle ? kCycle : dark);
    if (crit && t.color && !t.inCycle && x1 - x0 > px(6)) {
        int b = std::max(2, px(2));
        fill(RECT{ x0, top, x1, top + b }, kCrit);
        fill(RECT{ x0, bot - b, x1, bot }, kCrit);
        fill(RECT{ x0, top, x0 + b, bot }, kCrit);
        fill(RECT{ x1 - b, top, x1, bot }, kCrit);
    }
    if (t.inCycle) { InflateRect(&r, 1, 1); frame(r, kCycle); }
}

void Renderer::arrowLink(POINT a, bool fromRight, POINT b, bool toLeft, COLORREF c) {
    int m = px(6);
    int ah = std::max(3, px(4));
    std::vector<POINT> pts;
    pts.push_back(a);
    POINT a1{ fromRight ? a.x + m : a.x - m, a.y };
    POINT b1{ toLeft ? b.x - m : b.x + m, b.y };
    pts.push_back(a1);
    bool ok = toLeft ? (a1.x <= b.x - ah) : (a1.x >= b.x + ah);
    if (ok) {
        // desce (ou sobe) direto e entra na barra
        pts.push_back(POINT{ a1.x, b.y });
    } else {
        int yb = b.y > a.y ? b.y - rowH_ / 2 : b.y + rowH_ / 2;
        pts.push_back(POINT{ a1.x, yb });
        pts.push_back(POINT{ b1.x, yb });
        pts.push_back(POINT{ b1.x, b.y });
    }
    POINT tip{ toLeft ? b.x - 1 : b.x + 1, b.y };
    pts.push_back(POINT{ toLeft ? tip.x - ah : tip.x + ah, b.y });
    HPEN pen = CreatePen(PS_SOLID, std::max(1, px(1)), c);
    HGDIOBJ op = SelectObject(dc_, pen);
    Polyline(dc_, pts.data(), static_cast<int>(pts.size()));
    SelectObject(dc_, op);
    DeleteObject(pen);
    POINT tri[3];
    if (toLeft) { tri[0] = tip; tri[1] = POINT{ tip.x - ah, tip.y - ah }; tri[2] = POINT{ tip.x - ah, tip.y + ah }; }
    else        { tri[0] = tip; tri[1] = POINT{ tip.x + ah, tip.y - ah }; tri[2] = POINT{ tip.x + ah, tip.y + ah }; }
    poly(tri, 3, c);
}

void Renderer::chartRows(int x, int y, int width, int first, int count, Day dayAtX) {
    const Project& p = *o_.p;
    int n = static_cast<int>(p.tasks.size());
    int h = count * rowH_;
    RECT area{ x, y, x + width, y + h };
    fill(area, RGB(255, 255, 255));
    double ppd = o_.pxPerDay96 * o_.k;
    Day d0 = dayAtX - 1;
    Day d1 = dayAtX + static_cast<Day>(width / std::max(0.01, ppd)) + 2;

    // Fins de semana e linhas verticais da escala de baixo.
    Unit top, bottom;
    tiersFor(o_.pxPerDay96, top, bottom);
    if (o_.pxPerDay96 >= 6) {
        for (Day d = d0; d < d1; ++d) {
            int wd = weekday(d);
            if (wd == 0 || wd == 6) fill(RECT{ dayX(x, dayAtX, d), y, dayX(x, dayAtX, d + 1), y + h }, kWeekend);
        }
    }
    for (Day d = unitStart(bottom, d0); d < d1; d = unitNext(bottom, d))
        vline(dayX(x, dayAtX, d), y, y + h, RGB(236, 237, 240));

    // Seleção
    if (!o_.print) {
        for (int r = std::max(first, o_.selFirst); r <= o_.selLast && r < first + count; ++r)
            if (r >= 0) fill(RECT{ x, y + (r - first) * rowH_, x + width, y + (r - first + 1) * rowH_ }, RGB(232, 242, 251));
    }

    // Data de status
    if (p.statusDate) {
        int sx = dayX(x, dayAtX, *p.statusDate + 1);   // fim do dia de status
        HPEN pen = CreatePen(PS_DASH, 1, kStatus);
        HGDIOBJ op = SelectObject(dc_, pen);
        for (int w = 0; w < std::max(1, px(1.5)); ++w) { MoveToEx(dc_, sx + w, y, nullptr); LineTo(dc_, sx + w, y + h); }
        SelectObject(dc_, op);
        DeleteObject(pen);
    }

    // Linhas horizontais leves e barras
    for (int r = first; r < first + count && r < n; ++r) {
        const Task& t = p.tasks[r];
        int ry = y + (r - first) * rowH_;
        RECT row{ x, ry, x + width, ry + rowH_ };
        hline(x, x + width, ry + rowH_ - 1, RGB(242, 243, 245));
        if (o_.baseline && t.blStart && t.blFinish) {
            int bx0 = dayX(x, dayAtX, *t.blStart), bx1 = dayX(x, dayAtX, *t.blFinish + 1);
            if (t.isMilestone()) bx0 += static_cast<int>(ppd / 2);
            int bt = ry + rowH_ * 66 / 100, bb = ry + rowH_ * 80 / 100;
            if (*t.blFinish < *t.blStart || (t.isMilestone() && *t.blFinish == *t.blStart)) {
                int rad = (bb - bt);
                int cy = (bt + bb) / 2;
                POINT dm[4] = { { bx0, cy - rad }, { bx0 + rad, cy }, { bx0, cy + rad }, { bx0 - rad, cy } };
                poly(dm, 4, kBaseline);
            } else fill(RECT{ bx0, bt, std::max(bx1, bx0 + 1), bb }, kBaseline);
        }
        int x0 = dayX(x, dayAtX, t.es), x1 = dayX(x, dayAtX, t.ef);
        if (t.isMilestone()) x0 = x1 = dayX(x, dayAtX, t.displayStart()) + static_cast<int>(ppd / 2);
        int pct = t.summary ? t.pctCalc : t.pct;
        int xd = x0 + static_cast<int>(std::lround((x1 - x0) * pct / 100.0));
        bar(t, row, x0, x1, xd);
        // Responsáveis à direita da barra, como no MS Project (o marco já mostra a data).
        if (o_.resources && !t.assigned.empty() && !t.isMilestone()) {
            int tx = x1 + px(9);   // depois do início da seta de vínculo
            text(resourcesText(p, t), RECT{ tx, row.top, tx + px(600), row.top + (row.bottom - row.top) * (o_.baseline ? 84 : 100) / 100 }, DT_LEFT, small_, kText);
        }
    }

    // Vínculos
    if (o_.links) {
        std::vector<std::pair<int32_t, int>> byUid;
        byUid.reserve(n);
        for (int i = 0; i < n; ++i) byUid.emplace_back(p.tasks[i].uid, i);
        std::sort(byUid.begin(), byUid.end());
        auto find = [&](int32_t uid) {
            auto it = std::lower_bound(byUid.begin(), byUid.end(), std::make_pair(uid, INT32_MIN));
            return (it != byUid.end() && it->first == uid) ? it->second : -1;
        };
        for (int s = 0; s < n; ++s) {
            const Task& ts = p.tasks[s];
            for (const Link& l : ts.preds) {
                int pi = find(l.pred);
                if (pi < 0) continue;
                int lo = std::min(pi, s), hi = std::max(pi, s);
                if (hi < first || lo >= first + count) continue;
                const Task& tp = p.tasks[pi];
                bool fromFinish = l.type == LinkType::FS || l.type == LinkType::FF;
                bool toStart = l.type == LinkType::FS || l.type == LinkType::SS;
                int cyP = y + (pi - first) * rowH_ + rowH_ * (o_.baseline ? 42 : 50) / 100;
                int cyS = y + (s - first) * rowH_ + rowH_ * (o_.baseline ? 42 : 50) / 100;
                auto edgeX = [&](const Task& t, bool finish) {
                    if (t.isMilestone()) return dayX(x, dayAtX, t.displayStart()) + static_cast<int>(ppd / 2) + (finish ? 1 : -1) * ((rowH_ * 40 / 100) * 6 / 10 + px(1));
                    return dayX(x, dayAtX, finish ? t.ef : t.es);
                };
                POINT a{ edgeX(tp, fromFinish), cyP };
                POINT b{ edgeX(ts, !toStart), cyS };
                arrowLink(a, fromFinish, b, toStart, (o_.critical && tp.critical && ts.critical) ? kCrit : kLink);
            }
        }
    }
}

int Renderer::legend(int x, int y) {
    struct Item { const wchar_t* label; int kind; };
    const Item items[] = { { L"Tarefa", 0 }, { L"Cr\u00EDtica", 1 }, { L"Conclu\u00EDdo", 2 }, { L"Resumo", 3 }, { L"Marco", 4 }, { L"Linha de base", 5 } };
    int cx = x;
    int h = px(10);
    for (const auto& it : items) {
        if (it.kind == 1 && !o_.critical) continue;
        if (it.kind == 5 && !o_.baseline) continue;
        int w = px(22);
        RECT r{ cx, y - h / 2, cx + w, y + h / 2 };
        switch (it.kind) {
            case 0: fill(r, kBar); frame(r, kBarDone); break;
            case 1: fill(r, kCrit); frame(r, kCritDone); break;
            case 2: fill(r, kBarDone); break;
            case 3: fill(RECT{ r.left, r.top, r.right, r.top + h / 2 }, kSummary); break;
            case 4: {
                POINT d[4] = { { cx + w / 2, y - h / 2 }, { cx + w / 2 + h / 2, y }, { cx + w / 2, y + h / 2 }, { cx + w / 2 - h / 2, y } };
                poly(d, 4, kSummary);
                break;
            }
            case 5: fill(RECT{ r.left, y - h / 4, r.right, y + h / 4 }, kBaseline); break;
        }
        cx += w + px(5);
        SIZE sz{};
        SelectObject(dc_, small_);
        GetTextExtentPoint32W(dc_, it.label, lstrlenW(it.label), &sz);
        text(it.label, RECT{ cx, y - h, cx + sz.cx + 2, y + h }, DT_LEFT, small_, kText);
        cx += sz.cx + px(14);
    }
    return cx - x;
}

} // namespace gantt
