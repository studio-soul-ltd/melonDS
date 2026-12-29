/*
    Duotone: the drawing of the trainer's cut-in (MegaCutInPaint.h).

    Everything is laid out in screen heights from the middle of the game's picture, y up; the band's own
    parts in the same units on axes turned with it.
*/
#include "MegaCutInPaint.h"

#include <QPainterPath>

#include "CutInCurves.h"
#include "KeyStoneBurst.h"

using namespace CutInCurves;
using KeyStoneBurst::Moment;

namespace
{
constexpr double BandTilt = 0.12, BladeTilt = -0.07;   // radians
constexpr double WideFrom = 0.46, WideEnd = 0.68;      // from the eyes to the whole of them
constexpr double Widens = 0.45;                        // how much wider the burst pushes the band
constexpr double Reach = 1.4;                          // further than any screen's edge, sideways

QColor Dark(QRgb c, double k) { const QColor q(c); return QColor::fromRgbF(q.redF() * k, q.greenF() * k, q.blueF() * k); }

// How far the band is open at t: 0 .. 1, and more as the burst pushes it.
struct Band
{
    double in, open;
    explicit Band(double t) : in(RushIn(0, MegaCutInPaint::OpenSeconds, t)), open(in * (1 + 0.05 * t) * (1 + Widens * KeyStoneBurst::Spread(t))) {}
    double top(double x) const { return 0.31 * open + 0.035 * Ridge(x * 0.9 + 0.2) + 0.02 * (Fract(x * 1.7) >= 0.5); }
    double bottom(double x) const { return -0.29 * open - 0.045 * Ridge(x * 0.7 + 0.6) - 0.02 * (Fract(x * 1.3 + 0.3) >= 0.6); }
    static double Ridge(double x) { return std::abs(Fract(x) - 0.5) * 2; }
    QPolygonF shape(double less) const
    {
        constexpr double Step = 0.0125;
        QPolygonF edge;
        for (double x = -Reach; x <= Reach; x += Step) edge << QPointF(x, std::max(0.0, top(x) - less));
        for (double x = Reach; x >= -Reach; x -= Step) edge << QPointF(x, std::min(0.0, bottom(x) + less));
        return edge;
    }
};

// The halftone along the band's lower edge, smaller further up: one picture, made once and moved with that edge. A phone's
// QPainter sends every shape to the graphics chip by itself, and these are thousands of dots.
namespace Halftone
{
constexpr double Pitch = 1 / 46.0;
constexpr double Low = -4 * Pitch, High = 9 * Pitch;   // from the edge's middle: past its deepest notch, and where the dots end
constexpr double Half = 51 * Pitch;                    // sideways
constexpr int Rows = 1080;                             // the picture's pixels to a screen height

const QImage& Dots()
{
    static const QImage dots = []
    {
        QImage img(int(2 * Half * Rows), int((High - Low) * Rows), QImage::Format_ARGB32_Premultiplied);
        img.fill(0);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 140));
        p.scale(img.width() / (2 * Half), img.height() / (High - Low));
        p.translate(Half, -Low);   // (upside down, as the card's axes are: y up)
        bool odd = false;
        for (double y = Low; y < High; y += Pitch / 2, odd = !odd)
        {
            const double size = 0.42 * Clamped(0.5 - y * 1.7) * Pitch;
            if (size < Pitch / 12) break;
            for (double x = -Half + (odd ? Pitch / 2 : 0); x < Half; x += Pitch) p.drawEllipse(QPointF(x, y), size, size);
        }
        return img;
    }();
    return dots;
}
}  // namespace Halftone

// Slanted shards in the trainer's colour flying past over black, as flat as ink.
void PaintShards(QPainter& p, const Band& band, QRgb colour, double t)
{
    p.fillRect(QRectF(-Reach, -1, 2 * Reach, 2), QColor(9, 8, 13));
    p.setPen(Qt::NoPen);
    const double low = -0.45, high = 0.45;
    const auto slant = [&](double phase, double y) { return (phase + 1.1 * t - 0.9 * y) / 0.8; };
    p.setBrush(Dark(colour, 0.55));
    for (int k = -8; k <= 8; k++)
    {
        const auto x = [&](double side, double y) { return slant((k + side - 1.7 * y - 0.4 * t) / 2.3, y); };
        p.drawPolygon(QPolygonF({{x(0.86, low), low}, {x(1, low), low}, {x(1, high), high}, {x(0.86, high), high}}));
    }
    p.setBrush(QColor(colour));
    for (int k = -4; k <= 3; k++)
    {
        const auto x = [&](int side, double y) { return slant(k + 0.5 + side * (0.52 - (y + 0.2) * 0.5) / 2, y); };
        p.drawPolygon(QPolygonF({{x(-1, low), low}, {x(1, low), low}, {x(1, high), high}, {x(-1, high), high}}));
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(-Halftone::Half, Halftone::Low - 0.29 * band.open, 2 * Halftone::Half, Halftone::High - Halftone::Low), Halftone::Dots());
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
}

// `img` with its bottom left corner there, a pixel of it `pixel` screen heights large.
void DrawPixels(QPainter& p, const QImage& img, QPointF bottomLeft, double pixel)
{
    p.save();
    p.translate(bottomLeft);
    p.scale(pixel, -pixel);
    p.drawImage(QPointF(0, -img.height()), img);
    p.restore();
}

