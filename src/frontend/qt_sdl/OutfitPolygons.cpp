/*
    Duotone: what a battle sprite wears, as polygons among the game's own (GPL-3.0, same as melonDS).
    OutfitPolygons.h.
*/
#include "OutfitPolygons.h"

#include <algorithm>
#include <cmath>
#include <optional>

using namespace melonDS;

namespace
{
const double TexelUnit = 16;            // texture coordinates are in 1/16 texels
const s32 DepthStep = 0x200;            // the finest the DS's Z-buffer tells apart
const s32 Farthest = 0xFFFFFF;
const u32 IdShift = 24, IdMask = 0x3Fu << IdShift;
const u32 LastFreeId = 62;              // the parts count theirs up from 0; 63 is the speech bubbles'

u32 AlphaOf(const Polygon& p) { return p.Attr >> 16 & 0x1F; }

// Sheet pixels -> clip coordinates, from the three corners that lie furthest apart on the sheet.
std::optional<OutfitPolygons::ToClip> SheetToClip(const Polygon& polygon)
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
    OutfitPolygons::ToClip out;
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

// ... and the pixels of a cell that shows them as `picture` says.
OutfitPolygons::ToClip CellToClip(OutfitPolygons::ToClip sheet, const PokeSprite::CellPicture& picture)
{
    for (auto& row : sheet.Of) row[2] += row[0] * (picture.u - picture.x) + row[1] * (picture.v - picture.y);
    return sheet;
}

bool Shows(const Polygon& polygon, const PokeSprite::CellPicture& picture)
{
    const double edges[4] = {picture.u, picture.v, picture.u + picture.w, picture.v + picture.h};
    for (int k = 0; k < 4; k++) if (std::fabs(polygon.TexRect[k] - edges[k] * TexelUnit) > 1) return false;
    return true;
}

OutfitPolygons::Parts PartsOf(std::vector<std::pair<u32, const Polygon*>> polygons, const OutfitPolygons::Cells& cells)
{
    OutfitPolygons::Parts out;
    if (polygons.empty()) return out;
    out.like = polygons.front().second;
    out.first = polygons.front().first;
    out.last = polygons.back().first;
    // see-through parts have an ID each, and show one another; with one ID for all, a pixel is
    // drawn once, by the part that comes first
    out.blended = out.like->Translucent && (polygons.size() == 1 || (polygons.back().second->Attr & IdMask) != (out.like->Attr & IdMask));

    std::stable_sort(polygons.begin(), polygons.end(), [](const auto& a, const auto& b) { return a.second->FinalZ[0] < b.second->FinalZ[0]; });
    out.nearest = polygons.front().second->FinalZ[0];
    out.farthest = polygons.back().second->FinalZ[0];
    for (const auto& [place, polygon] : polygons)
    {
        const auto sheet = SheetToClip(*polygon);
        if (!sheet) continue;
        // (two cells may show the same picture: a part for each, only one of them may have the point)
        for (size_t cell = 0; cell < cells.size(); cell++)
            for (const PokeSprite::CellPicture& picture : cells[cell])
                if (Shows(*polygon, picture))
                {
                    out.pose.parts.push_back({int(cell), QTransform()});
                    out.toClip.push_back(CellToClip(*sheet, picture));
                }
    }
    return out;
}

// The prop's picture where its part of the sprite is, coloured and lit as the sprite.
AddedQuad QuadOf(const OutfitPolygons::Parts& parts, const OutfitDraw::Placed& placed, const OutfitPolygons::Picture& picture)
{
    AddedQuad quad;
    const double w = placed.picture.width(), h = placed.picture.height();
    const QPointF corners[4] = {{0, 0}, {0, h}, {w, h}, {w, 0}};
    for (int i = 0; i < 4; i++)
    {
        const QPointF at = placed.at.map(corners[i]);
        for (int k = 0; k < 4; k++)
        {
            const double* of = parts.toClip[size_t(placed.part)].Of[k];
            quad.Corners[i].Position[k] = s32(std::lround(of[0] * at.x() + of[1] * at.y() + of[2]));
        }
        quad.Corners[i].TexCoords[0] = s16(corners[i].x() * TexelUnit);
        quad.Corners[i].TexCoords[1] = s16(corners[i].y() * TexelUnit);
    }
    std::copy_n(parts.like->Vertices[0]->Color, 3, quad.Color);
    quad.Attr = parts.like->Attr;
    quad.WBuffer = parts.like->WBuffer;
    std::copy_n(parts.like->Viewport, 6, quad.Viewport);
    quad.TexParam = picture.texParam;
    quad.TexPalette = picture.texPalette;
    return quad;
}
}  // namespace

OutfitPolygons::Sprite OutfitPolygons::Find(const Polygon* const* picture, u32 count, u32 texture, u32 palette, const Cells& cells)
{
    std::vector<std::pair<u32, const Polygon*>> body, shadow;
    for (u32 i = 0; i < count; i++)
    {
        const Polygon* p = picture[i];
        if ((p->TexParam & 0xFFFF) << 3 != texture || p->Degenerate) continue;
        (p->TexPalette << 4 == palette ? body : shadow).push_back({i, p});
    }
    return {PartsOf(std::move(body), cells), PartsOf(std::move(shadow), cells)};
}

void OutfitPolygons::Dress(const Parts& parts, const std::vector<OutfitDraw::Placed>& placed, const PictureOf& pictureOf,
                           std::vector<AddedQuad>& quads)
{
    const size_t had = quads.size();
    const s32 behind = s32(std::count_if(placed.begin(), placed.end(), [](const auto& p) { return p.layer == OutfitDraw::Behind; }));
    for (s32 i = 0; i < s32(placed.size()); i++)
    {
        const Picture picture = pictureOf(placed[size_t(i)]);
        if (!picture.texParam) continue;
        AddedQuad quad = QuadOf(parts, placed[size_t(i)], picture);
        // `placed` starts at the farthest
        const bool isBehind = i < behind;
        quad.Depth = std::clamp(isBehind ? parts.farthest + DepthStep * (behind - i) : parts.nearest - DepthStep * (i - behind + 1), 0, Farthest);
        // Opaque: the depth says it all. See-through and blended: from the farthest to the nearest, each
        // with an ID no part has. See-through and drawn once: the nearest first.
        const bool early = isBehind == (parts.blended || !parts.like->Translucent);
        quad.Before = early ? parts.first : parts.last + 1;
        if (parts.blended) quad.Attr = (quad.Attr & ~IdMask) | (LastFreeId - u32(i)) << IdShift;
        quads.push_back(quad);
    }
    // (drawn once, two props over each other: the nearer first too)
    if (parts.like->Translucent && !parts.blended) std::reverse(quads.begin() + ptrdiff_t(had), quads.end());
}

void OutfitPolygons::DressShadow(const Parts& parts, const std::vector<OutfitDraw::Placed>& placed, const PictureOf& pictureOf,
                                 std::vector<AddedQuad>& quads)
{
    for (const OutfitDraw::Placed& p : placed)
    {
        const Picture picture = pictureOf(p);
        if (!picture.texParam) continue;
        AddedQuad quad = QuadOf(parts, p, picture);
        quad.Before = parts.last + 1;
        quads.push_back(quad);
    }
}
