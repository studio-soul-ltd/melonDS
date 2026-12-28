/*
    Duotone: what an affix draws on and round a Pokemon in battle (GPL-3.0, same as melonDS). AffixGlow.h.
*/
#include "AffixGlow.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "AffixLooks.h"
#include "GlowPaint.h"
#include "LegendAuras.h"

using namespace melonDS;
using namespace GlowPaint;

namespace
{
// A layer as a DS picture: only the pixels that are allowed.
void Finish(const Layer& layer, const Colours& colours, AffixGlow::Picture& to, const std::function<bool(int)>& allowed)
{
    to.colours.clear();
    for (const Rgb& c : colours.list) to.colours.push_back(Colour555(c));
    to.used = {};
    to.texels.fill(0);
    for (int y = layer.used.y0; y <= layer.used.y1; y++)
        for (int x = layer.used.x0; x <= layer.used.x1; x++)
        {
            const int i = SpriteShape::At(x, y);
            const int steps = int(std::lround(layer.alpha[size_t(i)] * 7));
            if (!steps || !allowed(i)) continue;
            to.texels[size_t(i)] = u8(steps << 5 | layer.number[size_t(i)]);
            to.used.add(x, y);
        }
}

// What an act or an entrance draws with.
struct Brush
{
    Layer& back;        // under the front one
    Layer& front;
    const SpriteShape& m;
    double t;           // seconds
};

// The Pokemon's outline.
void Line(const Brush& e, Rgb c, double a) { Outline(e.front, e.m, c, a, 1, [](int, int) { return 1.0; }); }

// Rings of the Pokemon's own outline, going outward.
void Rings(const Brush& e, Ramp ramp, double every, double reach, double a)
{
    const double u = Part(e.t / every), R = 2 + u * reach;
    Each(e.m.box.wider(int(R) + 2), [&](int x, int y, size_t i) {
        if (e.m.dist[i] > 0 && std::fabs(e.m.dist[i] - R) < .8) e.back.put(x, y, Of(ramp, u), a * (1 - u));
    });
}

// As it acts: a ring and sparks outward, farther as the aura comes on (the flash on it: Draw).
void Act(const Brush& e, const Palette& p, double since, bool wakes)
{
    const double time = .7, z = since / time;
    if (z >= 1) return;
    Brush once = e;
    once.t = since * 1.4;
    Rings(once, {p.light, p.mid}, 1, wakes ? 34 : 20, .9);
    const int sparks = wakes ? 18 : 10;
    for (int i = 0; i < sparks; i++)
    {
        const double way = i * 2.399, r = 16 + (1 - (1 - z) * (1 - z)) * (18 + 14 * Hash(i, 6)) * (wakes ? 1.6 : 1);
        Stamp(e.front, e.m.midX() + std::cos(way) * r, e.m.midY() + std::sin(way) * r, i % 2 ? Dot : Spark, i % 3 ? p.mid : p.light, White, std::min(1.0, (1 - z) * 4));
    }
}

// Palkia's ripple: a wave down the Pokemon that moves its pixels aside.
void Ripple(Layer& on, const SpriteShape& m, const AffixGlow::OwnColours& own, double t, double strength)
{
    for (int y = m.box.y0; y <= m.box.y1; y++)
    {
        const double b = Part(t * .45) * (m.box.h() + 60) - 20 - (y - m.box.y0);
        const int aside = int(std::lround(std::exp(-(b * b) / 180) * std::sin(y * .8 + t * 20) * strength * 1.6));
        if (!aside) continue;
        for (int x = m.box.x0; x <= m.box.x1; x++)
        {
            const int from = std::clamp(x - aside, 0, Side - 1);
            const u8 c = m.colour[size_t(SpriteShape::At(from, y))];
            if (c && m.colour[size_t(SpriteShape::At(x, y))]) on.put(x, y, Rgb888(own[c & 15]));
        }
    }
}

// --- the entrances --------------------------------------------------------------------------------

// How a line of light at `at` lights the row y.
double Glow(double y, double at) { const double d = std::fabs(y - at); return d < 2 ? 1 : d < 5 ? .5 : 0; }

struct Entrance
{
    const Brush& e;
    Layer& on;          // on the Pokemon
    Rgb c, light;       // the tier's colour
    double u, t;        // seconds since the ball opened; since its white shape is nearly gone
    double up(double z) const { return e.m.box.y1 + 4 - z * (e.m.box.h() + 12); }
    void outline(Rgb q, double a) const { if (a > 0) Line(e, q, Clamp(a)); }
    void passing(double at) const { Outline(e.front, e.m, light, 1, 1, [at](int, int y) { return Glow(y, at); }); }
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
        const SpriteShape::Box& b = e.m.box;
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

// How much more of an aura there is as it comes on, and while its affix acts again.
constexpr double Burst = 1.7, Flare = .4;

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

void AffixGlow::Draw(const SpriteShape& shape, const Moment& m, Trail& trail, const OwnColours& own, Picture& around, Picture& on)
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
        const LegendAuras::Brush e {back, front, tint, shape, m.now, Clamp(m.strength), 1 + (wakes ? burst * Burst : acting * Flare), wakes ? m.woke : -1};
        if (m.affix == LegendAuras::Dialga) trail.note(shape, m.now);
        LegendAuras::Draw(e, m.affix, p, trail);
        if (m.affix == LegendAuras::Palkia) Ripple(tint, shape, own, m.now, e.on * (e.power + acting));
        if (acting > 0)
        {
            Act({back, front, shape, m.now}, p, m.acted, wakes);
            const double flash = Clamp(1 - std::fabs(m.acted - .07) / .14) * .6;
            if (flash > 0) Each(shape.box, [&](int x, int y, size_t i) { if (shape.colour[i]) tint.put(x, y, p.light, flash); });
        }
    }
    if (m.tier > 0 && m.entered >= 0 && m.entered < EntranceTime(m.tier))
    {
        const Rgb c = TierColours[std::min(m.tier, 4)];
        const Brush e {back, front, shape, m.now};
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
