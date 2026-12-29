/*
    Duotone: the curves the Mega cut-in moves on (GPL-3.0, same as melonDS), shared by its card
    (MegaCutInPaint.cpp), the Key Stone's burst (KeyStoneBurst.cpp) and its clock (MegaCutIn.cpp). `a` and `b` are when a movement
    begins and ends, `x` is now; every one runs from 0 to 1 and stays there.
*/
#ifndef CUTINCURVES_H
#define CUTINCURVES_H

#include <algorithm>
#include <cmath>

namespace CutInCurves
{
constexpr double Pi = 3.14159265358979;
constexpr double FramesPerSecond = 60;   // the game's, which the whole scene is timed in

inline double Clamped(double x) { return std::clamp(x, 0.0, 1.0); }
inline double Fract(double x) { return x - std::floor(x); }
inline double Mix(double a, double b, double t) { return a + (b - a) * t; }
inline double Smooth(double a, double b, double x) { const double t = Clamped((x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline double RushIn(double a, double b, double x) { return 1 - std::pow(1 - Clamped((x - a) / (b - a)), 4); }   // fast, then landing
inline double RushOut(double a, double b, double x) { return std::pow(Clamped((x - a) / (b - a)), 3); }          // slow, then away
}

#endif
