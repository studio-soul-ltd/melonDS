/*
    Duotone: the partner's name over their head on the map, the unit tests (CoopTag.h; Duotone docs/COOP.md "Name tag"):
      - it comes, moves and goes, and is drawn again only then;
      - not too far away, off the map or without a name;
      - a field event hides it from its first faded frame to its end.

        cmake --build <build> --target duotone-cooptag-tests && <build>/duotone-cooptag-tests
        (Duotone: make emulator-cooptag-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>

#include "CoopTag.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what);
}

CoopTag::Frame rosaNear()
{
    CoopTag::Frame f;
    f.onMap = true;
    f.dx = 2;
    f.dz = -1;
    f.name = "Rosa";
    return f;
}

void comesAndMoves()
{
    CoopTag tag;
    check(!tag.shown(), "nobody yet");
    check(tag.step(rosaNear()) && tag.shown() && tag.name() == "Rosa" && tag.dx() == 2 && tag.dz() == -1, "it comes");
    check(!tag.step(rosaNear()), "nothing changed: no new drawing");
    CoopTag::Frame f = rosaNear();
    f.dx += 1.0 / 128;
    check(!tag.step(f), "less than 1/32 of a tile: no new drawing");
    f.dx = 2.5;
    check(tag.step(f) && tag.dx() == 2.5, "it moves with them");
}

void goes()
{
    CoopTag tag;
    tag.step(rosaNear());
    CoopTag::Frame f = rosaNear();
    f.dx = 9.5;
    check(tag.step(f) && !tag.shown(), "too far to the side");
    f.dx = 0;
    f.dz = -6.5;
    check(!tag.step(f) && !tag.shown(), "still away: no new drawing");
    tag.step(rosaNear());
    f = rosaNear();
    f.name.clear();
    check(tag.step(f) && !tag.shown(), "no name, no tag");
    tag.step(rosaNear());
    f = rosaNear();
    f.onMap = false;
    check(tag.step(f) && !tag.shown(), "off the map");
}

void events()
{
    CoopTag tag;
    CoopTag::Frame f = rosaNear();
    f.fieldEvent = true;
    tag.step(f);
    check(tag.shown(), "an event without a fade (a talk) keeps it");
    f.faded = true;
    check(tag.step(f) && !tag.shown(), "the event fades the screen");
    f.faded = false;
    tag.step(f);
    check(!tag.shown(), "between two flashes of the fade");
    tag.step(rosaNear());
    check(tag.shown(), "the event is over");
}
}

int main()
{
    comesAndMoves();
    goes();
    events();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
