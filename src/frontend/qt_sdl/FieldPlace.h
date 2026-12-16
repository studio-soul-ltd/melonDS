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

    The one home of this fit: the co-op name tag (AppShell::paintCoop), a trainer leaving
    (IronLeave) and the boss swarm (FieldSwarm) all place through it, with the View the game's 3D
    was given (AppShellHost::topViewGiven: the IRONVIEW mailbox's shape and the X menu's pan; a
    test window gives the game 4:3, its recording stretches that to 16:9, so the window's own
    shape is not the one). Follow-up (Duotone's docs/handover/2026-12-16-in-game-effects.md): the
    game's own camera at 0x2143C4C, read and projected, fits every zone exactly.
*/
#ifndef FIELDPLACE_H
#define FIELDPLACE_H

#include "DsRam.h"
#include "NDS.h"
#include "types.h"

namespace FieldPlace
{
constexpr float HeadX = 127.5f, HeadY = 72.5f, TilePx = 13.5f, BodyDown = 6.0f, BodyPx = 26.0f, LiftPx = 12.0f;

// What the game's 3D was given for the top screen: its width / height (0 = none given: the game
// widens to 16:9) and the X menu's sideways pan (screen half-widths, - = the world slides left).
struct View
{
    float aspect = 0, panX = 0;
};

// A spot (dx, dz) tiles from the player and dh tiles above the player's ground: where a person's
// head mark shows on the top screen (x, y: DS pixels), and how much bigger than on the player's
// row things are there (persp).
inline void Head(float dx, float dz, float dh, const View& v, float& x, float& y, float& persp)
{
    const float across = v.aspect > 0.1f ? (16.0f / 9.0f) / v.aspect : 1.0f;
    persp = 1.0f + 0.037f * dz;
    x = HeadX + 128.0f * v.panX + TilePx * across * dx * persp;
    y = HeadY + TilePx * dz + 0.6f * dz * dz - LiftPx * dh;
}

// The same spot: a person's middle (x, y: DS pixels) and a person's height there (size, DS pixels).
inline void Place(float dx, float dz, float dh, const View& v, float& x, float& y, float& size)
{
    float persp = 1;
    Head(dx, dz, dh, v, x, y, persp);
    y += BodyDown * persp;
    size = BodyPx * persp;
}

// The player's place in tiles (x, z: a tile's middle is n + 0.5) and ground height (tiles), from
// the field's player state `ps` (+4 / +8 / +0xC, fx32: 65536 a tile). false = not in main RAM.
inline bool Player(melonDS::NDS* nds, melonDS::u32 ps, float& x, float& z, float& h)
{
    if (!InMainRam(ps)) return false;
    x = melonDS::s32(Rd32(nds, ps + 4)) / 65536.0f;
    h = melonDS::s32(Rd32(nds, ps + 8)) / 65536.0f;
    z = melonDS::s32(Rd32(nds, ps + 0xC)) / 65536.0f;
    return true;
}
}

#endif
