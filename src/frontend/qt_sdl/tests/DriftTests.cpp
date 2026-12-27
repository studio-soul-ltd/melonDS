/*
    Duotone: the wind through a room that is open to the outside (Drift.h; Duotone docs/WORLD_EFFECTS.md "Light in rooms"):
      - from the first moment something is in the air, and it never runs empty;
      - it comes in by one door, all across it, and flies right through; what lands lies outside, before the doorstep;
      - it carries what lies at the place it comes from: sand from a desert, snow in winter, dust where there is nothing;
      - nothing goes through a post or a wall, jumps, or is more than the shader takes;
      - more is more: `many` and `lines`; at 0 there is none; no place outside, no wind.

        cmake --build <build> --target duotone-drift-tests && <build>/duotone-drift-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <set>
#include <string>
#include <vector>

#include "Drift.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what.c_str());
}

using View = Drift::View;
using Piece = Drift::Piece;
constexpr float Frame = 1 / 60.0f;

View Place(int kind, float share)
{
    View v;
    v.Blown[kind][0] = v.Blown[kind][1] = v.Blown[kind][2] = 0.8f;
    v.Blown[kind][3] = share;
    return v;
}

// A gate from north to south: its doors 96 wide at z = 0 and z = 176, its walls at x = -60 and 60.
Drift::Door North(const View* outside, Drift::Door::End end = Drift::Door::Open)
{
    return {{0, 0, 0}, {0, 1}, {1, 0}, 96, 48, {-60, 60}, 176, end, outside};
}

struct Seen { size_t least = 1000, most = 0, all = 0; float in = 1000, out = -1000, left = 0, right = 0; int kinds[5] {}; };

Seen Watch(Drift& drift, const std::vector<Drift::Door>& doors, const Drift::Amount& amount, int frames)
{
    Seen s;
    for (int f = 0; f < frames; f++)
    {
        drift.run(Frame, doors, amount);
        const size_t n = drift.pieces().size();
        s.least = std::min(s.least, n);
        s.most = std::max(s.most, n);
        s.all += n;
        for (const Piece& p : drift.pieces())
        {
            s.kinds[p.Kind]++;
            s.in = std::min(s.in, p.At[2]);
            s.out = std::max(s.out, p.At[2]);
            if (std::abs(p.At[2]) > 2) continue;
            s.left = std::min(s.left, p.At[0]);
            s.right = std::max(s.right, p.At[0]);
        }
    }
    return s;
}

void through()
{
    const View leaves = Place(View::Leaves, 1);
    Drift drift;
    drift.enter(1);
    drift.run(Frame, {North(&leaves)}, {1, 1, 1});
    check(!drift.pieces().empty() && !drift.lines().empty(), "who comes in finds it blowing");
    const Seen s = Watch(drift, {North(&leaves)}, {1, 1, 1}, 60 * 60);
    check(s.least > 0, "the air never runs empty");
    check(s.in < -80 && s.out > 170, "from far outside right through to the other end (" + std::to_string(s.in) + " .. " + std::to_string(s.out) + ")");
    check(s.left < -30 && s.right > 30, "all across the door (" + std::to_string(s.left) + " .. " + std::to_string(s.right) + ")");
    check(s.kinds[Piece::Leaf] > 0 && s.kinds[Piece::Sand] == 0 && s.kinds[Piece::Snow] == 0, "leaves from a place with leaves");
    check(Watch(drift, {North(&leaves, Drift::Door::Seen)}, {1, 1, 1}, 60 * 30).out > 230, "and out into the place behind the other end, where one sees it");
}

void kinds()
{
    for (const auto& [from, piece] : {std::pair {int(View::Sand), int(Piece::Sand)}, {int(View::Snow), int(Piece::Snow)}, {int(View::Petals), int(Piece::Petal)}})
    {
        const View place = Place(from, 1);
        Drift drift;
        drift.enter(2);
        const Seen s = Watch(drift, {North(&place)}, {1, 1, 1}, 60 * 20);
        check(s.kinds[piece] > int(s.all) / 2, "it has with it what lies there (" + std::to_string(piece) + ")");
        if (piece == Piece::Snow) check(s.kinds[piece] == int(s.all), "in the snow nothing but snow");
    }
    const View bare;
    Drift drift;
    drift.enter(3);
    const Seen s = Watch(drift, {North(&bare)}, {1, 1, 1}, 60 * 20);
    check(s.all > 0 && s.kinds[Piece::Dust] == int(s.all), "from a bare place dust");
}

// The shader draws a handful of snow by its number (Turn): it keeps that for as long as it flies.
void handfuls()
{
    const View snow = Place(View::Snow, 1);
    Drift drift;
    drift.enter(4);
    std::vector<float> before, gone;
    for (int f = 0; f < 60 * 20; f++)
    {
        drift.run(Frame, {North(&snow)}, {1, 1, 1});
        std::vector<float> now;
        for (const Piece& p : drift.pieces()) now.push_back(p.Turn);
        for (float t : now)
            if (std::find(gone.begin(), gone.end(), t) != gone.end()) return check(false, "a handful of snow changes its number");
        for (float t : before)
            if (std::find(now.begin(), now.end(), t) == now.end()) gone.push_back(t);
        const bool sized = std::all_of(now.begin(), now.end(), [](float t) { return t >= 1 && t < 4; });
        if (!sized) return check(false, "a flake's size is 1 to 3");
        before = now;
    }
    const size_t own = std::set<float>(before.begin(), before.end()).size();
    check(!gone.empty() && own == before.size(), "each handful of snow has its own number and keeps it");
}

void bounds()
{
    const View leaves = Place(View::Leaves, 1);
    Drift drift;
    for (unsigned seed = 1; seed <= 5; seed++)
    {
        drift.enter(seed);
        bool walls = true, floor = true, landed = true;
        for (int f = 0; f < 60 * 40; f++)
        {
            drift.run(Frame, {North(&leaves)}, {4, 4, 1});
            check(drift.pieces().size() <= size_t(melonDS::WorldLook::MaxPieces) && drift.lines().size() <= size_t(melonDS::WorldLook::MaxLines), "never more than the shader takes");
            for (const Piece& p : drift.pieces())
            {
                const float x = std::abs(p.At[0]), z = p.At[2];
                walls &= z < -12 || z > 188 || x <= (z < 0 || z > 176 ? 48 : 60);
                floor &= p.At[1] > 0 && p.At[1] < 60 && p.Strength >= 0 && p.Strength <= 1;
                if (p.At[1] < 0.45f && z > -8) landed = false;
            }
        }
        check(walls, "nothing goes through a post or a wall");
        check(floor, "nothing under the floor or over the door");
        check(landed, "what comes down lies before the doorstep");
    }
}

void amounts()
{
    const View leaves = Place(View::Leaves, 1);
    const auto all = [&](float many) { Drift d; d.enter(4); return Watch(d, {North(&leaves)}, {many, 0.3f, 1}, 60 * 60).all; };
    const size_t few = all(0.3f), more = all(0.6f);
    check(few > 0 && float(more) > 1.6f * float(few) && float(more) < 2.4f * float(few), "twice as much is twice as many (" + std::to_string(few) + ", " + std::to_string(more) + ")");
    Drift drift;
    drift.enter(5);
    drift.run(Frame, {North(&leaves)}, {0, 1, 1});
    check(drift.pieces().empty() && !drift.lines().empty(), "lines alone");
    drift.run(Frame, {North(&leaves)}, {0, 0, 1});
    check(drift.pieces().empty() && drift.lines().empty(), "off: nothing at once");
    drift.enter(6);
    Watch(drift, {North(nullptr)}, {1, 1, 1}, 300);
    check(drift.pieces().empty() && drift.lines().empty(), "no place outside, no wind");
    drift.run(Frame, {}, {1, 1, 1});
    check(drift.pieces().empty(), "no door, no wind");
}

void turns()
{
    // two doors: it comes in by the one whose place is known
    const View leaves = Place(View::Leaves, 1);
    Drift::Door south {{0, 0, 176}, {0, -1}, {1, 0}, 96, 48, {-60, 60}, 176, Drift::Door::Open, &leaves};
    for (unsigned seed = 1; seed <= 8; seed++)
    {
        Drift drift;
        drift.enter(seed);
        Watch(drift, {North(nullptr), south}, {1, 1, 1}, 180);
        const bool from = std::any_of(drift.pieces().begin(), drift.pieces().end(), [](const Piece& p) { return p.At[2] > 190; });
        check(from, "it comes in by the door whose place is known");
    }
}

void steady()
{
    // however it gusts, a line moves on by a frame's worth, never back
    const View leaves = Place(View::Leaves, 1);
    Drift drift;
    drift.enter(7);
    drift.run(Frame, {North(&leaves)}, {0, 1, 1});
    float most = 0, least = 1000;
    for (int f = 0; f < 60 * 30; f++)
    {
        const auto was = drift.lines();
        drift.run(Frame, {North(&leaves)}, {0, 1, 1});
        const auto& is = drift.lines();
        for (const Drift::Line& line : is)
        {
            // (the same one a frame ago: by its thickness, its own as long as it lives)
            const auto same = std::find_if(was.begin(), was.end(), [&](const Drift::Line& l) { return l.Thick == line.Thick; });
            if (same == was.end()) continue;
            most = std::max(most, line.Head[2] - same->Head[2]);
            least = std::min(least, line.Head[2] - same->Head[2]);
        }
    }
    check(least > 0 && most < 5, "the wind only goes on, and never jumps (" + std::to_string(least) + " .. " + std::to_string(most) + ")");
}
}

int main()
{
    through();
    kinds();
    handfuls();
    bounds();
    amounts();
    turns();
    steady();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
