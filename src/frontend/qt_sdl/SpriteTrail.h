/*
    Duotone: where a battle sprite was a moment ago (GPL-3.0, same as melonDS), for an aura that shows it (Dialga's echoes:
    LegendAuras.cpp).

    Pure.
*/
#ifndef SPRITETRAIL_H
#define SPRITETRAIL_H

#include <deque>
#include <vector>

#include "SpriteShape.h"

class SpriteTrail
{
public:
    struct Shape { double at = 0; std::vector<int> echo; };     // the pixels an echo of it shows
    void note(const SpriteShape& shape, double now);
    const Shape* before(double now, double ago) const;          // null: not seen yet
    void clear() { shapes.clear(); }

private:
    std::deque<Shape> shapes;
};

#endif
