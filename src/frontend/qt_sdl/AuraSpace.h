/*
    Duotone: the room round a Pokemon in battle, for an aura in three dimensions (GPL-3.0, same as melonDS;
    Duotone's docs/BATTLE_ENGINE.md "Affix effects").

    An aura is made of pieces, each with a place in the room: so far to the right, up and towards you from the
    middle of the Pokemon's feet, in its own pixels. This decides what that makes of the picture, for every
    aura the same way: seen from a little above, as the battle's camera sees them, a piece further away is
    smaller and darker; what is behind the Pokemon is hidden by it, what is before it goes over it; and a
    nearer piece covers a further one, whatever order they were made in.

    Pure. The auras themselves: LegendAuras.cpp.
*/
#ifndef AURASPACE_H
#define AURASPACE_H

#include <vector>

#include "GlowPaint.h"

struct AuraPlace { double right = 0, up = 0, toward = 0; };

class AuraSpace
{
public:
    using Rgb = GlowPaint::Rgb;
    // dark: what a colour turns towards far behind.
    AuraSpace(const SpriteShape& shape, Rgb dark) : m(shape), shade(dark) {}

    // How wide a ring round it is: half of the Pokemon, within bounds (a tiny one keeps some room, a wide one
    // stays on the canvas). How tall it is.
    double girth() const;
    double tall() const { return m.box.h() + 1; }
    // A place on a ring round it. way: 0 nearest to you, then to the right, half a Turn right behind it.
    static AuraPlace Round(double way, double radius, double up);

    // One piece: its pixels, counted from its place (down is more), all at its depth.
    class Piece
    {
    public:
        double size;            // 1 beside the Pokemon; more when nearer
        double away;            // -1 (a wide ring's nearest) .. 1 (its furthest)
        int x() const { return int(std::floor(left)); }     // the picture's column its place is in
        void put(double x, double y, Rgb c, double a = 1);

    private:
        friend class AuraSpace;
        AuraSpace* space;
        double left, top, dark;
    };
    Piece at(const AuraPlace& place);

    // Pieces most auras need.
    void dot(const AuraPlace& place, Rgb c, double a = 1) { at(place).put(0, 0, c, a); }
    void stamp(const AuraPlace& place, const char* drawing, Rgb c, Rgb bright, double a = 1);
    void ball(const AuraPlace& place, double radius, const GlowPaint::Palette& p, double a = 1);        // lit from the top left
    // f(way, u) for every step along a ring or a part of one, fine enough to leave no gaps. u: 0-1 along it.
    // What f makes is one sheet: where two steps next to each other land on the same pixel it counts once, or
    // a see-through sheet would show stripes.
    template <class F> void along(double from, double length, double radius, F f)
    {
        const int steps = StepsAlong(length, radius);
        sheet = ++sheets;
        for (int j = 0; j <= steps; j++) f(from + length * j / steps, double(j) / steps);
        sheet = 0;
    }

    // Everything made so far onto the picture: behind it, and before it (`front` round it, `over` on it).
    void paint(GlowPaint::Layer& back, GlowPaint::Layer& front, GlowPaint::Layer& over);

    // How many steps leave no gap even where the ring comes nearest, and so is drawn largest.
    static int StepsAlong(double length, double radius);

private:
    struct Pixel { float x, y, a; Rgb c; };
    struct Made { double toward; size_t first; int sheet; };
    const SpriteShape& m;
    Rgb shade;
    std::vector<Pixel> pixels;
    std::vector<Made> made;         // each piece's pixels go up to the next one's first
    int sheet = 0, sheets = 0;      // the one being made (0: none), and how many so far
};

#endif
