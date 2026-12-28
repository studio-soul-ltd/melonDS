/*
    Duotone: the shape of a battle sprite (SpriteShape.h) and what the affixes draw on it (AffixGlow.h):
    make emulator-affixfx-test. No game, no window: one round Pokemon, as a polygon the game sends.
    Ends with the number of checks that failed. With a folder's path: every picture it made, as .ppm.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>

#include "AffixGlow.h"
#include "AffixLooks.h"
#include "AuraSpace.h"
#include "LegendAuras.h"
#include "PictureSheet.h"

using namespace melonDS;

namespace
{
int failed = 0;
void Check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

const int Wide = 64, High = 80;
// A sheet of this size: an ellipse with a dark rim
SpriteShape::Texel Oval(int wide, int high)
{
    return [=](int u, int v) {
        const double x = (u + .5) / (wide / 2.0) - 1, y = (v + .5) / (high / 2.0) - 1, r = x * x + y * y;
        return r > 1 ? 0 : r > .85 ? 1 : 2 + (u / 8 + v / 8) % 3;
    };
}
const SpriteShape::Texel Body = Oval(Wide, High);

// The sheet as one flat picture, `size` DS pixels a sheet pixel, its top left (x, y) DS pixels from the
// screen's middle (y down).
struct Sent
{
    Vertex vertices[4] {};
    Polygon polygon {};
    SpritePolygons::List list {{7, &polygon}};
    Sent(double x, double y, double size, int wide = Wide, int high = High)
    {
        const s32 w = 0x4000;
        const int corners[4][2] = {{0, 0}, {0, high}, {wide, high}, {wide, 0}};
        for (int i = 0; i < 4; i++)
        {
            Vertex& v = vertices[i];
            v.Position[0] = s32(std::lround((x + corners[i][0] * size) / 128 * w));
            v.Position[1] = s32(std::lround(-(y + corners[i][1] * size) / 96 * w));
            v.Position[2] = 0;
            v.Position[3] = w;
            v.TexCoords[0] = s16(corners[i][0] * 16);
            v.TexCoords[1] = s16(corners[i][1] * 16);
            polygon.Vertices[i] = &v;
            polygon.FinalZ[i] = 5000;
        }
        polygon.NumVertices = 4;
        const double rect[4] = {0, 0, double(wide), double(high)};
        for (int k = 0; k < 4; k++) polygon.TexRect[k] = s32(rect[k] * 16);
    }
};

void Shapes()
{
    static SpriteShape shape;
    const Sent sent(-40, -30, 1.5);
    Check(shape.make(sent.list, Body), "a sprite in the picture has a shape");
    int own = 0, all = 0, wrong = 0;
    for (int v = 0; v < High; v++)
        for (int u = 0; u < Wide; u++)
        {
            all += Body(u, v) != 0;
            const int x = shape.box.x0 + u, y = shape.box.y0 + v;
            wrong += shape.colour[size_t(SpriteShape::At(x, y))] != Body(u, v);
        }
    for (u8 c : shape.colour) own += c != 0;
    Check(own == all && wrong == 0 && shape.box.w() == Wide - 1 && shape.box.h() == High - 1, "... its own pixels, each once, whatever its size on the screen");
    const int middle = SpriteShape::At(int(shape.midX()), int(shape.midY())), above = SpriteShape::At(int(shape.midX()), shape.box.y0 - 10);
    Check(shape.dist[size_t(middle)] == 0 && shape.deep[size_t(middle)] > 20 && std::fabs(shape.dist[size_t(above)] - 10) < 1.5, "how far each pixel is from it");
    const AddedQuad quad = shape.quad(shape.box);
    int off = 0;
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 2; k++) off = std::max(off, std::abs(quad.Corners[i].Position[k] - sent.vertices[i].Position[k]));
    Check(off <= 2, "a quad over its pixels lies where its polygon does");
    Check(!shape.make({}, Body) && !shape.make(sent.list, [](int, int) { return 0; }), "no polygons, or all clear: none");
}

void Save(const AffixGlow::Picture& around, const AffixGlow::Picture& on, const SpriteShape& shape, const std::string& path)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6 %d %d 255\n", SpriteShape::Side, SpriteShape::Side);
    const u8 greys[5] = {60, 20, 130, 150, 170};
    for (size_t i = 0; i < shape.colour.size(); i++)
    {
        double rgb[3];
        for (double& c : rgb) c = greys[shape.colour[i]];
        for (const AffixGlow::Picture* p : {&around, &on})
            if (const u8 t = p->texels[i]; t & 31)
            {
                const u16 c = p->colours[size_t(t & 31) - 1];
                const double a = (t >> 5) / 7.0;
                for (int k = 0; k < 3; k++) rgb[k] += (((c >> (5 * k)) & 31) * 255 / 31.0 - rgb[k]) * a;
            }
        for (double c : rgb) std::fputc(int(c), f);
    }
    std::fclose(f);
}

// The room round the Pokemon (AuraSpace.h): what is where in the picture.
void Room()
{
    using namespace GlowPaint;
    static SpriteShape shape;
    shape.make(Sent(-40, -30, 1).list, Body);
    const Rgb red {248, 0, 0}, blue {0, 0, 248};
    Colours colours;
    AuraSpace room(shape, Hex(0));
    const auto before = room.at(AuraSpace::Round(0, 30, 20)), behind = room.at(AuraSpace::Round(Turn / 2, 30, 20));
    Check(before.size > 1 && behind.size < 1 && before.away < 0 && behind.away > 0, "what is nearer is larger");
    {
        Layer back(colours), front(colours), over(colours);
        room.dot({0, 20, 30}, red);
        room.dot({0, 20, -30}, blue);
        room.paint(back, front, over);
        Check(!back.used.empty() && !front.used.empty() && front.used.y0 == over.used.y0 && back.used.y0 < front.used.y0,
              "behind it: under it and higher in the picture; before it: round it and on it");
        Check(back.number[size_t(SpriteShape::At(back.used.x0, back.used.y0))] == colours.of(Mix(blue, Hex(0), .55 / 2, 4)), "... and darker");
    }
    Layer back(colours), front(colours), over(colours);
    room.at({0, 40, 10}).put(0, 0, red);
    room.at({0, 40, 10}).put(0, 0, red);
    room.paint(back, front, over);
    const int x = front.used.x0, y = front.used.y0;
    for (int first = 0; first < 2; first++)
    {
        Layer b(colours), f(colours), o(colours);
        const auto put = [&](double toward, Rgb c) {      // on the same pixel of the picture, from its own depth
            auto piece = room.at({0, 40, toward});
            for (int up = -40; up <= 40; up++) piece.put(0, up, c);
        };
        put(first ? 10 : 25, first ? red : blue);
        put(first ? 25 : 10, first ? blue : red);
        room.paint(b, f, o);
        Check(f.number[size_t(SpriteShape::At(x, y))] == colours.of(blue), "the nearer one covers the further one, whichever was made first");
    }
    Layer b(colours), f(colours), o(colours);
    room.paint(b, f, o);
    Check(b.used.empty() && f.used.empty(), "once painted, the room is empty");

    Colours ringColours;
    Layer ringBack(ringColours), ring(ringColours), ringOver(ringColours);
    room.along(-Turn / 8, Turn / 4, 60, [&](double way, double) { room.dot(AuraSpace::Round(way, 60, 30), blue, .5); });
    room.paint(ringBack, ring, ringOver);
    int gaps = 0, stripes = 0;
    for (int x = ring.used.x0; x <= ring.used.x1; x++)
    {
        bool drawn = false;
        for (int y = ring.used.y0; y <= ring.used.y1; y++)
        {
            const float a = ring.alpha[size_t(SpriteShape::At(x, y))];
            drawn = drawn || a > 0;
            stripes += a > .51f;
        }
        gaps += !drawn;
    }
    Check(!ring.used.empty() && gaps == 0, "a wide ring has no gaps where it comes nearest");
    Check(stripes == 0, "... and is as see-through all along");
}

struct Tally { long pixels = 0; int covers = 0, off = 0, colours = 0, empty = 0, clipped = 0, before = 0, gaps = 0; double slowest = 0; };
void Look(const SpriteShape& shape, const AffixGlow::Moment& m, SpriteTrail& trail, Tally& t, const std::string& save)
{
    static AffixGlow::Picture around, on;
    const SpriteShape::OwnColours own {0, 0x1084, 0x4210, 0x5294, 0x6318};
    const auto began = std::chrono::steady_clock::now();
    AffixGlow::Draw(shape, m, trail, own, around, on);
    t.slowest = std::max(t.slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
    t.colours += around.colours.size() > 31 || on.colours.size() > 31;
    int pixels = 0, foreign = 0, columns = 0, left = SpriteShape::Side, right = -1;
    for (int x = 0; x < SpriteShape::Side; x++)
    {
        bool drawn = false;
        for (int y = 0; y < SpriteShape::Side; y++)
        {
            const size_t i = size_t(SpriteShape::At(x, y));
            const auto seen = [&](const AffixGlow::Picture& p) { return (p.texels[i] & 31) && p.texels[i] >> 5; };
            const auto outside = [&](const AffixGlow::Picture& p) { return p.used.empty() || x < p.used.x0 || x > p.used.x1 || y < p.used.y0 || y > p.used.y1; };
            pixels += seen(around);
            drawn = drawn || seen(around) || seen(on);
            foreign += seen(on) && std::find(own.begin(), own.end(), on.colours[size_t(on.texels[i] & 31) - 1]) == own.end();
            t.covers += seen(around) && shape.in(int(i));
            t.off += seen(on) && !shape.in(int(i));
            t.clipped += (seen(around) && outside(around)) || (seen(on) && outside(on));
        }
        if (!drawn) continue;
        columns++;
        left = std::min(left, x);
        right = x;
    }
    t.gaps += columns && columns != right - left + 1;
    t.empty += !pixels;
    t.before += foreign > 0;     // (not only its own pixels moved aside, as Palkia's ripple does)
    t.pixels += pixels;
    if (!save.empty()) Save(around, on, shape, save + ".ppm");
}

void Effects(const std::string& folder)
{
    static SpriteShape shape;
    shape.make(Sent(-40, -30, 1).list, Body);
    int looks = 0;
    Tally auras, acts, bursts, entrances;
    std::string silent, small, behind;
    int gaps = 0;
    const auto file = [&](const std::string& name) { return folder.empty() ? folder : folder + "/" + name; };
    for (int affix = 1; affix < 64; affix++)
    {
        if (!AffixLook::Of(affix)) continue;
        looks++;
        SpriteTrail trail;
        Tally t;
        const int frames = 240;     // 4 seconds
        for (int i = 0; i < frames; i++) Look(shape, {1000 + i / 60.0, affix, 1, -1, -1, 0, -1}, trail, t, i == 100 ? file("aura" + std::to_string(affix)) : "");
        if (t.empty > frames * 2 / 3) silent += " " + std::to_string(affix);
        if (affix == LegendAuras::Reshiram) gaps = t.gaps;      // (its fire always has a lowest row)
        if (!t.before) behind += " " + std::to_string(affix);
        auras.covers += t.covers; auras.off += t.off; auras.colours += t.colours; auras.clipped += t.clipped; auras.slowest = std::max(auras.slowest, t.slowest);
        for (int i = 0; i < 78; i++) Look(shape, {1004 + i / 60.0, affix, 1, 9, i / 60.0, 0, -1}, trail, acts, i == 12 ? file("act" + std::to_string(affix)) : "");
        // it comes on: more of it than when it has settled
        Tally burst;
        const int coming = int(AffixGlow::WakeTime * 60);
        for (int i = 0; i < coming; i++)
            Look(shape, {1006 + i / 60.0, affix, 1, i / 60.0, i / 60.0, 0, -1}, trail, burst, i % 15 == 9 ? file("burst" + std::to_string(affix) + "_" + std::to_string(100 + i)) : "");
        if (burst.pixels / coming < t.pixels / frames * 5 / 4) small += " " + std::to_string(affix);
        bursts.covers += burst.covers; bursts.off += burst.off; bursts.colours += burst.colours; bursts.clipped += burst.clipped; bursts.slowest = std::max(bursts.slowest, burst.slowest);
    }
    Check(small.empty(), ("every aura comes on with a burst" + small).c_str());
    Check(!bursts.covers && !bursts.off && !bursts.colours && !bursts.clipped, "... drawn within the same bounds");
    Check(looks == 24, "24 legendaries have a look");
    Check(silent.empty(), ("every aura shows most of the time" + silent).c_str());
    Check(behind == " " + std::to_string(LegendAuras::Dialga), ("every aura passes before the Pokemon too, but Dialga's, which stands behind:" + behind).c_str());
    Check(gaps == 0, "a wall of fire has every column");
    Check(auras.covers == 0 && acts.covers == 0, "what goes round the Pokemon never covers it");
    Check(auras.off == 0 && acts.off == 0, "what goes on it stays on it");
    Check(!auras.colours && !acts.colours && !auras.clipped && !acts.clipped, "each picture has its colours and its pixels");
    for (int tier = 1; tier <= 4; tier++)
    {
        SpriteTrail trail;
        const int frames = int(AffixGlow::EntranceTime(tier) * 60);
        for (int i = 0; i < frames; i++)
            Look(shape, {1000 + i / 60.0, 0, 0, -1, -1, tier, i / 60.0}, trail, entrances, i % 12 == 6 ? file("tier" + std::to_string(tier) + "_" + std::to_string(100 + i)) : "");
    }
    Check(!entrances.covers && !entrances.off && !entrances.colours && !entrances.clipped, "the entrances too");
    std::printf("slowest: aura %.2f ms, burst %.2f ms, act %.2f ms, entrance %.2f ms\n", auras.slowest, bursts.slowest, acts.slowest, entrances.slowest);

    SpriteTrail trail;
    static AffixGlow::Picture around, on;
    AffixGlow::Draw(shape, {}, trail, {}, around, on);
    Check(around.used.empty() && on.used.empty(), "a Pokemon with nothing to show: nothing");
}

// A Pokemon of a few pixels and one that nearly fills the canvas
void Sizes()
{
    static SpriteShape shape;
    const int sizes[][2] = {{6, 6}, {190, 150}};
    for (const auto& size : sizes)
    {
        shape.make(Sent(-95, -75, 1, size[0], size[1]).list, Oval(size[0], size[1]));
        std::string nothing, wrong;
        for (int affix = 1; affix < 64; affix++)
        {
            if (!AffixLook::Of(affix)) continue;
            SpriteTrail trail;
            Tally t;
            for (int i = 0; i < 90; i++) Look(shape, {1000 + i / 30.0, affix, 1, 9, -1, 0, -1}, trail, t, "");
            const int settled = t.pixels + t.before;    // (before the burst, which draws its own; a very wide Pokemon's ring only passes before it)
            for (int i = 0; i < 90; i++) Look(shape, {1000 + i / 30.0, affix, 1, i / 30.0, i / 30.0, 0, -1}, trail, t, "");
            if (!settled) nothing += " " + std::to_string(affix);
            if (t.covers || t.off || t.colours || t.clipped) wrong += " " + std::to_string(affix);
        }
        const std::string of = " on a Pokemon of " + std::to_string(size[0]) + " x " + std::to_string(size[1]) + " pixels";
        Check(nothing.empty(), ("every aura shows" + of + nothing).c_str());
        Check(wrong.empty(), ("... within its bounds" + wrong).c_str());
    }
}

// Four large Pokemon with auras at once, one of which comes on: their pictures' real sizes. (With five or six
// more is left out: Duotone's docs/BATTLE_ENGINE.md.)
void Crowd()
{
    static SpriteShape shape;
    static AffixGlow::Picture around, on;
    shape.make(Sent(-48, -48, 1, 96, 96).list, Oval(96, 96));
    std::vector<int> affixes;
    for (int affix = 1; affix < 64; affix++) if (AffixLook::Of(affix)) affixes.push_back(affix);
    int frames = 0, crowded = 0;
    for (size_t first = 0; first < affixes.size(); first++)
    {
        SpriteTrail trails[4];
        for (int i = 0; i < 40; i++, frames++)
        {
            std::vector<PictureSheet::Picture> all;
            for (size_t k = 0; k < 4; k++)
            {
                AffixGlow::Draw(shape, {1000 + i / 20.0 + double(k), affixes[(first + k * 6) % affixes.size()], 1, k ? 9 : i / 20.0, k ? -1 : i / 20.0, 0, -1}, trails[k], {}, around, on);
                for (const auto* p : {&around, &on}) if (!p->used.empty()) all.push_back({p->used.w() + 1, p->used.h() + 1});
            }
            PictureSheet::Place(all);
            crowded += std::any_of(all.begin(), all.end(), [](const auto& p) { return !p.placed; });
        }
    }
    Check(crowded * 100 < frames, ("four large Pokemon's auras fit on the sheet in nearly every frame: not in " + std::to_string(crowded) + " of " + std::to_string(frames)).c_str());
}

void Sheet()
{
    // Six pictures of three large Pokemon coming out at once, in the order they are drawn, with three auras
    std::vector<PictureSheet::Picture> all {{150, 120}, {96, 80}, {110, 128}, {90, 96}, {140, 110}, {80, 70}, {100, 100}, {96, 90}, {60, 70}};
    PictureSheet::Place(all);
    bool room = true, apart = true;
    for (size_t i = 0; i < all.size(); i++)
    {
        const auto& a = all[i];
        room = room && a.placed && a.x + a.w <= PictureSheet::Wide && a.y + a.h <= PictureSheet::High;
        for (size_t k = 0; k < i; k++)
        {
            const auto& b = all[k];
            apart = apart && (a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y);
        }
    }
    Check(room && apart, "the pictures of three large Pokemon and three auras all fit, none over another");
    std::vector<PictureSheet::Picture> full {{300, 60}, {400, 200}, {400, 100}};
    PictureSheet::Place(full);
    Check(full[1].placed && !full[2].placed, "too much: the highest one stays");
}

}

int main(int argc, char** argv)
{
    // (on a thread of its own, whose stack is as small as the emulator thread's)
    std::thread([&] {
        Shapes();
        Room();
        Sheet();
        Effects(argc > 1 ? argv[1] : "");
        Sizes();
        Crowd();
    }).join();
    std::printf("%d failed\n", failed);
    return failed;
}
