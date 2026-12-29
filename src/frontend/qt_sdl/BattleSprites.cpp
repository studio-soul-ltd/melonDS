/*
    Duotone: the Pokemon's sprites a battle shows (GPL-3.0, same as melonDS). BattleSprites.h.
*/
#include "BattleSprites.h"

#include "DsRam.h"

using namespace melonDS;

namespace
{
// Black 2 (US). The battle's view (overlay 168) and its list of sprites, Pokemon and trainers
const u32 ViewPointer = 0x021F4240, ListInView = 0x190;
const int Entries = 14;
const u32 EntryBytes = 0x5C, EntrySprite = 0x08, EntrySpecies = 0x34, EntryPid = 0x3C, EntryPosition = 0x50;
const int Trainers = 8;   // the positions from here on

// A sprite of the game's sprite system
const u32 TextureAddress = 0x9C, PaletteAddress = 0xC8, FadeNow = 0x134, FadeColour = 0x13C, Mosaic = 0x143, TextureSlot = 0x148;
const u32 LoadedArchive = 0x150, LoadedCells = 0x16C;    // what it was loaded from, kept up to date
const u32 PokemonArchive = 4;                            // a/0/0/4
const u32 FirstSheet = 0x24000, SheetBytes = 0x4000;
const int MostFaded = 16;
}

std::vector<BattleSprites::Sprite> BattleSprites::Read(NDS* nds)
{
    std::vector<Sprite> out;
    const u32 view = Rd32(nds, ViewPointer);
    const u32 list = InMainRam(view) ? Rd32(nds, view + ListInView) : 0;
    if (!InMainRam(list)) return out;
    for (int i = 0; i < Entries; i++)
    {
        const u32 entry = list + EntryBytes * u32(i), at = Rd32(nds, entry + EntrySprite);
        const int position = Rd8(nds, entry + EntryPosition);
        if (!InMainRam(at) || position >= Trainers || Rd32(nds, at + LoadedArchive) != PokemonArchive) continue;
        Sprite s;
        s.position = position;
        s.pid = Rd32(nds, entry + EntryPid);
        s.species = int(Rd32(nds, entry + EntrySpecies));
        s.cellsFile = int(Rd32(nds, at + LoadedCells));
        s.texture = Rd32(nds, at + TextureAddress);
        s.palette = Rd32(nds, at + PaletteAddress);
        s.slot = int(Rd32(nds, at + TextureSlot));
        s.fade = std::min<int>(Rd8(nds, at + FadeNow), MostFaded);
        s.fadeTo = Rd16(nds, at + FadeColour);
        s.mosaic = Rd8(nds, at + Mosaic) & 15;
        // (the view is being built or taken down: not a sprite)
        if (s.texture != FirstSheet + SheetBytes * u32(s.slot)) continue;
        out.push_back(s);
    }
    return out;
}
