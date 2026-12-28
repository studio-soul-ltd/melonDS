/*
    Duotone: the 24 legendaries' auras in battle (GPL-3.0, same as melonDS). LegendAuras.h.

    Sizes are in the Pokemon's own pixels, `way` is where on a ring round it (AuraSpace::Round).
*/
#include "LegendAuras.h"

#include "AuraSpace.h"

using namespace GlowPaint;
using namespace melonDS;
using LegendAuras::Brush;

namespace
{
constexpr double Half = Turn / 2;

// How far an aura has come on (1: it is there), quick at first ...
double Come(const Brush& e, double time) { const double rest = e.woke < 0 ? 0 : 1 - Clamp(e.woke / time); return 1 - rest * rest * rest; }
// ... and how far past its place it flies: on the way there (0 at both ends), and a little at every later act.
double Past(const Brush& e, double time) { return e.woke < 0 ? (e.power - 1) * .8 : e.woke > time ? 0 : std::sin(e.woke / time * Half); }
// How much a piece shows `u` (0-1) along its life or its length: it fades in and out at the ends.
double Ends(double u, double in = 6, double out = 6) { return Clamp(std::min(u * in, (1 - u) * out)); }

void Edge(const Brush& e, Rgb c, double a)
{
    const auto all = [](int, int) { return 1.0; };
    Outline(e.front, e.m, c, a * e.on, 1, all);
    for (int r = 2; r < 2 * e.power; r++) Outline(e.back, e.m, c, a * e.on * Clamp(e.power - 1) / r, r, all);
}

// Small things that come, move and go, `n` at a time and more with its power.
struct Mote { double u, a; int id, i; };        // how far along it is, how much it shows, its numbers
template <class F> void Motes(const Brush& e, double n, double life, F each)
{
    const double many = n * e.power;
    for (int i = 0; i < many; i++)
    {
        const double q = e.t / (life * (.7 + .6 * Hash(i, 5))) + Hash(i, 3), u = Part(q);
        each(Mote {u, Ends(u, 8, 5) * e.on * std::min(1.0, many - i), i * 53 + int(std::floor(q)) * 7, i});
    }
}

// A wall round it, from `bottom` up. of(way, row) draws one of its pixels: a colour and how much of it. It
// starts behind the Pokemon, where its two ends don't show. Each column of the picture is made once behind and
// once before: a ring's steps are fine enough for its nearest part, so elsewhere several land on one.
struct Paint { Rgb c; double a; };
template <class F> void Wall(AuraSpace& s, double radius, double bottom, double high, F of)
{
    int last = -1;
    bool lastBehind = false;
    s.along(-Half, Turn, radius, [&](double way, double) {
        AuraSpace::Piece column = s.at(AuraSpace::Round(way, radius, bottom));
        const bool behind = column.away > 0;
        if (column.x() == last && behind == lastBehind) return;
        last = column.x();
        lastBehind = behind;
        for (int row = 0; row < high * column.size; row++)
            if (const Paint p = of(way, row / column.size); p.a > 0) column.put(0, -row, p.c, p.a);
    });
}
// Lower before the Pokemon than behind it: it stays in sight.
double Lower(double way) { return .78 - .22 * std::cos(way); }

void Fire(AuraSpace& s, const Brush& e, Ramp ramp, double high)
{
    const double radius = s.girth() + 3 + Past(e, 1) * 10, top = high * e.power;
    Wall(s, radius, -2, top, [&](double way, double row) {
        const double x = way * radius, q = Noise(x * .13, (row - e.t * 34) * .08), fine = Noise(x * .3, (row - e.t * 51) * .2);
        const double heat = (1 - row / (top * Lower(way))) * 1.18 - (q * .62 + fine * .38) * .95;
        return Paint {Of(ramp, heat * 1.5), heat > 0 ? .9 * e.on : 0};
    });
}
void Smoke(AuraSpace& s, const Brush& e, Ramp ramp, double high, double a)
{
    const double radius = s.girth() + 4 + Past(e, 1.2) * 12, top = high * e.power;
    Wall(s, radius, -3, top, [&](double way, double row) {
        const double x = way * radius + e.t * 5, up = row - e.t * 15;
        const double thick = 1 - row / (top * Lower(way)) - .62 * Noise(x * .09 + std::sin(up * .05) * .4, up * .085) - .2 * Noise(x * .23, up * .2);
        return Paint {Of(ramp, thick * 2.2), thick > 0 ? a * e.on : 0};
    });
}

// A thin ring lying round it.
void Hoop(AuraSpace& s, double radius, double up, Rgb c, double a, int thick = 1)
{
    if (a <= 0 || radius <= 0) return;
    s.along(-Half, Turn, radius, [&](double way, double) {
        AuraSpace::Piece piece = s.at(AuraSpace::Round(way, radius, up));
        for (int q = 0; q < thick; q++) piece.put(0, q, c, a);
    });
}

// A lump of stone or earth that turns, lit from above. shades: from dark to bright.
void Lump(AuraSpace::Piece piece, double radius, double turn, const Rgb (&shades)[4], double a)
{
    const double r = radius * piece.size;
    const int out = int(r * 1.4) + 1;
    for (int j = -out; j <= out; j++)
        for (int i = -out; i <= out; i++)
        {
            const double way = std::atan2(j, i) + turn;
            if (std::hypot(i, j) > r * (1 + .22 * std::sin(way * 3) + .12 * std::sin(way * 5))) continue;
            const double lit = -(i + j * 1.4) / (r + .5) + std::sin(way * 2) * .3;
            piece.put(i, j, shades[lit > .75 ? 3 : lit > -.2 ? 2 : lit > -1.1 ? 1 : 0], a);
        }
}
void Bubble(AuraSpace::Piece piece, double radius, Rgb rim, Rgb shine, double a)
{
    const double r = radius * piece.size;
    for (int j = int(-r - 1); j <= r + 1; j++)
        for (int i = int(-r - 1); i <= r + 1; i++)
        {
            const double d = std::hypot(i, j);
            if (d > r) continue;
            if (d > r - 1) piece.put(i, j, rim, a);
            else if (std::hypot(i + r * .35, j + r * .35) < r * .3) piece.put(i, j, shine, a);
            else piece.put(i, j, rim, a * .2);
        }
}

// A copy of the Pokemon standing at a place of its own.
template <class List> void Copy(AuraSpace& s, const SpriteShape& m, const List& pixels, const AuraPlace& place, Rgb c, double a)
{
    AuraSpace::Piece copy = s.at(place);
    for (int i : pixels) copy.put(std::round((i % Side - m.midX()) * copy.size), std::round((i / Side - m.box.y1) * copy.size), c, a);
}

// --- things on a ring -----------------------------------------------------------------------------

// Seven balls of light on one slanting ring, each with a short tail; they light up one after another. As they
// come on they shoot out of it, past the ring, and settle.
void SevenLights(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.1), radius = (s.girth() + 13) * Come(e, .7) + past * 22, turn = e.t * 1.7 - (1 - Come(e, 1.2)) * 4;
    const int awake = int(std::floor(e.t * 2.6)) % 10;
    const auto at = [&](double way) { return AuraSpace::Round(way, radius, s.tall() * (.5 + std::sin(way - .7) * .16)); };
    for (int k = 0; k < 7; k++)
    {
        const double way = turn + k * Turn / 7;
        const Palette own {p.deep, k <= awake ? p.mid : p.deep, p.light};
        for (int j = 24; j > 0; j--) s.dot(at(way - j * (.022 + past * .02)), own.mid, (1 - j / 24.0) * .7 * e.on);
        s.ball(at(way), 3.6 + past * 1.2, own, e.on);
    }
    Edge(e, p.mid, .5);
}

