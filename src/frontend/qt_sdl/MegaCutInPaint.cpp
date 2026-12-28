/*
    Duotone: the drawing of the trainer's cut-in (MegaCutInPaint.h).

    Everything is laid out in screen heights from the middle of the game's picture, y up; the band's own
    parts in the same units on axes turned with it.
*/
#include "MegaCutInPaint.h"

#include <algorithm>
#include <cmath>

#include <QPainterPath>

namespace
{
constexpr double Pi = 3.14159265358979;

constexpr double BandTilt = 0.12, BladeTilt = -0.07;   // radians
constexpr double ShutFrom = 1.22, ShutEnd = 1.52;
constexpr double WideFrom = 0.46, WideEnd = 0.68;      // from the eyes to the whole of them
constexpr double StoneFrom = 0.62, StoneFull = 0.84, StoneFlash = 0.86;
constexpr double Reach = 1.4;                          // further than any screen's edge, sideways

double Clamped(double x) { return std::clamp(x, 0.0, 1.0); }
double Fract(double x) { return x - std::floor(x); }
double Mix(double a, double b, double t) { return a + (b - a) * t; }
double Smooth(double a, double b, double x) { const double t = Clamped((x - a) / (b - a)); return t * t * (3 - 2 * t); }
double RushIn(double a, double b, double x) { return 1 - std::pow(1 - Clamped((x - a) / (b - a)), 4); }
double RushOut(double a, double b, double x) { return std::pow(Clamped((x - a) / (b - a)), 3); }
QColor Dark(QRgb c, double k) { const QColor q(c); return QColor::fromRgbF(q.redF() * k, q.greenF() * k, q.blueF() * k); }

// How far the band is open at t, 0 .. 1; `out` = how far it has shut again.
struct Band
{
    double in, out, open;
    explicit Band(double t) : in(RushIn(0, MegaCutInPaint::OpenSeconds, t)), out(RushOut(ShutFrom, ShutEnd, t)), open(in * (1 + 0.05 * t) * (1 - out)) {}
    double top(double x) const { return 0.31 * open + (0.035 * Ridge(x * 0.9 + 0.2) + 0.02 * (Fract(x * 1.7) >= 0.5)) * (1 - out); }
    double bottom(double x) const { return -0.29 * open - (0.045 * Ridge(x * 0.7 + 0.6) + 0.02 * (Fract(x * 1.3 + 0.3) >= 0.6)) * (1 - out); }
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
    // halftone dots, smaller further up
    constexpr double Pitch = 1 / 46.0;
    p.setBrush(QColor(0, 0, 0, 140));
    for (double y = low; y < 0.05; y += Pitch / 2)
    {
        const double size = 0.42 * Clamped(0.5 - (y + 0.29 * band.open) * 1.7) * Pitch;
        if (size < Pitch / 12) break;
        const bool odd = int(std::lround((y - low) / (Pitch / 2))) & 1;
        for (double x = -1.1 + (odd ? Pitch / 2 : 0); x < 1.1; x += Pitch) p.drawEllipse(QPointF(x, y), size, size);
    }
}

// The Key Stone, a glass ball with a turning rainbow, in the picture's own pixels.
QImage KeyStone(double radius, double t)
{
    const int n = int(std::ceil(radius)) * 2;
    QImage stone(n, n, QImage::Format_ARGB32_Premultiplied);
    stone.fill(0);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
        {
            const double bx = (x + 0.5 - n / 2.0) / radius, by = (n / 2.0 - y - 0.5) / radius, l = std::hypot(bx, by);
            if (l > 1) continue;
            const double swirl = std::sin(std::atan2(by, bx) * 2 + l * 4 - t * 5), lit = 0.55 + 0.45 * Smooth(0.5, 0.8, t);
            double c[3];
            for (int i = 0; i < 3; i++)
            {
                const double rainbow = 0.55 + 0.45 * std::cos(2 * Pi * (i / 3.0 + swirl * 0.18 + l * 0.45 + t * 0.25));
                const double glass[] = {0.75, 0.9, 1}, rim[] = {0.1, 0.12, 0.25};
                c[i] = l > 0.93 ? rim[i] : Mix(glass[i], rainbow, 0.75) * lit;
            }
            if (std::hypot(bx + 0.3, by - 0.35) < 0.22) c[0] = c[1] = c[2] = 1;
            stone.setPixel(x, y, QColor::fromRgbF(Clamped(c[0]), Clamped(c[1]), Clamped(c[2])).rgb());
        }
    return stone;
}

// The light of the stone at `at`: a glow, a long star, turning rays, one ring going out.
void PaintLight(QPainter& p, QPointF at, double t)
{
    const double on = Smooth(StoneFrom, StoneFull, t), flash = std::exp(-std::pow((t - StoneFlash) / 0.09, 2));
    if (on <= 0) return;
    p.save();
    p.translate(at);
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    p.setPen(Qt::NoPen);
    const auto rainbow = [&](double turn, double alpha) { return QColor::fromHsvF(Fract(turn + t * 0.6), 0.5, 1, Clamped(alpha)); };
    constexpr int Rays = 14;
    for (int i = 0; i < Rays; i++)
    {
        const double a = 2 * Pi * i / Rays + t * 0.5, length = (0.22 + 0.16 * std::sin(i * 2.4 + t * 5)) * (0.8 + 0.5 * flash), half = 0.035;
        QRadialGradient fade(QPointF(0, 0), length);
        fade.setColorAt(0, rainbow(double(i) / Rays, on * (0.5 + 0.4 * flash)));
        fade.setColorAt(1, Qt::transparent);
        p.setBrush(fade);
        p.drawPolygon(QPolygonF({{0, 0}, {std::cos(a - half) * length, std::sin(a - half) * length}, {std::cos(a + half) * length, std::sin(a + half) * length}}));
    }
    const auto spark = [&](double wide, double high)
    {
        p.setBrush(QColor(255, 255, 255, int(255 * Clamped(on * (0.75 + flash)))));
        p.drawPolygon(QPolygonF({{-wide, 0}, {0, high}, {wide, 0}, {0, -high}}));
    };
    spark(0.75 * (0.8 + 0.4 * flash), 0.012);
    spark(0.010, 0.30 * (0.8 + 0.4 * flash));
    QRadialGradient glow(QPointF(0, 0), 0.30);
    glow.setColorAt(0, QColor(255, 255, 255, int(255 * on)));
    glow.setColorAt(0.14, QColor(255, 255, 255, int(190 * on)));
    glow.setColorAt(0.3, rainbow(0.55, 0.35 * on));
    glow.setColorAt(1, Qt::transparent);
    p.setBrush(glow);
    p.drawEllipse(QPointF(0, 0), 0.30, 0.30);
    const double out = (t - 0.80) * 1.7;
    if (out > 0)
    {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(rainbow(0.3, std::exp(-(t - 0.80) * 4)), 0.03));
        p.drawEllipse(QPointF(0, 0), out, out);
    }
    QRadialGradient burst(QPointF(0, 0), 1.3);
    burst.setColorAt(0, QColor(255, 255, 255, int(200 * flash)));
    burst.setColorAt(1, Qt::transparent);
    p.fillRect(QRectF(-2 * Reach, -1, 4 * Reach, 2), burst);
    p.restore();
}

