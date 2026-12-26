/*
    Duotone: what the wind carries in through a room's ways out (Drift.h).
*/
#include "Drift.h"

#include <algorithm>
#include <cmath>

using Piece = melonDS::WorldLook::Piece;

namespace
{
constexpr float Tile = 16;
// A gust: how long it rises, lasts and dies down, and the calm between two, seconds.
constexpr float Rises = 0.5f, Holds = 0.7f, Falls = 1.5f, CalmLeast = 4.5f, CalmMost = 8, FirstCalm = 1;
// How many come in a second when it is calm, and more of them in a gust.
constexpr float Calm = 0.7f, Gusty = 7;
// How far in they get at all, and from where on they fade.
constexpr float Deep = 6 * Tile, Fading = 4 * Tile;
constexpr float Outside = 8;            // they come from so far before the door
constexpr float Lies = 2.2f, Goes = 0.8f;   // how long one lies on the floor, and how long it fades
constexpr float StreakLives = 0.8f, StreakFast = 120, StreakLong = 34;

float Smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}
}

float Drift::dice(float from, float to)
{
    state = state * 1664525u + 1013904223u;
    return from + (to - from) * float(state >> 8) / float(1u << 24);
}

void Drift::enter(unsigned seed)
{
    *this = Drift();
    state = seed * 2654435761u + 1;
    next = FirstCalm;
}

void Drift::gust(float seconds, size_t doors)
{
    since += seconds;
    if (since > next + Rises + Holds + Falls)
    {
        since = 0;
        next = dice(CalmLeast, CalmMost);
    }
    const float at = since - next;      // (< 0: calm)
    const bool starts = at >= 0 && at < seconds;
    blowing = at < 0 ? 0 : Smooth(at / Rises) * (1 - Smooth((at - Rises - Holds) / Falls));
    if (!starts) return;
    windward = int(dice(0, float(doors) - 0.001f));
    for (int i = 0, n = int(dice(1, 2.99f)); i < n; i++)
        streaks.push_back({windward, -Outside - 26.0f * float(i), dice(-0.3f, 0.3f), dice(12, 34), 0, dice(0, 6.28f)});
}

void Drift::bring(int door, const Door& d)
{
    // which kind, by how much of it there is outside
    const float share[] = {d.blown[0][3], d.blown[1][3] * 8, d.blown[2][3] * 3, 0.06f};
    float at = dice(0, share[0] + share[1] + share[2] + share[3]);
    int kind = 0;
    while (kind < Piece::Dust && at >= share[kind]) at -= share[kind++];

    Loose l {};
    l.door = door;
    l.kind = kind;
    l.in = -dice(0, Outside);
    l.side = dice(-0.44f, 0.44f) * d.wide;
    const bool grain = kind == Piece::Sand || kind == Piece::Dust;
    l.up = grain ? dice(1, 18) : dice(8, std::min(d.high * 0.7f, 40.0f));
    l.fast[0] = dice(6, 14);
    l.turn = dice(0, 6.28f);
    l.seed = dice(0, 6.28f);
    l.strength = kind == Piece::Dust ? 0.6f : 1;
    // (the pictures' greens are a treetop's in the shade: a leaf in the light is brighter)
    const float bright = dice(0.85f, 1.15f) * (kind == Piece::Leaf ? 1.55f : 1);
    for (int i = 0; i < 3; i++) l.colour[i] = kind == Piece::Dust ? 0.86f : std::min(d.blown[kind][i] * bright, 1.0f);
    loose.push_back(l);
}