// Three crescents that go round it slowly, moonlight trailing from them.
void Moons(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.2), radius = (s.girth() + 11) * Come(e, .9) + past * 16;
    const auto at = [&](double way) { return AuraSpace::Round(way, radius, s.tall() * (.55 + std::sin(way + .9) * .2)); };
    for (int k = 0; k < 3; k++)
    {
        const double way = e.t * .9 + k * Turn / 3 - (1 - Come(e, 1.3)) * 5;
        for (int j = 40; j > 4; j--)
            if (Hash(j + int(e.t * 9), k) < .75 - j / 80.0 + past * .3)
            {
                AuraPlace dust = at(way - j * .028);
                dust.up += (Hash(j, k + 7) - .5) * (2 + j * .16);
                s.dot(dust, j % 3 ? p.mid : p.light, (1 - j / 44.0) * .9 * e.on);
            }
        AuraSpace::Piece moon = s.at(at(way));
        const double r = (4.6 + past * 1.4) * moon.size;
        for (int y = int(-r - 1); y <= r + 1; y++)
            for (int x = int(-r - 1); x <= r + 1; x++)
                if (std::hypot(x, y) <= r && std::hypot(x - r * .55, y + r * .2) > r * .82) moon.put(x, y, std::hypot(x, y) > r - 1 ? p.mid : p.light, e.on);
    }
    Edge(e, p.mid, .6);
}

