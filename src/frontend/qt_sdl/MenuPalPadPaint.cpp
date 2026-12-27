/*
    Duotone: the Pal Pad's layout and painting (GPL-3.0, same as melonDS; the page: MenuPalPad.h).
*/
#include "MenuPalPad.h"

#include <algorithm>

namespace PalPadScreen
{
QRectF MenuPalPad::listRect(const Canvas& c) const
{
    const Frame f = MakeFrame(c);
    const qreal rightW = f.body.width() * 0.32;
    return QRectF(f.body.left(), f.body.top() + c.u(26), f.body.width() - rightW - c.u(20), f.body.height() - c.u(26));
}

QRectF MenuPalPad::youRect(const Canvas& c) const
{
    const Frame f = MakeFrame(c);
    const qreal rightW = f.body.width() * 0.32;
    return QRectF(f.body.right() - rightW, f.body.top(), rightW, f.body.height());
}

qreal MenuPalPad::rowHeight(const Canvas& c) const { return c.u(c.phone ? 60 : 62); }

std::vector<QRectF> MenuPalPad::buttons(const Canvas& c) const
{
    const Frame f = MakeFrame(c);
    const QRectF you = youRect(c), list = listRect(c);
    const qreal bh = c.u(c.phone ? 52 : 48);
    std::vector<QRectF> B(3);
    B[0] = QRectF(you.left() + c.u(16), you.bottom() - c.u(16) - bh, you.width() - c.u(32), bh);
    const qreal gw = c.u(c.phone ? 210 : 190), gh = c.u(c.phone ? 46 : 40);
    B[1] = QRectF(list.right() - c.u(14) - gw, list.bottom() - c.u(10) - gh, gw, gh);
    B[2] = f.close;
    return B;
}

void MenuPalPad::paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    const Theme& t = host.theme();
    const Frame f = MakeFrame(c);
    const int n = int(coop.partners.size());
    const std::vector<QRectF> B = buttons(c);
    auto sel = [&](int i) { return padShown && focus == i; };
    PaintFrame(p, c, t, f, "Pal Pad", t.title, "friends", hint(), c.phone ? QString() : "↑↓ choose · A open · B close", sel(n + 2));
    const QRectF list = listRect(c);
    Caption(p, c, QRectF(list.left(), f.body.top(), list.width(), c.u(18)), t, "PARTNERS (DUOTONE CO-OP)");
    std::vector<QRectF> rows;
    const qreal rh = rowHeight(c), gap = c.u(8);
    if (n == 0)
    {
        Card(p, c, QRectF(list.left(), list.top(), list.width(), rh * 1.6), t);
        Font(p, c, 15);
        Text(p, QRectF(list.left() + c.u(20), list.top(), list.width() - c.u(40), rh * 1.6), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
             "Nobody yet. People you play co-op with are listed here.", t.textDim);
    }
    // the partners (MenuScroll: they follow the finger past MaxRows)
    const QRectF rowsArea(list.left(), list.top(), list.width(), MaxRows * (rh + gap) - gap);
    sc.layout(rh + gap, MaxRows, n);
    sc.step();
    const int top = sc.top();
    p.save();
    p.setClipRect(rowsArea.adjusted(-c.u(6), 0, c.u(6), 0));
    for (int i = top; i < n && i < top + sc.drawCount(); i++)
    {
        const Partner& pt = coop.partners[i];
        const QRectF r = QRectF(list.left(), list.top() + (i - top) * (rh + gap), list.width(), rh).translated(0, -sc.offsetPx());
        rows.push_back(r.intersected(rowsArea));
        const bool here = coop.phase == 2 && coop.peers.contains(pt.name);
        MenuStyle::Tile(p, c, r, c.u(14), t, true, sel(i));
        // a round badge with the first letter (co-op sends no picture of the partner)
        const QRectF face(r.left() + c.u(14), r.center().y() - rh * 0.34, rh * 0.68, rh * 0.68);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(here ? t.accent(AccentOptions) : t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(t.surfaceBand);
        p.drawEllipse(face);
        p.restore();
        Font(p, c, 18);
        Text(p, face, Qt::AlignCenter, pt.name.left(1).toUpper(), t.youLight);
        const qreal tx = face.right() + c.u(14);
        Font(p, c, 18);
        Text(p, QRectF(tx, r.top() + rh * 0.12, r.width() * 0.5, rh * 0.42), Qt::AlignLeft | Qt::AlignVCenter, pt.name, t.text);
        Font(p, c, 12);
        Text(p, QRectF(tx, r.top() + rh * 0.52, r.width() * 0.6, rh * 0.36), Qt::AlignLeft | Qt::AlignVCenter,
             here ? QString("co-op partner · playing with you now") : QString("co-op partner · last played %1").arg(Ago(pt.last)), sel(i) ? t.text : t.textDim);
        Font(p, c, 14);
        Text(p, r.adjusted(0, 0, -c.u(18), 0), Qt::AlignRight | Qt::AlignVCenter,
             QString("Sessions %1 · Battles %2").arg(pt.sessions).arg(pt.battles), sel(i) ? t.text : t.textDim);
    }
    p.restore();
    if (n > MaxRows)
    {
        Font(p, c, 11);
        Text(p, QRectF(list.left(), list.top() + MaxRows * (rh + gap) - c.u(4), list.width(), c.u(16)), Qt::AlignRight | Qt::AlignVCenter,
             QString("%1–%2 of %3").arg(top + 1).arg(std::min(n, top + MaxRows)).arg(n), t.textDim);
    }
    // the game's own roster: what it was, and the way to it
    const QRectF note(list.left(), B[1].top() - c.u(10), list.width(), B[1].height() + c.u(20));
    Card(p, c, note, t);
    Font(p, c, 12);
    Text(p, QRectF(note.left() + c.u(18), note.top(), B[1].left() - note.left() - c.u(30), note.height()), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
         "The game's Friend Roster and Friend Codes were for Nintendo WFC, which is gone: kept in the save, not shown here.", t.textDim);
    Button(p, c, B[1], t, "The game's Pal Pad", true, sel(n + 1), false, 14);
    // you
    const QRectF you = youRect(c);
    Card(p, c, you, t);
    const qreal yx = you.left() + c.u(18), yw = you.width() - c.u(36);
    qreal y = you.top() + c.u(14);
    Caption(p, c, QRectF(yx, y, yw, c.u(18)), t, "YOU");
    y += c.u(26);
    Font(p, c, 24);
    Text(p, QRectF(yx, y, yw, c.u(34)), Qt::AlignLeft | Qt::AlignVCenter, name, t.text);
    y += c.u(46);
    int sessions = 0, battles = 0;
    for (const Partner& pt : coop.partners) { sessions += pt.sessions; battles += pt.battles; }
    const qreal rh2 = c.u(c.phone ? 34 : 30);
    Row(p, c, QRectF(yx, y, yw, rh2), t, "ID NO.", QString("%1").arg(id, 5, 10, QChar('0')), true); y += rh2;
    Row(p, c, QRectF(yx, y, yw, rh2), t, "PARTNERS", QString::number(n), true); y += rh2;
    Row(p, c, QRectF(yx, y, yw, rh2), t, "CO-OP SESSIONS", QString::number(sessions), true); y += rh2;
    Row(p, c, QRectF(yx, y, yw, rh2), t, "BATTLES TOGETHER", QString::number(battles), true); y += rh2;
    Row(p, c, QRectF(yx, y, yw, rh2), t, "CO-OP NOW", coop.phase == 2 ? (coop.peers.isEmpty() ? QString("in a room") : "with " + coop.peers.join(", ")) : QString("off"), true);
    Button(p, c, B[0], t, "Open Co-op", coop.available, sel(n) || (!padShown && coop.available), true, 18);
    if (keep) { lastCanvas = c; keptRows = rows; keptButtons = B; keptTop = top; keptList = rowsArea; }
}
}  // namespace PalPadScreen
