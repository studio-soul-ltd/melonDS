// Duotone: the place banners' dungeon title card (see PlaceBanner.h).

#include "PlaceBanner.h"

#include <algorithm>
#include <cmath>

#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainterPath>
#include <QRadialGradient>

#include "MenuScreens.h"
#include "PanelStyle.h"
#include "RouteDexTier.h"
#include "PlaceBannerParts.h"

using namespace PanelStyle;

namespace
{
// text with the mock-up's 2-unit drop shadow
void ShadowText(QPainter& p, QPointF at, const QString& s, const QColor& col, qreal off)
{
    p.setPen(QColor(0, 0, 0, 128));
    p.drawText(at + QPointF(off, off), s);
    p.setPen(col);
    p.drawText(at, s);
}

// A chip (STYLE.md: 20 tall, radius 8, 12 ALL CAPS, letter-spacing 1): its width at `k`
struct Chip { QString text; QColor fg, bg; bool drop = false; };
qreal ChipWidth(QPainter& p, const MenuStyle::Canvas& c, const Chip& ch)
{
    SetFont(p, c, 12, 1);
    return QFontMetricsF(p.font()).horizontalAdvance(ch.text.toUpper()) + c.u(16) + (ch.drop ? c.u(16) : 0);
}
qreal DrawChip(QPainter& p, const MenuStyle::Canvas& c, QPointF at, const Chip& ch, qreal alpha = 1)
{
    const qreal w = ChipWidth(p, c, ch), h = c.u(20);
    p.setPen(Qt::NoPen);
    p.setBrush(Alpha(ch.bg, alpha));
    p.drawRoundedRect(QRectF(at.x(), at.y(), w, h), c.u(8), c.u(8));
    qreal x = at.x() + c.u(8);
    if (ch.drop)   // the weather's drop
    {
        QPainterPath d;
        const qreal cx = x + c.u(5), top = at.y() + c.u(4), r = c.u(4);
        d.moveTo(cx, top);
        d.cubicTo(cx - r * 0.6, top + r, cx - r, top + r * 1.4, cx - r, top + r * 2);
        d.arcTo(QRectF(cx - r, top + r * 1.1, 2 * r, 2 * r), 180, 180);
        d.cubicTo(cx + r, top + r * 1.4, cx + r * 0.6, top + r, cx, top);
        p.setBrush(Alpha(ch.fg, alpha));
        p.drawPath(d);
        x += c.u(16);
    }
    SetFont(p, c, 12, 1);
    p.setPen(Alpha(ch.fg, alpha));
    p.drawText(QRectF(x, at.y(), w, h), Qt::AlignLeft | Qt::AlignVCenter, ch.text.toUpper());
    return w;
}
}
void PlaceBanner::paintDungeon(QPainter& p, int winW, int winH)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone);
    const qreal e = elapsed();
    QColor accent = Duo::Green;
    for (const DungeonInfo& d : Dungeons) if (d.zone == cur.zone) accent = d.accent;
    const qreal fade = EaseOut(e / CardIn) * (1 - Clamp01((e - CardOutAt) / CardOut));
    if (fade <= 0) return;
    p.save();
    p.setOpacity(fade);
    const qreal top = c.area.top() + c.u(phone ? 70 : 96), mid = c.area.center().x();
    // the dark veil from the window's top, its whole width (Bg 0.75 -> 0, gone 300 units below the
    // area's top; a phone's area is inset from the window: the veil stopped short of its edges)
    {
        const qreal vb = c.area.top() + c.u(300);
        QLinearGradient g(0, c.screen.top(), 0, vb);
        g.setColorAt(0, QColor(10, 12, 18, 191)); g.setColorAt(0.6, QColor(10, 12, 18, 89)); g.setColorAt(1, QColor(10, 12, 18, 0));
        p.fillRect(QRectF(c.screen.left(), c.screen.top(), c.screen.width(), vb - c.screen.top()), g);
    }
    // two rules fading out from a 14-unit diamond, growing from it over 0.9 s
    const qreal grow = EaseOut(e / 0.9), ruleW = c.u(phone ? 110 : 170) * grow, gap = c.u(18);
    const qreal ry = top + c.u(8);
    {
        QLinearGradient l(mid - gap - ruleW, 0, mid - gap, 0);
        l.setColorAt(0, Alpha(accent, 0)); l.setColorAt(1, accent);
        p.fillRect(QRectF(mid - gap - ruleW, ry - c.u(1), ruleW, c.u(2)), l);
        QLinearGradient rr(mid + gap, 0, mid + gap + ruleW, 0);
        rr.setColorAt(0, accent); rr.setColorAt(1, Alpha(accent, 0));
        p.fillRect(QRectF(mid + gap, ry - c.u(1), ruleW, c.u(2)), rr);
        QPainterPath gem;
        const qreal d = c.u(10);
        gem.moveTo(mid, ry - d); gem.lineTo(mid + d, ry); gem.lineTo(mid, ry + d); gem.lineTo(mid - d, ry); gem.closeSubpath();
        p.setPen(QPen(accent, c.u(2)));
        p.setBrush(QColor(0, 0, 0, 102));
        p.drawPath(gem);
    }
    // the name: 32 ALL CAPS, letters closing in from 16 to 6 over 1.1 s, a glow in the accent
    const qreal track = EaseOut(e / 1.1);
    const qreal spacing = 16 - 10 * track;
    SetFont(p, c, 32, spacing);
    const QString title = cur.name.toUpper();
    QFontMetricsF fm(p.font());
    const qreal tw = fm.horizontalAdvance(title);
    const qreal ty = ry + c.u(10) + c.u(14);
    const QRectF trc(mid - tw / 2 - c.u(40), ty, tw + c.u(80), c.u(36));
    p.save();
    p.setOpacity(p.opacity() * Clamp01(track * 1.5));
    for (int i = 0; i < 8; i++)   // the glow: the accent spread round the letters
    {
        const qreal a = i * M_PI / 4, rad = c.u(3);
        p.setPen(Alpha(accent, 0.22));
        p.drawText(trc.translated(std::cos(a) * rad, std::sin(a) * rad), Qt::AlignCenter, title);
    }
    p.setPen(QColor(0, 0, 0, 153));
    p.drawText(trc.translated(c.u(2), c.u(2)), Qt::AlignCenter, title);
    p.setPen(Duo::Pastel);
    p.drawText(trc, Qt::AlignCenter, title);
    p.restore();
    // one row of chips: season, wild levels (the accent), what's new, the partner
    std::vector<Chip> chips;
    chips.push_back({SeasonWords[cur.season], SeasonColour(cur.season), QColor(18, 20, 28, 204)});
    for (const QString& words : cur.levels) chips.push_back({words, accent, Mix(accent, Duo::Card, 0.2)});
    if (cur.fresh > 0) chips.push_back({QString("%1 new Pokémon").arg(cur.fresh), MenuStyle::ForPlayer(rosa).you, QColor(18, 20, 28, 204)});
    if (!cur.partner.isEmpty()) chips.push_back({cur.partner + " is here", MenuStyle::ForPlayer(!rosa).you, QColor(18, 20, 28, 204)});
    qreal total = 0;
    for (const Chip& ch : chips) total += ChipWidth(p, c, ch) + c.u(6);
    qreal x = mid - (total - c.u(6)) / 2;
    const qreal cy = trc.bottom() + c.u(12);
    for (const Chip& ch : chips) x += DrawChip(p, c, QPointF(x, cy), ch) + c.u(6);
    p.restore();
    bandRect = trc;   // (the title card keeps its season chip: no season band)
}