// Notes that dance round it on two waving lines.
void Song(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.2), radius = (s.girth() + 9) * Come(e, .8) + past * 15;
    const auto at = [&](double way, double line) { return AuraSpace::Round(way, radius, s.tall() * .5 + std::sin(way * 3 - e.t * 4) * (4 + past * 5) + line * 5); };
    const double shown = Turn * (.62 + .3 * past), head = e.t * 1.2;
    s.along(head, -shown, radius, [&](double way, double u) {
        for (int line = 0; line < 2; line++) s.dot(at(way, line), line ? p.mid : p.deep, .7 * Ends(u, 12, 2) * e.on);
    });
    const int notes = 4 + int(std::lround(past * 3));
    for (int k = 0; k < notes; k++)
    {
        AuraPlace note = at(head - (k + .3) * shown / notes, .5);
        note.up += 3 + std::fabs(std::sin(e.t * 5 + k * 2)) * 4;
        s.stamp(note, k % 2 ? Notes : Note, k % 3 == 2 ? p.light : p.deep, White, e.on);
    }
    Edge(e, p.mid, .6);
}

// --- bands ----------------------------------------------------------------------------------------

// Bands of wind that climb round it, wider at the top. As they come on they whip up from the ground, wide and fast.
void Tornado(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double come = Come(e, 1), past = Past(e, 1.1), tall = (s.tall() + 10) * (.15 + .85 * come), radius = s.girth() + past * 13;
    for (int band = 0; band < 4; band++)
    {
        const double climb = Part(e.t * .28 + band / 4.0), fade = Ends(climb, 5, 5) * e.on;
        s.along(e.t * 5.2 + band * 2.2 - (1 - come) * 9, -Turn * .8, radius + 13, [&](double way, double u) {
            const double high = (climb - u * .10) * tall;
            if (high < 0) return;
            AuraSpace::Piece wind = s.at(AuraSpace::Round(way, radius * .8 + 5 + high / tall * 13, high));
            const long thick = std::lround(std::sin(u * Half) * (wind.away < 0 ? 5 : 3.4) * (1 + past * .8));
            for (int q = 0; q < thick; q++) wind.put(0, q, q == 0 ? p.light : q < 3 ? p.mid : p.deep, (wind.away > 0 ? .7 : .88) * fade);
        });
    }
}

// Two long ribbons that wind round it from its feet up and wave as they go. As they come on they unroll.
void Ribbons(AuraSpace& s, const Brush& e, const Palette& p)
{
    const Rgb shades[4] = {p.light, p.mid, Hex(0x8f7cf0), p.deep};
    const double come = Come(e, 1.2), past = Past(e, 1.2), radius = s.girth() + 6 + past * 9;
    for (int ribbon = 0; ribbon < 2; ribbon++)
        s.along(e.t * 1.1 + ribbon * Half, Turn * 1.35, radius, [&](double way, double u) {
            if (u > come) return;
            AuraSpace::Piece cloth = s.at(AuraSpace::Round(way, radius + std::sin(u * 7 - e.t * 2.4) * 3, 6 + u * s.tall() * .95 + std::sin(u * 9 - e.t * 3 + ribbon) * 3));
            // it turns about its own length: broad, then nearly on its edge
            const double facing = std::cos(u * 6 - e.t * 1.6 + ribbon * 2);
            const int rows = int(std::lround((1.6 + 6.4 * std::fabs(facing)) * Clamp(std::min(u, come - u) * 6) * cloth.size * (1 + past * .4)));
            for (int q = 0; q < rows; q++) cloth.put(0, q - rows / 2.0, shades[std::min(3, q * 3 / rows + (facing < 0))], .88 * e.on);
        });
    Edge(e, p.mid, .6);
}

