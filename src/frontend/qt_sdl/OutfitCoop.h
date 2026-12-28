/*
    Duotone: what the Pokemon of two co-op players wear (GPL-3.0, same as melonDS). Duotone's docs/DRESS_UP.md
    "In co-op".

    Each player's game says what the Pokemon in its party wear: their entries of the save's wardrobe (Wardrobe.h), all
    looks of each. This hands ours to the co-op client, which sends them when they change, and keeps the friend's for
    BattleOutfits, which dresses their Pokemon in the battles the two share. Ours go out whatever the player chose to
    see (Options, Game "Outfits"): that is for their own screen.

    Emulator thread; forgetGame() with the shell's lock held.
*/
#ifndef OUTFITCOOP_H
#define OUTFITCOOP_H

#include "BattleOutfits.h"
#include "types.h"

namespace melonDS { class NDS; }
class CoopSession;

class OutfitCoop
{
public:
    // Every emulated frame. hasOutfits: this ROM has any (BattlePicture). playerState: RouteDex::playerState.
    void step(melonDS::NDS* nds, bool hasOutfits, melonDS::u32 playerState, CoopSession& coop);
    // The friend's wardrobe, with what their party wears. Null: nothing, or no friend here.
    const BattleOutfits::SharedWardrobe& friends() const { return theirs; }
    // Another game is in memory: another wardrobe, or none.
    void forgetGame() { *this = OutfitCoop(); }

private:
    int wait = 0;   // frames until the next look at the wardrobe
    BattleOutfits::SharedWardrobe theirs;
};

#endif
