/*
    Duotone: the party the game plays with, read on a frame that shows it whole (GPL-3.0, same as melonDS;
    Duotone's docs/COOP.md "The party a battle together uses", docs/EMULATOR_BATTLE_UI.md "A party the game
    has half open").

    The game decrypts a record where it lies to read a value of it, and on a map its field code does so on
    every frame: a frame that ends in between shows that Pokemon half open, and when only its stats part is,
    nothing in the record says so. The game's own stamp of the whole party does.

    Emulator thread.
*/
#ifndef PARTYINPLAY_H
#define PARTYINPLAY_H

#include <vector>

#include "types.h"

namespace melonDS { class NDS; }

struct PartyInPlay
{
    melonDS::u32 playerState = 0;       // the field's (RouteDex::playerState)
    melonDS::u32 stamp = 0;             // the game's, of the whole party (CoopSession::partyStamp); 0: none now

    enum class Read
    {
        Whole,
        HalfOpen,       // or just changed: a frame or two later it is whole
        Unstamped,      // it reads, but the game says no stamp: its field code stands still (a menu, the Bag),
                        // or the app hasn't found it again yet (up to 3 s after a battle)
        None            // no party
    };
    // `records`: its Pokemon's records one after another (Whole, Unstamped; else empty)
    Read read(melonDS::NDS* nds, std::vector<melonDS::u8>& records) const;

    static constexpr int Patience = 60;         // frames: half open for longer, and a page says it couldn't
};

#endif