bool Drift::fly(Loose& l, float seconds, float gusts) const
{
    l.age += seconds;
    const bool grain = l.kind == Piece::Sand || l.kind == Piece::Dust;
    const float in = std::max(l.in, 0.0f);
    const float wind = (l.door == windward ? blowing : blowing * 0.25f) * gusts * std::exp(-in / (4 * Tile));
    const float swirl = l.age * (1.7f + 0.3f * l.seed) + l.seed;
    const bool down = l.up <= 0.5f;
    float to[3];
    if (down)
    {
        // it lies, unless the gust takes it along
        to[0] = wind > 0.3f ? 45 * wind : 0;
        to[1] = wind > 0.3f ? 12 * wind * std::sin(swirl) : 0;
        to[2] = wind > 0.55f && !grain ? 16 * wind : 0;
        l.lain += seconds;
    }
    else
    {
        to[0] = (grain ? 10 : 8) + (grain ? 105 : 85) * wind;
        to[1] = (4 + 26 * wind) * std::sin(swirl);
        to[2] = (grain ? -9 : -7) + (grain ? 3 : 5) * std::cos(swirl * 1.3f) + (grain ? 10 : 22) * wind;
    }
    const float follows = 1 - std::exp(-(down ? 9.0f : 3.5f) * seconds);
    for (int i = 0; i < 3; i++) l.fast[i] += (to[i] - l.fast[i]) * follows;
    l.in += l.fast[0] * seconds;
    l.side += l.fast[1] * seconds;
    l.up = std::max(l.up + l.fast[2] * seconds, 0.4f);
    l.turn += seconds * (down ? l.fast[0] * 0.08f : 1.2f + 7 * wind) * (l.seed > 3.14f ? 1 : -1);
    return l.lain < Lies + Goes && l.in < Deep && l.age < 14;
}

void Drift::run(float seconds, const std::vector<Door>& doors, float many, float gusts)
{
    out.clear();
    if (doors.empty() || many <= 0) { loose.clear(); streaks.clear(); return; }
    gust(seconds, doors.size());
    loose.erase(std::remove_if(loose.begin(), loose.end(), [&](Loose& l) { return !fly(l, seconds, gusts); }), loose.end());
    for (Streak& s : streaks) { s.age += seconds; s.in += StreakFast * seconds * (0.5f + 0.5f * blowing); }
    streaks.erase(std::remove_if(streaks.begin(), streaks.end(), [](const Streak& s) { return s.age > StreakLives + 0.3f; }), streaks.end());

    owed += seconds * many * (Calm + Gusty * blowing * gusts);
    for (; owed >= 1; owed -= 1)
    {
        // (in a gust nearly all by the door it blows in at)
        const int door = blowing > 0.1f && dice(0, 1) < 0.85f ? windward : int(dice(0, float(doors.size()) - 0.001f));
        if (door < int(doors.size()) && doors[door].blown && int(loose.size()) < MostLoose) bring(door, doors[door]);
    }
    show(doors);
}

void Drift::show(const std::vector<Door>& doors)
{
    const auto place = [&](const Door& d, float in, float side, float up, float* to) {
        to[0] = d.at[0] + d.into[0] * in + d.along[0] * side;
        to[1] = d.at[1] + up;
        to[2] = d.at[2] + d.into[1] * in + d.along[1] * side;
    };
    for (const Loose& l : loose)
    {
        if (l.door >= int(doors.size())) continue;
        Piece p;
        p.Kind = l.kind;
        place(doors[l.door], l.in, l.side, l.up, p.At);
        std::copy(l.colour, l.colour + 3, p.Colour);
        p.Strength = l.strength * std::min(l.age / 0.3f, 1.0f) * (1 - Smooth((l.lain - Lies) / Goes)) * (1 - Smooth((l.in - Fading) / (Deep - Fading)));
        p.Turn = l.turn;
        out.push_back(p);
    }
    int shown = 0;
    for (const Streak& s : streaks)
    {
        if (s.door >= int(doors.size()) || s.in < -Outside || shown == MostStreaks) continue;
        const Door& d = doors[s.door];
        Piece p;
        p.Kind = Piece::Streak;
        const float t = s.age / StreakLives, side = s.side * d.wide;
        place(d, s.in, side, s.up, p.At);
        place(d, std::max(s.in - StreakLong * Smooth(t * 2), -Outside), side, s.up + 2 * std::sin(s.seed), p.To);
        for (float& c : p.Colour) c = 1;
        p.Strength = 0.4f * std::sin(std::clamp(t, 0.0f, 1.0f) * 3.1416f);
        out.push_back(p);
        shown++;
    }
}
