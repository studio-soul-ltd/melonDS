/*
    Duotone: what the sun's shadows are made from (GPL-3.0, same as melonDS): the polygons the game
    sent for a picture of its map (GPU3D::IronSent: whole, those out of view and turned away too, so
    a house beyond the picture's edge still throws its shadow into it), sorted into what stands in
    the light and what is the game's own painted shadow. For GPU3D_OpenGL_Sun.h and the renderer;
    Duotone's docs/WORLD_EFFECTS.md "Sun shadows".

    A painted shadow is known by what it is, never by a place or a texture's address: a see-through
    polygon that lies on something (it faces up), whose picture is near black wherever it shows.
    The game paints houses' and trees' shadows and the disc under people that way.
*/
#pragma once

#include <unordered_map>
#include <vector>

#include "GPU3D.h"
#include "ScenePlaces.h"

namespace melonDS
{

class GPU;

class SunCasters
{
public:
    // A caster's corner, as the shadow map's shader takes it.
    struct Corner
    {
        WorldVec World;
        s16 S, T;               // the texture's place, 1/16 texels
        u32 TexParam, TexPalette;
    };

    // A new picture: its camera, and nothing known of its textures yet.
    void Begin(const GPU& gpu, const GPU3D::Scene& scene);

    // Whether a polygon of the picture (its clip coordinates) is a shadow the game painted.
    bool Painted(u32 attr, u32 texParam, u32 texPalette, const s32* const corners[3]);
    bool Painted(const Polygon& p);

    // Three corners a triangle of all that stands in the light. A picture that faces the camera (a
    // person, a Pokemon) leans back to do so: it is stood up, on its own feet.
    const std::vector<Corner>& Gather(const std::vector<GPU3D::SentPolygon>& sent);

    const ScenePlaces& Places() const { return View; }

private:
    bool Dark(u32 texParam, u32 texPalette, u32 alpha);

    const GPU* From = nullptr;
    ScenePlaces View {GPU3D::Scene {}};
    std::unordered_map<u64, bool> DarkPictures;     // this picture's: a texture's address says nothing in the next
    std::vector<Corner> Corners;
};

}
