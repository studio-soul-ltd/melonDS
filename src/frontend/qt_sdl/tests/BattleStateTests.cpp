/*
    Duotone: what a frame's snapshot of the battle starts as, the unit tests (BattlePanel.h State::clear):
      - no Ether's move list. It read as our first Pokemon's one whenever the direct battle controls
        were off: no damage or effectiveness on the moves, and the first tap already used a move;
      - the whole message shown, unless the game's printer says how much;
      - every byte the same whatever was there before: states are compared with memcmp;
      - the members' declared defaults say the same as clear() does;
    and which moves can be picked (State::canUse): not one that is greyed, whoever refuses it;
    which places on the field are foes' (isFoe); the caught ball (BattleCaught.h): asked until the battle's kind is
    known, then settled.

        cmake --build <build> --target duotone-battlestate-tests && <build>/duotone-battlestate-tests
        (Duotone: make emulator-battlestate-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>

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

// The caught ball of one Pokemon, asked frame by frame
struct Ball
{
    CaughtBefore before;
    std::optional<bool> wild;
    bool inDex = true;
    int askedFor = 0;   // the species the Pokedex was asked for

    bool shows(int species, bool foe = true)
    {
        return before.ball(melonDS::u16(species), foe, [&] { return wild; }, [&](melonDS::u16 of) { askedFor = of; return inDex; });
    }
};

void testBall()
{
    constexpr int Ditto = 132, Snivy = 495;
    {
        Ball b;
        check(!b.shows(Ditto) && !b.askedFor, "no ball while the battle's kind isn't known");
        b.wild = true;
        check(b.shows(Ditto), "the ball once it is known to be wild");
        b.inDex = false;
        check(b.shows(Snivy), "a Transform doesn't take it away");
    }
    {
        Ball b;
        b.shows(Ditto);
        b.wild = true;
        check(b.shows(Snivy) && b.askedFor == Ditto, "transformed before the kind was known: the species it came in as");
    }
    {
        Ball b;
        b.wild = true;
        b.inDex = false;
        check(!b.shows(Snivy), "no ball for a species not caught");
        b.inDex = true;
        check(!b.shows(Snivy), "nor once its twin is caught in this battle");
    }
    {
        Ball b;
        b.wild = false;
        check(!b.shows(Snivy), "no ball on a trainer's");
        Ball ours;
        ours.wild = true;
        check(!ours.shows(Snivy, false), "nor on our side");
    }
    check(WildSetup(0), "a wild battle");
    check(!WildSetup(1) && !WildSetup(2) && !WildSetup(3), "a trainer, a facility, another player: not wild");
    check(!WildSetup(4), "Bianca's catching lesson: not wild");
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
    const bool foes[BattlePanel::Targets6] = {true, true, false, false, true, false};
    for (int i = 0; i < BattlePanel::Targets6; i++) check(BattlePanel::isFoe(i) == foes[i], "whose place on the field it is");
    testBall();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
