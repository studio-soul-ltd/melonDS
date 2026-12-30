#include "FpsCounter.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>

#include "PanelStyle.h"
#include "TouchControls.h"

namespace
{
using namespace PanelStyle;

constexpr double Every = 1.0;               // seconds: a new number no more often (each one draws the window's picture again)
constexpr qreal Across = 0.25;              // its middle, of the window's width
constexpr qreal High = 0.034, PhoneHigh = 0.052;   // of the window's shorter side: the menus' margin at the top is larger
constexpr qreal LetterRoom = 0.9;           // the letters' em, of its height

// Its height, and its letters' size: a whole number of the pixel font's own, so they are sharp
struct Size { int em; qreal high; };        // screen pixels; window units
Size SizeIn(const AppView& v, qreal density)
{
    const qreal high = std::min(v.winW, v.winH) * (v.phone ? PhoneHigh : High);
    const int em = std::max(1, int(high * density * LetterRoom / GameFontEm)) * GameFontEm;
    return {em, std::max(high, em / LetterRoom / density)};
}
}

void FpsCounter::measured(int ran, double in)
{
    frames += ran;
    seconds += in;
    if (seconds < Every) return;
    const int now = int(std::lround(frames / seconds));
    frames = 0;
    seconds = 0;
    if (now == fps) return;
    fps = now;
    if (on) ver++;
}

void FpsCounter::paused()
{
    frames = 0;
    seconds = 0;
    if (fps && on) ver++;
    fps = 0;
}

qreal FpsCounter::foot(const AppView& v, qreal density) const
{
    if (!visible() || v.forViewers()) return 0;
    return TouchControls::Insets().top + SizeIn(v, density).high;
}

void FpsCounter::paint(QPainter& p, const AppView& v)
{
    const qreal density = DeviceScale(p);
    const Size size = SizeIn(v, density);
    p.save();
    p.scale(1 / density, 1 / density);   // screen pixels from here on
    QFont f = p.font();
    SetGameFont(f, size.em);
    p.setFont(f);
    const QFontMetricsF fm(f);
    // (as wide as the longest it says, so it doesn't jump with the number)
    const qreal wide = std::ceil(fm.horizontalAdvance("0000 FPS") + size.em), high = std::floor(size.high * density);
    const QRectF tab(std::round(v.winW * density * Across - wide / 2), std::round(TouchControls::Insets().top * density), wide, high);
    QColor ground = Duo::Panel;
    ground.setAlpha(210);
    p.fillRect(tab, ground);
    const qreal line = std::max<qreal>(1, size.em / GameFontEm);
    p.fillRect(QRectF(tab.left(), tab.bottom() - line, tab.width(), line), DuoGradient(tab));
    // on the digits' own middle: the font's line is higher than they are
    const QString said = QString("%1 FPS").arg(fps);
    const QRectF ink = fm.tightBoundingRect(said);
    p.setPen(Duo::Text);
    p.drawText(QPointF(std::round(tab.center().x() - fm.horizontalAdvance(said) / 2),
                       std::round(tab.top() + (high - line - ink.height()) / 2 - ink.top())), said);
    p.restore();
    if (v.keeps()) at = QRectF(tab.topLeft() / density, tab.size() / density);
}

QJsonObject FpsCounter::state() const
{
    QJsonObject o{{"on", on}, {"visible", visible()}, {"fps", fps}};
    o["rect"] = visible() ? QJsonArray{at.x(), at.y(), at.width(), at.height()} : QJsonArray();
    return o;
}
