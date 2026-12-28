// Duotone: the place banners' lettered names (routes, towns, ranches; see PlaceBanner.h).

#include "PlaceBanner.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainterPath>
#include <QRadialGradient>

#include "MenuScreens.h"
#include "PanelStyle.h"
#include "RouteDexTier.h"
#include "TouchControls.h"
#include "PlaceBannerParts.h"

using namespace PanelStyle;

namespace
{
// the zone header's weather (field 14 bits 0-5). Black 2 sets it in few places: 3 Route 4 /
// Desert Resort (sandstorm), 12 the Desert Resort's inner part, 9 the Giant Chasm (its mist).
QString WeatherWord(int w)
{
    switch (w)
    {
    case 3: case 12: return "Sandstorm";
    case 9: return "Mist";
    case 1: return "Rain";
    case 2: return "Snow";
    default: return "Weather";
    }
}

// the sea routes (the lettering's Blue outline)
bool SeaRoute(const QString& name) { return name == "Route 17" || name == "Route 21"; }

// The place-kind icons (24 x 24 view, white lines: the mock-up's symbols)
QPainterPath KindIcon(int kind)
{
    QPainterPath p;
    switch (kind)
    {
    case 0:   // town: a house
        p.moveTo(3, 11); p.lineTo(12, 4); p.lineTo(21, 11);
        p.moveTo(6, 10); p.lineTo(6, 20); p.lineTo(18, 20); p.lineTo(18, 10);
        p.moveTo(10, 20); p.lineTo(10, 14); p.lineTo(14, 14); p.lineTo(14, 20);
        break;
    case 1:   // route: a signpost
        p.moveTo(12, 3); p.lineTo(12, 21);
        p.moveTo(5, 6); p.lineTo(17, 6); p.lineTo(20, 9); p.lineTo(17, 12); p.lineTo(5, 12); p.closeSubpath();
        break;
    case 2:   // ranch: a fence
        p.moveTo(3, 20); p.lineTo(21, 20);
        for (int x : {5, 9, 14, 19}) { p.moveTo(x, 20); p.lineTo(x, 9); }
        p.moveTo(5, 12); p.lineTo(19, 12); p.moveTo(5, 16); p.lineTo(19, 16);
        break;
    case 3:   // woods: a tree
        p.moveTo(12, 3); p.lineTo(5, 13); p.lineTo(9, 13); p.lineTo(4, 19); p.lineTo(20, 19);
        p.lineTo(15, 13); p.lineTo(19, 13); p.closeSubpath();
        p.moveTo(12, 19); p.lineTo(12, 22);
        break;
    default:  // a place: a cave mouth / a pin
        p.moveTo(2, 20); p.lineTo(7, 9); p.lineTo(12, 5); p.lineTo(17, 9); p.lineTo(22, 20); p.closeSubpath();
        p.moveTo(9, 20); p.quadTo(12, 12, 15, 20);
        break;
    }
    return p;
}

}

