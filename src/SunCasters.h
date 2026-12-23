/*
    Duotone: what the sun's shadows are made from (GPL-3.0, same as melonDS): the polygons the game
    sent for a picture of its map (GPU3D::IronSent: whole, those out of view and turned away too, so
    a house beyond the picture's edge still throws its shadow into it), sorted into what stands in
    the light and what is the game's own painted shadow. For GPU3D_OpenGL_Sun.h and the renderer;
    Duotone's docs/WORLD_EFFECTS.md "Sun shadows".

    A painted shadow is known by what it is, never by a place or a texture's address: a see-through
    polygon that lies on something (it faces up, and not at the camera), whose picture is near black
    wherever it is see-through. The game paints houses' and trees' shadows and the disc under people that way.
*/
#pragma once

#include <unordered_map>
#include <vector>

#include "GPU3D.h"
#include "ScenePlaces.h"

namespace melonDS
{

// The DS's texture memory, for reading (the pass's is GpuTextures; the unit tests' a few bytes).
class TextureMemory
{
public:
    virtual ~TextureMemory() = default;
    virtual void Read(u32 at, u8* to, u32 bytes) const = 0;     // `at` and `bytes`: multiples of 8
    virtual u16 Colour(u32 at) const = 0;                       // of the palettes
};

class SunCasters
{
public:
    // A caster's corner, as the shadow map's shader takes it.
    struct Corner
    {
        WorldVec World;
        float Shades;           // it shades what lies below this height: its own, or a card's foot
        s16 S, T;               // the texture's place, 1/16 texels
        u32 TexParam, TexPalette;
    };

    // A new picture: its camera, and nothing known of its textures yet. Not asked again while the DS
    // shows the same picture (every second frame on the map): what is known of it stays.
    void Begin(const TextureMemory& textures, const GPU3D::Scene& scene);

    // What of a polygon of the picture (its clip coordinates) is a shadow the game painted. One picture
    // can hold a tree's roots, solid, and its shadow round them: only what is see-through is shadow.
    enum class Paint { None, Shadow, ShadowAndSolid };
    Paint Painted(u32 attr, u32 texParam, u32 texPalette, const s32* const corners[3]);
    Paint Painted(const Polygon& p);

    // Three corners a triangle of all that stands in the light. A picture that faces the camera (a
    // person, a Pokemon) leans back to do so: it is stood up, on its own feet.
    // A card (a picture with much of it cut out, hung in the world: a tree is three or four of them, a
    // fence one) has no inside and no thickness: it shades what lies at its foot, never the other
    // cards it makes a tree with.
    const std::vector<Corner>& Gather(const std::vector<GPU3D::SentPolygon>& sent);

    const ScenePlaces& Places() const { return View; }

private:
    struct Picture;
    Paint Dark(const Picture& picture, u32 texPalette, u32 alpha);
    bool Card(const GPU3D::SentPolygon& p);
    bool CutOut(const Picture& picture);
    void Load(const Picture& picture);
    void FindFeet(const std::vector<GPU3D::SentPolygon>& sent);
    float FootOf(const WorldVec* at, u32 count) const;

    const TextureMemory* From = nullptr;
    std::vector<u8> Texels;                         // the picture being looked at (Load)
    ScenePlaces View {GPU3D::Scene {}};
    std::unordered_map<u64, Paint> DarkPictures;     // this picture's: a texture's address says nothing in the next
    std::unordered_map<u32, bool> CutPictures;      // (as DarkPictures)
    std::unordered_map<u64, float> Feet;            // by tile: the lower edge of the upright cards in it
    std::vector<Corner> Corners;
    bool Gathered = false;                          // ... are this picture's
};

}
