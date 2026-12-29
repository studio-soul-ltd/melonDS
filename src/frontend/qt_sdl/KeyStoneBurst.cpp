/*
    Duotone: the Key Stone's burst (KeyStoneBurst.h).
*/
#include "KeyStoneBurst.h"

#include <array>

#include <QPolygonF>
#include <QRadialGradient>

#include "CutInCurves.h"
#include "DuoPaint.h"

using namespace CutInCurves;

namespace
{
constexpr double Charge = KeyStoneBurst::ChargeFrame / FramesPerSecond, Off = KeyStoneBurst::BurstFrame / FramesPerSecond;
constexpr double SpreadFrom = KeyStoneBurst::SpreadFrame / FramesPerSecond, White = KeyStoneBurst::WhiteFrame / FramesPerSecond;

constexpr int Rows = 144;              // the large pixels the light is drawn in: this many to the picture's height
constexpr double Pixel = 1.0 / Rows;

double Power(double t) { return Smooth(Charge, Off, t); }           // how full the stone is
double On(double t) { return Smooth(Off - 0.02, Off + 0.06, t); }   // it has gone off
QColor Hue(double turn, double saturation, double alpha = 1) { return QColor::fromHsvF(Fract(turn), saturation, 1, Clamped(alpha)); }
QPointF Around(double angle, double radius) { return {std::cos(angle) * radius, std::sin(angle) * radius}; }

// A picture of large pixels over the game's, to draw in with the same measures. `done` ends the drawing;
// `bloom` adds that much of its own light around it, blurred, as a bright thing has in the battle's own effects.
class PixelLayer
{
public:
    explicit PixelLayer(double aspect)
        : img(int(std::ceil(aspect * Rows / 2)) * 2, Rows, QImage::Format_ARGB32_Premultiplied)
    {
        img.fill(0);
        p.begin(&img);
        p.setPen(Qt::NoPen);
        p.translate(img.width() / 2.0, Rows / 2.0);
        p.scale(Rows, -Rows);
    }
    void dot(QPointF at, const QColor& colour, int size = 1)
    {
        p.fillRect(QRectF(std::floor(at.x() * Rows) * Pixel, std::floor(at.y() * Rows) * Pixel, size * Pixel, size * Pixel), colour);
    }
    // A ring with the whole rainbow around it.
    void ring(QPointF at, double radius, double thick, double alpha, double turn)
    {
        constexpr int Parts = 96;
        for (int i = 0; i < Parts; i++)
        {
            const double a = 2 * Pi * i / Parts, b = 2 * Pi * (i + 1) / Parts, inner = std::max(0.0, radius - thick);
            p.setBrush(Hue(turn + double(i) / Parts, 0.6, alpha));
            p.drawPolygon(QPolygonF({at + Around(a, inner), at + Around(b, inner), at + Around(b, radius), at + Around(a, radius)}));
        }
    }
    // The edge of the white that ends the cut-in and of its opening: rainbow outside `radius`, deepest at it.
    void rainbow(QPointF at, double radius, double turn)
    {
        constexpr int Bands = 3;
        constexpr double Wide = 0.03;
        for (int i = 0; i < Bands; i++) ring(at, radius + Wide * (Bands - i), Wide, 0.35 + 0.25 * i, turn + i * 0.08);
    }
    KeyStoneBurst::Layer done(double bloom)
    {
        p.end();
        if (bloom <= 0) return {img, {}, 0};
        constexpr int Shrink = 8;
        const QSize small(img.width() / Shrink, Rows / Shrink);
        return {img, img.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).scaled(small * 4, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), bloom};
    }

private:
    QImage img;   // (before its painter, which has to go first)

public:
    QPainter p;
};

// Where every piece comes from, thrown once: the same burst on every device and in every battle.
struct Mote { double phase, speed, angle, hue; };
struct Spark { double born, life, speed, angle, hue; };
constexpr int Motes = 46, Sparks = 150, Spikes = 12;
constexpr int FewMotes = 20, FewSparks = 50;

struct Pieces
{
    std::array<Mote, Motes> motes;
    std::array<Spark, Sparks> sparks;
    std::array<double, Spikes> spikes;
    Pieces()
    {
        DuoPaint::Rng next{639};
        for (Mote& m : motes) m = {next(0, 1), next(1.6, 2.6), next(0, 2 * Pi), next(0, 1)};
        for (Spark& s : sparks)
        {
            const double late = next(0, 1);
            s = {late * late * 0.8, next(0.35, 0.85), next(0.6, 2.2), next(0, 2 * Pi), next(0, 1)};
        }
        for (double& s : spikes) s = next(0.34, 0.56);
    }
};
const Pieces& Thrown() { static const Pieces pieces; return pieces; }
}  // namespace

void KeyStoneBurst::Layer::show(QPainter& to, double strength) const
{
    if (pixels.isNull() || strength <= 0) return;
    const double wide = double(pixels.width()) / Rows;
    const QRectF all(-wide / 2, -0.5, wide, 1);
    to.save();
    to.scale(1, -1);
    to.setOpacity(strength);
    to.drawImage(all, pixels);
    if (!glow.isNull())
    {
        to.setCompositionMode(QPainter::CompositionMode_Plus);
        to.setRenderHint(QPainter::SmoothPixmapTransform);
        to.setOpacity(strength * bloom);
        to.drawImage(all, glow);
    }
    to.restore();
}

