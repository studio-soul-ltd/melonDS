/*
    Duotone: how many pixels a place behind a page is drawn with (GPL-3.0, same as melonDS). PlacePicture.cpp's;
    Duotone's docs/EMULATOR_BATTLE_UI.md "The place behind the team preview".

    The picture must not get softer while somebody looks at it. So its size is found while the camera is still on
    its way in: each size is judged by the median of a few pictures, too slow is a step down, and in time ends it.
    When the camera rests the size is fixed: never down again, and never back up.

    It starts as fine as it may be: on a computer finer than the window (brought down on the graphics chip, for
    smooth edges), on a phone at the window's own size. That is this page's own rule: every other off-screen view
    starts a phone at a million pixels (Sharpness.h).

    Pure: no OpenGL, no clock.
*/
#ifndef PLACESIZE_H
#define PLACESIZE_H

#include <algorithm>
#include <cmath>
#include <vector>

#include <QSize>

class PlaceSize
{
public:
    static constexpr double FinerAtLeast = 1.25;   // less than this over the window's size only smears it
    static constexpr double MostPixels = 8.4e6, FewestPixels = 3.0e5;
    static constexpr double Step = 0.8;
    // What a picture may take, waited for to the end: a third of a frame while it is finer than the window (that is
    // a luxury), two thirds at the window's own size and under it
    static constexpr double FinerMs = 5.5, PlainMs = 11;
    // The first pictures at a size don't count (shaders compile, framebuffers are made); then this many are judged
    static constexpr int Warming = 2, Judged = 7;

    // `finest`: times the window's width and height to start with
    explicit PlaceSize(double finest) : times(finest) {}

    // How much finer than `window` it is drawn: 1 = its own size, under 1 = fewer pixels than it has
    double finer(QSize window) const
    {
        const double k = std::min(times, std::sqrt(MostPixels / pixels(window)));
        return k > 1 && k < FinerAtLeast ? 1 : k;
    }
    QSize of(QSize window) const
    {
        const double k = finer(window);
        return k == 1 ? window : QSize(std::max(1, int(window.width() * k)), std::max(1, int(window.height() * k)));
    }

    bool judging() const { return !fixed; }
    void fix() { fixed = true; }

    // A picture at of(window) took `ms`. True: too slow, the next one is a step smaller (`median` says how slow)
    bool took(QSize window, double ms)
    {
        if (fixed || ++seen <= Warming) return false;
        costs.push_back(ms);
        if (int(costs.size()) < Judged) return false;
        std::nth_element(costs.begin(), costs.begin() + Judged / 2, costs.end());
        median = costs[Judged / 2];
        costs.clear();
        seen = 0;
        const double k = finer(window);
        const bool slow = median > (k > 1 ? FinerMs : PlainMs);
        if (!slow || pixels(window) * k * k * Step * Step < FewestPixels) { fix(); return false; }
        times = k * Step;
        return true;
    }
    double median = 0;   // of the last size judged; 0: none yet

private:
    static double pixels(QSize s) { return std::max(1.0, double(s.width()) * s.height()); }

    double times;
    bool fixed = false;
    int seen = 0;
    std::vector<double> costs;
};

#endif