namespace
{
// ---- the lettering's helpers ------------------------------------------------------------------

// Where things go on a phone held sideways (the lead, 2026-12-03): the place's lettering
// slides down from the top beside the L button (between L and the TOUCH button), the season's
// word rises at the bottom beside the right-hand buttons (left of A B X Y, Start).
// Window pixels; the same sums as TouchControls::layout (landscape).
struct PhoneSlots { QRectF top; qreal bottomRight = 0, bottom = 0; };
PhoneSlots PhoneSlotsFor(int w, int h)
{
    PhoneSlots s;
    const TouchControls::ScreenInsets in = TouchControls::Insets();
    const qreal k = TouchControls::CornerMargin(), gap = h * 0.025;
    const qreal shoulderY = std::max(h * 0.04, std::max(k, in.top));
    const qreal lRight = h * 0.03 + std::max(k, in.left) + h * 0.26;
    const qreal touchLeft = w / 2.0 - h * 0.16;
    s.top = QRectF(lRight + gap, shoulderY, std::max<qreal>(h * 0.4, touchLeft - gap - (lRight + gap)), h * 0.5);
    const qreal faceLeft = w - h * 0.19 - in.right - h * 0.115 - h * 0.068;   // the A B X Y cluster's left edge
    const qreal startLeft = w - h * 0.15 - in.right - h * 0.17;
    s.bottomRight = std::min(faceLeft, startLeft) - gap;
    s.bottom = h - std::max(k, in.bottom) - h * 0.03;
    return s;
}

QColor KindColour(int kind, const QString& name)   // towns Amber, sea routes Blue, routes / ranches Green
{
    if (kind == 0) return Duo::Amber;
    if (name == "Route 17" || name == "Route 21") return Duo::Blue;
    return Duo::Green;
}

// the logo's lettering (art/logo: pastel letters, an outline in a colour, the dark edge round
// that, a drop shadow), as a path at `at` (the baseline's left)
void PaintLettering(QPainter& p, const QPainterPath& path, qreal k, const QColor& outline, const QColor& fill, qreal shadow)
{
    p.save();
    p.setBrush(Qt::NoBrush);
    if (shadow > 0)
    {
        const QPainterPath sp = path.translated(5 * k, 6 * k);
        p.setPen(QPen(QColor(0, 0, 0, int(120 * shadow)), 8 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(sp);
        p.fillPath(sp, QColor(0, 0, 0, int(120 * shadow)));
    }
    p.setPen(QPen(Duo::Edge, 8 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
    p.setPen(QPen(outline, 4 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
    p.fillPath(path, fill);
    p.restore();
}
} // namespace

const PlaceBanner::Lettered& PlaceBanner::lettered(const QPainter& p, const QString& text, const QFont& font, qreal k,
                                                   const QColor& outline, const QColor& fill, qreal shadow) const
{
    const qreal s = std::max<qreal>(1, p.transform().m11());   // (the panel paints at the window's physical resolution)
    const QString key = text + "|" + font.family() + "|" + QString::number(font.pixelSize()) + "|" + QString::number(font.pointSizeF()) + "|" +
                        QString::number(font.letterSpacing()) + "|" + QString::number(k, 'f', 3) + "|" + QString::number(s, 'f', 3) + "|" +
                        outline.name() + "|" + fill.name() + "|" + QString::number(shadow, 'f', 2);
    auto it = letterCache.find(key);
    if (it != letterCache.end()) return it.value();
    if (letterCache.size() > 12) letterCache.clear();
    QPainterPath path;
    path.addText(QPointF(0, 0), font, text);
    const qreal m = 14 * k + 2;
    const QRectF b = path.boundingRect().adjusted(-m, -m, m + 6 * k, m + 6 * k);
    Lettered L;
    L.origin = b.topLeft();
    L.img = QImage(std::max(1, int(std::ceil(b.width() * s))), std::max(1, int(std::ceil(b.height() * s))), QImage::Format_ARGB32_Premultiplied);
    L.img.fill(Qt::transparent);
    L.img.setDevicePixelRatio(s);
    QPainter q(&L.img);
    q.setRenderHint(QPainter::Antialiasing);
    q.translate(-b.topLeft());
    PaintLettering(q, path, k, outline, fill, shadow);
    q.end();
    return letterCache.insert(key, L).value();
}

// ---- every route / town / ranch: the logo lettering (the lead's pick B, 2026-12-03) -------------
// No box: the name in the Duotone logo's lettering (pastel, an outline in the kind's colour, the
// dark edge, a drop shadow) over a soft dark veil, the kind line over it, Duotone's blue-to-pink
// line drawn in under it with a spark at its tip, and a reminder of how the player is doing
// there ("Seen 7 of 12 · Caught 3", NEW + the count not seen elsewhere); the season lettered at
// the right (phone: the name at the top beside L, the season at the bottom beside the
// right-hand buttons).
void PlaceBanner::paintLettering(QPainter& p, int winW, int winH)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone);
    const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
    const qreal e = elapsed();
    const int kindIcon = cur.kind == KTown ? 0 : cur.kind == KRoute ? 1 : cur.kind == KRanch ? 2 : 4;
    const QColor accent = KindColour(cur.kind == KTown ? 0 : (cur.kind == KRoute || cur.kind == KRanch) ? 1 : 2, cur.name);
    const qreal in = EaseOut(e / LetterIn), out = EaseIn((e - outAt) / LetterOut);
    const qreal shown = in * (1 - out);
    if (shown <= 0) return;
    auto at = [&](qreal a, qreal d) { return EaseOut((e - a) / d); };
    const qreal op = p.opacity();
    const PhoneSlots spots = phone ? PhoneSlotsFor(winW, winH) : PhoneSlots();

    // the veil (a soft dark fade from the edge the words sit on)
    {
        p.save();
        p.setOpacity(op * shown);
        if (phone)
        {
            const qreal vh = std::min<qreal>(winH * 0.42, c.u(230));
            QLinearGradient g(0, 0, 0, vh);
            g.setColorAt(0, Alpha(Duo::Bg, 0.78)); g.setColorAt(0.55, Alpha(Duo::Bg, 0.42)); g.setColorAt(1, Alpha(Duo::Bg, 0));
            p.fillRect(QRectF(0, 0, winW, vh), g);
            QLinearGradient b(0, winH, 0, winH - c.u(140));
            b.setColorAt(0, Alpha(Duo::Bg, 0.6)); b.setColorAt(1, Alpha(Duo::Bg, 0));
            p.fillRect(QRectF(0, winH - c.u(140), winW, c.u(140)), b);
        }
        else
        {
            const qreal vh = c.u(250);
            QLinearGradient g(0, c.window.bottom(), 0, c.window.bottom() - vh);
            g.setColorAt(0, Alpha(Duo::Bg, 0.85)); g.setColorAt(0.45, Alpha(Duo::Bg, 0.52)); g.setColorAt(1, Alpha(Duo::Bg, 0));
            p.fillRect(QRectF(c.window.left(), c.window.bottom() - vh, c.window.width(), vh), g);
        }
        p.restore();
    }

    // the words and their sizes
    const QString kind = (SeaRoute(cur.name) ? QString("SEA ROUTE") : cur.kindWord.toUpper());
    const QString over = (kind.isEmpty() ? QString() : kind + "  ·  ") + "UNOVA";
    qreal nameSize = phone ? 56 : 64;
    QString name = cur.name;
    SetFont(p, c, nameSize, 1);
    qreal nameW = QFontMetricsF(p.font()).horizontalAdvance(name);
    const qreal maxW = phone ? spots.top.width() - c.u(10) : c.area.width() * 0.62;
    if (phone && nameW > maxW && !cur.kindWord.isEmpty())   // (a phone: the kind is in the line over it)
    {
        QString b = name;
        if (b.startsWith(cur.kindWord + " ")) b = b.mid(cur.kindWord.size() + 1);
        else if (b.endsWith(" " + cur.kindWord)) b.chop(cur.kindWord.size() + 1);
        if (!b.trimmed().isEmpty()) name = b;
        nameW = QFontMetricsF(p.font()).horizontalAdvance(name);
    }
    while (nameW > maxW && nameSize > 28)
    {
        nameSize -= 4;
        SetFont(p, c, nameSize, 1);
        nameW = QFontMetricsF(p.font()).horizontalAdvance(name);
    }
    const QFont nameFont = p.font();
    QFontMetricsF nfm(nameFont);
    // the reminder: "Seen 7 of 12 · Caught 3" (+ NEW n), a tap / P opens the route Pokedex
    QString stats;
    if (cur.kinds > 0 && cur.dexRead) stats = QString("Seen %1 of %2 · Caught %3").arg(cur.seenN).arg(cur.kinds).arg(cur.caughtN);
    else if (cur.kinds > 0) stats = QString("%1 kinds of Pokémon here").arg(cur.kinds);
    const bool withPill = !stats.isEmpty() || cur.fresh > 0;

    // where: the block (over line, name, line, pill) from its top-left
    const qreal overH = c.u(16), gap1 = c.u(6), nameH = c.u(nameSize), gap2 = c.u(10), lineH = c.u(4), gap3 = c.u(12), pillH = c.u(phone ? 40 : 30);
    const qreal blockH = overH + gap1 + nameH + gap2 + lineH + (withPill ? gap3 + pillH : 0);
    QPointF tl = phone ? QPointF(spots.top.left() + c.u(4), spots.top.top() + c.u(2))
                       : QPointF(c.area.left() + c.u(44), c.area.bottom() - c.u(24) - blockH);
    const QPointF motion = phone ? QPointF(0, -c.u(36) * (1 - in) - c.u(16) * out) : QPointF(0, c.u(14) * out);
    p.save();
    p.translate(motion);
    p.setOpacity(op * Clamp01(shown * 1.3));
    // the kind line: icon + "ROUTE · UNOVA" (the kind in its colour), sliding in from the left
    {
        const qreal la = at(0.05, 0.3);
        p.save();
        p.setOpacity(p.opacity() * la);
        p.translate(-c.u(16) * (1 - la), 0);
        const QRectF ib(tl.x(), tl.y(), overH, overH);
        p.save();
        p.translate(ib.topLeft());
        p.scale(overH / 24.0, overH / 24.0);
        p.setPen(QPen(accent, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(KindIcon(kindIcon));
        p.restore();
        SetFont(p, c, 14, 4);
        QFontMetricsF lfm(p.font());
        const QRectF lr(ib.right() + c.u(8), tl.y() - c.u(2), c.u(400), overH + c.u(4));
        const QString k1 = kind.isEmpty() ? QString() : kind;
        p.setPen(QColor(0, 0, 0, 150));
        p.drawText(lr.translated(c.u(2), c.u(2)), Qt::AlignLeft | Qt::AlignVCenter, over);
        p.setPen(Duo::Pastel);
        p.drawText(lr, Qt::AlignLeft | Qt::AlignVCenter, over);
        if (!k1.isEmpty()) { p.setPen(accent); p.drawText(lr, Qt::AlignLeft | Qt::AlignVCenter, k1); }
        p.restore();
    }
    // the name: lettered, wiped in left to right while it rises
    const qreal nameTop = tl.y() + overH + gap1;
    {
        const qreal wipe = at(0.12, 0.38), rise = c.u(10) * (1 - at(0.12, 0.45));
        const QPointF base(tl.x(), nameTop + nfm.ascent() * (nameH / nfm.height()) + rise);
        p.save();
        const qreal wx = tl.x() - c.u(10) + (nameW + c.u(40)) * wipe;
        p.setClipRect(QRectF(tl.x() - c.u(14), nameTop - c.u(24), wx - (tl.x() - c.u(14)), nameH + c.u(48)), Qt::IntersectClip);
        if (getenv("IRON_NO_LETTER_CACHE"))
        {
            QPainterPath path;
            path.addText(base, nameFont, name);
            PaintLettering(p, path, c.k, accent, Duo::Pastel, 1);
        }
        else
        {
            const Lettered& L = lettered(p, name, nameFont, c.k, accent, Duo::Pastel, 1);
            p.drawImage(base + L.origin, L.img);
        }
        p.restore();
    }
    // the line under it: blue to pink, drawn in, with a spark riding its tip (then twinkling at the end)
    const qreal lineY = nameTop + nameH + gap2;
    const qreal lineW = std::max(nameW + c.u(30), phone ? spots.top.width() * 0.75 : c.u(420));
    {
        const qreal g = at(0.3, 0.55);
        const qreal lw = lineW * g;
        QLinearGradient lg(tl.x(), 0, tl.x() + lineW, 0);
        lg.setColorAt(0, Duo::Blue); lg.setColorAt(1, Duo::Pink);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 122, 168, 60));
        p.drawRoundedRect(QRectF(tl.x() - c.u(2), lineY - c.u(3), lw + c.u(4), lineH + c.u(6)), c.u(5), c.u(5));
        p.setBrush(lg);
        p.drawRoundedRect(QRectF(tl.x(), lineY, std::max<qreal>(1, lw), lineH), c.u(2), c.u(2));
        if (g > 0)
        {
            const QPointF tip(tl.x() + lw, lineY + lineH / 2);
            const qreal tw = e > 0.85 ? 0.75 + 0.25 * std::sin((e - 0.85) * 7) : 1;
            const qreal r = c.u(8) * tw;
            QRadialGradient glow(tip, r * 3.2);
            glow.setColorAt(0, QColor(255, 255, 255, 170)); glow.setColorAt(0.35, QColor(255, 122, 168, 90)); glow.setColorAt(1, QColor(255, 122, 168, 0));
            p.setBrush(glow);
            p.drawEllipse(tip, r * 3.2, r * 3.2);
            QPainterPath d;
            d.moveTo(tip.x(), tip.y() - r); d.lineTo(tip.x() + r, tip.y()); d.lineTo(tip.x(), tip.y() + r); d.lineTo(tip.x() - r, tip.y()); d.closeSubpath();
            p.setBrush(Duo::Pastel);
            p.drawPath(d);
        }
    }
    // the reminder pill
    QRectF pr;
    if (withPill)
    {
        const qreal pa = at(0.6, 0.3);
        p.save();
        p.setOpacity(p.opacity() * pa);
        p.translate(0, c.u(6) * (1 - pa));
        SetFont(p, c, 12, 1);
        const qreal tagW = QFontMetricsF(p.font()).horizontalAdvance("NEW 99") + c.u(12);
        SetFont(p, c, 16);
        QFontMetricsF fm(p.font());
        const QString key = phone ? QString("· tap") : QString("Route Pokédex");
        const qreal sw = stats.isEmpty() ? 0 : fm.horizontalAdvance(stats);
        const qreal kw = fm.horizontalAdvance(key) + (phone ? 0 : c.u(24));
        const qreal pw = c.u(8) + (cur.fresh > 0 ? tagW + c.u(10) : 0) + sw + c.u(14) + kw + c.u(14);
        pr = QRectF(tl.x(), lineY + lineH + gap3, pw, pillH);
        p.setPen(QPen(Duo::Line, c.u(2)));
        p.setBrush(Alpha(Duo::Bg, 0.88));
        p.drawRoundedRect(pr, pillH / 2, pillH / 2);
        qreal x = pr.left() + c.u(8);
        if (cur.fresh > 0)
        {
            const QRectF tag(x, pr.center().y() - c.u(9), tagW, c.u(18));
            p.setPen(Qt::NoPen);
            p.setBrush(t.you);
            p.drawRoundedRect(tag, c.u(9), c.u(9));
            SetFont(p, c, 12, 1);
            p.setPen(Duo::Bg);
            p.drawText(tag, Qt::AlignCenter, QString("NEW %1").arg(cur.fresh));
            x = tag.right() + c.u(10);
            SetFont(p, c, 16);
        }
        if (!stats.isEmpty())
        {
            p.setPen(Duo::Text);
            p.drawText(QRectF(x, pr.top(), sw + c.u(4), pillH), Qt::AlignLeft | Qt::AlignVCenter, stats);
            x += sw + c.u(14);
        }
        if (!phone)
        {
            const QRectF kb(x, pr.center().y() - c.u(10), c.u(20), c.u(20));
            p.setPen(QPen(Duo::Line, std::max<qreal>(1, c.u(1))));
            p.setBrush(Duo::Card2);
            p.drawRoundedRect(kb, c.u(6), c.u(6));
            p.setPen(Duo::Text);
            p.drawText(kb, Qt::AlignCenter, "P");
            x = kb.right() + c.u(4);
        }
        p.setPen(Duo::Dim);
        p.drawText(QRectF(x, pr.top(), kw + c.u(4), pillH), Qt::AlignLeft | Qt::AlignVCenter, key);
        p.restore();
    }
    bandRect = QRectF(tl.x(), tl.y(), std::max(lineW, pr.width()), blockH).translated(motion);
    tierRect = pr.isEmpty() ? QRectF() : pr.translated(motion);
    p.restore();

    // the season (or the weather), lettered: desk = at the right, level with the name; phone = at the
    // bottom beside the right-hand buttons. Slides in from the right / rises.
    {
        const QString word = cur.weather ? WeatherWord(cur.weather).toUpper() : QString(SeasonWords[cur.season & 3]).toUpper();
        const QColor sc = cur.weather ? Duo::Blue : SeasonColour(cur.season);
        const qreal sa = at(0.2, 0.35);
        SetFont(p, c, 32, 4);
        const QFont sf = p.font();
        QFontMetricsF sfm(sf);
        const qreal ww = sfm.horizontalAdvance(word), icon = c.u(30);
        const qreal total = icon + c.u(12) + ww;
        QPointF base = phone ? QPointF(spots.bottomRight - total, spots.bottom - c.u(8))
                             : QPointF(c.area.right() - c.u(48) - total, nameTop + nameH * 0.5 + c.u(16));
        p.save();
        p.setOpacity(op * sa * (1 - out));
        p.translate(phone ? QPointF(0, c.u(24) * (1 - sa) + c.u(14) * out) : QPointF(c.u(60) * (1 - sa), c.u(14) * out));
        const QRectF ib(base.x(), base.y() - c.u(26), icon, icon);
        p.save();
        p.translate(ib.topLeft());
        p.scale(icon / 24.0, icon / 24.0);
        p.setPen(QPen(Duo::Edge, 5.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(SeasonIcon(cur.season));
        p.setPen(QPen(sc, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush((cur.season & 3) == 1 ? Alpha(sc, 0.5) : QBrush(Qt::NoBrush));
        p.drawPath(SeasonIcon(cur.season));
        p.restore();
        if (getenv("IRON_NO_LETTER_CACHE"))
        {
            QPainterPath sp;
            sp.addText(QPointF(ib.right() + c.u(12), base.y()), sf, word);
            PaintLettering(p, sp, c.k * 0.75, sc, Duo::Pastel, 0.8);
        }
        else
        {
            const Lettered& L = lettered(p, word, sf, c.k * 0.75, sc, Duo::Pastel, 0.8);
            p.drawImage(QPointF(ib.right() + c.u(12), base.y()) + L.origin, L.img);
        }
        seasonBandRect = QRectF(ib.left(), base.y() - c.u(32), total, c.u(40));
        p.restore();
    }
    p.setOpacity(op);
}
