/*
    Duotone: the Medal Box's layout and painting (GPL-3.0, same as melonDS; the page: MenuMedals.h).
*/
#include "MenuMedals.h"

#include <algorithm>

#include <QPainterPath>

namespace MedalScreen
{
namespace
{
const char* KindNames[KindCount] = {"Special", "Adventure", "Battle", "Entertainment", "Challenge"};
const unsigned KindColour[KindCount] = {0xffd621, 0x18de7b, 0xff5a4a, 0xde7bff, 0x4aa5ff};
QColor hex(unsigned v) { return QColor((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF); }
}  // namespace

QRectF MenuMedals::cardRect(const Canvas& c) const
{
    const Frame f = MakeFrame(c);
    const qreal w = f.body.width() * 0.33;
    return QRectF(f.body.right() - w, f.body.top(), w, f.body.height());
}

std::vector<QRectF> MenuMedals::tabRects(const Canvas& c) const
{
    const Frame f = MakeFrame(c);
    std::vector<QRectF> T;
    const qreal h = c.u(c.phone ? 44 : 34), gap = c.u(6);
    const qreal widths[KindCount + 1] = {52, 82, 96, 70, 128, 96};
    qreal x = f.body.left();
    for (int i = 0; i <= KindCount; i++) { T.push_back(QRectF(x, f.body.top(), c.u(widths[i]), h)); x += c.u(widths[i]) + gap; }
    return T;
}

QRectF MenuMedals::gridRect(const Canvas& c) const
{
    const Frame f = MakeFrame(c);
    const QRectF card = cardRect(c);
    const qreal top = f.body.top() + c.u(c.phone ? 52 : 42);
    return QRectF(f.body.left(), top, card.left() - c.u(16) - f.body.left(), f.body.bottom() - top);
}

int MenuMedals::columns(const Canvas& c) const { return duo ? MedalsLook::Columns : c.phone ? 9 : 7; }
qreal MenuMedals::cellSize(const Canvas& c) const { return (gridRect(c).width() - c.u(16) - c.u(34)) / columns(c); }
int MenuMedals::visibleRows(const Canvas& c) const { return duo ? MedalsLook::Seen : std::max(1, int((gridRect(c).height() - c.u(12)) / cellSize(c))); }

std::vector<QRectF> MenuMedals::pageRects(const Canvas& c) const
{
    const QRectF g = gridRect(c);
    const qreal s = c.u(c.phone ? 44 : 28);
    return {QRectF(g.right() - s - c.u(6), g.top() + c.u(8), s, s), QRectF(g.right() - s - c.u(6), g.bottom() - c.u(8) - s, s, s)};
}

std::vector<QRectF> MenuMedals::buttonRects(const Canvas& c) const
{
    const QRectF card = cardRect(c);
    const qreal bh = c.u(c.phone ? 46 : 38), gap = c.u(8);
    const QRectF b1(card.left() + c.u(16), card.bottom() - c.u(14) - bh, card.width() - c.u(32), bh);
    return {QRectF(b1.left(), b1.top() - gap - bh, b1.width(), bh), b1};
}

void MenuMedals::paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    const Theme& t = host.theme();
    const Frame f = MakeFrame(c);
    const QColor gold = t.accent(AccentTrainer);
    const std::vector<int> list = shownList();
    const int n = int(list.size()), cols = columns(c);
    int collected = 0, hints = 0, waiting = 0;
    counts(collected, hints, waiting);
    const QString rankName = rank < int(ranks.size()) ? ranks[rank] : QString::number(rank);
    PaintFrame(p, c, t, f, "Medal Box", gold, QString("%1 of %2 · %3 Hint Medal%4 · Rank: %5").arg(collected).arg(MedalCount).arg(hints).arg(hints == 1 ? "" : "s").arg(rankName), hint(collected, waiting),
               c.phone ? QString() : "↑↓←→ choose · L/R kind · Y mine / all · SELECT the game's box · B close", false);
    // the kinds
    const std::vector<QRectF> T = tabRects(c);
    for (int i = 0; i <= KindCount; i++)
    {
        const bool on = tab == i;
        MenuStyle::Flat(p, c, T[i], c.u(10), t, on);
        if (on) p.fillRect(QRectF(T[i].left() + c.u(8), T[i].bottom() - c.u(4), T[i].width() - c.u(16), c.u(3)), i == 0 ? gold : hex(KindColour[i - 1]));
        Font(p, c, c.phone ? 14 : 13);
        Text(p, T[i], Qt::AlignCenter, i == 0 ? QString("All") : QString(KindNames[i - 1]), on ? t.text : t.textDim);
    }
    Font(p, c, 12);
    Text(p, QRectF(T[KindCount].right() + c.u(10), T[0].top(), gridRect(c).right() - T[KindCount].right() - c.u(10), T[0].height()),
         Qt::AlignRight | Qt::AlignVCenter, mine ? "in your box" : "all 255", t.textDim);
    // the grid
    const QRectF grid = gridRect(c);
    Card(p, c, grid, t);
    const qreal cell = cellSize(c), pad = c.u(8);
    const int rows = visibleRows(c);
    sc.layout(cell, rows, (n + cols - 1) / cols);
    sc.step();
    const int top = sc.top();
    std::vector<std::pair<int, QRectF>> cells;
    p.save();
    p.setClipRect(grid.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)));
    for (int k = top * cols; k < n && k < (top + sc.drawCount()) * cols; k++)
    {
        const int medal = list[k];
        const Medal& m = medals[medal];
        const QRectF r(grid.left() + pad + (k % cols) * cell, grid.top() + pad + (k / cols - top) * cell - sc.offsetPx(), cell - c.u(8), cell - c.u(8));
        cells.push_back({medal, r.intersected(grid)});
        const bool on = k == std::clamp(focus, 0, std::max(0, n - 1));
        MenuStyle::Tile(p, c, r, c.u(10), t, m.state != None, on);
        drawMedal(p, c, t, QRectF(r.center().x() - r.width() * 0.30, r.center().y() - r.height() * 0.34, r.width() * 0.60, r.width() * 0.60), medal, m);
        if (m.state == HintMedal || (m.state == Earned && m.dated()) || m.state == HintWaiting)
        {
            Font(p, c, 9);
            Text(p, QRectF(r.left(), r.bottom() - c.u(16), r.width(), c.u(14)), Qt::AlignCenter, m.state == HintWaiting ? "?" : "HINT", gold);
        }
        if (medal == favourite)
        {
            Font(p, c, 12);
            Text(p, QRectF(r.right() - c.u(18), r.top() + c.u(2), c.u(16), c.u(16)), Qt::AlignCenter, "★", gold);
        }
        if (m.fresh && m.state != None)
        {
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(t.accent(AccentPokedex));
            p.drawEllipse(QPointF(r.left() + c.u(9), r.top() + c.u(9)), c.u(4), c.u(4));
        }
    }
    p.restore();
    if (n == 0)
    {
        Font(p, c, 15);
        Text(p, grid.adjusted(c.u(20), 0, -c.u(20), 0), Qt::AlignCenter | Qt::TextWordWrap,
             given ? "No medals of this kind in your box yet." : "No medals yet. Mr. Medal hands them out in Pokémon Centers.", t.textDim);
    }
    // the page buttons (touch) and where the view is
    const std::vector<QRectF> P = pageRects(c);
    const int totalRows = (n + cols - 1) / cols;
    Button(p, c, P[0], t, "▲", top > 0, false, false, 14);
    Button(p, c, P[1], t, "▼", top + rows < totalRows, false, false, 14);
    QRectF bar;
    if (totalRows > rows)
    {
        const QRectF track(P[0].left() + P[0].width() / 2 - c.u(3), P[0].bottom() + c.u(8), c.u(6), P[1].top() - P[0].bottom() - c.u(16));
        bar = QRectF(P[0].left(), track.top(), P[0].width(), track.height());   // (grab it: as wide as the buttons)
        p.fillRect(track, t.surface);
        p.fillRect(sc.thumb(track, c.u(18)), t.frame);
    }
    // the one chosen
    const QRectF card = cardRect(c);
    Card(p, c, card, t);
    const qreal cx = card.left() + c.u(16), cw = card.width() - c.u(32);
    qreal y = card.top() + c.u(16);
    const std::vector<QRectF> G = buttonRects(c);
    if (n > 0)
    {
        const int medal = list[std::clamp(focus, 0, n - 1)];
        const Medal& m = medals[medal];
        const bool inBox = m.state == Collected;
        const bool hintOnly = m.state == HintMedal || (m.state == Earned && m.dated());
        const qreal d = c.u(c.phone ? 60 : 66);
        drawMedal(p, c, t, QRectF(cx, y, d, d), medal, m);
        Font(p, c, 18);
        const QString nm = inBox ? line(names, medal) : hintOnly ? QString("Hint Medal") : QString("?????");
        Text(p, QRectF(cx + d + c.u(12), y, cw - d - c.u(12), d * 0.62), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, nm, t.text);
        Font(p, c, 12);
        Text(p, QRectF(cx + d + c.u(12), y + d * 0.62, cw - d - c.u(12), d * 0.38), Qt::AlignLeft | Qt::AlignVCenter,
             QString("No. %1 · %2").arg(medal + 1).arg(KindNames[kindOf(medal)]), hex(KindColour[kindOf(medal)]));
        y += d + c.u(12);
        const QRectF box(cx, y, cw, c.u(c.phone ? 96 : 104));
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath bp;
        bp.addRoundedRect(box, c.u(12), c.u(12));
        p.fillPath(bp, t.surface);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.drawPath(bp);
        p.restore();
        QString what;
        if (inBox) what = line(descriptions, medal);
        else if (hintOnly) { what = line(hintsText, medal); if (what == "None" || what.isEmpty()) what = "This medal has no hint."; }
        else if (m.state == Earned) what = "You have earned this one. Mr. Medal is waiting to hand it over.";
        else if (m.state == HintWaiting) what = "Mr. Medal has a Hint Medal for this one.";
        else what = "Not found yet.";
        Font(p, c, 13);
        Text(p, box.adjusted(c.u(12), c.u(8), -c.u(12), -c.u(8)), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, what, t.text);
        y += box.height() + c.u(10);
        const qreal rh = c.u(28);
        const QString date = m.dated() ? QString("%1/%2/20%3").arg(m.month).arg(m.day).arg(m.year, 2, 10, QChar('0')) : QString("—");
        Row(p, c, QRectF(cx, y, cw, rh), t, inBox ? "DATE OBTAINED" : "DATE RECEIVED", inBox || hintOnly ? date : QString("—"), true);
        y += rh;
        Row(p, c, QRectF(cx, y, cw, rh), t, "STATUS", QString(), true);
        const QString chip = inBox ? "COLLECTED" : m.state == Earned ? "AT MR. MEDAL" : hintOnly ? "HINT MEDAL" : m.state == HintWaiting ? "HINT WAITING" : "NOT YET";
        const QColor fill = inBox ? t.accent(AccentOptions) : m.state == Earned || m.state == HintWaiting ? gold : t.surfaceHigh;
        const qreal chw = c.u(118);
        Chip(p, c, QRectF(cx + cw - chw, y + rh / 2 - c.u(11), chw, c.u(22)), chip, fill, inBox || m.state == Earned || m.state == HintWaiting ? t.edge : t.textDim);
        y += rh;
        if (medal == favourite) { Row(p, c, QRectF(cx, y, cw, rh), t, "FAVORITE MEDAL", "★", true); y += rh; }
    }
    Button(p, c, G[0], t, "The game's Medal Box", true, false, false, 14);
    Button(p, c, G[1], t, mine ? "Show all 255" : "Only my box", true, false, false, 14);
    if (keep) { lastCanvas = c; keptCells = cells; keptTabs = T; keptPages = P; keptButtons = G; keptClose = f.close; keptGrid = grid; keptBar = bar; }
}

