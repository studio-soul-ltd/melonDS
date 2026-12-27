/*
    Duotone: the wind through a room that is open to the outside (Drift.h).
*/
#include "Drift.h"

#include <algorithm>
#include <cmath>

using Piece = melonDS::WorldLook::Piece;
using Line = melonDS::WorldLook::WindLine;

namespace
{
constexpr float Tile = 16, Round = 6.2832f;
// The wind when it is calm, and how much more in a gust, units a second.
constexpr float Breeze = 50, GustAdds = 85;
// A gust: how long it rises, lasts and dies down at one place, and the calm between two, seconds; how fast it rolls in.
constexpr float Rises = 0.5f, Holds = 0.7f, Falls = 1.5f, CalmLeast = 2.5f, CalmMost = 5, FirstCalm = 1.5f, Rolls = 130;
// It sways so far to the side, once in so many units, and that wave goes along with it so many times a second.
constexpr float SwayWide = 5, SwayLong = 120, SwayTurns = 0.45f;
// Things come up so far outside (as far as one sees out there) and are gone so far past the other end.
constexpr float OutLeast = 88, OutMost = 136, Past = 96, Fades = Tile;
// How many there are in a unit of the air that comes in, and how many more of them in a gust. (By the air, not by the second: so a
// gust brings many and leaves no hole behind it.)
constexpr float Many = 1 / 16.0f, MoreInGusts = 0.5f, ManyLines = 1 / 68.0f, MoreLines = 0.2f;
constexpr float Posts = 3, Funnel = 12;     // so far from a post they keep, and from so far before a door on
// Of leaves and petals, and of grains, so many come down outside: from so near the door to so far from it.
constexpr float LeavesLand = 0.4f, GrainsLand = 0.2f, LandNear = 16, LandFar = 76, Goes = 0.9f;
constexpr float Oldest = 24, Doubt = 1.5f;
constexpr float LineFast = 1.3f;            // the lines, of the wind (a leaf lags behind it)
constexpr float LineShort = 22, LineLong = 62, LineComes = 0.5f;
constexpr float LineSways = 0.5f;           // ... and how far to the side, of the way (nearly straight)

float Smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}

bool Grain(int kind) { return kind == Piece::Sand || kind == Piece::Dust; }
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

// One wind a visit: by which of the doors is chance, or the only one it is known of (a view that couldn't be drawn).
bool Drift::turnTo(const std::vector<Door>& doors, float seconds)
{
    if (windward >= int(doors.size())) windward = -1;
    if (windward < 0) windward = int(dice(0, float(doors.size()) - 0.001f));
    if (doors[windward].outside) return true;
    waited += seconds;
    if (waited < Doubt) return false;
    for (size_t i = 0; i < doors.size(); i++) if (doors[i].outside) { windward = int(i); return true; }
    return false;
}

float Drift::blows(float in) const
{
    const float at = since - next - std::max(in + OutMost, 0.0f) / Rolls;       // (< 0: calm)
    return at < 0 ? 0 : Smooth(at / Rises) * (1 - Smooth((at - Rises - Holds) / Falls));
}

float Drift::flows(float in, float gusts) const { return Breeze + GustAdds * blows(in) * gusts; }

float Drift::sways(float in) const { return SwayWide * std::sin(Round * (in / SwayLong - clock * SwayTurns)); }

Drift::Path Drift::pathOf(const Door& d, float aim, float turns, float height)
{
    const float most = d.wide / 2 - Posts - SwayWide;
    return {aim * most, (std::clamp(aim * most + turns, -most, most) - aim * most) / std::max(d.through, 1.0f), height};
}

// At a wall it is gone when it gets there, past an open end soon after it, past one with a place behind far out in that.
float Drift::gone(const Door& d)
{
    if (d.end == Door::Wall) return d.through;
    return d.through + (d.end == Door::Seen ? Past : Fades);
}

float Drift::beside(const Door& d, float in, float side)
{
    // how far it is from the nearer of the two openings, in the room (deep) or out of it
    const float inside = std::min(in, d.end == Door::Wall ? 1e5f : d.through - in);
    const float post = d.wide / 2 - Posts + std::max(-inside - Funnel, 0.0f), deep = std::clamp(inside / (1.5f * Tile), 0.0f, 1.0f);
    return std::clamp(side, -post + deep * (d.room[0] + Posts + post), post + deep * (d.room[1] - Posts - post));
}

void Drift::gust(float seconds, const Door& d)
{
    clock += seconds;
    since += seconds;
    if (since > next + Rises + Holds + Falls + (OutMost + d.through) / Rolls)
    {
        since = 0;
        next = dice(CalmLeast, CalmMost);
    }
}

