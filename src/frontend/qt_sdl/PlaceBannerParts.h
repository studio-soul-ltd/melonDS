// Duotone: what the place banners' files share (PlaceBanner.h): the timings, the season's words,
// colour and emblem, the easing. Included by the PlaceBanner*.cpp files only (one class's files:
// the anonymous namespace is on purpose).
#ifndef PLACEBANNERPARTS_H
#define PLACEBANNERPARTS_H

#include <algorithm>
#include <cmath>

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QString>

#include "MenuScreens.h"
#include "PanelStyle.h"

using namespace PanelStyle;

namespace
{
const char* SeasonWords[4] = {"Spring", "Summer", "Autumn", "Winter"};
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

// the sea routes (Blue; the others are Green, towns Amber)
bool SeaRoute(const QString& name) { return name == "Route 17" || name == "Route 21"; }

// the season chips (STYLE.md "C: banners": palette only)
QColor SeasonColour(int s)
{
    switch (s & 3)
    {
    case 0: return Duo::Pink;
    case 1: return Duo::Green;
    case 2: return Duo::Amber;
    default: return Duo::Blue;
    }
}
// generated dungeons (src/areas/*.json: zone, the card's accent)
struct DungeonInfo { int zone; QColor accent; };
const DungeonInfo Dungeons[] = {{220, Duo::Green}, {221, Duo::Pink}};   // Floccesy Woods, Rift Grotto

const qreal BandIn = 0.22, BandOutAt = 2.82, BandOut = 0.20;
const qreal BandH = 96;     // the top band's height (canvas units: 32 / 192 of the top screen's 576)
const qreal SeasonH = 72;   // the season's band, bottom right
const qreal TierAt = 0.35, TierIn = 0.24, ChipAt = 0.52, ChipIn = 0.26;
const qreal CardIn = 0.70, CardOutAt = 3.2, CardOut = 0.60;
const int AwaitedFrames = 180; // the game's band comes within this of entering a dungeon, once the map has faded in
const int HeldFrames = 180;   // a dungeon's card waits this long for the level cap (found within 120 frames of the map)
const qreal SeasonIn = 0.5, SeasonOutAt = 2.8, SeasonOut = 0.4;
const qreal ToastIn = 0.2, ToastOutAt = 2.0, ToastOut = 0.25;
const qreal LetterIn = 0.3, LetterOutAt = 3.0, LetterOut = 0.3;   // the lettering (every route / town / ranch)
qreal Clamp01(qreal v) { return std::clamp<qreal>(v, 0, 1); }
qreal EaseOut(qreal t) { t = Clamp01(t); return 1 - std::pow(1 - t, 3); }
qreal EaseIn(qreal t) { t = Clamp01(t); return t * t * t; }
QColor Alpha(QColor c, qreal a) { c.setAlphaF(std::clamp<qreal>(c.alphaF() * a, 0, 1)); return c; }
QColor Mix(const QColor& a, const QColor& b, qreal t)   // t of a
{
    return QColor::fromRgbF(a.redF() * t + b.redF() * (1 - t), a.greenF() * t + b.greenF() * (1 - t),
                            a.blueF() * t + b.blueF() * (1 - t), a.alphaF() * t + b.alphaF() * (1 - t));
}

void SetFont(QPainter& p, const MenuStyle::Canvas& c, qreal px, qreal spacing = 0)
{
    MenuStyle::Font(p, c, px);
    QFont f = p.font();   // (always set: MenuStyle::Font keeps the last spacing)
    f.setLetterSpacing(QFont::AbsoluteSpacing, spacing > 0 ? c.u(spacing) : 0);
    p.setFont(f);
}

// shapes in a unit box round (0, 0), drawn scaled to a particle's size
const QPainterPath& LeafPath()   // a maple-ish leaf, point up, its stem down
{
    static QPainterPath p = [] {
        QPainterPath l;
        l.moveTo(0, -1.0);
        l.lineTo(0.22, -0.55); l.lineTo(0.58, -0.70); l.lineTo(0.46, -0.30); l.lineTo(0.95, -0.18);
        l.lineTo(0.60, 0.10); l.lineTo(0.72, 0.40); l.lineTo(0.18, 0.32); l.lineTo(0.06, 0.62);
        l.lineTo(-0.06, 0.62); l.lineTo(-0.18, 0.32); l.lineTo(-0.72, 0.40); l.lineTo(-0.60, 0.10);
        l.lineTo(-0.95, -0.18); l.lineTo(-0.46, -0.30); l.lineTo(-0.58, -0.70); l.lineTo(-0.22, -0.55);
        l.closeSubpath();
        return l;
    }();
    return p;
}

// the season's emblem (24 x 24 view, white lines like the place-kind icons)
QPainterPath SeasonIcon(int s)
{
    QPainterPath p;
    switch (s & 3)
    {
    case 0:   // spring: a five-petal blossom
        for (int i = 0; i < 5; i++)
        {
            const qreal a = -M_PI / 2 + i * 2 * M_PI / 5;
            const QPointF c(12 + std::cos(a) * 5.2, 12 + std::sin(a) * 5.2);
            p.addEllipse(c, 3.6, 3.6);
        }
        p.addEllipse(QPointF(12, 12), 1.8, 1.8);
        break;
    case 1:   // summer: a sun
        p.addEllipse(QPointF(12, 12), 4.6, 4.6);
        for (int i = 0; i < 8; i++)
        {
            const qreal a = i * M_PI / 4;
            p.moveTo(12 + std::cos(a) * 7.4, 12 + std::sin(a) * 7.4);
            p.lineTo(12 + std::cos(a) * 10.4, 12 + std::sin(a) * 10.4);
        }
        break;
    case 2:   // autumn: a leaf and its stem
    {
        QTransform t;
        t.translate(12, 11);
        t.scale(9.5, 9.5);
        p.addPath(t.map(LeafPath()));
        p.moveTo(12, 16.9); p.lineTo(12, 21.5);
        p.moveTo(12, 16.9); p.lineTo(12, 6.5);
        break;
    }
    default:  // winter: a snowflake
        for (int i = 0; i < 3; i++)
        {
            const qreal a = M_PI / 2 + i * M_PI / 3;
            const qreal cx = std::cos(a), sy = std::sin(a);
            p.moveTo(12 - cx * 10, 12 - sy * 10); p.lineTo(12 + cx * 10, 12 + sy * 10);
            for (int e : {-1, 1})
            {
                const QPointF b(12 + e * cx * 6, 12 + e * sy * 6);
                for (int side : {-1, 1})
                {
                    const qreal ba = a + (e < 0 ? M_PI : 0) + side * M_PI / 4;
                    p.moveTo(b); p.lineTo(b + QPointF(std::cos(ba) * 3.4, std::sin(ba) * 3.4));
                }
            }
        }
        break;
    }
    return p;
}
}

#endif
