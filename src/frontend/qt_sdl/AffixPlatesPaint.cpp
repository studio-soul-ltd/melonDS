/*
    Duotone: a Pokemon's rarity over the game's own party and PC screens (GPL-3.0, same as melonDS): the marks
    on the party's plates and the box's grid, the tier over the box's picture, the party list. AffixScreens.h.
*/
#include "AffixScreens.h"

#include <algorithm>

#include "GameData.h"
#include "SummaryToday.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace SummaryToday;

// The game's party plates (measured on the plist screen's raw bottom picture, 2026-12-01: their
// white rims): two columns of 126 x 43 DS pixels at x 1 / 129, rows 48 apart from y 12, the right
// column 8 lower.
void AffixScreens::paintPlates(QPainter& p, const QRectF& bottomArea)
{
    if (pcBox.valid && !party.valid) { paintBoxGrid(p, bottomArea); return; }
    if (!party.valid || bottomArea.isEmpty()) return;
    const qreal sx = bottomArea.width() / 256.0, sy = bottomArea.height() / 192.0;
    auto ds = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(bottomArea.x() + x * sx, bottomArea.y() + y * sy, w * sx, h * sy); };
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (size_t i = 0; i < party.mons.size(); i++)
    {
        const Mon& m = party.mons[i];
        const int place = i < party.places.size() ? party.places[i] : int(i);
        if (!m.rarity || place < 0 || place > 5) continue;
        const int col = place % 2, row = place / 2;
        const QRectF plate = ds(1 + 128 * col, 12 + 48 * row + 8 * col, 126, 43);
        const QColor tier = TierColor(m.rarity);
        // the plate the game's cursor is on: a wider glow and a white line inside the tier's (the
        // tier outline covers the game's own cyan cursor border)
        const bool sel = place == party.cursor;
        QColor glow = tier;
        glow.setAlpha(sel ? 150 : 70);
        p.setPen(QPen(glow, (sel ? 7 : 4) * sx));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(plate, 4 * sx, 4 * sx);
        p.setPen(QPen(tier, (sel ? 2 : 1.2) * sx));
        p.drawRoundedRect(plate, 4 * sx, 4 * sx);
        if (sel)
        {
            p.setPen(QPen(QColor(255, 255, 255, 220), 1 * sx));
            p.drawRoundedRect(plate.adjusted(1.6 * sx, 1.6 * sx, -1.6 * sx, -1.6 * sx), 3 * sx, 3 * sx);
        }
        // the tier word: a small tag on the plate's top edge, left
        const qreal px = std::max(7.0, 8 * sy);
        const QString word = TierName(m.rarity);
        const qreal tw = LabelWidth(p, word, px) + 6 * sx;
        const QRectF tag(plate.x() + 30 * sx, plate.y() - 5 * sy, tw, 10 * sy);
        Rounded(p, tag, 3 * sx, Duo::Edge, tier, 1 * sx);
        Label(p, tag, Qt::AlignCenter, word, px, tier);
    }
    p.restore();
}

// The PC's box grid (the touch screen): each Pokemon with a rarity gets a rounded square in its tier
// colour round its icon (a soft glow, the cell the cursor is on brighter) and a dot in the corner.
// Hidden while the grid slides to another box.
void AffixScreens::paintBoxGrid(QPainter& p, const QRectF& bottomArea)
{
    if (bottomArea.isEmpty() || pcBox.quiet > 0 || pcBox.box < 0) return;
    const qreal sx = bottomArea.width() / 256.0, sy = bottomArea.height() / 192.0;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (int k = 0; k < 30; k++)
    {
        const int r = pcBox.rarity[k];
        if (!r) continue;
        const qreal cx = 24 + 24 * (k % 6), cy = 52 + 24 * (k / 6);
        const QRectF cell(bottomArea.x() + (cx - 11) * sx, bottomArea.y() + (cy - 11) * sy, 22 * sx, 22 * sy);
        const QColor tier = TierColor(r);
        const bool sel = k == pcBox.cursor;
        QColor glow = tier;   // (no fill: it would wash out the icon under it)
        glow.setAlpha(sel ? 150 : 80);
        p.setPen(QPen(glow, (sel ? 4 : 3) * sx));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(cell, 4 * sx, 4 * sx);
        p.setPen(QPen(tier, 1.2 * sx));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(cell, 4 * sx, 4 * sx);
        // the tier's dot (top right), with a dark rim so it reads on the grass
        p.setPen(QPen(Duo::Edge, 0.8 * sx));
        p.setBrush(tier);
        p.drawEllipse(QPointF(cell.right() - 1.5 * sx, cell.top() + 1.5 * sy), 2.6 * sx, 2.6 * sy);
    }
    p.restore();
}

