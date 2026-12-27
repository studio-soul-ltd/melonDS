/*
    Duotone: which way people's shadows fall in a room (PeopleShadows.h).
*/
#include "PeopleShadows.h"

#include <algorithm>
#include <cmath>

namespace melonDS
{

namespace
{
constexpr float Tile = 16;
// How far the light is as strong as at the window, and where it has got as weak as it gets.
constexpr float Near = 2 * Tile, Far = 12 * Tile;
// Of two sides: this far from its windows one gives half the light it gives beside them.
constexpr float Half = 8 * Tile;
// A window of another room (its own ends before them) counts as this many times further, for each unit past it.
constexpr float PastWall = 4;
// How much softer than the main shadow one is that hardly has any light behind it (times, on top).
constexpr float Softer = 1.2f;
// The eye finds a second shadow by its shape, but not one as faint as its light: a power of its share of the light.
constexpr float Seen = 0.42f;
// ... and a third is a clutter: fainter by this power of its share of the second.
constexpr float Third = 2;
struct Side
{
    float Into[2];
    float Light;        // what it gives where the person stands
};
}

PersonShadows ShadowsIn(const WorldLook::RoomShadows& room, float x, float z)
{
    std::array<Side, WorldLook::MaxLights> sides {};
    int count = 0;
    float nearest = 1e9f;
    for (int i = 0; i < room.NumWindows; i++)
    {
        const WorldLook::Window& w = room.Windows[i];
        const float dx = x - std::clamp(x, w.West, w.East), dz = z - std::clamp(z, w.North, w.South);
        const float past = std::max({w.Room[0] - x, w.Room[1] - z, x - w.Room[2], z - w.Room[3], 0.0f});
        const float far = std::sqrt(dx * dx + dz * dz) + past * PastWall;
        const float light = w.Strength / (1 + far * far / (Half * Half));
        nearest = std::min(nearest, far);
        int s = 0;
        while (s < count && (sides[s].Into[0] != w.Into[0] || sides[s].Into[1] != w.Into[1])) s++;
        if (s == count) sides[count++] = {{w.Into[0], w.Into[1]}, 0};
        sides[s].Light = std::max(sides[s].Light, light);
    }
    std::sort(sides.begin(), sides.begin() + count, [](const Side& a, const Side& b) { return a.Light > b.Light; });

    float weak = std::clamp((nearest - Near) / (Far - Near), 0.0f, 1.0f);
    weak = weak * weak * (3 - 2 * weak);
    const float dark = 1 + (room.Fades - 1) * weak;
    PersonShadows shadows;
    float seen = dark;
    for (int s = 0; s < std::min(count, int(shadows.size())); s++)
    {
        const float share = sides[s].Light / sides[0].Light;        // (1 for the main one)
        if (s > 1) seen *= std::pow(sides[s].Light / sides[s - 1].Light, Third);
        const float east = sides[s].Into[0], south = sides[s].Into[1] + room.Lean;
        const float length = room.Tall / std::max(std::sqrt(east * east + south * south), 1e-3f);
        shadows[s] = {east * length, south * length, seen * std::pow(share, Seen), 1 + Softer * (1 - share)};
    }
    return shadows;
}

}
