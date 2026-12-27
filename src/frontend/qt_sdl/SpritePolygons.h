/*
    Duotone: a battle sprite's polygons in the game's 3D picture (GPL-3.0, same as melonDS). The game
    sends a sprite as a few flat pictures from its sheet. They are told from the rest by where the
    sheet is in texture memory, and where each of the sheet's pixels is in the 3D world is read off
    their corners. For what is drawn on or round a sprite: OutfitPolygons.h, SpriteShape.h.

    Pure: polygons in.
*/
#ifndef SPRITEPOLYGONS_H
#define SPRITEPOLYGONS_H

#include <optional>
#include <utility>
#include <vector>

#include "GPU3D.h"

namespace SpritePolygons
{
constexpr double TexelUnit = 16;    // texture coordinates are in 1/16 texels

// Each with its place in the picture's list, in that order.
using List = std::vector<std::pair<melonDS::u32, const melonDS::Polygon*>>;
struct Sprite { List body, shadow; };
// The sprite whose sheet and palette are at these addresses, in a picture of `count` polygons. (Its
// shadow on the ground is sent the same way, in another palette.)
Sprite Find(const melonDS::Polygon* const* picture, melonDS::u32 count, melonDS::u32 texture, melonDS::u32 palette);

// Pixels -> clip coordinates (each of x, y, z, w = a * column + b * row + c).
struct ToClip { double Of[4][3]; };
// ... the sheet's, as this polygon shows them. None: a sliver at the picture's edge.
std::optional<ToClip> SheetToClip(const melonDS::Polygon& polygon);

// The polygon IDs left for our see-through polygons in one picture, from the other end than the
// game's. One count for the whole picture: of two see-through polygons with one ID, the DS draws only
// the first where they overlap.
struct Ids { melonDS::u32 next = 62; };
}

#endif
