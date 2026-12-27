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
constexpr int MostSides = 4;
// A lamp: how high a head is under it (its shadow's end), how much longer than the true one its shadow is drawn (they hang
// high: a true one hardly shows), the longest a shadow gets, a unit of height; the length
// from which on it is all there (right under a lamp there is none), and the light from which on.
constexpr float HeadHigh = 28, Drawn = 1.7f, Longest = 1.15f, Grown = 0.25f, Bright = 0.2f;
// What the dark windows' shadows have left where no lamp's light is, and how much light that counts as.
constexpr float Moonlit = 0.35f, Moonlight = 0.03f;
// The sun's side, through ways out to the east or west: how far a shadow reaches when it is lowest and at midday (to the south),
// a unit of height; how much softer it is than a window's, and how much more so at midday.
constexpr float SunLong = 1.15f, SunSouth = 0.35f, SunSoft = 1.35f, NoonSoft = 0.45f;
struct Side
{
    float Into[2];
    float Light;        // what it gives where the person stands
};

float Smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}

bool Darker(const PersonShadow& a, const PersonShadow& b) { return a.Dark > b.Dark; }

// The shadows from the two brightest lamps, `shadows[0]` and `[1]`; back: how much light the brightest gives there.
float LampShadows(const WorldLook::RoomShadows& room, float x, float z, PersonShadow* shadows)
{
    struct Lit { const WorldLook::Lamp* Lamp; float Light; };
    std::array<Lit, WorldLook::MaxLamps + 3> lamps {};      // (three more: none of them there)
    for (int i = 0; i < room.NumLamps; i++)
    {
        const WorldLook::Lamp& l = room.Lamps[i];
        const float part = 1 - std::min(((x - l.X) * (x - l.X) + (z - l.Z) * (z - l.Z)) / (l.Reach * l.Reach), 1.0f);
        lamps[i] = {&l, l.Light * part};
    }
    std::partial_sort(lamps.begin(), lamps.begin() + 3, lamps.end(), [](const Lit& a, const Lit& b) { return a.Light > b.Light; });
    const float most = lamps[0].Light;
    for (int i = 0; i < 2 && lamps[i].Light > 0; i++)
    {
        const WorldLook::Lamp& l = *lamps[i].Lamp;
        const float east = x - l.X, south = z - l.Z, away = std::sqrt(east * east + south * south);
        const float length = std::min(Drawn * away / std::max(l.High - HeadHigh, HeadHigh), Longest) * room.Tall;
        // (less what the third gives: so the second and the third change places unseen)
        const float share = (lamps[i].Light - lamps[2].Light) / most;
        const float dark = Smooth(length / Grown) * Smooth(most / Bright) * std::pow(share, Seen);
        if (away > 0) shadows[i] = {east / away * length, south / away * length, dark, 1 + Softer * (1 - lamps[i].Light / most)};
    }
    return most;
}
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

    const float dark = 1 + (room.Fades - 1) * Smooth((nearest - Near) / (Far - Near));
    PersonShadows shadows;
    float seen = dark;
    for (int s = 0; s < std::min(count, MostSides); s++)
    {
        const float share = sides[s].Light / sides[0].Light;        // (1 for the main one)
        if (s > 1) seen *= std::pow(sides[s].Light / sides[s - 1].Light, Third);
        const float east = sides[s].Into[0], south = sides[s].Into[1] + room.Lean;
        const float length = room.Tall / std::max(std::sqrt(east * east + south * south), 1e-3f);
        shadows[s] = {east * length, south * length, seen * std::pow(share, Seen), 1 + Softer * (1 - share)};
    }
    // through ways out to the east or west: by day the sun's side alone (at night all as before: its moonlight is nobody's)
    const bool aside = std::any_of(room.Windows, room.Windows + room.NumWindows, [](const WorldLook::Window& w) { return w.Open && w.Into[0] != 0; });
    if (aside)
    {
        const float day = std::clamp(room.Day, 0.0f, 1.0f), low = std::abs(room.Sun);
        for (PersonShadow& s : shadows) s.Dark *= 1 - day;
        // (a room open to the side has two sides at most: the third place is free)
        shadows[2] = {room.Sun * SunLong * room.Tall, SunSouth * room.Tall, room.Side * dark * room.SunUp * day, SunSoft + NoonSoft * (1 - low)};
        std::sort(shadows.begin(), shadows.begin() + MostSides, Darker);
    }
    if (room.NumLamps == 0) return shadows;

    // the lamps', and of the two lights the stronger one's
    const float lamps = LampShadows(room, x, z, &shadows[MostSides]);
    const float day = std::max(count ? sides[0].Light * room.Day : 0, Moonlight);
    const float share = lamps / (lamps + day);
    for (int s = 0; s < MostSides; s++) shadows[s].Dark *= (1 - share) * (Moonlit + (1 - Moonlit) * std::min(room.Day, 1.0f));
    for (size_t s = MostSides; s < shadows.size(); s++) shadows[s].Dark *= share;
    std::sort(shadows.begin(), shadows.end(), Darker);
    return shadows;
}

}