void Drift::bring(const Door& d)
{
    // which kind, by how much of it there is outside
    const View& outside = *d.outside;
    const float snowy = outside.Blown[View::Snow][3];
    const float share[] = {outside.Blown[View::Leaves][3], outside.Blown[View::Petals][3] * 8, outside.Blown[View::Sand][3] * 3, snowy, 0.15f};
    float at = dice(0, share[0] + share[1] + share[2] + share[3] + (snowy > 0 ? 0 : share[4]));
    int kind = 0;
    while (kind < Piece::Dust && at >= share[kind]) at -= share[kind++];
    const bool grain = Grain(kind);

    Loose l {};
    l.kind = kind;
    l.path = pathOf(d, dice(-1, 1), dice(-30, 30), grain ? dice(4, 22) : dice(9, std::min(d.high * 0.7f, 40.0f)));
    l.lands = dice(0, 1) < (grain ? GrainsLand : LeavesLand);
    l.landing = -dice(LandNear, LandFar);
    l.lies = grain ? dice(0.8f, 1.6f) : dice(2.5f, 5);
    l.in = -dice(OutLeast, OutMost);
    l.side = l.path.aim + l.path.slant * l.in + sways(l.in);
    l.up = l.path.height;
    l.fast[0] = Breeze;
    l.turn = dice(0, Round);
    l.seed = dice(0, Round);
    l.strength = kind == Piece::Dust ? 0.6f : 1;
    // (the more snow, the larger its flakes)
    if (kind == Piece::Snow) l.turn = 1 + std::floor(dice(0, 0.8f + 2.2f * snowy)) + dice(0, 0.98f);
    const float dust[3] = {0.86f, 0.86f, 0.86f}, bright = kind == Piece::Snow || kind == Piece::Dust ? 1 : dice(0.88f, 1.12f);
    const float* colour = outside.Blown[kind == Piece::Dust ? 0 : kind];
    if (kind == Piece::Dust) colour = dust;
    if (kind == Piece::Leaf) colour = outside.Tints[int(dice(0, 3.99f))];
    for (int i = 0; i < 3; i++) l.colour[i] = std::min(colour[i] * bright, 1.0f);
    loose.push_back(l);
}

void Drift::spin(const Door& d)
{
    Thread t {};
    const bool thick = dice(0, 1) < 0.4f;
    t.path = pathOf(d, dice(-1, 1), dice(-24, 24), dice(8, 34));
    t.in = -dice(OutLeast, OutMost) + LineShort;
    t.length = dice(LineShort, thick ? LineLong : LineLong * 0.8f);
    t.thick = thick ? dice(2.2f, 3.2f) : dice(0.8f, 1.2f);
    t.tilt = dice(-2, 2);
    threads.push_back(t);
}

bool Drift::fly(Loose& l, const Door& d, float seconds, float gusts) const
{
    l.age += seconds;
    const bool grain = Grain(l.kind), down = l.lands && l.up <= 0.5f;
    const float wind = blows(l.in) * gusts, flow = flows(l.in, gusts), swirl = l.age * (1.7f + 0.3f * l.seed) + l.seed;
    float to[3];
    if (down)
    {
        // it lies; a gust nudges it along, but never over the doorstep
        const float nudge = l.in < -LandNear * 0.75f && wind > 0.4f ? 14 * wind : 0;
        to[0] = nudge;
        to[1] = 0.4f * nudge * std::sin(swirl);
        to[2] = 0;
        l.lain += seconds;
    }
    else
    {
        const float level = l.path.height + (grain ? 2.5f : 5) * std::sin(swirl * 1.3f);
        // (one that lands is slowed as it gets near the ground there)
        const float falls = l.lands ? Smooth((l.in - l.landing + 55) / 55) : 0;
        to[0] = flow * (grain ? 1.1f : 1) * (1 - 0.75f * falls);
        const float side = l.path.aim + l.path.slant * l.in + sways(l.in) + (grain ? 1 : 3) * std::sin(swirl);
        to[1] = 3 * (side - l.side) + l.path.slant * to[0];
        to[2] = 3 * (std::max(level, 4.0f) * (1 - falls) - falls - l.up);
    }
    const float follows = 1 - std::exp(-(down ? 9.0f : 5.0f) * seconds);
    for (int i = 0; i < 3; i++) l.fast[i] += (to[i] - l.fast[i]) * follows;
    l.in += l.fast[0] * seconds;
    if (l.lands) l.in = std::min(l.in, -LandNear * 0.5f);
    l.side = beside(d, l.in, l.side + l.fast[1] * seconds);
    l.up = std::max(l.up + l.fast[2] * seconds, 0.4f);
    if (l.kind != Piece::Snow) l.turn += seconds * (down ? l.fast[0] * 0.08f : 2 + 6 * wind) * (l.seed > Round / 2 ? 1 : -1);
    return l.lain < l.lies + Goes && l.in < gone(d) && l.age < Oldest;
}