// A rainbow that flies round it, its end fraying.
void Rainbow(AuraSpace& s, const Brush& e)
{
    static constexpr Rgb colours[6] = {Hex(0xff5b4a), Hex(0xff9d3c), Hex(0xffe14a), Hex(0x6fe07a), Hex(0x5cb0ec), Hex(0xb07af0)};
    const double past = Past(e, 1.2), radius = s.girth() + 8 + past * 12;
    s.along(e.t * 2 - (1 - Come(e, 1.2)) * 6, -Turn * .86 * Come(e, .8), radius, [&](double way, double u) {
        AuraSpace::Piece band = s.at(AuraSpace::Round(way, radius, s.tall() * (.42 + .16 * std::sin(way + .6)) + std::sin(u * 9 - e.t * 4) * 2));
        const double thick = (1.15 + past * .7) * band.size * std::min(1.0, u * 14);
        for (int q = 0; q < thick * 6; q++)
        {
            const int colour = std::min(5, int(q / thick));
            if (u < .7 || Hash(int(u * 90), colour) > (u - .7) * 3.3) band.put(0, q - thick * 3, colours[colour], .9 * e.on);
        }
    });
}

// A sheer scarf that floats round it, once and a little more, rising: bright hems, soft folds.
void Veil(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.2), radius = s.girth() + 8 + past * 12, wide = 7 + s.tall() * .09 + past * 5;
    const double length = Turn * 1.12 * Come(e, .9);
    s.along(e.t * .7, length, radius, [&](double way, double u) {
        const double wave = std::sin(u * 11 - e.t * 2.2), narrow = std::min({1.0, u * 5, (1 - u) * 5});     // (its ends taper)
        AuraSpace::Piece cloth = s.at(AuraSpace::Round(way, radius + wave * 2, s.tall() * (.22 + u * .5) + wave * 3));
        const int half = int(wide * narrow / 2);
        const double fold = .5 + .5 * std::sin(u * 34 - e.t * 3);
        for (int j = -half; j <= half; j++) {
            if (std::abs(j) == half) cloth.put(0, j, fold > .6 ? p.light : p.mid, .9 * e.on);
            else cloth.put(0, j, fold > .75 ? p.mid : p.deep, (.3 + .25 * fold) * e.on);
        }
    });
}

// Two crossed hoops of steel, a glint running along each.
void Hoops(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.1), radius = (s.girth() + 9) * Come(e, .7) + past * 15;
    for (int hoop = 0; hoop < 2; hoop++)
        s.along(-Half, Turn, radius, [&](double way, double) {
            AuraSpace::Piece steel = s.at(AuraSpace::Round(way, radius, s.tall() * (.5 + (hoop ? -.24 : .24) * std::sin(way + e.t * .5))));
            const double behind = Part((e.t * 2.6 - way) / Turn * (hoop ? -1 : 1) + hoop * .5);        // the glint
            const Rgb c = behind < .06 * e.power ? White : behind < .16 * e.power ? p.light : behind < .38 ? p.mid : p.deep;
            steel.put(0, 0, c, e.on);
            steel.put(0, 1, behind < .16 * e.power ? p.mid : p.deep, .9 * e.on);
            if (past > .3) steel.put(0, 2, p.deep, .6 * e.on);
        });
    Edge(e, p.deep, .8);
}

// --- small things ---------------------------------------------------------------------------------

// Snow that falls round it in a slow whirl.
void Snow(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.2);
    Motes(e, 14, 3, [&](const Mote& f) {
        const double way = Hash(f.id, 1) * Turn + f.u * (1.6 + past * 2), radius = s.girth() * (.7 + .5 * Hash(f.id, 2)) + 6 + past * 10;
        const AuraPlace at = AuraSpace::Round(way, radius, (1 - f.u) * (s.tall() + 14));
        s.stamp(at, at.toward > 0 && f.id % 3 ? Flake : Spark, f.id % 2 ? p.light : p.mid, White, f.a);
    });
    Edge(e, p.light, .85);
}

// Leaves that climb round it in two streams.
void Leaves(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.2), tall = s.tall() + 14;
    const auto at = [&](double u, int stream) { return AuraSpace::Round(u * Turn * 1.2 + stream * Half + e.t * .5, (s.girth() + 8 + past * 14) * (1 - u * .2), u * tall); };
    const double many = 10 * e.power;
    for (int i = 0; i < many; i++)
    {
        const double u = Part(i / std::ceil(many) + e.t * .3), a = Ends(u) * e.on;
        for (int j = 1; j < 9; j++) s.dot(at(std::max(0.0, u - j * .008), i % 2), p.mid, a * .6 * (1 - j / 9.0));
        s.stamp(at(u, i % 2), int(e.t * 5 + i) % 2 ? Leaf : Leaf2, i % 3 ? p.mid : p.deep, p.light, a);
    }
}

