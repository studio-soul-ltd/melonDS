/*
    Duotone: the wind through a room that is open to the outside (GPL-3.0, same as melonDS). It comes in by one door
    and leaves at the room's other end, all the time, and every few seconds a gust rolls through in it. It has with it what
    lies loose at the place it comes from this season (WorldLook::View::Blown: leaves, petals, sand, snow; else plain
    dust): most of that flies through the whole room and out again, some comes down outside before the door, lies there
    and is gone. The wind itself is seen as pale lines, thick and thin. All of it goes by the same wind: as fast
    (`flows`), and swaying together (`sways`).
    Duotone's docs/WORLD_EFFECTS.md "Light in rooms".

    Pure: the doors and the seconds in, the places of pieces and lines out, in the room's world units. The world pass
    draws them (WorldLook::Piece, WindLine), lit by who asks.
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
    using Line = melonDS::WorldLook::WindLine;
    using View = melonDS::WorldLook::View;
    // A way out: the middle of its foot, the way in and along it (east, south), how wide it is between its posts and how
    // high, how far to either side of its middle the room goes (along it), how far it is to the room's other end and what
    // is there, and the place outside it (null: not known yet, no wind comes from there).
    struct Door
    {
        enum End { Wall, Open, Seen };          // (Open: another way out, but nothing is seen behind it)
        std::array<float, 3> at {};
        std::array<float, 2> into {}, along {};
        float wide = 0, high = 0;
        std::array<float, 2> room {-1e5f, 1e5f};
        float through = 0;
        End end = Wall;
        const View* outside = nullptr;
    };
    // How much of it there is: the pieces and the lines, times (0: none), and how strong the gusts are, times.
    struct Amount { float many = 0, lines = 0, gusts = 1; };

    // Another room: the air is empty until the wind is known, then full at once.
    void enter(unsigned seed);
    void run(float seconds, const std::vector<Door>& doors, const Amount& amount);      // `seconds` further
    // What is there now (their own colours).
    const std::vector<Piece>& pieces() const { return shownPieces; }
    const std::vector<Line>& lines() const { return shownLines; }

private:
    // The way something takes through the room: so far to the side at the door, so much more a unit in, so high.
    struct Path { float aim, slant, height; };
    struct Loose
    {
        int kind;
        bool lands;                             // it comes down outside, at `landing`
        float landing, lies;                    // ... and lies there so long
        Path path;
        float in, side, up;                     // where: into the room (< 0: still outside), along the door, over the floor
        float fast[3];                          // ... and how fast
        float colour[3], strength;
        float age, lain, turn, seed;            // (a flake's `turn`: WorldLook::Piece::Turn)
    };
    struct Thread { Path path; float in, length, thick, age, tilt; };     // (`in`: its head)

    float dice(float from, float to);
    bool turnTo(const std::vector<Door>& doors, float seconds);         // the door the wind comes in by; false: none yet
    void step(float seconds, const Door& d, const Amount& amount);
    void gust(float seconds, const Door& d);
    void bring(const Door& d);
    void spin(const Door& d);
    float blows(float in) const;                                        // the gust at that place, 0..1
    float flows(float in, float gusts) const;                           // how fast the wind is there, units a second
    float sways(float in) const;                                        // ... and how far to the side of its path
    static Path pathOf(const Door& d, float aim, float turns, float height);
    static float beside(const Door& d, float in, float side);           // kept between posts and walls
    static float gone(const Door& d);                                   // so far in, nothing is left of what flies
    bool fly(Loose& l, const Door& d, float seconds, float gusts) const;    // false: it is gone
    void show(const Door& d);

    std::vector<Loose> loose;
    std::vector<Thread> threads;
    std::vector<Piece> shownPieces;
    std::vector<Line> shownLines;
    unsigned state = 1;
    float clock = 0, since = 0, next = 0, owed = 0, owedLines = 0;
    float waited = 0;
    int windward = -1;
};

#endif
