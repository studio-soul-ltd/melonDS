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
const double TexelUnit = SpritePolygons::TexelUnit;
const s32 DepthStep = 0x200;            // the finest the DS's Z-buffer tells apart
const s32 Farthest = 0xFFFFFF;
const u32 IdShift = 24, IdMask = 0x3Fu << IdShift;

u32 AlphaOf(const Polygon& p) { return p.Attr >> 16 & 0x1F; }

// A sheet's pixels -> those of a cell that shows them as `picture` says.
SpritePolygons::ToClip CellToClip(SpritePolygons::ToClip sheet, const PokeSprite::CellPicture& picture)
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

OutfitPolygons::Parts PartsOf(SpritePolygons::List polygons, const OutfitPolygons::Cells& cells)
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
        const auto sheet = SpritePolygons::SheetToClip(*polygon);
        if (!sheet) continue;
        const auto& rect = polygon->TexRect;
        out.pieces.push_back({int(rect[0] / TexelUnit), int(rect[1] / TexelUnit), int(rect[2] / TexelUnit), int(rect[3] / TexelUnit)});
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
    SpritePolygons::Sprite found = SpritePolygons::Find(picture, count, texture, palette);
    return {PartsOf(std::move(found.body), cells), PartsOf(std::move(found.shadow), cells)};
}

void OutfitPolygons::Dress(const Parts& parts, const std::vector<OutfitDraw::Placed>& placed, const PictureOf& pictureOf, Ids& ids,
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
        if (parts.blended) quad.Attr = (quad.Attr & ~IdMask) | ids.next-- << IdShift;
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
