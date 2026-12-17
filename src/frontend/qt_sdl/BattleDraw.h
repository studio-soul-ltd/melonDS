/*
    Duotone: the battle screen's drawing helpers (GPL-3.0, same as melonDS): the player's theme
    and the mock-ups' look (docs/EMULATOR_BATTLE_UI.md). Shared by the battle panel and the App screens drawn in battle
    (the level-up card: LevelUpCard.h), so each draws exactly as before (Refactor 6, branch 3).
*/
#ifndef BATTLEDRAW_H
#define BATTLEDRAW_H

#include <algorithm>
#include <cmath>

#include <QColor>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include "MenuScreens.h"
#include "PanelStyle.h"

namespace PanelStyle
{
// The player's colours on the battle screen (STYLE.md "Player theme"): read from the menus' token
// set (MenuStyle::ForPlayer, MenuScreens.cpp), so a redone palette reaches the battle screen too.
// sex: 0 Nate (and unknown), 1 Rosa (the save's player block +0x21)
struct PlayerTheme
{
    QColor you, light, deep, dark, onYou;   // the player (their Bag icon): accents, a lit button, the panel top line
    QColor sel, selDeep, selRim, selPale;   // the game's steel blue (the selection's Classic colour)
    MenuStyle::Theme menu;                  // the whole token set (MenuStyle::DrawSelection)
};
const PlayerTheme& ThemeFor(int sex);   // (BattlePanel.cpp)
}

namespace BattleDraw
{
inline const QColor WRing(18, 20, 28);   // the dark ring round every button (the mock-ups' #12141c)
inline QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor(int(a.red() + (b.red() - a.red()) * t), int(a.green() + (b.green() - a.green()) * t),
                  int(a.blue() + (b.blue() - a.blue()) * t), int(a.alpha() + (b.alpha() - a.alpha()) * t));
}
// the pixel font at `px` window units, in device pixels, with a faint shadow (shadow = false: none)
inline void WText(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, const QColor& c, bool shadow = true)
{
    const qreal d = PanelStyle::DeviceScale(p);
    const QFont f = PanelStyle::DeviceGameFont(p, px, d);
    const QRectF rd(r.x() * d, r.y() * d, r.width() * d, r.height() * d);
    const QString t = (flags & Qt::TextWordWrap) ? s : QFontMetrics(f).elidedText(s, Qt::ElideRight, int(rd.width()) + 1);
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(f);
    if (shadow)
    {
        const qreal sh = std::max<qreal>(1, std::round(f.pixelSize() / 16.0));
        p.setPen(QColor(0, 0, 0, 150));
        p.drawText(rd.translated(sh, sh), flags, t);
    }
    p.setPen(c);
    p.drawText(rd, flags, t);
    p.restore();
}
inline qreal WTextWidth(const QPainter& p, const QString& s, qreal px)
{
    const qreal d = PanelStyle::DeviceScale(p);
    return QFontMetricsF(PanelStyle::DeviceGameFont(p, px, d)).horizontalAdvance(s) / d;
}
// a rounded shape with the mock-ups' look: a dark ring outside, a coloured border, the fill
inline void WShape(QPainter& p, const QPainterPath& path, const QBrush& fill, const QColor& border, qreal bw, qreal ring)
{
    p.save();
    p.setBrush(Qt::NoBrush);
    if (ring > 0) { p.setPen(QPen(WRing, bw + 2 * ring)); p.drawPath(path); }
    p.fillPath(path, fill);
    p.setPen(QPen(border, bw));
    p.drawPath(path);
    p.restore();
}
// a soft glow round a shape (layers of a wide faint stroke)
inline void WGlow(QPainter& p, const QPainterPath& path, const QColor& c, qreal size)
{
    p.save();
    p.setBrush(Qt::NoBrush);
    for (int i = 4; i >= 1; i--)
    {
        QColor g = c;
        g.setAlphaF(c.alphaF() * 0.22);
        p.setPen(QPen(g, size * i / 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
    }
    p.restore();
}
inline QPainterPath Pill(const QRectF& r) { QPainterPath p; p.addRoundedRect(r, r.height() / 2, r.height() / 2); return p; }
inline QPainterPath RoundBox(const QRectF& r, qreal rad) { QPainterPath p; p.addRoundedRect(r, rad, rad); return p; }
inline QPainterPath Disc(QPointF c, qreal r) { QPainterPath p; p.addEllipse(c, r, r); return p; }
// A neutral chip: a small word in a pill in the Duotone look's tokens (Card2 fill, a Line rim, Text):
// a fact about something, never a rarity (the tier words own the colours). ChipWidth: the width
// a chip of `text` at `px` takes. First use: the battle screen's "SYNCED" mark on an HP box (level
// sync, Duotone docs/PARTY_TIER.md "Built: branch 4").
inline qreal ChipWidth(const QPainter& p, const QString& text, qreal px) { return WTextWidth(p, text, px) + px; }
inline void Chip(QPainter& p, const QRectF& r, const QString& text, qreal px)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPainterPath pill = Pill(r);
    p.fillPath(pill, PanelStyle::Duo::Card2);
    p.setPen(QPen(PanelStyle::Duo::Line, std::max<qreal>(1, px / 10)));
    p.setBrush(Qt::NoBrush);
    p.drawPath(pill);
    WText(p, r, Qt::AlignCenter, text, px, PanelStyle::Duo::Text, false);
    p.restore();
}
// a circle button's fill: lighter at 40% / 35% (the mock-ups' radial gradient)
inline QRadialGradient DiscFill(QPointF c, qreal r, const QColor& hi, const QColor& lo)
{
    QRadialGradient g(c, r, QPointF(c.x() - 0.2 * r, c.y() - 0.3 * r));
    g.setColorAt(0, hi);
    g.setColorAt(0.7, lo);
    g.setColorAt(1, lo.darker(110));
    return g;
}
}

#endif
