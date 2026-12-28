/*
    Duotone: what a battle has on the top screen's text layers (BattleLayers.h).
*/
#include "BattleLayers.h"

#include "NDS.h"

using namespace melonDS;

namespace BattleLayers
{
namespace
{
constexpr int Foe = 3;                                  // BG3
constexpr int BackgroundRows = 4;                       // rows 0-3: only a background is there, and each one a move uses is
constexpr int PopupTop = 6, PopupBottom = 10;           // the foe's pop-up: rows 6-9
constexpr int StatsTiles = 100;                         // of the stats' 168 cells: the box is up (a tile left behind is not)
}

GPU2D::Unit& Top(NDS* nds)
{
    return nds->PowerControl9 & (1 << 15) ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
}

Map::Map(const GPU& gpu, const GPU2D::Unit& unit, int layer)
    : gpu(gpu), unit(unit), layer(layer), wide(unit.BGCnt[layer] & 0x4000), high(unit.BGCnt[layer] & 0x8000) {}

u16 Map::vram(u32 address) const
{
    return unit.Num == 0 ? gpu.ReadVRAM_ABG<u16>(address) : gpu.ReadVRAM_BBG<u16>(address);
}

u16 Map::at(int column, int row) const
{
    const u32 base = ((unit.BGCnt[layer] >> 8) & 31) * 0x800 + (unit.Num == 0 ? ((unit.DispCnt >> 27) & 7) * 0x10000 : 0);
    const u32 block = column / 32 + row / 32 * (wide ? 2 : 1);
    return vram(base + block * 0x800 + (row % 32 * 32 + column % 32) * 2);
}

u16 Map::onScreen(int column, int row) const
{
    return at((column + unit.BGXPos[layer] / 8) % columns(), (row + unit.BGYPos[layer] / 8) % rows());
}

u32 Map::pictureHash(int column0, int row0, int column1, int row1) const
{
    const u16 control = unit.BGCnt[layer];
    const u32 tiles = ((control >> 2) & 15) * 0x4000 + (unit.Num == 0 ? ((unit.DispCnt >> 24) & 7) * 0x10000 : 0);
    const u32 bytes = control & 0x80 ? 64 : 32;         // a tile's: 8 or 4 bits a pixel
    u32 hash = 2166136261u;
    for (int row = row0; row < row1; row++)
        for (int column = column0; column < column1; column++)
        {
            const u16 entry = onScreen(column, row);
            hash = (hash ^ entry) * 16777619u;
            for (u32 b = 0; b < bytes; b += 2) hash = (hash ^ vram(tiles + (entry & 0x3FF) * bytes + b)) * 16777619u;
        }
    return hash;
}

const char* Name(FoeLayer use)
{
    static const char* const names[] = {"", "background", "stats", "closing", "popup"};
    return names[int(use)];
}

FoeLayer OnFoeLayer(NDS* nds, FoeLayer before)
{
    const GPU2D::Unit& top = Top(nds);
    if (!(top.DispCnt & (0x100u << Foe)) || (top.DispCnt & 7)) return FoeLayer::Empty;   // (off, or no text layer)
    const Map map(nds->GPU, top, Foe);
    const auto used = [&](int from, int to) {
        for (int row = from; row < to; row++)
            for (int column = 0; column < map.columns(); column++)
                if (Map::Used(map.at(column, row))) return true;
        return false;
    };
    if (used(0, BackgroundRows)) return FoeLayer::MoveBackground;
    int stats = 0;
    for (int row = StatsTop; row < StatsBottom; row++)
        for (int column = StatsLeft; column < StatsRight; column++) stats += Map::Used(map.onScreen(column, row));
    if (stats >= StatsTiles) return FoeLayer::LevelStats;
    // the game wipes the stats a step before it moves the layer away from where they stood (scroll 0)
    const bool wasStats = before == FoeLayer::LevelStats || before == FoeLayer::StatsClosing;
    if (wasStats && top.BGXPos[Foe] == 0) return FoeLayer::StatsClosing;
    return used(PopupTop, PopupBottom) ? FoeLayer::AbilityPopup : FoeLayer::Empty;
}
}
