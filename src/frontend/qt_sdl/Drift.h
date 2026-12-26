/*
    Duotone: what the wind carries in through a room's open ways out (GPL-3.0, same as melonDS): leaves, petals and
    sand from the place outside (what lies loose there: WorldLook::View::Blown), plain dust elsewhere. Few at a time:
    each comes up far out in the place one looks at, flies to the door and in through it, anywhere between its posts, spreads
    over the room, sinks, lies a moment and is gone some tiles further in. Every few seconds a gust rolls in from out there
    by one of the doors: more of them, faster, swirling up, and a pale streak or two of the wind itself.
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
    // A way out: the middle of its foot, the way in and along it (east, south), how wide it is between its posts and how
    // high, how far to either side of its middle the room goes (along it), and what lies loose outside it (null: not
    // known yet, nothing comes in).
    struct Door
    {
        std::array<float, 3> at {};
        std::array<float, 2> into {}, along {};
        float wide = 0, high = 0;
        std::array<float, 2> room {-1e5f, 1e5f};
        const float (*blown)[4] = nullptr;      // leaves, petals, sand: red, green, blue, share
    };

    // Another room: the air is empty, and the first gust not far off.
    void enter(unsigned seed);
    // `seconds` further. many: how much comes in, times; gusts: how strong they are, times.
    void run(float seconds, const std::vector<Door>& doors, float many, float gusts);
    // What is in the air and on the floor now (their own colours).
    const std::vector<Piece>& pieces() const { return out; }

private:
    static constexpr int MostLoose = melonDS::WorldLook::MaxPieces - 2, MostStreaks = 2;
    struct Loose
    {
        int door, kind;
        float in, side, up;                     // where: into the room (< 0: still outside), along the door, over the floor
        float aim, slant, height;               // it goes through the door at `aim`, `slant` to the side a unit in, so high
        float fast[3];                          // ... and how fast
        float colour[3], strength;
        float age = 0, lain = 0, turn, seed;
    };
    struct Streak { int door; float in, side, up, age, seed, from; };    // (`age` < 0: the gust isn't there yet)

    float dice(float from, float to);
    void gust(float seconds, size_t doors);
    void bring(int door, const Door& d);
    float blows(float in) const;                                // the gust so far into the room (< 0: out), 0..1
    bool fly(Loose& l, const Door& d, float seconds, float gusts) const;    // false: it is gone
    void show(const std::vector<Door>& doors);

    std::vector<Loose> loose;
    std::vector<Streak> streaks;
    std::vector<Piece> out;
    unsigned state = 1;
    float since = 0, next = 0, owed = 0;
    int windward = 0;                           // the door this gust comes in by
};

#endif
