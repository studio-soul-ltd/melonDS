/*
    Duotone: what an affix draws on and round a Pokemon in battle (GPL-3.0, same as melonDS). AffixGlow.h.
*/
#include "AffixGlow.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>

#include "AffixLooks.h"

using namespace melonDS;

namespace
{
using Shape = SpriteShape;
using Box = Shape::Box;
constexpr int Side = Shape::Side;
constexpr double Turn = 6.283185307179586;

struct Rgb { int r, g, b; };
constexpr Rgb White {255, 255, 255};
constexpr Rgb Hex(u32 c) { return {int(c >> 16 & 255), int(c >> 8 & 255), int(c & 255)}; }
u16 Colour555(Rgb c) { return u16(c.r >> 3 | (c.g >> 3) << 5 | (c.b >> 3) << 10); }
Rgb Rgb888(u16 c) { return {(c & 31) << 3 | (c >> 2 & 7), (c >> 5 & 31) << 3 | (c >> 7 & 7), (c >> 10 & 31) << 3 | (c >> 12 & 7)}; }
double Clamp(double v, double a = 0, double b = 1) { return v < a ? a : v > b ? b : v; }
double Part(double v) { return v - std::floor(v); }
// In a few steps: a colour that changes all the time takes no more than that many of the picture's 31.
Rgb Mix(Rgb a, Rgb b, double k, int steps = 6)
{
    k = std::round(Clamp(k) * steps) / steps;
    const auto of = [&](int p, int q) { return int(std::lround(p + (q - p) * k)); };
    return {of(a.r, b.r), of(a.g, b.g), of(a.b, b.b)};
}

// The same numbers for the same place every time: an effect is a function of the time.
double Hash(s32 a, s32 b = 0)
{
    u32 h = u32(a) * 374761393u + u32(b) * 668265263u;
    h = (h ^ h >> 13) * 1274126177u;
    return double(h ^ h >> 16) / 4294967296.0;
}
float Noise(double x, double y)
{
    const double fx = std::floor(x), fy = std::floor(y), u = x - fx, v = y - fy, s = u * u * (3 - 2 * u), q = v * v * (3 - 2 * v);
    const s32 a = s32(fx), b = s32(fy);
    const double top = Hash(a, b) + (Hash(a + 1, b) - Hash(a, b)) * s, bottom = Hash(a, b + 1) + (Hash(a + 1, b + 1) - Hash(a, b + 1)) * s;
    return float(top + (bottom - top) * q);
}

// The colours of one picture, by number (0: clear).
struct Colours
{
    std::vector<Rgb> list;
    static constexpr size_t Most = 31;
    u8 of(Rgb c)
    {
        size_t nearest = 0;
        int least = 1 << 30;
        for (size_t i = 0; i < list.size(); i++)
        {
            const int dr = list[i].r - c.r, dg = list[i].g - c.g, db = list[i].b - c.b, gap = dr * dr + dg * dg + db * db;
            if (gap < least) { least = gap; nearest = i; }
        }
        if (least && list.size() < Most) { list.push_back(c); return u8(list.size()); }
        return u8(nearest + 1);
    }
};

// Pixels drawn over one another. A pixel has one colour: the one that shows most of it.
class Layer
{
public:
    explicit Layer(Colours& c) : colours(c) {}
    void put(double x, double y, Rgb c, double a = 1)
    {
        const int px = int(std::floor(x)), py = int(std::floor(y));
        if (px < 1 || py < 1 || px >= Side - 1 || py >= Side - 1 || a <= 0) return;
        const size_t i = size_t(Shape::At(px, py));
        const float over = float(std::min(a, 1.0)), rest = alpha[i] * (1 - over);
        if (over >= rest) number[i] = colours.of(c);
        alpha[i] = over + rest;
        used.add(px, py);
    }
    void over(const Layer& top)
    {
        if (top.used.empty()) return;
        for (int y = top.used.y0; y <= top.used.y1; y++)
            for (int x = top.used.x0; x <= top.used.x1; x++)
            {
                const size_t i = size_t(Shape::At(x, y));
                if (top.alpha[i] <= 0) continue;
                const float rest = alpha[i] * (1 - top.alpha[i]);
                if (top.alpha[i] >= rest) number[i] = top.number[i];
                alpha[i] = top.alpha[i] + rest;
                used.add(x, y);
            }
    }
    // (not in the object: the emulator's thread has half a megabyte of stack on a Mac)
    std::vector<u8> number = std::vector<u8>(Side * Side);
    std::vector<float> alpha = std::vector<float>(Side * Side);
    Box used;

private:
    Colours& colours;
};

void Finish(const Layer& layer, const Colours& colours, AffixGlow::Picture& to, const std::function<bool(int)>& allowed)
{
    to.colours.clear();
    for (const Rgb& c : colours.list) to.colours.push_back(Colour555(c));
    to.used = {};
    to.texels.fill(0);
    for (int y = layer.used.y0; y <= layer.used.y1; y++)
        for (int x = layer.used.x0; x <= layer.used.x1; x++)
        {
            const int i = Shape::At(x, y);
            const int steps = int(std::lround(layer.alpha[size_t(i)] * 7));
            if (!steps || !allowed(i)) continue;
            to.texels[size_t(i)] = u8(steps << 5 | layer.number[size_t(i)]);
            to.used.add(x, y);
        }
}

// --- the parts the auras are made of -------------------------------------------------------------

struct Palette { Rgb deep, mid, light; };
using Ramp = std::initializer_list<Rgb>;            // from the outside in
Rgb Of(Ramp r, double k) { return r.begin()[std::min(int(r.size()) - 1, std::max(0, int(k * double(r.size()))))]; }
Rgb Pick(Ramp r, int id) { return Of(r, Hash(id, 77)); }

// One Pokemon's effect being drawn. power: 1; more as it comes on (Burst) and while the affix acts (Flare):
// every aura grows with it in its own way.
constexpr double Burst = 1.7, Flare = .4;
struct Brush
{
    Layer& back;        // behind the Pokemon
    Layer& front;       // in front of it (kept off its pixels all the same)
    const Shape& m;
    double t, on, power;
    Layer* over = nullptr;      // on the Pokemon itself, for an aura with depth (null: they are all flat)
    double woke = -1;           // since it came on, while it does (< 0: it is there)
    double feet() const { return m.box.y1; }
};

template <class F> void Each(const Box& box, F f)
{
    for (int y = box.y0; y <= box.y1; y++) for (int x = box.x0; x <= box.x1; x++) f(x, y, size_t(Shape::At(x, y)));
}

const char* const Dot = "#", * const Square = "##/##", * const Star = "..#../..#../##o##/..#../..#..", * const Spark = ".#./#o#/.#.",
    * const Leaf = "..##/.#o#/#o#./##..", * const Leaf2 = "##../#o#./.#o#/..##", * const Note = "..##./..#.#/..#../###../###..",
    * const Notes = ".#####/.#...#/.#...#/##..##/##..##", * const Bubble = ".##./#o.#/#..#/.##.", * const Bubble2 = ".#./#.#/.#.",
    * const Moon = ".###/##../#.../##../.###", * const Rock = ".##./#o##/####/.##.", * const Rock2 = "##./#o#/.##",
    * const Flake = "#.#.#/.#o#./#ooo#/.#o#./#.#.#";

// A small drawing with its middle at (x, y): # in `c`, o in `high`, / the next row.
void Stamp(Layer& l, double x, double y, const char* drawing, Rgb c, Rgb high, double a = 1)
{
    int w = 0, h = 1;
    while (drawing[w] && drawing[w] != '/') w++;
    for (const char* p = drawing; *p; p++) h += *p == '/';
    const double left = std::round(x - w / 2.0), top = std::round(y - h / 2.0);
    int i = 0, j = 0;
    for (const char* p = drawing; *p; p++)
    {
        if (*p == '/') { i = 0; j++; continue; }
        if (*p != '.') l.put(left + i, top + j, *p == 'o' ? high : c, a);
        i++;
    }
}

// How far below (x, y) the Pokemon is, the edge of it swaying.
double Below(const Shape& m, int x, int y, double t, double sway)
{
    const int q = int(std::lround(std::sin(y * .13 + t * 5) * sway * .5 + (Noise(x * .09, y * .07 + t * 2) - .5) * sway));
    const auto at = [&](int z) { return double(std::min(60.f, m.up[size_t(Shape::At(std::clamp(z, 1, Side - 2), y))])); };
    return (at(x + q) * 2 + at(x + q - 5) + at(x + q + 5)) / 4;
}

void Flames(const Brush& e, Ramp ramp, double high, double side)
{
    const double H = high * e.power, scale = .13;
    Each(e.m.box.wider(int(H) + 2), [&](int x, int y, size_t i) {
        const double d = e.m.dist[i];
        if (d == 0 || d > H) return;
        const double v = std::max(1 - std::max(Below(e.m, x, y, e.t, 5), d * .9) / H, 1 - d / side);
        if (v <= 0) return;
        const double q = Noise(x * scale, (y + e.t * 34) * scale * .62) * .62 + Noise(x * scale * 2.3, (y + e.t * 51) * scale * 1.5) * .38;
        const double s = v * 1.18 - q * .95;
        if (s > 0) e.back.put(x, y, Of(ramp, s * 1.5), .92 * e.on);
    });
}

void Smoke(const Brush& e, Ramp ramp, double high, double a, double speed, double side)
{
    const double H = high * e.power;
    Each(e.m.box.wider(int(std::max(H, side)) + 2), [&](int x, int y, size_t i) {
        const double d = e.m.dist[i];
        if (d == 0 || d > std::max(H, side) * 1.2) return;
        const double v = std::max(1 - std::max(Below(e.m, x, y, e.t * .4, 9), d * .9) / H, 1 - d / side);
        if (v <= 0) return;
        const double s = v - .62 * Noise(x * .09 + std::sin(y * .05 + e.t) * .4, (y + e.t * speed) * .085) - .2 * Noise(x * .23, (y + e.t * speed) * .2);
        if (s > 0) e.back.put(x, y, Of(ramp, s * 2.2), a * e.on);
    });
}

// The outline, `r` pixels out, as strong as `where` says.
template <class F> void Line(Layer& to, const Brush& e, Rgb c, double a, double r, F where)
{
    Each(e.m.box.wider(int(r) + 2), [&](int x, int y, size_t i) {
        const double d = e.m.dist[i];
        if (d < r || d >= r + 1) return;
        const double q = where(x, y);
        if (q > 0) to.put(x, y, c, a * q * e.on);
    });
}
void Line(const Brush& e, Rgb c, double a)
{
    const auto all = [](int, int) { return 1.0; };
    Line(e.front, e, c, a, 1, all);
    for (int r = 2; r < 2 * e.power; r++) Line(e.back, e, c, a * Clamp(e.power - 1) / r, r, all);
}

// Rings of the Pokemon's own outline, going outward.
void Rings(const Brush& e, Ramp ramp, double every, double reach, double a)
{
    if (reach <= 0 || a <= 0) return;
    const double u = Part(e.t / every), R = 2 + u * reach * e.power;
    Each(e.m.box.wider(int(R) + 2), [&](int x, int y, size_t i) {
        if (e.m.dist[i] > 0 && std::fabs(e.m.dist[i] - R) < .8) e.back.put(x, y, Of(ramp, u), a * (1 - u) * e.on);
    });
}

// Sparks running along the outline.
void Arcs(const Brush& e, const Palette& p, int n, double rate, int length, double out)
{
    if (e.m.edge.empty()) return;
    const Rgb colours[3] = {p.deep, p.mid, p.light};
    for (int k = 0; k < int(std::lround(n * e.power)); k++)
    {
        const int s = int(std::floor(e.t * rate + k * .37));
        if (Hash(s, k + 40) < .35) continue;
        const int from = e.m.edge[size_t(Hash(s, k * 9 + 1) * double(e.m.edge.size()))];
        double x = from % Side, y = from / Side, way = Hash(s, k + 90) * Turn;
        for (int j = 0; j < length; j++)
        {
            const Rgb c = colours[j % 3 == 0 ? 2 : 0];
            e.front.put(x, y, p.light, e.on);
            e.front.put(x + 1, y, c, .85 * e.on);
            e.front.put(x, y + 1, p.deep, .5 * e.on);
            way += (Hash(s * 31 + j, k) - .5) * 2.3;
            x = Clamp(x + std::cos(way) * 1.7, 1, Side - 2);
            y = Clamp(y + std::sin(way) * 1.7, 1, Side - 2);
            if (e.m.dist[size_t(Shape::At(int(x), int(y)))] > out) way += Turn * .3;
        }
    }
}

// Small things that come, move and go. The way of one: from how far along it is (0-1) and its numbers.
struct Spot { double x, y; bool front; };
using Way = std::function<Spot(double u, int id, int i, int n)>;
void Bits(const Brush& e, int n, double life, std::initializer_list<const char*> drawings, Ramp ramp, Rgb high, const Way& way)
{
    const double many = n * e.power;
    for (int i = 0; i < many; i++)
    {
        const double q = e.t / (life * (.7 + .6 * Hash(i, 5))) + Hash(i, 3), u = Part(q);
        const int id = i * 53 + int(std::floor(q)) * 7;
        const Spot at = way(u, id, i, n);
        const double a = std::min({1.0, u * 8, (1 - u) * 5});
        Stamp(at.front ? e.front : e.back, at.x, at.y, drawings.begin()[size_t(Hash(id, 9) * double(drawings.size()))], Pick(ramp, id), high, a * e.on * std::min(1.0, many - i));
    }
}
Way Rise(const Brush& e, double high, double sway, double wide)
{
    return [=](double u, int id, int, int) {
        const Box& b = e.m.box;
        return Spot{b.x0 - wide + Hash(id, 1) * (b.w() + wide * 2) + std::sin(u * 7 + id) * sway, b.y1 - u * high * e.power - Hash(id, 2) * b.h() * .5, Hash(id, 4) > .5};
    };
}
Way Fall(const Brush& e, double high, double wide)
{
    return [=](double u, int id, int, int) {
        const Box& b = e.m.box;
        return Spot{b.x0 - wide + Hash(id, 1) * (b.w() + wide * 2) + std::sin(u * 5 + id) * 4, b.y0 - 12 + u * high + Hash(id, 2) * b.h() * .4, Hash(id, 4) > .5};
    };
}
Way Orbit(const Brush& e, double wide, double high, double middle)
{
    return [=](double, int, int i, int n) {
        const double way = ((i + .5 * (i / n)) / n + e.t * .22) * Turn, out = 12 * (e.power - 1);   // (those of a burst between the others)
        return Spot{e.m.midX() + std::cos(way) * (e.m.box.w() / 2.0 + wide + out), e.m.box.y0 + e.m.box.h() * middle + std::sin(way) * high * e.power, std::sin(way) > 0};
    };
}
Way Helix(const Brush& e, double wide, double turns)
{
    return [=](double u, int, int i, int) {
        const double way = u * Turn * turns + i * 2.4;
        return Spot{e.m.midX() + std::cos(way) * (e.m.box.w() / 2.0 + wide * e.power) * (1 - u * .25), e.m.box.y1 + 2 - u * (e.m.box.h() + 16) + std::sin(way) * 5, std::sin(way) > 0};
    };
}

// --- the auras -----------------------------------------------------------------------------------

void Echo(const Brush& e, const Palette& p, const AffixGlow::Trail& trail)
{
    for (int k = 2; k >= 1; k--)
        if (const auto* was = trail.before(e.t, k * 4 / 15.0))
        {
            const int s = int(std::lround(std::sin(e.t * 1.3) * 5 * k * e.power));
            for (int i : was->echo) e.back.put(i % Side + s, i / Side, p.mid, .6 * (1 - k / 3.0) * e.on);
        }
}

void WindRibbon(const Brush& e, const Palette& p)
{
    const Box& b = e.m.box;
    const double length = .45, more = e.power - 1;      // (a gust: more ribbons, wider)
    for (int k = 0; k < 1 + int(std::ceil(more * 2)); k++)
    for (int j = 0; j < 170; j++)
    {
        const double u = j / 170.0, z = Part(u - e.t * .6 + k * .37);
        if (z > length) continue;
        const double way = u * Turn * 1.7 + e.t * .8 + k * 2.1;
        const double x = e.m.midX() + std::cos(way) * (b.w() / 2.0 + 7 + more * 9 * (k + 1) / 2) * (1.05 - u * .3), y = b.y1 - u * (b.h() + 10) + std::sin(way) * 5;
        const int thick = std::max(1, int(std::lround(3 * std::sin(z / length * Turn / 2))));
        for (int q = 0; q < thick; q++) (std::sin(way) > 0 ? e.front : e.back).put(x, y + q, q ? p.mid : p.light, .85 * e.on * (k ? Clamp(more * 2 - k + 1) : 1));
    }
}

void Bolt(const Brush& e, const Palette& p)
{
    const double every = e.power > 1.3 ? .28 : 2.1;     // (a burst: one after another)
    const double z = Part(e.t / every) * every / 2.1;
    const int c = int(std::floor(e.t / every));
    Line(e, z < .16 ? p.mid : p.deep, z < .16 ? 1 : .6);
    if (z >= .09) return;
    double x = e.m.midX() + (Hash(c) - .5) * 24;
    for (int y = std::max(2, e.m.box.y0 - 34); y < e.m.box.y0 + 12; y++)
    {
        if (y % 7 == 0) x += (Hash(c, y) - .5) * 12;
        for (int q = -1; q < 2; q++) e.front.put(x + q, y, q ? p.mid : p.light, e.on);
    }
}

// Loose earth: crumbs and a few small clods come away under the Pokemon, drift up its lower edge, turn
// slowly and crumble.
void Earth(const Brush& e)
{
    const Rgb soil[4] = {{58, 32, 20}, {98, 58, 34}, {140, 88, 50}, {196, 142, 88}};
    const Shape& m = e.m;
    const double half = std::max(17.0, m.footWide / 2 + 7) * (1 + (e.power - 1) * .5);
    const double many = 20 * e.power;
    for (int k = 0; k < many; k++)
    {
        const double q = e.t / (2.6 + 1.6 * Hash(k, 1)) + Hash(k, 2), u = Part(q);
        const int n = int(std::floor(q));
        const bool big = k % 3 == 0;
        const double a = Hash(k * 7 + n, 3) * 2 - 1, side = std::copysign(std::pow(std::fabs(a), .6), a);
        const double x = m.footMid + side * half * (1 + u * .18) + std::sin(e.t * 1.1 + k * 2) * 1.2;
        const double y = m.box.y1 + 1 - (1 - std::pow(1 - u, 1.7)) * (big ? 24 : 34) * e.power * (.6 + .5 * Hash(k, 4));
        const double fade = std::min(1.0, u * 7) * std::min(1.0, (1 - u) * 3.5) * std::min(1.0, many - k), r = (big ? 3.3 : 1.5) * (1 - u * .4), turn = u * 2.4 * (side < 0 ? -1 : 1) + k;
        for (int j = -4; j <= 4; j++)
            for (int i = -4; i <= 4; i++)
            {
                const double way = std::atan2(j, i) + turn;
                if (std::hypot(i, j) > r * (1 + .22 * std::sin(way * 3 + k) + .12 * std::sin(way * 5))) continue;
                const double lit = -(i + j * 1.4) / (r + .5) + std::sin(way * 2) * .3;
                const int shade = big ? (lit > .75 ? 3 : lit > -.2 ? 2 : lit > -1.1 ? 1 : 0) : j < 0 ? 2 : k % 2;
                (k % 2 ? e.front : e.back).put(x + i, y + j, soil[shade], fade * e.on);
            }
    }
    // a breath of dust at the very bottom
    for (int x = int(std::lround(m.footMid - half - 5)); x <= m.footMid + half + 5; x++)
        for (int j = 0; j < 7; j++)
        {
            const double v = Noise(x * .22 + 9, j * .3 + e.t * .9) * (1 - std::fabs(x - m.footMid) / (half + 6)) * (1 - j / 7.0);
            if (v > .3) e.back.put(x, m.box.y1 + 1 - j, soil[2], (v - .3) * .9 * e.on);
        }
}

void FallingStars(const Brush& e, const Palette& p)
{
    const Box& b = e.m.box;
    const double many = 2 + (e.power - 1) * 5;          // (a burst: a shower of them)
    for (int k = 0; k < many; k++)
    {
        const double q = e.t / 2.2 + (k < 2 ? k * .5 : Hash(k, 8)), u = Part(q) / .55;
        const int c = int(std::floor(q)) * 2 + k;
        if (u > 1) continue;
        const double x = b.x1 + 6 - Hash(c, 3) * b.w() * (k < 2 ? .5 : 1) - u * 34, y = b.y0 - 8 + Hash(c, 4) * 14 + u * 46;
        for (int j = 1; j < 9; j++) e.front.put(x + j * 1.5, y - j * 2, p.mid, (1 - j / 9.0) * e.on * std::min(1.0, many - k));
        Stamp(e.front, x, y, Star, p.mid, p.light, e.on * std::min(1.0, many - k));
    }
    Line(e, p.mid, .45);
}

void Rainbow(const Brush& e)
{
    const Rgb band[6] = {Hex(0xff5b4a), Hex(0xff9d3c), Hex(0xffe14a), Hex(0x6fe07a), Hex(0x5cb0ec), Hex(0xb07af0)};
    const double wide = 2.5 + (e.power - 1) * 5;
    Each(e.m.box.wider(int(wide) + 1), [&](int x, int y, size_t i) {
        if (e.m.dist[i] > 0 && e.m.dist[i] < wide) e.back.put(x, y, band[s64(std::floor(600 + e.t * 4 - (x + y) * .07)) % 6], .95 * e.on);
    });
}

void NightPool(const Brush& e, const Palette& p)
{
    const Box& b = e.m.box;
    const int out = int(std::lround((e.power - 1) * 10));
    for (int y = b.y1 - 7 - out; y < b.y1 + 8 + out; y++)
        for (int x = b.x0 - 12 - out; x < b.x1 + 13 + out; x++)
        {
            const double d = std::hypot((x - e.m.midX()) / (b.w() / 2.0 + 9 + out), (y - e.feet()) / (6 + out * .5)) + .3 * Noise(x * .14 + e.t, y * .3);
            if (d < 1.05) e.back.put(x, y, d > .9 ? p.mid : p.deep, .8 * e.on);
        }
    Bits(e, 3, 3, {Bubble2}, {p.light}, White, Rise(e, 34, 5, 4));
}

void SevenLights(const Brush& e, const Palette& p)
{
    const double out = 9 + (e.power - 1) * 10;
    const int awake = e.power > 1.3 ? 6 : int(std::floor(e.t * 2.6)) % 10;     // (a burst: all seven)
    for (int k = 0; k < 7; k++)
    {
        const double way = Turn / 2 * (1.12 + k / 6.0 * .76);
        Stamp(e.front, e.m.midX() + std::cos(way) * (e.m.box.w() / 2.0 + out), e.m.midY() + std::sin(way) * (e.m.box.h() / 2.0 + out), Square,
              k <= awake ? p.mid : p.deep, p.light, e.on);
    }
    Line(e, p.mid, .5);
}

void AfterImage(const Brush& e, const Palette& p)
{
    const int s = int(std::floor(e.t * 7));
    if (Hash(s, 1) < .3) return;
    const int aside = int(std::lround((Hash(s, 2) < .5 ? -4 : 4) * (1 + (e.power - 1) * 1.5)));
    Each(e.m.box, [&](int x, int y, size_t i) { if (e.m.colour[i] && e.m.deep[i] < 2.5) e.back.put(x + aside, y, p.mid, .9 * e.on); });
}

void NorthernLight(const Brush& e, const Palette& p)
{
    const Rgb shades[3] = {p.deep, Hex(0x8f7cf0), p.mid};
    const Box& b = e.m.box;
    for (int x = b.x0 - 14; x <= b.x1 + 14; x++)
    {
        const double low = e.m.midY() - 2 + std::sin(x * .07 + e.t * 1.2) * 6, high = (11 + 5 * Noise(x * .12, e.t)) * e.power;
        const double fade = Clamp(std::min(x - b.x0 + 14, b.x1 + 14 - x) / 12.0);
        for (int j = 0; j < high; j++)
            if (Hash(x, j) < fade + .15) e.back.put(x, low - j, shades[std::clamp(int((1 - j / high) * 3), 0, 2)], .8 * (1 - j / high * .5) * e.on);
    }
    Line(e, p.mid, .6);
}

// --- with depth (a trial: AffixGlow::Depth) -------------------------------------------------------
// Round the Pokemon in three dimensions: a place on a ring round it is behind it for half of the way
// (hidden by it) and before it for the other half (over it), smaller and darker the further away.

// Seen from a little above, as the battle's camera sees them.
struct Place { double x, y, away; };        // away: -1 nearest .. 1 furthest
Place Round(const Brush& e, double way, double radius, double high)
{
    const double tilt = .30, far = 170, z = -std::cos(way) * radius, size = far / (far + z);
    return {e.m.midX() + std::sin(way) * radius * size, e.feet() - high * size - z * tilt * size, z / radius};
}
void PutRound(const Brush& e, double x, double y, double away, Rgb c, double a)
{
    if (away > 0) return e.back.put(x, y, c, a);
    e.front.put(x, y, c, a);
    e.over->put(x, y, c, a);
}
// How far an aura has come on (1: it is there), quick at first; and how far past its place it flies: on the way
// there (0 at both ends), and a little at every later act.
double Come(const Brush& e, double time) { const double rest = e.woke < 0 ? 0 : 1 - Clamp(e.woke / time); return 1 - rest * rest * rest; }
double Past(const Brush& e, double time) { return e.woke < 0 ? (e.power - 1) * .8 : e.woke > time ? 0 : std::sin(e.woke / time * Turn / 2); }
double Girth(const Brush& e) { return Clamp(e.m.box.w() / 2.0, 14, 44); }

// Bands of wind that climb round it, wider at the top. As they come on they whip up from the ground, wide and fast.
void Tornado(const Brush& e, const Palette& p)
{
    const double come = Come(e, 1), past = Past(e, 1.1), tall = (e.m.box.h() + 10) * (.15 + .85 * come), girth = Girth(e) + past * 13;
    for (int band = 0; band < 4; band++)
    {
        const double climb = Part(e.t * .28 + band / 4.0), fade = Clamp(std::min(climb, 1 - climb) * 5);
        const double length = Turn * .8, head = e.t * 5.2 + band * 2.2 - (1 - come) * 9;
        const int steps = int(length * (girth + 16) * 1.3);
        for (int j = 0; j <= steps; j++)
        {
            const double u = double(j) / steps, way = head - u * length, high = (climb - u * .10) * tall;
            if (high < 0) continue;
            const Place at = Round(e, way, girth * .8 + 5 + high / tall * 13, high);
            const double thick = std::sin(u * Turn / 2) * (at.away < 0 ? 5 : 3.4) * (1 + past * .8);
            for (int q = 0; q < std::lround(thick); q++)
            {
                const Rgb c = at.away > .15 ? (q ? p.deep : p.main) : q == 0 ? p.light : q < 3 ? p.main : p.deep;
                PutRound(e, at.x, at.y + q, at.away, c, (at.away > 0 ? .6 : .88) * fade * e.on);
            }
        }
    }
}

// Seven balls of light on one slanting ring, each with a short tail. As they come on they shoot out of it, past the
// ring, and settle.
void SevenOrbiting(const Brush& e, const Palette& p)
{
    const double come = Come(e, .7), past = Past(e, 1.1), girth = (Girth(e) + 13) * come + past * 22, turn = e.t * 1.7 - (1 - Come(e, 1.2)) * 4;
    Line(e, p.main, .5);
    const int awake = int(std::floor(e.t * 2.6)) % 10;
    const auto at = [&](double way) { return Round(e, way, girth, e.m.box.h() * .5 + std::sin(way - .7) * e.m.box.h() * .16); };
    for (int k = 0; k < 7; k++)
    {
        const double way = turn + k * Turn / 7;
        const Rgb own = k <= awake ? p.main : p.deep;
        for (int j = 24; j > 0; j--)
        {
            const Place tail = at(way - j * (.022 + past * .02));
            PutRound(e, tail.x, tail.y, tail.away, own, (1 - j / 24.0) * .7 * e.on);
        }
        const Place ball = at(way);
        const double r = 3.6 - ball.away * 1.2 + past * 1.2;
        for (int y = int(-r - 1); y <= r + 1; y++)
            for (int x = int(-r - 1); x <= r + 1; x++)
            {
                const double d = std::hypot(x, y);
                if (d > r) continue;
                const bool shine = std::hypot(x + r * .3, y + r * .35) < r * .45;
                const Rgb c = shine ? p.light : d > r - .9 ? p.deep : own;
                PutRound(e, ball.x + x, ball.y + y, ball.away, ball.away > .3 && !shine ? Mix(c, p.deep, .5) : c, e.on);
            }
    }
}

// Two long ribbons that wind round it from its feet up and wave as they go. As they come on they unroll.
void Ribbons(const Brush& e, const Palette& p)
{
    const Rgb shades[4] = {p.light, p.main, Hex(0x8f7cf0), p.deep};
    const double come = Come(e, 1.2), past = Past(e, 1.2), tall = e.m.box.h() * .95, girth = Girth(e) + past * 9;
    Line(e, p.main, .6);
    for (int ribbon = 0; ribbon < 2; ribbon++)
    {
        const double length = Turn * 1.35;
        const int steps = int(length * (girth + 12) * 1.4);
        for (int j = 0; j <= steps; j++)
        {
            const double u = double(j) / steps;
            if (u > come) break;
            const double way = u * length + e.t * 1.1 + ribbon * Turn / 2;
            const double high = 6 + u * tall + std::sin(u * 9 - e.t * 3 + ribbon) * 3;
            const Place at = Round(e, way, girth + 6 + std::sin(u * 7 - e.t * 2.4) * 3, high);
            // it turns about its own length: broad, then nearly on its edge
            const double facing = std::cos(u * 6 - e.t * 1.6 + ribbon * 2), broad = (1.6 + 6.4 * std::fabs(facing)) * Clamp(std::min(u, come - u) * 6) * (1 - at.away * .2) * (1 + past * .4);
            const int rows = int(std::lround(broad));
            for (int q = 0; q < rows; q++)
            {
                const int shade = std::min(3, int(q * 3.0 / std::max(rows, 1)) + (facing < 0) + (at.away > .3));
                PutRound(e, at.x, at.y - rows / 2.0 + q, at.away, shades[shade], (at.away > 0 ? .75 : .9) * e.on);
            }
        }
    }
}

namespace Id
{
enum { Dialga = 1, Palkia, Giratina, Reshiram, Zekrom, Kyurem, Cresselia, Cobalion, Terrakion, Virizion, Tornadus, Thundurus, Landorus,
       Jirachi, HoOh, Meloetta, Victini, Darkrai, Regigigas = 37, Latias, Manaphy, Entei, Raikou, Suicune };
}

void Aura(const Brush& e, int affix, const Palette& p, const AffixGlow::Trail& trail)
{
    if (e.over)
    {
        if (affix == Id::Tornadus) return Tornado(e, p);
        if (affix == Id::Regigigas) return SevenOrbiting(e, p);
        if (affix == Id::Suicune) return Ribbons(e, p);
    }
    switch (affix)
    {
    case Id::Dialga: Echo(e, p, trail); break;
    case Id::Palkia: Line(e, p.mid, .75); Rings(e, {p.light, p.mid, p.mid}, 2.4, 13, .8); break;
    case Id::Giratina: Smoke(e, {Hex(0x24123a), Hex(0x5a2c86)}, 19, .86, 14, 4); break;
    case Id::Reshiram: Flames(e, {p.deep, p.mid, p.light}, 15, 3); break;
    case Id::Zekrom: Line(e, p.mid, .55); Arcs(e, p, 3, 9, 11, 5); break;
    case Id::Kyurem: Line(e, p.light, .85); Bits(e, 5, 3, {Flake, Spark}, {p.light, p.mid}, White, Fall(e, 60, 8)); break;
    case Id::Cresselia: Line(e, p.mid, .6); Bits(e, 3, 9, {Moon}, {p.light}, White, Orbit(e, 9, 7, .4)); break;
    case Id::Cobalion:
    {
        const auto glint = [&](double wide, double ahead) {
            return [&e, wide, ahead](int x, int y) { return Part(std::atan2(y - e.m.midY(), x - e.m.midX()) / Turn - e.t * .35 + ahead) < wide ? 1.0 : 0.0; };
        };
        Line(e, p.deep, .9);
        Line(e.front, e, p.mid, 1, 1, glint(.3 * e.power, .1));
        Line(e.front, e, p.light, 1, 1, glint(.1 * e.power, 0));
        break;
    }
    case Id::Terrakion: Bits(e, 7, 2.2, {Rock, Rock2}, {p.deep}, p.mid, Rise(e, 26, 0, 10)); break;
    case Id::Virizion: Bits(e, 6, 2.8, {Leaf, Leaf2}, {p.deep}, p.mid, Helix(e, 7, 1.2)); break;
    case Id::Tornadus: WindRibbon(e, p); break;
    case Id::Thundurus: Bolt(e, p); break;
    case Id::Landorus: Earth(e); break;
    case Id::Jirachi: FallingStars(e, p); break;
    case Id::HoOh: Rainbow(e); break;
    case Id::Meloetta:
        Bits(e, 3, 9, {Note, Notes}, {p.deep}, White, [&](double u, int id, int i, int n) {
            Spot at = Orbit(e, 10, 7, .35)(u, id, i, n);
            at.y += std::sin(e.t * 5 + i * 2) * 3;
            return at;
        });
        Line(e, p.mid, .6);
        break;
    case Id::Victini: Flames(e, {p.deep, p.mid}, 7, 3); Bits(e, 7, 1.1, {Square, Dot}, {p.mid, p.light}, White, Rise(e, 40, 4, 3)); break;
    case Id::Darkrai: NightPool(e, p); break;
    case Id::Regigigas: SevenLights(e, p); break;
    case Id::Latias:
    {
        const auto piece = [&](int x, int y) { return Noise(x * .07, y * .07 + e.t * .6) > .55 ? 1.0 : 0.0; };
        Line(e.front, e, p.light, .9, 3, piece);
        Line(e.back, e, p.deep, .7, 4, piece);
        break;
    }
    case Id::Manaphy: Line(e, p.mid, .65); Bits(e, 6, 2.6, {Bubble, Bubble2}, {p.deep}, White, Rise(e, 42, 3, 6)); break;
    case Id::Entei: Smoke(e, {p.deep, Hex(0x4a2f30)}, 15, .55, 18, 3); Line(e, Mix(p.mid, p.light, .5 + .5 * std::sin(e.t * 3)), .95); break;
    case Id::Raikou: AfterImage(e, p); break;
    case Id::Suicune: NorthernLight(e, p); break;
    default: break;
    }
}

// As it acts: a ring and sparks outward, farther as the aura comes on (the flash on it: Draw).
void Act(const Brush& e, const Palette& p, double since, bool wakes)
{
    const double time = .7;
    if (since >= time) return;
    Brush once = e;
    once.power = 1;
    once.t = since * 1.4;
    Rings(once, {p.light, p.mid}, 1, wakes ? 34 : 20, .9);
    once.t = since;
    const double z = since / time;
    Bits(once, wakes ? 18 : 10, .9, {Dot, Spark}, {p.mid, p.light}, White, [&](double, int, int i, int) {
        const double way = i * 2.399, r = 16 + (1 - (1 - z) * (1 - z)) * (18 + 14 * Hash(i, 6)) * (wakes ? 1.6 : 1);
        return Spot{e.m.midX() + std::cos(way) * r, e.m.midY() + std::sin(way) * r, true};
    });
}

// Palkia's ripple: a wave down the Pokemon that moves its pixels aside.
void Ripple(Layer& on, const Shape& m, const AffixGlow::OwnColours& own, double t, double strength)
{
    for (int y = m.box.y0; y <= m.box.y1; y++)
    {
        const double b = Part(t * .45) * (m.box.h() + 60) - 20 - (y - m.box.y0);
        const int aside = int(std::lround(std::exp(-(b * b) / 180) * std::sin(y * .8 + t * 20) * strength * 1.6));
        if (!aside) continue;
        for (int x = m.box.x0; x <= m.box.x1; x++)
        {
            const int from = std::clamp(x - aside, 0, Side - 1);
            const u8 c = m.colour[size_t(Shape::At(from, y))];
            if (c && m.colour[size_t(Shape::At(x, y))]) on.put(x, y, Rgb888(own[c & 15]));
        }
    }
}

// --- the entrances --------------------------------------------------------------------------------

// How a line of light at `at` lights the row y.
double Glow(double y, double at) { const double d = std::fabs(y - at); return d < 2 ? 1 : d < 5 ? .5 : 0; }

struct Entrance
{
    const Brush& e;     // (on and power are 1)
    Layer& on;          // on the Pokemon
    Rgb c, light;       // the tier's colour
    double u, t;        // seconds since the ball opened; since its white shape is nearly gone
    double up(double z) const { return e.m.box.y1 + 4 - z * (e.m.box.h() + 12); }
    void outline(Rgb q, double a) const { if (a > 0) Line(e, q, Clamp(a)); }
    void passing(double at) const { Line(e.front, e, light, 1, 1, [at](int, int y) { return Glow(y, at); }); }
    template <class F> void tint(F of) const
    {
        Each(e.m.box, [&](int x, int y, size_t i) {
            if (!e.m.colour[i]) return;
            const std::pair<Rgb, double> k = of(x, y);
            on.put(x, y, k.first, k.second);
        });
    }

