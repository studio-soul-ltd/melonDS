/*
    Duotone: what the game's polygons are made of (GPL-3.0, same as melonDS): water, and what comes later.
    A polygon is of a kind when its texture is one of the kind's pictures: the same size and format,
    texels and colours. Which pictures those are is the frontend's to say (Surfaces.h, from the ROM).
    Duotone's docs/WORLD_EFFECTS.md "Surfaces".
*/
#pragma once

#include <functional>
#include <unordered_map>
#include <vector>

#include "DsPicture.h"

namespace melonDS
{

class SurfaceKinds
{
public:
    // Kinds: 1..14, 0 none, and one no picture is known by: a person, a Pokemon (SunCasters.h says who;
    // DUO_SURFACE_STANDING in GPU3D_OpenGL_World_shaders.h). 4 bits of a vertex's attributes.
    static constexpr u32 Most = 14, Standing = 15;

    // A number for a picture as it looks: its shape, its texels, and the colours they show.
    // `texels`: Bytes() of them; `colour(i)`: the palette's i-th.
    static u64 LookOf(const DsPicture& picture, const std::vector<u8>& texels, const std::function<u16(u32)>& colour);

    // A picture of a kind: its TexParam (of any place) and its number.
    void Add(u32 texParam, u64 look, u8 kind);
    size_t Count() const { return Known.size(); }

    // A new picture of the game's: nothing known of its textures yet.
    void Begin(const TextureMemory& textures) { From = &textures; Seen.clear(); }
    u8 Of(u32 texParam, u32 texPalette);

private:
    // Format and size: a polygon whose texture has none of the known shapes isn't looked at.
    static u32 ShapeOf(u32 texParam) { return texParam & 0x1FF00000; }

    const TextureMemory* From = nullptr;
    std::unordered_map<u64, u8> Known;  // the kinds, by a picture's number
    std::vector<u32> Shapes;
    std::unordered_map<u64, u8> Seen;   // this picture's textures so far, by address and palette
    std::vector<u8> Texels;
};

}
