/*
    Duotone: what a frame's snapshot of the battle starts as, the unit tests (BattlePanel.h State::clear):
      - no Ether's move list. It read as our first Pokemon's one whenever the direct battle controls
        were off: no damage or effectiveness on the moves, and the first tap already used a move;
      - the whole message shown, unless the game's printer says how much;
      - every byte the same whatever was there before: states are compared with memcmp;
      - the members' declared defaults say the same as clear() does;
    and which moves can be picked (State::canUse): not one that is greyed, whoever refuses it.

        cmake --build <build> --target duotone-battlestate-tests && <build>/duotone-battlestate-tests
        (Duotone: make emulator-battlestate-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <cstring>
#include <memory>

#include "BattlePanel.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    printf("FAILED: %s\n", what);
}
}

int main()
{
    using State = BattlePanel::State;
    const auto one = std::make_unique<State>(), other = std::make_unique<State>();
    std::memset(static_cast<void*>(one.get()), 0xA5, sizeof(State));
    std::memset(static_cast<void*>(other.get()), 0x5A, sizeof(State));
    one->clear();
    other->clear();
    check(one->etherMember == -1, "no Ether's move list to begin with");
    check(one->messagePrinted == -1, "the whole message to begin with");
    check(!one->inBattle && one->mode == BattlePanel::Hidden, "no battle to begin with");
    // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the padding is what is tested
    check(std::memcmp(one.get(), other.get(), sizeof(State)) == 0, "two cleared states are the same bytes");

    // the declared defaults and clear() are one truth (cursor: read() always sets it)
    const State fresh{};
    check(fresh.etherMember == one->etherMember && fresh.messagePrinted == one->messagePrinted, "the defaults: no Ether's list, the whole message");
    check(fresh.pokeIdx == one->pokeIdx, "the defaults: pokeIdx");
    check(fresh.canSwitch == one->canSwitch && fresh.canRun == one->canRun && fresh.canBag == one->canBag, "the defaults: Pokemon, Run and Bag");

    // the moves that can be picked: BattlePanel::handle and directHandle ask this before they use one
    State& s = *one;
    s.moves[0].id = 33;
    s.moves[1].id = 52;
    s.moves[1].locked = true;
    check(!s.canUse(0), "no move is picked off the move list");
    s.mode = BattlePanel::Moves;
    check(s.canUse(0), "a move is picked on the move list");
    check(!s.canUse(1), "a greyed move is never picked");
    check(!s.canUse(2), "an empty place is no move");
    check(!s.canUse(-1) && !s.canUse(4), "only the four places are moves");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