// Stones that hang round it and drop back.
void Stones(AuraSpace& s, const Brush& e, const Palette& p)
{
    const Rgb shades[4] = {Mix(p.deep, Hex(0x1c120a), .5), p.deep, p.mid, p.light};
    const double past = Past(e, 1.1), radius = s.girth() + 9 + past * 14;
    const int stones = 7;
    for (int k = 0; k < stones; k++)
    {
        const double lift = std::sin(e.t * 1.3 + k * 2.4) * .5 + .5, up = 3 + (lift * 26 + Hash(k, 1) * 12) * (Come(e, .6) + past * .8);
        const AuraPlace at = AuraSpace::Round(k * Turn / stones + e.t * .35, radius, up);
        for (int i = -4; i <= 4; i++) s.dot({at.right + i, 0, at.toward}, shades[0], .4 * (1 - std::abs(i) / 5.0) * e.on);     // its shadow
        Lump(s.at(at), 3 + 1.8 * Hash(k, 2) + past * 1.3, e.t * (k % 2 ? .8 : -.8) + k, shades, e.on);
    }
}

// Loose earth: clods and crumbs come away from the ground round it, drift up, turn slowly and crumble; dust
// lies at the bottom.
void Earth(AuraSpace& s, const Brush& e)
{
    const Rgb soil[4] = {{58, 32, 20}, {98, 58, 34}, {140, 88, 50}, {196, 142, 88}};
    const double past = Past(e, 1.1), radius = s.girth() + past * 12;
    Motes(e, 26, 3, [&](const Mote& f) {
        const bool big = f.i % 3 == 0;
        const AuraPlace at = AuraSpace::Round(Hash(f.id, 1) * Turn + f.u * .5, radius * (.75 + .5 * Hash(f.id, 2)) + 3,
                                              (1 - std::pow(1 - f.u, 1.7)) * (big ? 26 : 40) * e.power * (.6 + .5 * Hash(f.id, 4)));
        Lump(s.at(at), (big ? 3.2 : 1.4) * (1 - f.u * .4), f.u * 3 + f.i, soil, f.a);
    });
    Wall(s, radius + 5, -1, 8 * e.power, [&](double way, double row) {
        const double v = Noise(way * radius * .16 + e.t * 1.5, row * .3 - e.t * .9) * (1 - row / (8 * e.power));
        return Paint {soil[2], v > .3 ? (v - .2) * 1.3 * e.on : 0};
    });
}

// Bubbles that rise round it, over rings of water at its feet.
void Bubbles(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.2);
    for (int k = 0; k < 2; k++)
    {
        const double u = Part(e.t * .45 + k * .5);
        Hoop(s, s.girth() * .7 + u * 20 * e.power, 0, u < .5 ? p.mid : p.deep, (1 - u) * .8 * e.on);
    }
    Motes(e, 11, 2.8, [&](const Mote& f) {
        const AuraPlace at = AuraSpace::Round(Hash(f.id, 1) * Turn + std::sin(f.u * 7 + f.id) * .15, s.girth() + 3 + Hash(f.id, 2) * 9 + past * 12, f.u * (s.tall() + 8));
        Bubble(s.at(at), 1.6 + 2.6 * Hash(f.id, 4), p.mid, White, f.a);
    });
    Edge(e, p.mid, .65);
}

