/*
    Duotone: a battle sprite's polygons in the game's 3D picture (GPL-3.0, same as melonDS). SpritePolygons.h.
*/
#include "SpritePolygons.h"

#include <cmath>

using namespace melonDS;

SpritePolygons::Sprite SpritePolygons::Find(const Polygon* const* picture, u32 count, u32 texture, u32 palette)
{
    Sprite out;
    for (u32 i = 0; i < count; i++)
    {
        const Polygon* p = picture[i];
        if ((p->TexParam & 0xFFFF) << 3 != texture || p->Degenerate) continue;
        (p->TexPalette << 4 == palette ? out.body : out.shadow).push_back({i, p});
    }
    return out;
}

// (from the three corners that lie furthest apart on the sheet)
std::optional<SpritePolygons::ToClip> SpritePolygons::SheetToClip(const Polygon& polygon)
{
    const auto texel = [&](u32 i, int k) { return polygon.Vertices[i]->TexCoords[k] / TexelUnit; };
    u32 a = 0, b = 0, c = 0;
    double most = 0;
    for (u32 i = 0; i < polygon.NumVertices; i++)
        for (u32 j = i + 1; j < polygon.NumVertices; j++)
            for (u32 k = j + 1; k < polygon.NumVertices; k++)
            {
                const double area = (texel(j, 0) - texel(i, 0)) * (texel(k, 1) - texel(i, 1))
                                  - (texel(k, 0) - texel(i, 0)) * (texel(j, 1) - texel(i, 1));
                if (std::fabs(area) > std::fabs(most)) { most = area; a = i; b = j; c = k; }
            }
    if (std::fabs(most) < 1) return std::nullopt;   // (a sliver at the picture's edge)
    const double u0 = texel(a, 0), v0 = texel(a, 1);
    const double u1 = texel(b, 0) - u0, v1 = texel(b, 1) - v0, u2 = texel(c, 0) - u0, v2 = texel(c, 1) - v0;
    ToClip out;
    for (int k = 0; k < 4; k++)
    {
        const double p0 = polygon.Vertices[a]->Position[k];
        const double p1 = polygon.Vertices[b]->Position[k] - p0, p2 = polygon.Vertices[c]->Position[k] - p0;
        const double du = (p1 * v2 - p2 * v1) / most, dv = (p2 * u1 - p1 * u2) / most;
        out.Of[k][0] = du;
        out.Of[k][1] = dv;
        out.Of[k][2] = p0 - du * u0 - dv * v0;
    }
    return out;
}