void Drift::step(float seconds, const Door& d, const Amount& amount)
{
    gust(seconds, d);
    loose.erase(std::remove_if(loose.begin(), loose.end(), [&](Loose& l) { return !fly(l, d, seconds, amount.gusts); }), loose.end());
    for (Thread& t : threads)
    {
        t.age += seconds;
        t.in += LineFast * flows(t.in - t.length / 2, amount.gusts) * seconds;
    }
    const float last = d.through + (d.end == Door::Seen ? Past : 0);
    threads.erase(std::remove_if(threads.begin(), threads.end(), [&](const Thread& t) { return t.in - t.length > last; }), threads.end());

    const float blowing = blows(-OutMost) * amount.gusts, air = seconds * flows(-OutMost, amount.gusts);
    if (amount.many <= 0) loose.clear();
    if (amount.lines <= 0) threads.clear();
    for (owed += air * amount.many * d.outside->Plenty * Many * (1 + MoreInGusts * blowing); owed >= 1; owed -= 1)
        if (loose.size() < melonDS::WorldLook::MaxPieces) bring(d);
    // (fewer lines are fainter ones first: the wind is always to be seen)
    const float lines = amount.lines > 0 ? 0.4f + 0.6f * std::min(amount.lines, 1.0f) : 0;
    for (owedLines += air * LineFast * lines * ManyLines * (1 + MoreLines * blowing); owedLines >= 1; owedLines -= 1)
        if (threads.size() < melonDS::WorldLook::MaxLines) spin(d);
}

void Drift::run(float seconds, const std::vector<Door>& doors, const Amount& amount)
{
    shownPieces.clear();
    shownLines.clear();
    if (doors.empty() || (amount.many <= 0 && amount.lines <= 0))
    {
        loose.clear();
        threads.clear();
        return;
    }
    const bool first = clock == 0;
    if (!turnTo(doors, seconds)) return;
    const Door& d = doors[windward];
    // (it blew before one came in: no empty room to begin with)
    if (first)
    {
        for (float t = 0; t < (OutMost + d.through) / Breeze; t += 0.05f) step(0.05f, d, amount);
        since = 0;
        next = FirstCalm;
    }
    step(seconds, d, amount);
    show(d);
}

void Drift::show(const Door& d)
{
    const auto place = [&](float in, float side, float up, float* to) {
        to[0] = d.at[0] + d.into[0] * in + d.along[0] * side;
        to[1] = d.at[1] + up;
        to[2] = d.at[2] + d.into[1] * in + d.along[1] * side;
    };
    const float end = gone(d);
    for (const Loose& l : loose)
    {
        Piece p;
        p.Kind = l.kind;
        p.Outside = l.in < 0 || (d.end == Door::Seen && l.in > d.through);
        place(l.in, l.side, l.up, p.At);
        std::copy(l.colour, l.colour + 3, p.Colour);
        p.Strength = l.strength * std::min(l.age / 0.6f, 1.0f) * (1 - Smooth((l.lain - l.lies) / Goes)) * (1 - Smooth((l.in - end + Fades) / Fades));
        p.Turn = l.turn;
        shownPieces.push_back(p);
    }
    // (snow shows the wind: stronger lines, the more there is)
    const float clear = 1 + 0.3f * d.outside->Blown[View::Snow][3];
    for (const Thread& t : threads)
    {
        Line p;
        const float tail = t.in - t.length;
        const auto at = [&](float in, float up, float* to) { place(in, beside(d, in, t.path.aim + t.path.slant * in), up, to); };
        at(t.in, t.path.height, p.Head);
        at(tail, t.path.height + t.tilt, p.Tail);
        p.Across[0] = d.along[0] * SwayWide * LineSways;
        p.Across[2] = d.along[1] * SwayWide * LineSways;
        p.Phase = std::fmod(Round * (t.in / SwayLong - clock * SwayTurns), Round);
        p.Waves = -Round * t.length / SwayLong;
        p.Strength = clear * Smooth(t.age / LineComes) * (1 - Smooth((tail - end + 2 * Tile) / (2 * Tile)));
        p.Thick = t.thick;
        p.Door = std::clamp(t.in / t.length, 0.0f, 1.0f);
        p.End = std::clamp((t.in - d.through) / t.length, 0.0f, 1.0f);
        p.View = d.end == Door::Seen;
        shownLines.push_back(p);
    }
}