// Stars that fall round it to the ground, and what flies up where they land.
void FallingStars(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.3), high = s.tall() + 26, many = 4 + past * 7;
    for (int k = 0; k < many; k++)
    {
        const double q = e.t / 1.9 + (k < 4 ? k * .27 : Hash(k, 8)), u = Part(q) / .62, a = std::min(1.0, many - k) * e.on;
        const int id = int(std::floor(q)) * 11 + k;
        const double land = Hash(id, 3) * Turn, radius = s.girth() + 6 + Hash(id, 4) * 10 + past * 6;
        const auto at = [&](double v) { return AuraSpace::Round(land - (1 - v) * 1.1, radius, (1 - v) * high); };
        if (u < 1)
        {
            for (int j = 1; j < 26; j++) if (u - j * .009 > 0) s.dot(at(u - j * .009), j < 8 ? p.light : p.mid, (1 - j / 26.0) * a);
            s.stamp(at(u), Star, p.mid, p.light, a);
            continue;
        }
        const double since = (u - 1) / .61;
        for (int j = 0; j < 7; j++)
        {
            AuraPlace bit = at(1);
            bit.right += std::sin(j * .9) * since * 11;
            bit.toward += std::cos(j * .9) * since * 11;
            bit.up += std::sin(since * Half) * (5 + 6 * Hash(id, j));
            s.dot(bit, j % 2 ? p.mid : p.light, (1 - since) * a);
        }
    }
    Edge(e, p.mid, .45);
}

// Sparks of a fire, rising round it.
void Sparks(AuraSpace& s, const Brush& e, double n, double high, Rgb c, Rgb bright)
{
    const double past = Past(e, 1);
    Motes(e, n, 1.3, [&](const Mote& f) {
        const AuraPlace at = AuraSpace::Round(Hash(f.id, 1) * Turn + std::sin(f.u * 6 + f.id) * .12, s.girth() + 2 + Hash(f.id, 2) * 8 + past * 12, 2 + f.u * high * e.power);
        s.stamp(at, f.i % 3 ? Dot : Square, f.id % 2 ? c : bright, bright, f.a);
    });
}

// --- lightning ------------------------------------------------------------------------------------

// Sparks that jump from place to place round it.
void Arcs(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.2);
    for (int k = 0; k < int(std::lround(5 * e.power)); k++)
    {
        const int beat = int(std::floor(e.t * 9 + k * .37));
        if (Hash(beat, k + 40) < .3) continue;
        double way = Hash(beat, k * 9 + 1) * Turn, up = (.1 + .8 * Hash(beat, k * 5 + 2)) * s.tall(), climb = 0;
        const double radius = s.girth() + 4 + 8 * Hash(beat, k + 60) + past * 12, ahead = Hash(beat, k + 90) < .5 ? -1 : 1;
        const int length = 30 + int(past * 14);
        for (int j = 0; j < length; j++)
        {
            if (j % 4 == 0) climb = (Hash(beat * 31 + j, k) - .5) * 4.4;
            way += ahead * 1.1 / radius;
            up = Clamp(up + climb, 0, s.tall() + 8);
            AuraSpace::Piece bolt = s.at(AuraSpace::Round(way, radius, up));
            const double a = Ends(double(j) / length, 12, 5) * e.on;
            bolt.put(0, 0, p.light, a);
            bolt.put(0, 1, p.mid, .9 * a);
            bolt.put(0, -1, p.mid, .7 * a);
            bolt.put(0, 2, p.deep, .5 * a);
        }
    }
    Edge(e, p.mid, .55);
}

// Lightning that strikes the ground beside and behind it, and runs out over it from there.
void Strikes(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double every = e.power > 1.3 ? .28 : .9, q = e.t / every, since = Part(q) * every;      // (a burst: one after another)
    const int id = int(std::floor(q));
    const double aside = .6 + Hash(id, 1) * 2.2, past = Past(e, 1.3);       // (never right before it)
    const AuraPlace ground = AuraSpace::Round(Hash(id, 2) < .5 ? aside : -aside, s.girth() + 8 + past * 10, 0);
    if (since < .16)
    {
        AuraSpace::Piece bolt = s.at(ground);
        // One line down from the sky, white inside: long pieces leaning one way (`lean`), short sharp ones back.
        // From `x` at `row` up to `top`.
        const auto line = [&](double x, int row, int top, double lean, int seed, double a) {
            bool back = false;
            double slope = lean;
            for (int left = 7; row < top; row++, left--)
            {
                if (left <= 0)
                {
                    back = !back;
                    const double by = Hash(id * 7 + row, seed);
                    slope = back ? -lean * (1.6 + 1.4 * by) : lean * (.6 + .8 * by);
                    left = back ? 2 + int(3 * by) : 6 + int(8 * Hash(id * 7 + row, seed + 1));
                }
                x += slope;
                const int wide = 1 + int(std::fabs(slope) / 2);     // (no gaps where it is flat)
                for (int k = -wide - 1; k <= wide + 1; k++)
                    bolt.put(x + k, -row, std::abs(k) > wide ? p.deep : std::abs(k) == wide ? p.mid : White, (std::abs(k) > wide ? .5 : 1) * a);
            }
            return x;
        };
        const double lean = ground.right < 0 ? -.9 : .9;       // (it comes in from outside, not across the Pokemon)
        const int high = int((s.tall() + 30) * bolt.size), fork = high / 2;
        const double x = line(0, 0, fork, lean, 5, e.on);
        line(x, fork, high, lean, 7, e.on);
        line(x, fork, fork + high / 4, -lean, 9, .7 * e.on);
    }
    const double run = since / std::min(every, .7);
    if (run < 1)
        for (int k = 0; k < 6; k++)
        {
            const double way = k * Turn / 6 + Hash(id, k) * .8;
            for (int j = 0; j < 9; j++)
            {
                const double r = run * 24 + j * .9, bend = way + (Hash(id * 13 + j / 3, k) - .5) * .5;
                s.dot({ground.right + std::sin(bend) * r, 0, ground.toward + std::cos(bend) * r}, j % 3 ? p.mid : White, (1 - run) * e.on);
            }
        }
    Edge(e, since < .16 ? p.mid : p.deep, since < .16 ? 1 : .6);
}

