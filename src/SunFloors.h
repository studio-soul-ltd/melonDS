/*
    Duotone: what the sun's casters stand over (GPL-3.0, same as melonDS): the solid surfaces of the
    game's map that face up (its ground, floors, roofs, water), and which of them lies under a place.
    For SunCasters.h: a thing on the ground is known by the ground under it, a board over a roof by the roof.
*/
#pragma once

#include <array>
#include <optional>
#include <vector>

#include "ScenePlaces.h"

namespace melonDS
{

class SunFloors
{
public:
    struct Floor { float Height; WorldVec Normal; };    // where it lies under the place asked, and its way up

    void Clear();
    // A flat polygon of 3 or 4 corners, in the world.
    void Add(const WorldVec* corners, u32 count);
    // The highest one under a place, or no more than Slack over it (what lies on the ground dips into it).
    std::optional<Floor> Under(WorldVec at) const;

private:
    struct Surface { WorldVec At[4]; WorldVec Normal; u32 Count; };
    struct Link { u32 Surface; int Next; };             // (one cell's surfaces, chained: nothing to allocate a picture)
    static constexpr float Slack = 1, Cell = 64;
    static constexpr int Side = 32;                     // cells further apart than this share a chain
    static size_t ChainOf(int x, int z) { return size_t(z & (Side - 1)) * Side + (x & (Side - 1)); }
    static bool Covers(const Surface& s, float x, float z);

    std::vector<Surface> Surfaces;
    std::vector<Link> Links;
    std::array<int, Side * Side> First {};              // by cell: its first link, -1 = none
};

}
