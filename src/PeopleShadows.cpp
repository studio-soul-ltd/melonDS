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
// Under a window the way out of it is into the room: as if they stood this much further in.
constexpr float OffWall = 0.5f * Tile;
// A window of another room (its own ends before them) counts as this many times further, for each unit past it.
constexpr float PastWall = 4;
// Pulled two ways, a shadow is as long as ever until less than this is left of its way (of 1).
constexpr float Whole = 0.4f;
}

PersonShadow ShadowIn(const WorldLook::RoomShadows& room, float x, float z)
{
    float east = 0, south = 0, all = 0, nearest = 1e9f;
    for (int i = 0; i < room.NumWindows; i++)
    {
        const WorldLook::Window& w = room.Windows[i];
        const float dx = x - std::clamp(x, w.West, w.East), dz = z - std::clamp(z, w.North, w.South);
        const float past = std::max({w.Room[0] - x, w.Room[1] - z, x - w.Room[2], z - w.Room[3], 0.0f});
        const float far = std::sqrt(dx * dx + dz * dz) + past * PastWall;
        const float wayX = dx + w.Into[0] * OffWall, wayZ = dz + w.Into[1] * OffWall;
        const float length = std::max(std::sqrt(wayX * wayX + wayZ * wayZ), 1e-3f);
        const float count = 1 / (far * far + Near * Near);
        east += count * wayX / length;
        south += count * wayZ / length;
        all += count;
        nearest = std::min(nearest, far);
    }
    if (all == 0) return {};
    east /= all;
    south = south / all + room.Lean;
    const float length = room.Tall / std::max(std::sqrt(east * east + south * south), Whole);
    float weak = std::clamp((nearest - Near) / (Far - Near), 0.0f, 1.0f);
    weak = weak * weak * (3 - 2 * weak);
    return {east * length, south * length, 1 + (room.Fades - 1) * weak};
}

}