// --- the ground and the space round it ------------------------------------------------------------

// A pool of night it stands in; rings of it rise and are gone.
void NightPool(AuraSpace& s, const Brush& e, const Palette& p)
{
    const double past = Past(e, 1.2), radius = (s.girth() + 12) * Come(e, .7) + past * 15;
    for (double z = -radius; z <= radius && radius > 0; z += 2)
    {
        AuraSpace::Piece row = s.at({0, 0, z});
        const double wide = radius * row.size + 4;
        for (int x = int(-wide); x <= wide; x++)
        {
            const double d = std::hypot(x / row.size, z) / radius + .22 * (Noise(x * .14 + e.t, z * .12) - .5);
            if (d < 1) row.put(x, 0, d > .88 ? p.mid : p.deep, .85 * e.on);
        }
    }
    for (int k = 0; k < 3; k++)
    {
        const double u = Part(e.t * .3 + k / 3.0);
        Hoop(s, radius * (.95 - u * .25), u * s.tall() * .75 * (1 + past * .5), k ? p.mid : p.light, Ends(u, 6, 1.6) * .85 * e.on, 1 + (past > .3));
    }
    Motes(e, 6, 3, [&](const Mote& f) {
        s.dot(AuraSpace::Round(Hash(f.id, 1) * Turn, radius * (.6 + .4 * Hash(f.id, 2)), f.u * 40), p.light, f.a);
    });
}

// Space itself gives way round it: rings that open outward, one above the other.
void Ripples(AuraSpace& s, const Brush& e, const Palette& p)
{
    for (int k = 0; k < 3; k++)
    {
        const double u = Part(e.t * .42 + k / 3.0), radius = s.girth() * .8 + u * 22 * e.power;
        s.along(-Half, Turn, radius, [&](double way, double) {
            AuraSpace::Piece ring = s.at(AuraSpace::Round(way, radius, s.tall() * (.2 + k * .3) + std::sin(way * 5 + e.t * 6) * 1.6 * e.power));
            ring.put(0, 0, u < .35 ? p.light : p.mid, (1 - u) * .95 * e.on);
            ring.put(0, 1, p.deep, (1 - u) * .7 * e.on);
        });
    }
    Edge(e, p.mid, .75);
}

// Palkia's: a wave down the Pokemon that moves its pixels aside.
void Bend(const Brush& e)
{
    const SpriteShape& m = e.m;
    const double strength = e.on * (e.power + e.acting);
    for (int y = m.box.y0; y <= m.box.y1; y++)
    {
        const double b = Part(e.t * .45) * (m.box.h() + 60) - 20 - (y - m.box.y0);
        const int aside = int(std::lround(std::exp(-(b * b) / 180) * std::sin(y * .8 + e.t * 20) * strength * 1.6));
        if (!aside) continue;
        for (int x = m.box.x0; x <= m.box.x1; x++)
        {
            const int from = std::clamp(x - aside, 0, Side - 1);
            const u8 c = m.colour[size_t(SpriteShape::At(from, y))];
            if (c && m.colour[size_t(SpriteShape::At(x, y))]) e.over.put(x, y, Rgb888(e.own[c & 15]));
        }
    }
}