// The stone of `card` with its middle at `at`.
void DrawStone(QPainter& p, const MegaCutInPaint::Card& card, QPointF at, double pixel, double t)
{
    const QPointF half(card.stone.width() / 2.0 * pixel, card.stone.height() / 2.0 * pixel);
    DrawPixels(p, KeyStoneBurst::Stone(card.stone, t), at - half, pixel);
}

// Where the trainer stands in the band: close on the eyes, then the snap back to the whole of them. y is up here, a
// picture's down.
struct Stand
{
    double pixel;     // a picture's pixel in screen heights
    QPointF corner;   // the picture's bottom left
    Stand(const MegaCutInPaint::Card& card, double slide, double t)
    {
        const double wide = RushIn(WideFrom, WideEnd, t), w = card.body.width();
        pixel = Mix(0.0225 * (1 + 0.10 * t), 0.0136 * (1 + 0.05 * t), wide);
        const QPointF eyes = QPointF(0.02, 0.02) - (card.eyes - QPointF(w / 2, 0)) * pixel;
        corner = {Mix(eyes.x(), 0.10 - 0.05 * t, wide) + slide - w / 2 * pixel, Mix(eyes.y(), -0.43, wide)};
    }
};

void DrawTrainer(QPainter& p, const MegaCutInPaint::Card& card, const Stand& stand, const Moment& m)
{
    const QPointF stone(card.hand.x(), card.body.height() - card.hand.y());   // (y down)
    DrawPixels(p, card.shadow, stand.corner - QPointF(0.035, 0), stand.pixel);
    DrawPixels(p, KeyStoneBurst::Lit(card.body, stone, m.t), stand.corner, stand.pixel);
    DrawStone(p, card, m.at, stand.pixel, m.t);
    if (card.fingers.isNull()) return;
    const QPointF top(card.fingersAt.x(), card.body.height() - card.fingersAt.y() - card.fingers.height());   // (y down)
    DrawPixels(p, KeyStoneBurst::Lit(card.fingers, stone - top, m.t), stand.corner + card.fingersAt * stand.pixel, stand.pixel);
}

// Axes in screen heights from the middle of `screen`, y up, and nothing drawn outside it.
void EnterScreen(QPainter& p, const QRectF& screen)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.setClipRect(screen);
    p.translate(screen.center());
    p.scale(screen.height(), -screen.height());
    p.setPen(Qt::NoPen);
}

template <typename Draw>
void Turned(QPainter& p, double tilt, const Draw& draw)
{
    p.save();
    p.rotate(-tilt * 180 / Pi);
    draw();
    p.restore();
}
}  // namespace

void MegaCutInPaint::Prepare() { Halftone::Dots(); }

void MegaCutInPaint::Draw(QPainter& p, const QRectF& screen, const Card& card, int frame, bool light)
{
    if (frame >= KeyStoneBurst::WhiteFrame) return p.fillRect(screen, Qt::white);
    const double t = frame / FramesPerSecond;
    const Band band(t);
    const bool alone = card.body.isNull();

    // everything in the band rushes in with it
    Moment m {t, screen.width() / screen.height(), {(1 - band.in) * 2.6, 0}, light};
    Stand stand(card, m.at.x(), t);
    stand.corner += KeyStoneBurst::Shake(m);
    if (!alone) m.at = stand.corner + card.hand * stand.pixel;

    p.save();
    p.fillRect(screen, QColor(0, 0, 0, int(184 * band.in)));
    EnterScreen(p, screen);
    Turned(p, BladeTilt, [&]   // a flat blade behind the band, moving the other way
    {
        const auto half = [&](double x) { return std::max(0.0, 0.40 * band.in - 0.10 * std::abs(Fract(x * 0.55 - t * 0.25) - 0.5)); };
        QPolygonF blade;
        for (double x = -Reach; x <= Reach; x += 0.05) blade << QPointF(x, 0.02 + half(x));
        for (double x = Reach; x >= -Reach; x -= 0.05) blade << QPointF(x, 0.02 - half(x));
        p.setBrush(Dark(card.colour, 0.42));
        p.drawPolygon(blade);
    });
    const KeyStoneBurst::Layer rays = KeyStoneBurst::Rays(m);
    rays.show(p, 0.75 * KeyStoneBurst::Spread(t));   // past the band's edges
    QPainterPath inside;
    inside.addPolygon(band.shape(0.011));
    Turned(p, BandTilt, [&]
    {
        p.setBrush(Qt::white);
        p.drawPolygon(band.shape(0));   // the white edge: what the picture inside leaves of it
        p.setClipPath(inside, Qt::IntersectClip);
        PaintShards(p, band, card.colour, t);
    });
    p.save();
    p.setClipPath(QTransform().rotate(-BandTilt * 180 / Pi).map(inside), Qt::IntersectClip);
    rays.show(p);
    if (alone) DrawStone(p, card, m.at, 0.019 * (1 + 0.10 * t), t);
    else DrawTrainer(p, card, stand, m);
    KeyStoneBurst::Gather(p, m);
    KeyStoneBurst::Glow(p, m);
    p.restore();
    KeyStoneBurst::Burst(p, m);
    p.restore();
}

void MegaCutInPaint::DrawOpening(QPainter& p, const QRectF& screen, int frame, bool light)
{
    p.save();
    EnterScreen(p, screen);
    KeyStoneBurst::Opening(p, {frame / FramesPerSecond, screen.width() / screen.height(), {0, 0}, light}, frame);
    p.restore();
}