// Where the band's contents are sideways: they rush in with it and out with it.
double Slide(const Band& band) { return (1 - band.in) * 2.6 - band.out * 3.2; }

// No picture of the trainer: the stone alone, coming nearer.
void PaintStone(QPainter& p, const Band& band, double t)
{
    constexpr double Ball = 14;
    const double pixel = 0.0136 * (1 + 0.10 * t);   // (as large as a trainer's)
    const QImage stone = KeyStone(Ball, t);
    p.save();
    p.translate(Slide(band), 0);
    p.scale(pixel, -pixel);
    p.drawImage(QPointF(-stone.width() / 2.0, -stone.height() / 2.0), stone);
    p.restore();
    PaintLight(p, QPointF(Slide(band), 0), t);
}

// The trainer: close on the eyes, then the snap back to the whole of them. y is up here, a picture's down.
void PaintTrainer(QPainter& p, const QImage& picture, const MegaCutInPaint::Trainer& who, const Band& band, double t)
{
    const double wide = RushIn(WideFrom, WideEnd, t), w = picture.width();
    const double pixel = Mix(0.0225 * (1 + 0.10 * t), 0.0136 * (1 + 0.05 * t), wide);   // a picture's pixel in screen heights
    const QPointF eyes = QPointF(0.02, 0.02) - (who.eyes - QPointF(w / 2, 0)) * pixel;
    const QPointF feet(Mix(eyes.x(), 0.10 - 0.05 * t, wide) + Slide(band), Mix(eyes.y(), -0.43, wide));
    const auto draw = [&](const QImage& img, QPointF bottomLeft)
    {
        p.save();
        p.translate(bottomLeft);
        p.scale(pixel, -pixel);
        p.drawImage(QPointF(0, -img.height()), img);
        p.restore();
    };
    QImage shadow = picture;
    {
        QPainter black(&shadow);
        black.setCompositionMode(QPainter::CompositionMode_SourceIn);
        black.fillRect(shadow.rect(), QColor(5, 5, 5));
    }
    const QPointF corner = feet - QPointF(w / 2 * pixel, 0);
    draw(shadow, corner - QPointF(0.035, 0));
    draw(picture, corner);
    const QImage stone = KeyStone(who.ball, t);
    const QPointF hand = corner + who.hand * pixel, half(stone.width() / 2.0 * pixel, stone.height() / 2.0 * pixel);
    draw(stone, hand - half);
    PaintLight(p, hand, t);
}
}  // namespace

