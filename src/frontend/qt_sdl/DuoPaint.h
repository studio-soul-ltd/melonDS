/*
    Duotone: small painting helpers shared by our App screens (GPL-3.0, same as melonDS).
    Moved out of IntroDream.cpp (2026-12-14) when the boss reveal (RevealScreen, since gone) needed the same
    silhouette tint; PlaceBanner.cpp and TextUI.cpp still keep their own EaseOut.
*/
#ifndef DUOPAINT_H
#define DUOPAINT_H

#include <QColor>
#include <QImage>
#include <QPainter>
#include <algorithm>

namespace DuoPaint
{
// 0-1 eased out (a cubic: quick start, soft landing); t outside 0-1 is clamped
inline double EaseOut(double t) { t = std::clamp(t, 0.0, 1.0); return 1 - (1 - t) * (1 - t) * (1 - t); }

// 0-1 eased in and out (smoothstep); t outside 0-1 is clamped
inline double EaseInOut(double t) { t = std::clamp(t, 0.0, 1.0); return t * t * (3 - 2 * t); }

// The same numbers on every device (the dream's discs and motes, the swarm's Unown): a 64-bit
// LCG, not <random>'s distributions (their output differs between the Mac's and Android's
// standard libraries). r(a, b) = the next number in [a, b).
struct Rng
{
    unsigned long long s;
    double operator()(double a, double b)
    {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return a + (b - a) * double(s >> 11) * (1.0 / 9007199254740992.0);
    }
};

// `c` with alpha `a` (0-1, clamped)
inline QColor WithAlpha(QColor c, double a)
{
    c.setAlphaF(std::clamp(a, 0.0, 1.0));
    return c;
}

// `img` with `amount` (0-1) of `colour` over its pixels (the clear ones stay clear): 1 = a
// silhouette of that colour
inline QImage Tinted(const QImage& img, const QColor& colour, double amount)
{
    QImage out = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter c(&out);
    c.setCompositionMode(QPainter::CompositionMode_SourceAtop);
    c.setOpacity(std::clamp(amount, 0.0, 1.0));
    c.fillRect(out.rect(), colour);
    return out;
}
}

#endif