// --- copies of it ---------------------------------------------------------------------------------

// Where it was a moment ago stands behind it, further and further back.
void Echoes(AuraSpace& s, const Brush& e, const Palette& p)
{
    e.trail.note(e.m, e.t);
    const double past = Past(e, 1.3);
    const int copies = 3;
    for (int k = copies; k >= 1; k--)
        if (const auto* was = e.trail.before(e.t, k * .17))
            Copy(s, e.m, was->echo, {std::sin(e.t * 1.3 - k * .5) * (7 + past * 13) * k, 0, -(9.0 + past * 9) * k}, k == 1 ? p.light : p.mid, (.85 - k * .16) * e.on);
}

// Too fast to see: it stands beside and behind itself for a moment, a streak of light running round it.
void AfterImages(AuraSpace& s, const Brush& e, const Palette& p)
{
    std::vector<int> outline;
    Each(e.m.box, [&](int, int, size_t i) { if (e.m.colour[i] && e.m.deep[i] < 2.5) outline.push_back(int(i)); });
    const double past = Past(e, 1.2);
    for (int k = 0; k < 2 + int(std::lround(past * 2)); k++)
    {
        const int beat = int(std::floor(e.t * 6 + k * .5));
        if (Hash(beat, k * 3 + 1) < .3) continue;
        const double aside = Half * (.55 + .35 * Hash(beat, k * 3 + 2));
        Copy(s, e.m, outline, AuraSpace::Round((beat + k) % 2 ? aside : -aside, 12 + past * 16, 0), k % 2 ? p.deep : p.mid, .8 * e.on);
    }
    const double radius = s.girth() + 8 + past * 12;
    for (int streak = 0; streak < 2; streak++)
        s.along(e.t * 8 + streak * 2.6, -1.9, radius, [&](double way, double u) {
            AuraSpace::Piece light = s.at(AuraSpace::Round(way, radius, s.tall() * (.25 + .4 * streak)));
            for (int q = 0; q < 1 + int((1 - u) * (1.5 + past * 2)); q++) light.put(0, q, u < .15 ? White : u < .5 ? p.mid : p.deep, (1 - u) * e.on);
        });
}
}  // namespace

void LegendAuras::Draw(const Brush& e, int affix, const Palette& p)
{
    AuraSpace s(e.m, Mix(p.deep, Hex(0x101018), .4));
    switch (affix)
    {
    case Dialga: Echoes(s, e, p); break;
    case Palkia: Ripples(s, e, p); break;
    case Giratina: Smoke(s, e, {Hex(0x24123a), Hex(0x3e1f60), Hex(0x5a2c86)}, 50, .88); break;
    case Reshiram: Fire(s, e, {p.deep, p.mid, p.light}, 35); break;
    case Zekrom: Arcs(s, e, p); break;
    case Kyurem: Snow(s, e, p); break;
    case Cresselia: Moons(s, e, p); break;
    case Cobalion: Hoops(s, e, p); break;
    case Terrakion: Stones(s, e, p); break;
    case Virizion: Leaves(s, e, p); break;
    case Tornadus: Tornado(s, e, p); break;
    case Thundurus: Strikes(s, e, p); break;
    case Landorus: Earth(s, e); break;
    case Jirachi: FallingStars(s, e, p); break;
    case HoOh: Rainbow(s, e); break;
    case Meloetta: Song(s, e, p); break;
    case Victini: Fire(s, e, {p.deep, p.mid}, 13); Sparks(s, e, 12, 44, p.mid, p.light); break;
    case Darkrai: NightPool(s, e, p); break;
    case Regigigas: SevenLights(s, e, p); break;
    case Latias: Veil(s, e, p); break;
    case Manaphy: Bubbles(s, e, p); break;
    case Entei:
        Smoke(s, e, {p.deep, Hex(0x4a2f30)}, 24, .7);
        Sparks(s, e, 9, 38, p.mid, p.light);
        Edge(e, Mix(p.mid, p.light, .5 + .5 * std::sin(e.t * 3)), .95);
        break;
    case Raikou: AfterImages(s, e, p); break;
    case Suicune: Ribbons(s, e, p); break;
    default: break;
    }
    s.paint(e.back, e.front, e.over);
    if (affix == Palkia) Bend(e);       // (over what passes before it)
}