void MenuMedals::drawMedal(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int medal, const Medal& m)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QColor kind = hex(KindColour[kindOf(medal)]);
    if (m.state == Collected)
    {
        // a disc in the kind's colour with a ribbon notch: ours (the game's medal pictures aren't read yet)
        QRadialGradient g(r.center() - QPointF(r.width() * 0.15, r.height() * 0.2), r.width() * 0.7);
        g.setColorAt(0, kind.lighter(150));
        g.setColorAt(1, kind.darker(170));
        p.setPen(QPen(t.accent(AccentTrainer), std::max<qreal>(1, c.u(2.5))));
        p.setBrush(g);
        p.drawEllipse(r);
        p.setPen(QPen(QColor(255, 255, 255, 150), std::max<qreal>(1, c.u(1.5))));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(r.adjusted(r.width() * 0.2, r.height() * 0.2, -r.width() * 0.2, -r.height() * 0.2));
    }
    else
    {
        const bool hint = m.state == HintMedal || (m.state == Earned && m.dated());
        p.setPen(QPen(m.state == None ? t.frame : m.state == Earned ? t.accent(AccentTrainer) : kind.darker(130), std::max<qreal>(1, c.u(2)),
                      m.state == Earned ? Qt::DashLine : Qt::SolidLine));
        p.setBrush(m.state == None ? t.surface : t.surfaceHigh);
        p.drawEllipse(r);
        if (hint || m.state == HintWaiting || m.state == Earned)
        {
            QFont f = p.font();
            SetGameFont(f, std::max(1, int(r.height() * 0.5)));
            p.setFont(f);
            Text(p, r, Qt::AlignCenter, m.state == Earned && !hint ? "!" : "?", m.state == Earned ? t.accent(AccentTrainer) : t.textDim);
        }
    }
    p.restore();
}
}  // namespace MedalScreen
