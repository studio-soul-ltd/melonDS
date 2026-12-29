/*
    Duotone: the Pokemon's sprites a battle shows, from the game's own list of them (GPL-3.0, same as
    melonDS; Duotone's docs/DRESS_UP.md "In battle" has the addresses). Whose each one is, which of
    the ROM's sprites it is drawn from now, where that is in texture memory and how far it is faded:
    all as the game has it, nothing guessed from messages or places on the screen. Emulator thread.
*/
#ifndef BATTLESPRITES_H
#define BATTLESPRITES_H

#include <vector>

#include "types.h"

namespace melonDS { class NDS; }

namespace BattleSprites
{
struct Sprite
{
    int position = 0;               // the game's place in the battle: 0 / 1 a single's (ours, theirs), 2-5 a double's, 6 / 7 a triple's middle ones
    melonDS::u32 pid = 0;           // the Pokemon it looks like (under Illusion its disguise; after Transform the one copied)
    int species = 0;                // ... and that one's species
    int cellsFile = 0;              // the file of a/0/0/4 its cells are from (PokeSprite::spriteOf): the Substitute doll's while that is out
    melonDS::u32 texture = 0;       // its sheet's address in texture memory
    melonDS::u32 palette = 0;       // ... its palette's
    int slot = 0;                   // ... and its texture slot (IRONFLIP `shown`)
    int fade = 0;                   // 0-16: its colours are this far on the way to `fadeTo` (coming out of a ball, a hit)
    melonDS::u16 fadeTo = 0;
    int mosaic = 0;                 // 0-8: the game's mosaic, as it changes into another (SpriteMosaic.h)
};

// While a battle is loaded (GameFacts::battleLoaded); empty between its screens.
std::vector<Sprite> Read(melonDS::NDS* nds);
}

#endif
