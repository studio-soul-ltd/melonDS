/*
    Duotone: what the sun's casters stand over (SunFloors.h).
*/
#include "SunFloors.h"

#include <algorithm>
#include <cmath>

namespace melonDS
{

void SunFloors::Clear()
{
    Surfaces.clear();
    Links.clear();
    First.fill(-1);
}

void SunFloors::Add(const WorldVec* corners, u32 count)
{
    Surface s {{}, Unit(Cross(corners[1] - corners[0], corners[2] - corners[0])), count};
    if (s.Normal.y < 0) s.Normal = s.Normal * -1;
    if (s.Normal.y < 0.01f) return;                     // (upright, or a line)
    float west = corners[0].x, east = west, north = corners[0].z, south = north;
    for (u32 i = 0; i < count; i++)
    {
        s.At[i] = corners[i];
        west = std::min(west, corners[i].x); east = std::max(east, corners[i].x);
        north = std::min(north, corners[i].z); south = std::max(south, corners[i].z);
    }
    // (a surface as wide as all the chains is in each of them once)
    const auto cells = [](float from, float to) {
        const int first = int(std::floor(from / Cell));
        return std::array<int, 2> {first, std::min(int(std::floor(to / Cell)), first + Side - 1)};
    };
    const auto across = cells(west, east), down = cells(north, south);
    const u32 at = u32(Surfaces.size());
    Surfaces.push_back(s);
    for (int z = down[0]; z <= down[1]; z++)
        for (int x = across[0]; x <= across[1]; x++)
        {
            int& first = First[ChainOf(x, z)];
            Links.push_back({at, first});
            first = int(Links.size()) - 1;
        }
}

// Seen from above: on the same side of all its edges.
bool SunFloors::Covers(const Surface& s, float x, float z)
{
    bool left = false, right = false;
    for (u32 i = 0; i < s.Count; i++)
    {
        const WorldVec a = s.At[i], edge = s.At[(i + 1) % s.Count] - a;
        const float side = edge.x * (z - a.z) - edge.z * (x - a.x);
        left |= side > 0;
        right |= side < 0;
    }
    return !(left && right);
}

std::optional<SunFloors::Floor> SunFloors::Under(WorldVec at) const
{
    std::optional<Floor> best;
    for (int i = First[ChainOf(int(std::floor(at.x / Cell)), int(std::floor(at.z / Cell)))]; i >= 0; i = Links[i].Next)
    {
        const Surface& s = Surfaces[Links[i].Surface];
        if (!Covers(s, at.x, at.z)) continue;
        const WorldVec from = s.At[0];
        const float height = from.y - (s.Normal.x * (at.x - from.x) + s.Normal.z * (at.z - from.z)) / s.Normal.y;
        if (height <= at.y + Slack && (!best || height > best->Height)) best = Floor {height, s.Normal};
    }
    return best;
}

}
