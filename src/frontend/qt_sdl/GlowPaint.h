/*
    Duotone: the paint of the affixes' effects in battle (GPL-3.0, same as melonDS): colours, layers of pixels on
    SpriteShape's canvas, small drawings, and numbers that look random but are the same every time (an effect is
    a function of the time). Used by AffixGlow.cpp, AuraSpace.cpp and LegendAuras.cpp.

    Pure.
*/
#ifndef GLOWPAINT_H
#define GLOWPAINT_H

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

#include "SpriteShape.h"

namespace GlowPaint
{
constexpr int Side = SpriteShape::Side;
constexpr double Turn = 6.283185307179586;

struct Rgb { int r, g, b; };
constexpr Rgb White {255, 255, 255};
constexpr Rgb Hex(melonDS::u32 c) { return {int(c >> 16 & 255), int(c >> 8 & 255), int(c & 255)}; }
inline melonDS::u16 Colour555(Rgb c) { return melonDS::u16(c.r >> 3 | (c.g >> 3) << 5 | (c.b >> 3) << 10); }
inline Rgb Rgb888(melonDS::u16 c) { return {(c & 31) << 3 | (c >> 2 & 7), (c >> 5 & 31) << 3 | (c >> 7 & 7), (c >> 10 & 31) << 3 | (c >> 12 & 7)}; }
// In a few steps: a colour that changes all the time takes no more than that many of the picture's 31.
Rgb Mix(Rgb a, Rgb b, double k, int steps = 6);
struct Palette { Rgb deep, mid, light; };       // a legendary's own (AffixLooks)
using Ramp = std::initializer_list<Rgb>;        // from the outside in
inline Rgb Of(Ramp r, double k) { return r.begin()[std::clamp(int(k * double(r.size())), 0, int(r.size()) - 1)]; }

inline double Clamp(double v, double a = 0, double b = 1) { return v < a ? a : v > b ? b : v; }
inline double Part(double v) { return v - std::floor(v); }
double Hash(melonDS::s32 a, melonDS::s32 b = 0);        // 0-1
float Noise(double x, double y);                        // 0-1, smooth

// The colours of one picture, by number (0: clear).
struct Colours
{
    std::vector<Rgb> list;
    static constexpr size_t Most = 31;
    melonDS::u8 of(Rgb c);                              // (the nearest one, once it is full)
};

// Pixels drawn over one another. A pixel has one colour: the one that shows most of it.
class Layer
{
public:
    explicit Layer(Colours& c) : colours(c) {}
    void put(double x, double y, Rgb c, double a = 1);
    void over(const Layer& top);
    // (not in the object: the emulator's thread has half a megabyte of stack on a Mac)
    std::vector<melonDS::u8> number = std::vector<melonDS::u8>(Side * Side);
    std::vector<float> alpha = std::vector<float>(Side * Side);
    SpriteShape::Box used;

private:
    Colours& colours;
};

template <class F> void Each(const SpriteShape::Box& box, F f)
{
    for (int y = box.y0; y <= box.y1; y++) for (int x = box.x0; x <= box.x1; x++) f(x, y, size_t(SpriteShape::At(x, y)));
}

// Small drawings: # in a colour, o in its bright one, / the next row.
inline const char* const Dot = "#", * const Square = "##/##", * const Star = "..#../..#../##o##/..#../..#..", * const Spark = ".#./#o#/.#.",
    * const Leaf = "....###/..###o#/.###o##/###o##./##o##../#o##.../#......", * const Leaf2 = "###..../#o###../##o###./.##o###/..##o##/...##o#/......#", * const Note = "..##./..#.#/..#../###../###..",
    * const Notes = ".#####/.#...#/.#...#/##..##/##..##",
    * const Flake = "#.#.#/.#o#./#ooo#/.#o#./#.#.#";
struct Size { int w, h; };
Size SizeOf(const char* drawing);
template <class F> void EachOf(const char* drawing, F f)        // f(column, row, bright)
{
    int i = 0, j = 0;
    for (const char* p = drawing; *p; p++)
    {
        if (*p == '/') { i = 0; j++; continue; }
        if (*p != '.') f(i, j, *p == 'o');
        i++;
    }
}
// ... one with its middle at (x, y)
void Stamp(Layer& to, double x, double y, const char* drawing, Rgb c, Rgb bright, double a = 1);

// The Pokemon's outline, `r` pixels out, as strong as `where(x, y)` says.
template <class F> void Outline(Layer& to, const SpriteShape& m, Rgb c, double a, double r, F where)
{
    Each(m.box.wider(int(r) + 2), [&](int x, int y, size_t i) {
        const double d = m.dist[i];
        if (d < r || d >= r + 1) return;
        const double q = where(x, y);
        if (q > 0) to.put(x, y, c, a * q);
    });
}
}

#endif
