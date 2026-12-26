/*
    Duotone: which way people's shadows fall in a room (PeopleShadows.h; Duotone docs/WORLD_EFFECTS.md
    "People's shadows"):
      - away from the nearest window, on whichever wall it is, wherever in the room one stands;
      - darker near a window than far from it, and never gone while the room has one;
      - along a walk from wall to wall, and past a window's end, it turns little by little: it never jumps,
        flips or disappears;
      - a window of the room next door hardly counts;
      - no windows, no shadow.

        cmake --build <build> --target duotone-peopleshadows-tests && <build>/duotone-peopleshadows-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string>

#include "PeopleShadows.h"

using namespace melonDS;

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what.c_str());
}

constexpr float Tile = 16;
// A hall as wide as a Center, 0..240 by 0..320, a row of windows along its west and its east wall.
constexpr WorldLook::Window West {0, 32, 0, 288, {1, 0}, {0, 0, 240, 320}};
constexpr WorldLook::Window East {240, 32, 240, 288, {-1, 0}, {0, 0, 240, 320}};

WorldLook::RoomShadows Hall(std::initializer_list<WorldLook::Window> windows)
{
    WorldLook::RoomShadows room;
    for (const WorldLook::Window& w : windows) room.Windows[room.NumWindows++] = w;
    room.Tall = 1;
    room.Lean = 0.5f;
    room.Fades = 0.6f;
    return room;
}

float Length(const PersonShadow& s) { return std::hypot(s.East, s.South); }

void away()
{
    const WorldLook::RoomShadows hall = Hall({West, East});
    for (float z = 40; z < 280; z += Tile)
    {
        check(ShadowIn(hall, 2 * Tile, z).East > 0.3f, "by the west windows it falls east");
        check(ShadowIn(hall, 240 - 2 * Tile, z).East < -0.3f, "by the east ones west");
    }
    WorldLook::RoomShadows one = Hall({{100, 0, 140, 0, {0, 1}, {0, 0, 240, 320}}});
    check(ShadowIn(one, 120, 0).South > 0.9f, "right under a window it falls into the room");
    one.Lean = 0;
    const PersonShadow aside = ShadowIn(one, 200, 60);
    check(aside.East > 0.5f && aside.South > 0.5f, "to the side of a window: away from its near end");
    check(std::abs(Length(aside) - one.Tall) < 1e-3f, "as long as the room says, one way or another");
    one.Tall = 1.5f;
    check(std::abs(Length(ShadowIn(one, 200, 60)) - 1.5f) < 1e-3f, "... and longer in the evening");
}

void fades()
{
    const WorldLook::RoomShadows room = Hall({West});
    float before = 2;
    for (float x = 0; x <= 40 * Tile; x += Tile)
    {
        const float dark = ShadowIn(room, x, 160).Dark;
        check(dark <= before && dark >= room.Fades - 1e-4f, "it gets weaker into the room, never less than `fades`");
        before = dark;
    }
    check(ShadowIn(room, Tile, 160).Dark == 1 && std::abs(before - room.Fades) < 1e-4f, "whole by the window, `fades` far from it");
}

// The furthest a shadow's end, a person's height (28 units) up, may move while they walk one of a tile's 16
// units, a frame of a walk: under two units, so it creeps along with their step and never jumps past it.
constexpr float Height = 28, MostAFrame = 2;

void walk(const WorldLook::RoomShadows& room, const std::string& name, float x, float z, float dx, float dz, int steps)
{
    float most = 0, darker = 0, shortest = 1e9f;
    PersonShadow was = ShadowIn(room, x, z);
    for (int i = 1; i <= steps; i++)
    {
        const PersonShadow is = ShadowIn(room, x + dx * float(i), z + dz * float(i));
        most = std::max(most, std::hypot(is.East - was.East, is.South - was.South) * Height);
        darker = std::max(darker, std::abs(is.Dark - was.Dark));
        shortest = std::min(shortest, Length(is));
        was = is;
    }
    check(most < MostAFrame, name + ": it never jumps (" + std::to_string(most) + " units a frame at most)");
    check(darker < 0.02f, name + ": nor does its darkness (" + std::to_string(darker) + ")");
    check(shortest > 0.4f, name + ": it is there all the way (" + std::to_string(shortest) + " of their height)");
}

void smooth()
{
    const WorldLook::RoomShadows hall = Hall({West, East});
    walk(hall, "from wall to wall", 8, 160, 1, 0, 224);
    walk(hall, "past the windows' ends", 24, 0, 0, 1, 320);
    walk(hall, "across, aslant", 8, 8, 0.7f, 0.7f, 320);
    const PersonShadow middle = ShadowIn(hall, 120, 160);
    check(std::abs(middle.East) < 1e-3f && middle.South > 0.9f, "in the middle, pulled both ways: towards the camera");
    // two windows in the walls of a corner
    walk(Hall({West, {60, 0, 180, 0, {0, 1}, {0, 0, 240, 320}}}), "round a corner", 8, 200, 0.6f, -0.6f, 300);
}

void nextDoor()
{
    // a room east of the hall, its window in the wall between them
    const WorldLook::Window next {250, 100, 250, 220, {1, 0}, {250, 0, 490, 320}};
    const PersonShadow alone = ShadowIn(Hall({West}), 160, 160), both = ShadowIn(Hall({West, next}), 160, 160);
    check(both.East > 0 && std::abs(both.East - alone.East) < 0.25f, "the room next door hardly turns it");
}
}

int main()
{
    away();
    fades();
    smooth();
    nextDoor();
    const PersonShadow none = ShadowIn(Hall({}), 100, 100);
    check(none.Dark == 0 && none.East == 0 && none.South == 0, "no windows, no shadow");
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
