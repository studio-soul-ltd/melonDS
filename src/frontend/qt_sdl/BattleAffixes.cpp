/*
    Duotone: the affixes' auras and entrances in the game's 3D picture (GPL-3.0, same as melonDS).
    BattleAffixes.h.
*/
#include "BattleAffixes.h"

#include <algorithm>
#include <chrono>
#include <cstring>

#include <QJsonObject>

#include "GPU.h"

using namespace melonDS;

namespace
{
// AddedQuad's fields (GBATEK: 0x040004A4, 0x040004A8)
const u32 Format = 1u << 26, Wide512 = 6u << 20, High256 = 5u << 23;
const u32 IdShift = 24, IdMask = 0x3Fu << IdShift, AlphaMask = 0x1Fu << 16, KeepsDepth = 1u << 11;
// Drawn whole with the see-through ones: as solid as those get, or the DS would draw its solid pixels
// into the edge marking
const u32 NearlySolid = 30u << 16;
const s32 DepthStep = 0x200, Farthest = 0xFFFFFF;
// Further from the sprite than what it wears (OutfitPolygons::Dress)
const s32 DepthsAway = 32;

SpriteShape::Texel TexelOf(const GPU& gpu, const Polygon& p)
{
    const u32 at = (p.TexParam & 0xFFFF) << 3, wide = 8u << (p.TexParam >> 20 & 7), high = 8u << (p.TexParam >> 23 & 7), format = p.TexParam >> 26 & 7;
    return [&gpu, at, wide, high, format](int u, int v) {
        if (u32(u) >= wide || u32(v) >= high) return 0;
        const u32 pixel = u32(v) * wide + u32(u);
        if (format == 4) return int(gpu.ReadVRAM_Texture<u8>(at + pixel));
        if (format != 3) return 0;
        const u8 two = gpu.ReadVRAM_Texture<u8>(at + pixel / 2);
        return int(pixel & 1 ? two >> 4 : two & 15);
    };
}
}  // namespace

void BattleAffixes::collect(const GPU& gpu, const std::vector<BattleSprites::Sprite>& onScreen, AddedPolygons& picture, SpritePolygons::Ids& ids)
{
    shown.clear();
    AddedPolygons::TextureSlot& texture = picture.Textures[0];
    if (onScreen.empty() || !AddedPolygons::Room(gpu, texture.Slot)) return;
    const GPU3D& gpu3d = gpu.GPU3D;
    const auto& list = gpu3d.RenderPolygonRAM;
    const u32 count = gpu3d.RenderNumPolygons;
    const u32 seeThrough = u32(std::find_if(list.begin(), list.begin() + count, [](const Polygon* p) { return p->Translucent; }) - list.begin());
    Rows rows;
    for (const BattleSprites::Sprite& sprite : onScreen)
    {
        const AffixGlow::Moment moment = stage.at(sprite.position);
        const bool entering = moment.tier > 0 && moment.entered >= 0 && moment.entered < AffixGlow::EntranceTime(moment.tier);
        if (!entering && !(moment.affix && moment.strength > 0)) continue;
        const auto began = std::chrono::steady_clock::now();
        const SpritePolygons::Sprite found = SpritePolygons::Find(list.data(), count, sprite.texture, sprite.palette);
        if (found.body.empty() || !shape.make(found.body, TexelOf(gpu, *found.body.front().second))) continue;
        AffixGlow::OwnColours own {};
        for (u32 i = 0; i < own.size(); i++) own[i] = gpu.ReadVRAM_TexPal<u16>(sprite.palette + 2 * i);
        AffixGlow::Draw(shape, moment, trails[sprite.position], own, around, on);

        const auto add = [&](const AffixGlow::Picture& from, s32 depth, u32 before) {
            int at[2];
            if (from.used.empty() || !put(from, from.used, texture, rows, at)) return 0;
            const u32 palette = picture.AddPalette(from.colours.data(), from.colours.size());
            if (!palette) return 0;
            AddedQuad quad = shape.quad(from.used);
            const int w = from.used.w() + 1, h = from.used.h() + 1, corners[4][2] = {{0, 0}, {0, h}, {w, h}, {w, 0}};
            for (int i = 0; i < 4; i++)
                for (int k = 0; k < 2; k++) quad.Corners[i].TexCoords[k] = s16((at[k] + corners[i][k]) * int(SpritePolygons::TexelUnit));
            quad.TexParam = texture.At >> 3 | Wide512 | High256 | Format;
            quad.TexPalette = palette;
            quad.Attr = (quad.Attr & ~(IdMask | AlphaMask | KeepsDepth)) | NearlySolid | ids.next-- << IdShift;
            quad.Depth = std::clamp(depth, 0, Farthest);
            quad.Before = before;
            picture.Quads.push_back(quad);
            return w * h;
        };
        Shown s {sprite.position, sprite.species, moment.affix, entering ? moment.tier : 0};
        const int before = rows.leftOut;
        s.around = add(around, shape.farthest + DepthStep * DepthsAway, shape.like->Translucent ? shape.first : seeThrough);
        s.on = add(on, shape.nearest - DepthStep * DepthsAway, count);
        s.leftOut = rows.leftOut - before;
        s.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        shown.push_back(s);
    }
}

bool BattleAffixes::put(const AffixGlow::Picture& picture, const SpriteShape::Box& pixels, AddedPolygons::TextureSlot& to, Rows& rows, int at[2]) const
{
    const int w = pixels.w() + 1, h = pixels.h() + 1;
    if (rows.x + w > SheetWide)
    {
        rows.y += rows.high;
        rows.x = rows.high = 0;
    }
    if (rows.y + h > SheetHigh)
    {
        rows.leftOut++;
        return false;
    }
    at[0] = rows.x;
    at[1] = rows.y;
    for (int y = 0; y < h; y++)
        std::memcpy(to.Texels + (rows.y + y) * SheetWide + rows.x, picture.texels.data() + SpriteShape::At(pixels.x0, pixels.y0 + y), size_t(w));
    rows.x += w;
    rows.high = std::max(rows.high, h);
    to.Used = std::max(to.Used, u32((rows.y + rows.high) * SheetWide));
    return true;
}

QJsonArray BattleAffixes::state() const
{
    QJsonArray out;
    for (const Shown& s : shown)
        out.append(QJsonObject{{"position", s.position}, {"species", s.species}, {"affix", s.affix}, {"tier", s.tier}, {"around", s.around}, {"on", s.on}, {"left_out", s.leftOut}, {"ms", s.ms}});
    return out;
}
