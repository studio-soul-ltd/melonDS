/*
    Duotone: which way people's shadows fall in a room (PeopleShadows.h; Duotone docs/WORLD_EFFECTS.md
    "People's shadows"):
      - lit from two sides, one shadow away from each; the side that gives more light throws the darker, sharper
        one, by its windows' strength and by how near they are: beside the weaker windows the two change places;
      - from one side, however many windows it has, one shadow; from no windows, none; from three sides, two
        and a third fainter yet;
      - each keeps its way wherever one walks, and its darkness and softness change little by little;
      - the whole is darker near a window than far from it, and never gone while the room has one;
      - a window of the room next door hardly counts.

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
#include <utility>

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
// A hall as wide as a Center, 0..240 by 0..320, a row of windows along its west and its east wall, the east ones weaker.
constexpr WorldLook::Window West {0, 32, 0, 288, {1, 0}, {0, 0, 240, 320}, 1};
constexpr WorldLook::Window East {240, 32, 240, 288, {-1, 0}, {0, 0, 240, 320}, 0.35f};
constexpr WorldLook::Window North {60, 0, 180, 0, {0, 1}, {0, 0, 240, 320}, 0.8f};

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

void twoSides()
{
    const WorldLook::RoomShadows hall = Hall({West, East});
    for (const float x : {32.0f, 80.0f, 120.0f})
    {
        const PersonShadows both = ShadowsIn(hall, x, 160);
        const PersonShadow &main = both[0], &other = both[1];
        check(main.East > 0.8f && other.East < -0.8f, "one falls away from each side");
        check(main.Dark > other.Dark * 1.3f && other.Dark > 0.1f, "the stronger side's is the darker, and the other is there");
        check(main.Soft == 1 && other.Soft > 1.3f, "... and the other's edge is softer");
        check(main.South > 0.4f && std::abs(Length(main) - 1) < 1e-3f && std::abs(Length(other) - 1) < 1e-3f, "both a little towards the camera, and as long as the room says");
    }
    const PersonShadows both = ShadowsIn(hall, 232, 160);
    const PersonShadow &main = both[0], &other = both[1];
    check(main.East < 0 && other.East > 0 && other.Dark < main.Dark, "beside the weaker windows theirs is the main one");
    check(ShadowsIn(hall, 160, 160)[1].Dark > ShadowsIn(hall, 48, 160)[1].Dark * 1.2f, "nearer the weaker side its shadow is darker");
}

void oneSide()
{
    WorldLook::RoomShadows one = Hall({{20, 0, 42, 0, {0, 1}, {0, 0, 240, 320}}, {165, 0, 187, 0, {0, 1}, {0, 0, 240, 320}}});
    const PersonShadows s = ShadowsIn(one, 120, 40);
    check(s[0].South > 0.99f && s[0].Dark > 0.9f && s[1].Dark == 0, "two windows in one wall: one shadow, straight into the room");
    one.Tall = 1.5f;
    check(std::abs(Length(ShadowsIn(one, 200, 60)[0]) - 1.5f) < 1e-3f, "longer in the evening");
    const PersonShadows none = ShadowsIn(Hall({}), 100, 100);
    check(none[0].Dark == 0 && none[1].Dark == 0, "no windows, no shadow");
}

void fades()
{
    const WorldLook::RoomShadows room = Hall({West});
    float before = 2;
    for (float x = 0; x <= 40 * Tile; x += Tile)
    {
        const float dark = ShadowsIn(room, x, 160)[0].Dark;
        check(dark <= before && dark >= room.Fades - 1e-4f, "it gets weaker into the room, never less than `fades`");
        before = dark;
    }
    check(ShadowsIn(room, Tile, 160)[0].Dark == 1 && std::abs(before - room.Fades) < 1e-4f, "whole by the window, `fades` far from it");
}

// The most a shadow's darkness may change while they walk one of a tile's 16 units, a frame of a walk: 3 of a
// hundred, so on Strong the floor changes by under 4 of 255, too little to see; and its edge, 5 of a hundred of a main one's.
constexpr float MostDark = 0.03f, MostSoft = 0.05f;

// Along a walk the shadow of every side (known by its way: the two may change places) keeps its way and changes little by little.
void walk(const WorldLook::RoomShadows& room, const std::string& name, float x, float z, float dx, float dz, int steps)
{
    float darker = 0, softer = 0, least = 1;
    const auto of = [](const PersonShadows& all, const PersonShadow& like) {
        for (const PersonShadow& s : all)
            if (s.Dark > 0 && std::abs(s.East - like.East) < 1e-3f && std::abs(s.South - like.South) < 1e-3f) return s;
        return PersonShadow {like.East, like.South, 0, like.Soft};
    };
    PersonShadows was = ShadowsIn(room, x, z);
    for (int i = 1; i <= steps; i++)
    {
        const PersonShadows is = ShadowsIn(room, x + dx * float(i), z + dz * float(i));
        for (const auto& [from, to] : {std::pair {was, is}, {is, was}})
            for (const PersonShadow& s : from)
            {
                if (s.Dark == 0) continue;
                const PersonShadow same = of(to, s);
                darker = std::max(darker, std::abs(same.Dark - s.Dark));
                softer = std::max(softer, std::abs(same.Soft - s.Soft));
            }
        least = std::min(least, is[0].Dark);
        was = is;
    }
    check(darker < MostDark, name + ": no shadow comes, goes or turns at once (" + std::to_string(darker) + " at most)");
    check(softer < MostSoft, name + ": nor does its edge (" + std::to_string(softer) + ")");
    check(least >= room.Fades - 1e-4f, name + ": the main one is there all the way (" + std::to_string(least) + ")");
}

void smooth()
{
    walk(Hall({West, East}), "from wall to wall", 8, 160, 1, 0, 224);
    walk(Hall({West, East}), "past the windows' ends", 24, 0, 0, 1, 320);
    walk(Hall({West, North}), "round a corner", 8, 200, 0.6f, -0.6f, 300);
    const WorldLook::RoomShadows three = Hall({West, East, North});
    const PersonShadows most = ShadowsIn(three, 60, 40);
    check(most[1].Dark > most[2].Dark * 1.5f, "a third side's shadow is fainter yet (" + std::to_string(most[1].Dark) + ", " + std::to_string(most[2].Dark) + ")");
    walk(three, "lit from three sides", 8, 100, 1, 0, 224);
    walk(three, "... and aslant", 8, 8, 0.7f, 0.7f, 320);
}

void nextDoor()
{
    // a room east of the hall, its window in the wall between them
    const WorldLook::Window next {250, 100, 250, 220, {0, 1}, {250, 0, 490, 320}, 1};
    const PersonShadows both = ShadowsIn(Hall({West, next}), 120, 160);
    const PersonShadow &main = both[0], &other = both[1];
    check(main.East > 0 && other.Dark < main.Dark * 0.45f, "the room next door hardly counts (" + std::to_string(other.Dark) + ")");
}
}

int main()
{
    twoSides();
    oneSide();
    fades();
    smooth();
    nextDoor();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
