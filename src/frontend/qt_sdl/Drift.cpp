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
// A gust: how long it rises, lasts and dies down at one place, and the calm between two, seconds.
constexpr float Rises = 0.5f, Holds = 0.7f, Falls = 1.5f, CalmLeast = 2.5f, CalmMost = 6, FirstCalm = 0.5f;
// How many come in a second when it is calm, and more of them in a gust.
constexpr float Calm = 1.1f, Gusty = 9;
// They come up so far outside (as far as one sees out there), and a gust rolls in from there so fast (units a second).
constexpr float OutLeast = 104, OutMost = 136, Rolls = 110;
// How far in they get at all, and from where on they fade.
constexpr float Deep = 6 * Tile, Fading = 4 * Tile;
constexpr float Posts = 3, Funnel = 12;     // so far from a post they keep, and from so far before the door on
constexpr float Lies = 2.2f, Goes = 0.8f;   // how long one lies on the floor, and how long it fades
constexpr float Oldest = 24;
constexpr float StreakLives = 0.9f, StreakFast = 120, StreakLong = 34, StreakOut = 48;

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

float Drift::blows(float in) const
{
    const float at = since - next - std::max(in + OutMost, 0.0f) / Rolls;       // (< 0: calm)
    return at < 0 ? 0 : Smooth(at / Rises) * (1 - Smooth((at - Rises - Holds) / Falls));
}

void Drift::gust(float seconds, size_t doors)
{
    since += seconds;
    if (since > next + Rises + Holds + Falls + (OutMost + Deep) / Rolls)
    {
        since = 0;
        next = dice(CalmLeast, CalmMost);
    }
    const float at = since - next;
    if (at < 0 || at >= seconds) return;
    windward = int(dice(0, float(doors) - 0.001f));
    for (int i = 0, n = int(dice(1, 2.99f)); i < n; i++)
    {
        const float from = -StreakOut - 26.0f * float(i);
        streaks.push_back({windward, from, dice(-0.42f, 0.42f), dice(12, 34), -(from + OutMost) / Rolls - Rises * 0.5f, dice(0, 6.28f), from});
    }
}

void Drift::bring(int door, const Door& d)
{
    // which kind, by how much of it there is outside
    const float share[] = {d.blown[0][3], d.blown[1][3] * 8, d.blown[2][3] * 3, 0.15f};
    float at = dice(0, share[0] + share[1] + share[2] + share[3]);
    int kind = 0;
    while (kind < Piece::Dust && at >= share[kind]) at -= share[kind++];

    Loose l {};
    l.door = door;
    l.kind = kind;
    l.in = -dice(OutLeast, OutMost);
    l.aim = dice(-0.5f, 0.5f) * (d.wide - 2 * Posts);
    l.slant = dice(-0.4f, 0.4f);
    l.side = l.aim + l.slant * l.in;
    const bool grain = kind == Piece::Sand || kind == Piece::Dust;
    l.up = l.height = grain ? dice(3, 18) : dice(8, std::min(d.high * 0.7f, 40.0f));
    l.fast[0] = dice(18, 30);
    l.turn = dice(0, 6.28f);
    l.seed = dice(0, 6.28f);
    l.strength = kind == Piece::Dust ? 0.6f : 1;
    const float bright = dice(0.85f, 1.15f);
    for (int i = 0; i < 3; i++) l.colour[i] = kind == Piece::Dust ? 0.86f : std::min(d.blown[kind][i] * bright, 1.0f);
    loose.push_back(l);
}

