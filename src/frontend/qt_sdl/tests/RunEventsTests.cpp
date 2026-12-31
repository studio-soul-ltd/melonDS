/*
    Duotone: the run loot's waiting events' and toast's unit tests (RunEvents.h, RunToast.h; Duotone docs/DUNGEON_REVAMP.md
    "Built: run-loot"):
      - the same thing again (an item in two turns, two prizes, a Material stored twice) is one event
        with the sum; another item, another kind of loot or another place is its own;
      - they come out in the order each first came, once;
      - a run that ends takes what it held and its money with it, not what the store took
        or what was the player's at once;
      - another game in memory (a save state loaded) leaves none;
      - the toast: lines that come while it is up join it and it stays longer; the oldest go when there are
        too many; it fades in and out, and is gone after.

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
#include "RunToast.h"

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

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what);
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

    events.add({Kind::Gained, 17, Item, 1});
    events.add({Kind::Held, 17, Item, 1});
    events.add({Kind::MoneyPaid, 0, 0, 700});
    events.add({Kind::Money, 0, 0, 300});
    check(events, {{Kind::Gained, 17, Item, 1}, {Kind::Held, 17, Item, 1}, {Kind::MoneyPaid, 0, 0, 700}, {Kind::Money, 0, 0, 300}},
          "the player's at once and held for the boss are never summed together");
}

void testRunOver()
{
    RunEvents events;
    events.add({Kind::Held, 17, Item, 1});
    events.add({Kind::ToMaterials, 4, Material, 2});
    events.add({Kind::Money, 0, 0, 300});
    events.add({Kind::ToCrates, 9, Item, 1});
    events.add({Kind::Gained, 17, Item, 1});
    events.add({Kind::MoneyPaid, 0, 0, 700});
    events.runOver();
    check(events, {{Kind::ToMaterials, 4, Material, 2}, {Kind::ToCrates, 9, Item, 1}, {Kind::Gained, 17, Item, 1}, {Kind::MoneyPaid, 0, 0, 700}},
          "a run that ends takes what it held along, not what is stored or the player's already");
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

void testToast()
{
    RunToast toast;
    check(!toast.up(0) && toast.alpha(0) == 0, "no lines: no toast");
    toast.add({}, 0);
    check(!toast.up(1), "nothing said: no toast");
    toast.add({"a"}, 1000);
    const qint64 gone = 1000 + RunToast::StayMs + RunToast::LineMs + RunToast::FadeOutMs;
    check(toast.alpha(1000) == 0 && toast.alpha(1000 + RunToast::FadeInMs) == 1, "it fades in");
    check(toast.up(gone - 1) && toast.alpha(gone - 1) < 0.1 && !toast.up(gone), "it fades out and is gone");
    toast.add({"b"}, 3000);
    check(toast.lines() == QStringList({"a", "b"}) && toast.up(gone) && toast.alpha(3000) == 1, "a later line joins the one that is up, which stays longer");
    toast.add({"c"}, 60000);
    check(toast.lines() == QStringList({"c"}) && toast.alpha(60000) == 0, "after it has gone a line starts a new one");
    QStringList many;
    for (int i = 0; i < RunToast::MostLines + 2; i++) many << QString::number(i);
    toast.add(many, 61000);
    check(toast.lines().size() == RunToast::MostLines && toast.lines().last() == many.last(), "too many lines: the oldest go");
}
}  // namespace

int main()
{
    testSums();
    testRunOver();
    testTogether();
    testClear();
    testToast();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