void MegaCutInPaint::Draw(QPainter& p, const QRectF& screen, const Trainer& trainer, const QImage& picture, double t)
{
    const Band band(t);
    p.save();
    p.fillRect(screen, QColor(0, 0, 0, int(184 * band.in * (1 - band.out))));
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.setClipRect(screen);
    p.translate(screen.center());
    p.scale(screen.height(), -screen.height());
    p.setPen(Qt::NoPen);

    const auto turned = [&](double tilt, auto&& draw)
    {
        p.save();
        p.rotate(-tilt * 180 / Pi);
        draw();
        p.restore();
    };
    turned(BladeTilt, [&]   // a flat blade behind the band, moving the other way
    {
        const auto half = [&](double x) { return std::max(0.0, 0.40 * band.in - 0.10 * std::abs(Fract(x * 0.55 - t * 0.25) - 0.5)) * (1 - band.out); };
        QPolygonF blade;
        for (double x = -Reach; x <= Reach; x += 0.05) blade << QPointF(x, 0.02 + half(x));
        for (double x = Reach; x >= -Reach; x -= 0.05) blade << QPointF(x, 0.02 - half(x));
        p.setBrush(Dark(trainer.colour, 0.42));
        p.drawPolygon(blade);
    });
    QPainterPath inside;
    inside.addPolygon(band.shape(0.011));
    turned(BandTilt, [&]
    {
        p.setBrush(Qt::white);
        p.drawPolygon(band.shape(0));   // the white edge: what the picture inside leaves of it
        p.setClipPath(inside, Qt::IntersectClip);
        PaintShards(p, band, trainer.colour, t);
    });
    p.setClipPath(QTransform().rotate(-BandTilt * 180 / Pi).map(inside), Qt::IntersectClip);
    if (picture.isNull()) PaintStone(p, band, t);
    else PaintTrainer(p, picture, trainer, band, t);
    p.restore();
}