bool Drift::fly(Loose& l, const Door& d, float seconds, float gusts) const
{
    l.age += seconds;
    const bool grain = l.kind == Piece::Sand || l.kind == Piece::Dust;
    const float in = std::max(l.in, 0.0f);
    const float outside = Smooth(-l.in / Funnel);       // (1 out there, where the air moves all the time, 0 in the room)
    const float wind = blows(l.in) * (l.door == windward ? 1 : 0.25f) * gusts * std::exp(-in / (4 * Tile));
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
        to[0] = (grain ? 10 : 8) + 18 * outside + (grain ? 105 : 85) * wind;
        to[1] = l.slant * to[0] + (4 + 26 * wind) * std::sin(swirl) + outside * 1.5f * (l.aim + l.slant * l.in - l.side);
        const float sinks = (grain ? -9 : -7) + (grain ? 3 : 5) * std::cos(swirl * 1.3f) + (grain ? 10 : 22) * wind;
        const float holds = 1.5f * (l.height - l.up) + (grain ? 3 : 8) * std::cos(swirl * 1.3f);
        to[2] = sinks + (holds - sinks) * outside;
    }
    const float follows = 1 - std::exp(-(down ? 9.0f : 3.5f) * seconds);
    for (int i = 0; i < 3; i++) l.fast[i] += (to[i] - l.fast[i]) * follows;
    l.in += l.fast[0] * seconds;
    l.side += l.fast[1] * seconds;
    l.up = std::max(l.up + l.fast[2] * seconds, 0.4f);
    // between the posts, and in the room between its walls
    const float post = d.wide / 2 - Posts + std::max(-l.in - Funnel, 0.0f), deep = std::clamp(l.in / (1.5f * Tile), 0.0f, 1.0f);
    l.side = std::clamp(l.side, -post + deep * (d.room[0] + Posts + post), post + deep * (d.room[1] - Posts - post));
    l.turn += seconds * (down ? l.fast[0] * 0.08f : 1.2f + 7 * wind) * (l.seed > 3.14f ? 1 : -1);
    return l.lain < Lies + Goes && l.in < Deep && l.age < Oldest;
}

void Drift::run(float seconds, const std::vector<Door>& doors, float many, float gusts)
{
    out.clear();
    if (doors.empty() || many <= 0) { loose.clear(); streaks.clear(); return; }
    gust(seconds, doors.size());
    loose.erase(std::remove_if(loose.begin(), loose.end(), [&](Loose& l) {
        return l.door >= int(doors.size()) || !fly(l, doors[l.door], seconds, gusts);
    }), loose.end());
    for (Streak& s : streaks)
    {
        s.age += seconds;
        if (s.age > 0) s.in += StreakFast * seconds * (0.5f + 0.5f * blows(s.in));
    }
    streaks.erase(std::remove_if(streaks.begin(), streaks.end(), [](const Streak& s) { return s.age > StreakLives + 0.3f; }), streaks.end());

    const float blowing = blows(-OutMost);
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
        Piece p;
        p.Kind = l.kind;
        p.Outside = l.in < 0;
        place(doors[l.door], l.in, l.side, l.up, p.At);
        std::copy(l.colour, l.colour + 3, p.Colour);
        p.Strength = l.strength * std::min(l.age / 0.6f, 1.0f) * (1 - Smooth((l.lain - Lies) / Goes)) * (1 - Smooth((l.in - Fading) / (Deep - Fading)));
        p.Turn = l.turn;
        out.push_back(p);
    }
    int shown = 0;
    for (const Streak& s : streaks)
    {
        if (s.door >= int(doors.size()) || s.age <= 0 || shown == MostStreaks) continue;
        const Door& d = doors[s.door];
        Piece p;
        p.Kind = Piece::Streak;
        p.Outside = s.in < 0;
        const float t = s.age / StreakLives, side = s.side * d.wide;
        place(d, s.in, side, s.up, p.At);
        place(d, std::max(s.in - StreakLong * Smooth(t * 2), s.from), side, s.up + 2 * std::sin(s.seed), p.To);
        for (float& c : p.Colour) c = 1;
        p.Strength = 0.4f * std::sin(std::clamp(t, 0.0f, 1.0f) * 3.1416f);
        out.push_back(p);
        shown++;
    }
}
