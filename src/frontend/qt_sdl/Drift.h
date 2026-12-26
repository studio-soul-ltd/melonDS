/*
    Duotone: what the wind carries in through a room's open ways out (GPL-3.0, same as melonDS): leaves, petals and
    sand from the place outside (what lies loose there: WorldLook::View::Blown), plain dust elsewhere. Few at a time;
    each comes in at the door, sinks, lies a moment and is gone some tiles further in. Every few seconds a gust blows
    in at one of the doors: more of them, faster, swirling up, and a pale streak or two of the wind itself.
    Duotone's docs/WORLD_EFFECTS.md "Light in rooms".

    Pure: the doors and the seconds in, the pieces' places out, in the room's world units. The world pass draws them
    (WorldLook::Piece), lit by who asks.
*/
#ifndef DRIFT_H
#define DRIFT_H

#include <array>
#include <vector>

#include "GPU3D.h"

class Drift
{
public:
    using Piece = melonDS::WorldLook::Piece;
    // A way out: the middle of its foot, the way in and along it (east, south), how wide and high it is, and what
    // lies loose outside it (null: not known yet, nothing comes in).
    struct Door
    {
        std::array<float, 3> at {};
        std::array<float, 2> into {}, along {};
        float wide = 0, high = 0;
        const float (*blown)[4] = nullptr;      // leaves, petals, sand: red, green, blue, share
    };

    // Another room: the air is empty, and the first gust not far off.
    void enter(unsigned seed);
    // `seconds` further. many: how much comes in, times; gusts: how strong they are, times.
    void run(float seconds, const std::vector<Door>& doors, float many, float gusts);
    // What is in the air and on the floor now (their own colours).
    const std::vector<Piece>& pieces() const { return out; }
    float wind() const { return blowing; }      // the gust, 0..1

private:
    static constexpr int MostLoose = melonDS::WorldLook::MaxPieces - 2, MostStreaks = 2;
    struct Loose
    {
        int door, kind;
        float in, side, up;                     // where: into the room, along the door, over the floor
        float fast[3];                          // ... and how fast
        float colour[3], strength;
        float age = 0, lain = 0, turn, seed;
    };
    struct Streak { int door; float in, side, up, age, seed; };

    float dice(float from, float to);
    void gust(float seconds, size_t doors);
    void bring(int door, const Door& d);
    bool fly(Loose& l, float seconds, float gusts) const;       // false: it is gone
    void show(const std::vector<Door>& doors);

    std::vector<Loose> loose;
    std::vector<Streak> streaks;
    std::vector<Piece> out;
    unsigned state = 1;
    float blowing = 0, since = 0, next = 0, owed = 0;
    int windward = 0;                           // the door this gust comes in by
};

#endif
