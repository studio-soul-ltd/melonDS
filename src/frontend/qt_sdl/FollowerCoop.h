/*
    Duotone: the follower Pokemon of two co-op players (GPL-3.0, same as melonDS). Duotone's docs/FOLLOWERS_PLAN.md
    "Built: co-op".

    Each game says in its IRONFOLW mailbox what its player's follower is and does (`mine`) and shows the friend's as it
    finds it there (`theirs`). This carries both, every emulated frame: ours to the co-op client, which sends it when it
    changes, and what the client heard of the friend's into the game. It decides nothing.

    The game loads its side anew with each map: then the new mailbox gets the friend's at once. While no field runs (a
    battle, a menu, a map being loaded) our follower is where it was: the friend goes on seeing it.

    Threads: step() on the emulator thread; forgetGame() with the shell's lock held.
*/
#ifndef FOLLOWERCOOP_H
#define FOLLOWERCOOP_H

#include <array>

#include "DsRam.h"
#include "IRONFOLW_reader.h"

class CoopSession;

class FollowerCoop
{
public:
    // `game`: the IRONFOLW mailbox as of this frame (FollowerCard::gameSide).
    void step(melonDS::NDS* nds, const MovingMailbox& game, CoopSession& coop);
    // Another game is in memory: it may have no followers, or stand elsewhere.
    void forgetGame() { *this = FollowerCoop(); }

private:
    using Now = std::array<melonDS::u8, IronMailbox::Folw::FollowerNow::Size>;   // a FollowerNow, as it is in the game

    bool known = false;   // this game has followers
    Now mine{};           // ours as the game said it last
    Now given{};          // the friend's as the game has it, and the number it was given with
    melonDS::u32 givenAs = 0;
};

#endif
