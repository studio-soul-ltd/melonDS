/*
    Duotone: what a battle sprite wears, as polygons among the game's own (GPL-3.0, same as melonDS;
    Duotone's docs/DRESS_UP.md "In battle"). The game sends a sprite as a few flat pictures, each a
    cell of its sheet. Which cell is read off a polygon's texture coordinates, and where the cell's
    pixels are in the 3D world off its corners: so what is placed on a cell (OutfitDraw::place) goes
    where the game put that cell, whatever the camera, the move or the size of the window. The
    sprite's shadow on the ground is sent the same way, and is dressed too.

    Pure: polygons in, quads out. BattleOutfits.h has the game and the pictures.
*/
#ifndef OUTFITPOLYGONS_H
#define OUTFITPOLYGONS_H

#include <functional>
#include <vector>

#include "AddedPolygons.h"
#include "OutfitDraw.h"
#include "PokeSprite.h"

class OutfitPolygons
{
public:
    using Cells = std::vector<std::vector<PokeSprite::CellPicture>>;
    // A cell's pixels -> clip coordinates (each of x, y, z, w = a * column + b * row + c).
    struct ToClip { double Of[4][3]; };
    // The polygons of one sprite in a picture: the sprite itself, or its shadow.
    struct Parts
    {
        PokeSprite::Pose pose;          // the cells shown, the nearest first; each `at` leaves the cell's pixels as they are
        std::vector<ToClip> toClip;     // one per part of the pose
        const melonDS::Polygon* like = nullptr;     // one of them (null: none in the picture)
        melonDS::u32 first = 0, last = 0;           // where they are in the picture's list
        melonDS::s32 nearest = 0, farthest = 0;     // in its depth buffer
        bool blended = false;           // see-through, and each part shows those behind it
    };
    struct Sprite { Parts body, shadow; };
    // A prop's picture in texture memory.
    struct Picture { melonDS::u32 texParam = 0, texPalette = 0; };
    using PictureOf = std::function<Picture(const OutfitDraw::Placed&)>;   // texParam 0: there is no room for it

    // The sprite whose sheet and palette are at these addresses, in a picture of `count` polygons.
    static Sprite Find(const melonDS::Polygon* const* picture, melonDS::u32 count, melonDS::u32 texture, melonDS::u32 palette, const Cells& cells);
    // The polygon IDs left for the see-through props of a picture, from the parts' other end (these count
    // up from 0; 63 is the speech bubbles'). One count for all its sprites: of two see-through polygons
    // with one ID, the DS draws only the first where they overlap.
    struct Ids { melonDS::u32 next = 62; };
    // The props placed on `parts` (OutfitDraw::place with its pose) as quads.
    static void Dress(const Parts& parts, const std::vector<OutfitDraw::Placed>& placed, const PictureOf& picture, Ids& ids,
                      std::vector<melonDS::AddedQuad>& quads);
    // ... and on the shadow, which is one colour wherever it falls.
    static void DressShadow(const Parts& parts, const std::vector<OutfitDraw::Placed>& placed, const PictureOf& picture,
                            std::vector<melonDS::AddedQuad>& quads);
};

#endif