    void trained() const        // one line of light runs up it
    {
        if (t <= 0 || t >= .5) return;
        const double at = up(t / .5);
        passing(at);
        tint([&](int, int y) { return std::pair(light, Glow(y, at) * .85); });
    }
    void gifted() const         // two lines, and its outline lights up
    {
        if (t <= 0) return;
        const double first = up(t / .4), second = up((t - .22) / .4);
        passing(first);
        passing(second);
        outline(c, (t < .5 ? t * 2 : 1) * (1 - (t - .5) / .45));
        tint([&](int, int y) { return std::pair(light, std::max(Glow(y, first), Glow(y, second)) * .85); });
    }
    void champion() const       // it stands in the tier's light, which burns off from the feet up
    {
        if (t <= 0) return tint([&](int, int) { return std::pair(Mix(White, c, u / .2), Clamp(u / .1)); });
        const double z = Clamp((t - .2) / .55), at = up(z);
        outline(c, 1.2 - std::max(0.0, t - .7) / .4);
        if (z > 0 && z < 1)
            for (int k = 0; k < 26; k++)
            {
                const double a = Part(Hash(k, 1) + t * 2.2), x = e.m.box.x0 + Hash(k, 2) * e.m.box.w();
                Stamp(e.front, x + std::sin(a * 6 + k) * 3, at - a * 20, k % 3 ? Dot : Square, k % 2 ? c : light, light, 1 - a);
            }
        if (t > .72 && t < 1.2)
        {
            Brush once = e;
            once.t = t - .72;
            Rings(once, {light, c}, .5, 14, 1);
        }
        tint([&](int, int y) { return y < at ? std::pair(Glow(y, at) > 0 ? White : c, .92) : std::pair(light, Glow(y, at) * .8); });
    }
    void legendary() const      // light gathers into a golden shape, then breaks open
    {
        const double whole = .62, after = t - whole;
        const Box& b = e.m.box;
        const double x = e.m.midX(), y = e.m.midY();
        if (after < 0)
        {
            for (int k = 0; k < 44; k++)
            {
                const double a = Part(Hash(k, 1) + t * 1.7), way = k * 2.399, r = 12 + (1 - a) * (1 - a) * 46;
                Stamp(e.front, x + std::cos(way) * (r + b.w() * .34), y + std::sin(way) * (r + b.h() * .3), k % 4 ? Dot : Spark, k % 2 ? c : light, White, a);
            }
            outline(light, Clamp(t * 3));
            const Rgb shape = Mix(Mix(White, c, u / .25), White, (after + .22) / .2);
            return tint([&](int, int) { return std::pair(shape, .96); });
        }
        outline(c, 1.1 - after / .95);
        if (after < .5)
        {
            Brush once = e;
            once.t = after;
            Rings(once, {White, light, c}, .5, 26, 1);
            for (int k = 0; k < 10; k++)
            {
                const double way = k / 10.0 * Turn + .2, from = std::max(b.w(), b.h()) * .5 + after * 44, length = 16 * (1 - after / .5);
                for (int j = 0; j < length; j++) e.front.put(x + std::cos(way) * (from + j), y + std::sin(way) * (from + j), j < length / 2 ? light : c);
            }
        }
        if (after < 1)
            for (int k = 0; k < 22; k++)
                Stamp(e.front, b.x0 - 6 + Hash(k, 5) * (b.w() + 12), b.y0 - 6 + Hash(k, 6) * b.h() * .7 + after * 34, k % 3 ? Dot : Spark,
                      k % 2 ? c : light, White, (1 - after) * (std::sin(after * 22 + k) > -.4 ? 1 : .2));
        const double at = b.y0 - 6 + Clamp(after / .55) * (b.h() + 14);
        tint([&](int, int row) { return row > at ? std::pair(after < .1 || Glow(row, at) > 0 ? White : c, .92) : std::pair(light, Glow(row, at) * .8); });
    }
};

const Rgb TierColours[5] = {White, Hex(0x7fd99a), Hex(0x6ea8ff), Hex(0xff7aa8), Hex(0xffc66e)};   // (PanelStyle's Duo colours: AffixScreens::TierColor)

const double EchoEvery = 1 / 15.0;      // how often the trail keeps a shape
const size_t EchoesKept = 10;
}  // namespace

