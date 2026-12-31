/*
    Duotone: how far the game has faded a battle's surroundings (GPL-3.0, same as melonDS). For a move it draws the
    colours in their palettes toward another one, black or red, and back: colour' = colour + (other - colour) x k. A
    place of the frontend's own (GPU3D.h PlacePainter) stands in for them, so it has to fade as they do. Duotone's
    docs/BATTLE_PLACES.md "The game's fades".
*/
#pragma once

#include <vector>

#include "DsPicture.h"
#include "GPU3D.h"

namespace melonDS
{

class PlaceFade
{
public:
    // Whether the game means a polygon as part of the surroundings: its lamps light them alone.
    static bool OfThePlace(u32 attr) { return attr & 0xF; }

    // A new picture, from what the game sent in perspective.
    void Gather(const TextureMemory& textures, const std::vector<GPU3D::SentPolygon>& sent);

    // A colour (0..1) is shown as colour x Keep + Add.
    float Keep = 1;
    float Add[3] {};

private:
    // One of the surroundings' palettes: the colours its texture uses, where they are and what they were unfaded.
    struct Palette
    {
        u32 TexParam, TexPalette;
        std::vector<u32> At;
        std::vector<u16> Unfaded;
    };
    enum class Fit { None, Faded, Brighter, Other };

    void Learn(const TextureMemory& textures, const std::vector<GPU3D::SentPolygon>& sent);
    static Palette PaletteOf(const TextureMemory& textures, u32 texParam, u32 texPalette);
    Fit Compare(const TextureMemory& textures);
    void Unfade();

    std::vector<Palette> Palettes;
};

}