double KeyStoneBurst::Spread(double t) { return Smooth(SpreadFrom, White - 0.2, t); }

QPointF KeyStoneBurst::Shake(const Moment& m)
{
    if (m.light || m.t < Charge) return {};
    constexpr double PerSecond = 30;   // a new place this often
    const double k = m.t < Off ? 0.0035 * Power(m.t) : 0.002 + 0.013 * std::exp(-(m.t - Off) * 5);
    DuoPaint::Rng next{(unsigned long long)(m.t * PerSecond) + 1};
    next(0, 1);   // (neighbouring seeds start alike)
    return {next(-k, k), next(-k, k)};
}

QImage KeyStoneBurst::Stone(const QImage& own, double t)
{
    QImage stone = own.convertToFormat(QImage::Format_ARGB32);
    const double radius = stone.width() / 2.0, power = Power(t), on = On(t);
    for (int y = 0; y < stone.height(); y++)
    {
        QRgb* row = reinterpret_cast<QRgb*>(stone.scanLine(y));
        for (int x = 0; x < stone.width(); x++)
        {
            if (!qAlpha(row[x])) continue;
            const double bx = (x + 0.5) / radius - 1, by = 1 - (y + 0.5) / radius, l = std::hypot(bx, by);
            const double swirl = std::sin(std::atan2(by, bx) * 2 + l * 4 - t * 9);
            const QColor glass = QColor::fromRgba(row[x]), rainbow = Hue(swirl * 0.18 + l * 0.45 + t * 0.7, 0.6);
            const double colours = Clamped(power * (1.35 - 0.4 * l));
            const double white = Clamped((0.30 + 0.22 * on + 0.08 * std::sin(t * 18)) * power * 1.5 - l * 1.1);
            const auto mixed = [&](double a, double b) { return Clamped(Mix(Mix(a, b, colours), 1, white)); };
            row[x] = QColor::fromRgbF(mixed(glass.redF(), rainbow.redF()), mixed(glass.greenF(), rainbow.greenF()), mixed(glass.blueF(), rainbow.blueF()), glass.alphaF()).rgba();
        }
    }
    return stone;
}

QImage KeyStoneBurst::Lit(const QImage& picture, QPointF stone, double t)
{
    const double going = t < Off ? 0 : std::exp(-(t - Off) * 4), strength = 0.35 * Power(t) + 0.12 * On(t) + 0.4 * going;
    if (strength <= 0) return picture;
    constexpr double Far = 75;        // the light's reach in the picture's pixels ..
    constexpr double Steps = 5;       // .. which it covers in this many flat shades, as an artist would
    constexpr double Outline = 0.1;   // darker than this is the drawing's outline, which stays
    QImage lit = picture.convertToFormat(QImage::Format_ARGB32);
    const QColor tint = Hue(t * 0.7, 0.35);
    const double add[] = {tint.redF(), tint.greenF(), tint.blueF()};
    for (int y = 0; y < lit.height(); y++)
    {
        QRgb* row = reinterpret_cast<QRgb*>(lit.scanLine(y));
        for (int x = 0; x < lit.width(); x++)
        {
            const QColor c = QColor::fromRgba(row[x]);
            if (c.alphaF() < 0.5 || c.lightnessF() < Outline) continue;
            const double shade = Clamped(1.15 - std::hypot(x - stone.x(), y - stone.y()) / Far);
            const double k = std::floor(shade * Steps) / Steps * strength * 0.45;
            row[x] = QColor::fromRgbF(Clamped(c.redF() + add[0] * k), Clamped(c.greenF() + add[1] * k), Clamped(c.blueF() + add[2] * k), c.alphaF()).rgba();
        }
    }
    return lit;
}

KeyStoneBurst::Layer KeyStoneBurst::Rays(const Moment& m)
{
    if (m.t < Charge) return {};
    PixelLayer layer(m.aspect);
    layer.p.fillRect(QRectF(-m.aspect, -1, 2 * m.aspect, 2), QColor(5, 4, 14, int(215 * Power(m.t))));
    const double on = On(m.t), length = RushIn(Off - 0.02, Off + 0.22, m.t) * (m.aspect + 0.5);
    if (on > 0)
    {
        constexpr int Rays = 28;   // (turning so slowly that fewer than three of them a second cross a place)
        for (int i = 0; i < Rays; i++)
        {
            const double a = 2 * Pi * i / Rays + m.t * 0.55, half = Pi / Rays;
            const bool deep = i & 1;
            layer.p.setBrush(QColor::fromHsvF(Fract(i / 14.0 - m.t * 0.5), deep ? 0.85 : 0.55, deep ? 0.75 : 1, on));
            layer.p.drawPolygon(QPolygonF({m.at, m.at + Around(a - half, length), m.at + Around(a + half, length)}));
        }
    }
    return layer.done(m.light ? 0 : 0.25 * on);
}