void AffixScreens::paintBoxTop(QPainter& p, const QRectF& top)
{
    if (!pcBox.valid || top.isEmpty() || pcBox.quiet > 0 || !pcBox.shown.valid || !pcBox.shown.rarity) return;
    // the tier word, a pill in its colour at the top right of the game's top screen (above the
    // Pokemon's picture: the game draws nothing else there)
    const qreal sx = top.width() / 256.0, sy = top.height() / 192.0;
    const QColor tier = TierColor(pcBox.shown.rarity);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal px = std::max(7.0, 10 * sy);
    const QString word = TierName(pcBox.shown.rarity);
    const qreal tw = LabelWidth(p, word, px) + 10 * sx;
    const QRectF tag(top.x() + 250 * sx - tw, top.y() + 24 * sy, tw, 13 * sy);
    QColor glow = tier;
    glow.setAlpha(60);
    Rounded(p, tag.adjusted(-2 * sx, -2 * sy, 2 * sx, 2 * sy), 6 * sx, glow);
    Rounded(p, tag, 5 * sx, Duo::Edge, tier, 1.2 * sx);
    Label(p, tag, Qt::AlignCenter, word, px, tier);
    p.restore();
}

// The party list (the field's plist screen): every Pokemon with its tier word and affixes.
void AffixScreens::paintParty(QPainter& p, qreal winW, qreal winH)
{
    const Canvas c = Fit(winW, winH);
    const qreal s = c.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    DuoCard(p, c.r(32, 22, 960, 532), 16 * s);
    Text(p, c.r(56, 38, 600, 32), Qt::AlignLeft | Qt::AlignVCenter, "Party", 22, s, Duo::Text);
    Text(p, c.r(400, 38, 568, 32), Qt::AlignRight | Qt::AlignVCenter,
         (affixKey.phone ? QString() : AffixLines::HelpFor(affixKey, "an affix", "grades").full() + " · ") + "Summary: every affix and what it does", 13, s, Duo::Dim);
    for (size_t i = 0; i < party.mons.size() && i < 6; i++)
    {
        const Mon& m = party.mons[i];
        const qreal x = 56 + (i % 2) * 468, y = 84 + (i / 2) * 154;
        const QRectF r = c.r(x, y, 444, 140);
        const QColor tier = TierColor(m.rarity);
        if (m.rarity)
        {
            QColor g = tier;
            g.setAlpha(40);
            Rounded(p, r.adjusted(-4 * s, -4 * s, 4 * s, 4 * s), 16 * s, g);
        }
        Rounded(p, r, 12 * s, Duo::Card, m.rarity ? tier : Duo::Line, 2 * s);
        const int place = i < party.places.size() ? party.places[i] : int(i);
        if (place == party.cursor) DuoHighlight(p, r.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 14 * s, 3 * s);   // the game's cursor
        const QImage& ic = icon(m.species);
        if (!ic.isNull()) Pixels(p, c.r(x + 10, y + 10, 64, 64), ic, QRect(0, 0, 32, 32));
        const QString name = m.egg ? QString("Egg") : m.nicknamed ? m.nickname : speciesName(m.species);
        Text(p, c.r(x + 84, y + 12, 250, 28), Qt::AlignLeft | Qt::AlignVCenter, name, 20, s, Duo::Text);
        Text(p, c.r(x + 334, y + 12, 96, 28), Qt::AlignRight | Qt::AlignVCenter, QString("Lv %1").arg(m.level), 16, s, Duo::Dim);
        if (m.rarity) Text(p, c.r(x + 84, y + 42, 340, 22), Qt::AlignLeft | Qt::AlignVCenter, TierName(m.rarity), 15, s, tier);
        else Text(p, c.r(x + 84, y + 42, 340, 22), Qt::AlignLeft | Qt::AlignVCenter, "Plain", 14, s, Duo::Dim);
        // its affixes' names: prefixes blue, suffixes pink
        qreal ay = y + 76;
        QString pre, suf;
        for (const AffixLines::Line& l : partyLines[i].of(m.record))
        {
            QString& names = l.prefix ? pre : suf;
            names += (names.isEmpty() ? "" : ", ") + l.shown(affixKey.held).name;
        }
        if (!pre.isEmpty()) { Text(p, c.r(x + 16, ay, 412, 22), Qt::AlignLeft | Qt::AlignVCenter, pre, 13, s, Duo::Blue); ay += 26; }
        if (!suf.isEmpty()) Text(p, c.r(x + 16, ay, 412, 22), Qt::AlignLeft | Qt::AlignVCenter, suf, 13, s, Duo::Pink);
    }
    p.restore();
}
