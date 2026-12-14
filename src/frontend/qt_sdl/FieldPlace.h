/*
    Duotone: where a spot of the map shows on the top screen (GPL-3.0, same as melonDS). Moved out
    of IronLeave.cpp (2026-12-14) when the boss swarm (FieldSwarm.h) needed the same fit.

    The field camera follows the player, so a spot's place on the top screen comes from its tile
    minus the player's position, as the co-op name tag is placed (AppShell::paintCoop, measured in
    Aspertia; it fits Floccesy Woods too): the player's head at (127.5, 72.5) DS pixels, 13.5
    pixels a tile across on the player's row, x = 13.5 dx (1 + 0.037 dz), y = 13.5 dz + 0.6 dz^2
    (measured at 16:9; a wider screen fits more tiles across). A tile of height lifts it ~12 pixels
    (the camera looks down at ~60 degrees). A person's sprite middle is ~6 pixels under the head
    mark, ~26 pixels tall on the player's row. (Tune in game: Duotone's docs/MAP_STUDIO.md
    "Trainers who leave".)
*/
#ifndef FIELDPLACE_H
#define FIELDPLACE_H

#include <cstring>

#include "NDS.h"
#include "types.h"

namespace FieldPlace
{
constexpr float HeadX = 127.5f, HeadY = 72.5f, TilePx = 13.5f, BodyDown = 6.0f, BodyPx = 26.0f, LiftPx = 12.0f;

// A spot (dx, dz) tiles from the player and dh tiles above the player's ground: its place on the
// top screen (x, y: DS pixels; a person's middle) and a person's height there (size, DS pixels).
// topAspect = the top screen's shown width / height (4:3 = 1.33, the widescreen 1.78).
inline void Place(float dx, float dz, float dh, float topAspect, float& x, float& y, float& size)
{
    const float across = topAspect > 0.1f ? (16.0f / 9.0f) / topAspect : 1.0f;
    const float persp = 1.0f + 0.037f * dz;
    x = HeadX + TilePx * across * dx * persp;
    y = HeadY + TilePx * dz + 0.6f * dz * dz - LiftPx * dh + BodyDown * persp;
    size = BodyPx * persp;
}

// The player's place in tiles (x, z: a tile's middle is n + 0.5) and ground height (tiles), from
// the field's player state `ps` (+4 / +8 / +0xC, fx32: 65536 a tile). false = not in main RAM.
inline bool Player(melonDS::NDS* nds, melonDS::u32 ps, float& x, float& z, float& h)
{
    if (ps < 0x02000000 || ps >= 0x02400000) return false;
    auto rd = [&](melonDS::u32 a) { melonDS::s32 v; std::memcpy(&v, nds->MainRAM + (a & nds->MainRAMMask), 4); return v; };
    x = rd(ps + 4) / 65536.0f;
    h = rd(ps + 8) / 65536.0f;
    z = rd(ps + 0xC) / 65536.0f;
    return true;
}
}

#endif