void KeyStoneBurst::Gather(QPainter& p, const Moment& m)
{
    if (m.t <= Charge || m.t >= Off) return;
    PixelLayer layer(m.aspect);
    const double power = Power(m.t), since = m.t - Charge;
    for (int i = 0; i < (m.light ? FewMotes : Motes); i++)
    {
        const Mote& mote = Thrown().motes[i];
        const double way = Fract(mote.phase + since * mote.speed), radius = 0.62 * std::pow(1 - way, 1.5) + 0.09, angle = mote.angle + way * 2.6;
        constexpr int Tail = 4;
        for (int j = Tail; j >= 0; j--)
            layer.dot(m.at + Around(angle - 0.05 * j, radius + 0.013 * j), Hue(mote.hue + m.t, j ? 0.7 : 0.25, power * std::sqrt(way) * (1 - 0.2 * j) * 1.8), j ? 1 : 3);
    }
    const int rings = m.light ? 1 : 3;
    for (int i = 0; i < rings; i++)
    {
        const double way = Fract(since * 2.5 + double(i) / rings);
        layer.ring(m.at, 0.5 * (1 - way) + 0.12, 0.008, power * way, m.t);
    }
    layer.done(m.light ? 0 : 0.9).show(p);
}

void KeyStoneBurst::Glow(QPainter& p, const Moment& m)
{
    const double power = Power(m.t), on = On(m.t), alpha = 0.35 * power - 0.05 * on;
    if (alpha <= 0) return;
    const double radius = 0.16 + 0.10 * power + 0.12 * on + 0.012 * std::sin(m.t * 16);
    QRadialGradient glow(m.at, radius);
    glow.setColorAt(0, QColor::fromRgbF(1, 1, 1, alpha));
    glow.setColorAt(0.35, Hue(m.t * 0.8, 0.45, alpha * 0.6));
    glow.setColorAt(1, Qt::transparent);
    p.save();
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    p.setBrush(glow);
    p.drawEllipse(m.at, radius, radius);
    p.restore();
}

void KeyStoneBurst::Burst(QPainter& p, const Moment& m)
{
    const double since = m.t - Off;
    if (since < 0) return;
    PixelLayer layer(m.aspect);
    for (int i = 0; i < (m.light ? 1 : 3); i++)
    {
        const double u = since - 0.12 * i;
        if (u > 0) layer.ring(m.at, 0.13 + u * 2.3, 0.05 * std::exp(-1.5 * u) + 0.008, std::exp(-2.3 * u), m.t + i * 0.3);
    }
    for (int i = 0; i < (m.light ? FewSparks : Sparks); i++)
    {
        const Spark& spark = Thrown().sparks[i];
        const double u = since - spark.born, left = 1 - u / spark.life;
        if (u < 0 || left < 0) continue;
        constexpr int Tail = 5;
        for (int j = Tail; j >= 0; j--)
        {
            const double then = std::max(0.0, u - 0.012 * j), radius = 0.12 + spark.speed * then * (1 - 0.25 * then);
            layer.dot(m.at + Around(spark.angle, radius), Hue(spark.hue, j ? 0.75 : 0.2, left * (1 - 0.16 * j) * 1.5), j ? 1 : 2);
        }
    }
    const double shot = RushIn(Off, Off + 0.12, m.t);
    layer.p.setBrush(QColor(255, 255, 255, 235));
    for (int i = 0; i < Spikes; i++)
    {
        const double a = 2 * Pi * i / Spikes - 0.4 * m.t, length = (Thrown().spikes[i] + 0.05 * std::sin(14 * m.t + i)) * shot;
        const QPointF side = Around(a + Pi / 2, 0.022);
        if (length > 0.14) layer.p.drawPolygon(QPolygonF({m.at + Around(a, 0.14) - side, m.at + Around(a, length), m.at + Around(a, 0.14) + side}));
    }
    // The card's one white: it grows out of the stone until nothing else is left.
    const double grown = RushOut(White - 0.40, White, m.t) * (m.aspect + 0.6);
    if (grown > 0)
    {
        layer.rainbow(m.at, grown, m.t);
        layer.p.setBrush(Qt::white);
        layer.p.drawEllipse(m.at, grown, grown);
    }
    layer.done(m.light ? 0 : 0.7).show(p);
}

void KeyStoneBurst::Opening(QPainter& p, const Moment& m, double frames)
{
    const double way = Clamped(frames / OpeningFrames), hole = way * way * (m.aspect / 2 + 0.6);
    if (way >= 1) return;
    PixelLayer layer(m.aspect);
    layer.p.fillRect(QRectF(-m.aspect, -1, 2 * m.aspect, 2), Qt::white);
    layer.rainbow(m.at, hole, m.t);
    layer.p.setCompositionMode(QPainter::CompositionMode_Clear);
    layer.p.setBrush(Qt::white);
    layer.p.drawEllipse(m.at, hole, hole);
    layer.done(m.light ? 0 : 0.35).show(p);
}
