/*
    Duotone: what a frame's snapshot of the battle starts as, the unit tests (BattlePanel.h State::clear):
      - no Ether's move list. It read as our first Pokemon's one whenever the direct battle controls
        were off: no damage or effectiveness on the moves, and the first tap already used a move;
      - the whole message shown, unless the game's printer says how much;
      - every byte the same whatever was there before: states are compared with memcmp.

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
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
