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

// A developer's switch, for a trial (Kanban 85wu6isr): three of the auras go round the Pokemon.
bool Depth()
{
#ifndef IRON_RELEASE
    static const bool on = qEnvironmentVariable("IRON_AURA_3D") == "1";
    return on;
#else
    return false;
#endif
}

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
    pieces.clear();
    size_t drawn = 0;      // of `pictures`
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
        if (pictures.size() < drawn + 2) pictures.resize(drawn + 2);
        AffixGlow::Picture &around = pictures[drawn++], &on = pictures[drawn++];
        AffixGlow::Draw(shape, moment, trails[sprite.position], own, around, on, Depth());

        const auto add = [&](const AffixGlow::Picture& from, s32 depth, u32 before, int Shown::*size) {
            if (from.used.empty()) return;
            AddedQuad quad = shape.quad(from.used);
            quad.Attr = (quad.Attr & ~(IdMask | AlphaMask | KeepsDepth)) | NearlySolid | ids.next-- << IdShift;
            quad.Depth = std::clamp(depth, 0, Farthest);
            quad.Before = before;
            pieces.push_back({&from, quad, shown.size(), size});
        };
        add(around, shape.farthest + DepthStep * DepthsAway, shape.like->Translucent ? shape.first : seeThrough, &Shown::around);
        add(on, shape.nearest - DepthStep * DepthsAway, count, &Shown::on);
        Shown s {sprite.position, sprite.species, moment.affix, entering ? moment.tier : 0};
        s.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        shown.push_back(s);
    }
    send(picture);
}

// The pieces' pictures onto the texture, and their quads into `picture`.
void BattleAffixes::send(AddedPolygons& picture)
{
    AddedPolygons::TextureSlot& texture = picture.Textures[0];
    std::vector<PictureSheet::Picture> places;
    for (const Piece& p : pieces) places.push_back({p.picture->used.w() + 1, p.picture->used.h() + 1});
    PictureSheet::Place(places);
    for (size_t n = 0; n < pieces.size(); n++)
    {
        Piece& piece = pieces[n];
        const PictureSheet::Picture& at = places[n];
        Shown& of = shown[piece.shown];
        const u32 palette = at.placed ? picture.AddPalette(piece.picture->colours.data(), piece.picture->colours.size()) : 0;
        if (!palette)
        {
            of.leftOut++;
            continue;
        }
        const SpriteShape::Box& used = piece.picture->used;
        for (int y = 0; y < at.h; y++)
            std::memcpy(texture.Texels + (at.y + y) * PictureSheet::Wide + at.x, piece.picture->texels.data() + SpriteShape::At(used.x0, used.y0 + y), size_t(at.w));
        texture.Used = std::max(texture.Used, u32((at.y + at.h) * PictureSheet::Wide));
        const int corners[4][2] = {{at.x, at.y}, {at.x, at.y + at.h}, {at.x + at.w, at.y + at.h}, {at.x + at.w, at.y}};
        for (int i = 0; i < 4; i++)
            for (int k = 0; k < 2; k++) piece.quad.Corners[i].TexCoords[k] = s16(corners[i][k] * int(SpritePolygons::TexelUnit));
        piece.quad.TexParam = texture.At >> 3 | Wide512 | High256 | Format;
        piece.quad.TexPalette = palette;
        picture.Quads.push_back(piece.quad);
        of.*piece.size = at.w * at.h;
    }
}

QJsonArray BattleAffixes::state() const
{
    QJsonArray out;
    for (const Shown& s : shown)
        out.append(QJsonObject{{"position", s.position}, {"species", s.species}, {"affix", s.affix}, {"tier", s.tier}, {"around", s.around}, {"on", s.on}, {"left_out", s.leftOut}, {"ms", s.ms}});
    return out;
}