double AffixGlow::EntranceTime(int tier)
{
    const double times[5] = {BallTime, .85, 1.15, 1.35, 1.9};
    return times[std::clamp(tier, 0, 4)];
}

void AffixGlow::Trail::note(const SpriteShape& m, double now)
{
    if (!shapes.empty() && now - shapes.back().at < EchoEvery) return;
    Shape s;
    s.at = now;
    for (int y = m.box.y0; y <= m.box.y1; y++)
        for (int x = m.box.x0; x <= m.box.x1; x++)
        {
            const int i = SpriteShape::At(x, y);
            if (m.in(i) && (y % 2 || m.deep[size_t(i)] < 2)) s.echo.push_back(i);
        }
    shapes.push_back(std::move(s));
    if (shapes.size() > EchoesKept) shapes.pop_front();
}

const AffixGlow::Trail::Shape* AffixGlow::Trail::before(double now, double ago) const
{
    for (auto it = shapes.rbegin(); it != shapes.rend(); ++it) if (now - it->at >= ago - EchoEvery / 2) return &*it;
    return nullptr;
}

void AffixGlow::Draw(const SpriteShape& shape, const Moment& m, Trail& trail, const OwnColours& own, Picture& around, Picture& on, bool depth)
{
    Colours roundColours, onColours;
    Layer back(roundColours), front(roundColours), tint(onColours);

    const AffixLook* look = AffixLook::Of(m.affix);
    const double acting = m.acted < 0 || m.acted >= ActTime ? 0 : m.acted < .12 ? m.acted / .12 : Clamp(1 - (m.acted - .12) / 1.1);
    if (look && m.strength > 0)
    {
        const Palette p {Hex(look->deep), Hex(look->mid), Hex(look->light)};
        // up at once, then it settles
        const bool wakes = m.woke >= 0 && m.woke < WakeTime;
        const double burst = wakes ? Clamp(m.woke / .18) * std::pow(1 - m.woke / WakeTime, 1.4) : 0;
        const Brush e {back, front, shape, m.now, Clamp(m.strength), 1 + (wakes ? burst * Burst : acting * Flare), depth ? &tint : nullptr, wakes ? m.woke : -1};
        if (m.affix == Id::Dialga) trail.note(shape, m.now);
        Aura(e, m.affix, p, trail);
        if (m.affix == Id::Palkia) Ripple(tint, shape, own, m.now, e.on * (e.power + acting));
        if (acting > 0)
        {
            Act(e, p, m.acted, wakes);
            const double flash = Clamp(1 - std::fabs(m.acted - .07) / .14) * .6;
            if (flash > 0) Each(shape.box, [&](int x, int y, size_t i) { if (shape.colour[i]) tint.put(x, y, p.light, flash); });
        }
    }
    if (m.tier > 0 && m.entered >= 0 && m.entered < EntranceTime(m.tier))
    {
        const Rgb c = TierColours[std::min(m.tier, 4)];
        const Brush e {back, front, shape, m.now, 1, 1};
        const Entrance enter {e, tint, c, Mix(c, White, .65, 20), m.entered, m.entered - BallTime * .7};
        if (m.tier == 1) enter.trained();
        else if (m.tier == 2) enter.gifted();
        else if (m.tier == 3) enter.champion();
        else enter.legendary();
    }
    back.over(front);
    Finish(back, roundColours, around, [&](int i) { return !shape.in(i); });
    Finish(tint, onColours, on, [&](int i) { return shape.in(i); });
}
