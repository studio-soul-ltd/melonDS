/*
    Duotone: who fights, in a picture of a battle (GPL-3.0, same as melonDS): the Pokemon and trainers
    the game lays flat on the picture, found among the polygons it sent (GPU3D::IronSentFlat), and where
    in the battle they stand. A place of the frontend's own round the battle (GPU3D.h PlacePainter) lights
    them and catches their shadows. Duotone's docs/BATTLE_PLACES.md "The fighters".

    One is known by its texture's place: the battle keeps eight pictures of 256 x 128 texels one behind
    the other, each with a palette of its own. The dark shape the game lays on the ground for it has the
    same picture and a ninth palette, and is in perspective: it tells how far away the fighter is.
*/
#pragma once

#include <vector>

#include "DsPicture.h"
#include "GPU3D.h"
#include "ScenePlaces.h"

namespace melonDS
{

class BattleFighters
{
public:
    static constexpr int Most = 8;
    static constexpr int PictureW = 256, PictureH = 128;    // one's, texels
    static constexpr int MaskW = PictureW, MaskH = PictureH * Most;

    // Which of the eight a polygon shows, 0..7; -1: something else, or its shadow.
    static int Of(u32 texParam, u32 texPalette);
    // Whether it is one's shadow, as the game paints it.
    static bool IsShadow(u32 texParam, u32 texPalette);

    // A corner of a picture stood upright on its feet, and its place in the mask (0..1).
    struct Corner { WorldVec At; float U, V; };
    struct Card { Corner Corners[4]; };
    struct Sprite
    {
        bool There = false;
        bool Grounded = false;      // the game lays its shadow on the ground: Feet and Half are known
        WorldVec Feet;              // under the middle of it, as high as its lowest solid texel
        float Half = 0;             // half its width, battle units
        float Shown = 0;            // how much of it: less than 1 while it fades
        float Top = 0, Bottom = 0;  // of what is solid, in the picture, -1..1 up
        float TexelW = 0, TexelH = 0;   // a texel of it there
    };

    // A new picture, from what the game sent `flat` and in perspective (`deep`). When the DS shows the one
    // before again, asking twice changes nothing.
    void Gather(const TextureMemory& textures, const GPU3D::Scene& scene,
                const std::vector<GPU3D::SentPolygon>& flat, const std::vector<GPU3D::SentPolygon>& deep);

    const Sprite& operator[](int n) const { return Sprites[n]; }
    int Standing() const;       // how many throw a shadow
    // ... and their pictures.
    const std::vector<Card>& Cards() const { return Casting; }
    // Where the eight pictures are solid (255, else 0), one below the other: MaskW x MaskH. Mask's number is
    // another one whenever something in it is; 0 is none's.
    const std::vector<u8>& Mask() const { return Solid; }
    u32 MaskNumber() const { return Number; }

private:
    void Read(const TextureMemory& textures, int n);
    bool SolidAt(int n, int s, int t) const;

    Sprite Sprites[Most];
    std::vector<Card> Casting;
    std::vector<u8> Texels[Most], Solid, Fresh;
    u32 Number = 0;
};

}
