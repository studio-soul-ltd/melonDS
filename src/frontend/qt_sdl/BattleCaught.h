/*
    Duotone: whether a Pokemon on the field shows the caught ball (GPL-3.0, same as melonDS). BattlePanel::applyOwn;
    Duotone docs/EMULATOR_BATTLE_UI.md.

    Only a wild foe whose species the player had caught before this battle. It is settled once for each Pokemon:
    catching its twin, or a Transform, doesn't change it. What kind of battle it is may be known only some frames
    after the Pokemon is there: until then there is no ball, and the question stays open.
*/
#ifndef BATTLECAUGHT_H
#define BATTLECAUGHT_H

#include <optional>

#include "types.h"

// BtlSetup +0 (Duotone src/code/engine/relay.cpp): 0 wild, 1 a trainer, 2 a battle facility, 3 another player,
// 4 the catching demo (Bianca's lesson: she throws the ball, so it isn't the player's wild Pokemon)
constexpr bool WildSetup(melonDS::u32 kind) { return kind == 0; }

class CaughtBefore
{
public:
    // Asked each frame. wild(): is this a wild battle, nullopt = not known (yet); inDex(species): the player's Pokedex has it as caught
    template <typename Wild, typename InDex>
    bool ball(melonDS::u16 now, bool foe, Wild&& wild, InDex&& inDex)
    {
        if (!foe) return false;
        if (!species) species = now;
        if (!answer)
            if (const std::optional<bool> known = wild()) answer = *known && inDex(species);
        return answer.value_or(false);
    }

private:
    melonDS::u16 species = 0;   // as it came in
    std::optional<bool> answer;
};

#endif
