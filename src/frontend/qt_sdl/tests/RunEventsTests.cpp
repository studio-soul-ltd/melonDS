/*
    Duotone: the run loot's waiting events' unit tests (RunEvents.h; Duotone docs/DUNGEON_REVAMP.md
    "Built: run-loot"):
      - the same thing again (an item in two turns, two prizes, a Material stored twice) is one event
        with the sum; another item, another kind of loot or another place is its own;
      - they come out in the order each first came, once;
      - a run that ends takes what it held and its money with it, not what the store took;
      - another game in memory (a save state loaded) leaves none.

        cmake --build <build> --target duotone-runevents-tests && <build>/duotone-runevents-tests
        (Duotone: make emulator-runevents-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cstdio>
#include <tuple>
#include <vector>

#include "RunEvents.h"

namespace
{
using Kind = RunEvent::Kind;
constexpr melonDS::u8 Item = 0, Material = 1;   // (two kinds of loot: any two)
int g_checks = 0, g_failed = 0;

// What is waiting, taken, is exactly this
void check(RunEvents& events, const std::vector<RunEvent>& wanted, const char* what)
{
    g_checks++;
    const std::vector<RunEvent> got = events.take();
    const bool ok = std::equal(got.begin(), got.end(), wanted.begin(), wanted.end(), [](const RunEvent& a, const RunEvent& b) {
        return std::tie(a.kind, a.id, a.lootKind, a.amount) == std::tie(b.kind, b.id, b.lootKind, b.amount);
    });
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what);
    for (const RunEvent& e : got) fprintf(stderr, "    got kind %d id %u loot %u x%u\n", int(e.kind), e.id, e.lootKind, e.amount);
}

void testSums()
{
    RunEvents events;
    events.add({Kind::Held, 17, Item, 1});
    events.add({Kind::Money, 0, 0, 300});
    events.add({Kind::Held, 17, Item, 2});
    events.add({Kind::Money, 0, 0, 200});
    check(events, {{Kind::Held, 17, Item, 3}, {Kind::Money, 0, 0, 500}}, "an item of two turns and two prizes: a sum each, in the order they first came");
    check(events, {}, "taken once");

    events.add({Kind::ToMaterials, 4, Material, 2});
    events.add({Kind::ToMaterials, 4, Material, 5});
    events.add({Kind::ToCrates, 4, Material, 1});
    check(events, {{Kind::ToMaterials, 4, Material, 7}, {Kind::ToCrates, 4, Material, 1}}, "stored twice: a sum for each place");

    events.add({Kind::Held, 4, Item, 1});
    events.add({Kind::Held, 4, Material, 1});
    events.add({Kind::Held, 5, Item, 1});
    check(events, {{Kind::Held, 4, Item, 1}, {Kind::Held, 4, Material, 1}, {Kind::Held, 5, Item, 1}}, "an item and a Material of the same number are two things");
}

void testRunOver()
{
    RunEvents events;
    events.add({Kind::Held, 17, Item, 1});
    events.add({Kind::ToMaterials, 4, Material, 2});
    events.add({Kind::Money, 0, 0, 300});
    events.add({Kind::ToCrates, 9, Item, 1});
    events.runOver();
    check(events, {{Kind::ToMaterials, 4, Material, 2}, {Kind::ToCrates, 9, Item, 1}}, "a run that ends takes its own along, not what is stored");
}

void testTogether()
{
    RunEvents events;
    events.add({Kind::ToCrates, 9, Item, 1});
    events.add({Kind::Held, 9, Item, 1});
    check(events, {{Kind::ToCrates, 9, Item, 1}, {Kind::Held, 9, Item, 1}}, "stored and held at once: one note's lines");
}

void testClear()
{
    RunEvents events;
    events.add({Kind::Held, 17, Item, 1});
    events.add({Kind::ToMaterials, 4, Material, 2});
    events.clear();
    check(events, {}, "another game: none left, stored ones neither");
}
}  // namespace

int main()
{
    testSums();
    testRunOver();
    testTogether();
    testClear();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
