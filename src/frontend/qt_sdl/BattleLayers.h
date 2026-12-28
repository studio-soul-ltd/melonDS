/*
    Duotone: what a battle has on the top screen's text layers (GPL-3.0, same as melonDS; Duotone's
    docs/EMULATOR_BATTLE_UI.md "The moves' own backgrounds"). The game shares BG3 between the background
    some moves put behind the field, the foe's ability pop-up and the level-up stats; the app draws the last
    two itself, so the layer is shown or hidden by what is on it. Told by the tiles in its map, read from
    video memory as it is now: the picture that is drawn next. Emulator thread.
*/
#ifndef BATTLELAYERS_H
#define BATTLELAYERS_H

#include "GPU2D.h"
#include "types.h"

namespace melonDS { class NDS; class GPU; }

namespace BattleLayers
{
// The 2D engine on the top screen now (POWCNT1 bit 15).
melonDS::GPU2D::Unit& Top(melonDS::NDS* nds);

// The map of one of an engine's text layers, 256 or 512 pixels wide and high.
class Map
{
public:
    Map(const melonDS::GPU& gpu, const melonDS::GPU2D::Unit& unit, int layer);
    int columns() const { return wide ? 64 : 32; }
    int rows() const { return high ? 64 : 32; }
    // the map's entry at a place in the map; and under a tile of the screen, the layer's scroll counted in.
    // Its low 10 bits are the tile: 0 = nothing there
    melonDS::u16 at(int column, int row) const;
    melonDS::u16 onScreen(int column, int row) const;
    static bool Used(melonDS::u16 entry) { return entry & 0x3FF; }
    // a 32-bit sum over the entries under a part of the screen and their tiles' pixels: whether its picture changed
    melonDS::u32 pictureHash(int column0, int row0, int column1, int row1) const;

private:
    melonDS::u16 vram(melonDS::u32 address) const;
    const melonDS::GPU& gpu;
    const melonDS::GPU2D::Unit& unit;
    int layer;
    bool wide, high;
};

// The level-up stats' place, in tiles of the screen: columns and rows from .. to (not in it).
constexpr int StatsLeft = 20, StatsTop = 4, StatsRight = 32, StatsBottom = 18;

// StatsClosing: the level-up stats are wiped and the layer hasn't moved back yet, so a part of the pop-up kept beside
// them is on the screen. AbilityPopup: the pop-up is in the map; its scroll tells whether it is on the screen.
enum class FoeLayer { Empty, MoveBackground, LevelStats, StatsClosing, AbilityPopup };
const char* Name(FoeLayer use);   // (control port, tests)
// What is on the top screen's BG3; `before` = the answer of the frame before.
FoeLayer OnFoeLayer(melonDS::NDS* nds, FoeLayer before);
}

#endif
