/*
    Duotone: the sun's casters' unit tests (SunCasters.h; Duotone docs/WORLD_EFFECTS.md "Sun shadows"):
      - what counts as a shadow the game painted, and is taken out of its picture: a dark see-through
        picture on the ground, whole or cut by the picture's edge, with solid roots in it or not;
      - what never does: the same upright, facing the camera at any angle it looks down, bright (water,
        glass, snow), solid, or too faint;
      - what casts, and how: a person stood up at their feet, a card down to its foot and no further;
      - what lies on the ground and so casts none: snow, tracks, foam; not the same hung higher;
      - people where the ground is drawn lower than they walk: the shadow at the feet as seen, not in a hop;
      - a board over a roof, down to it; not a gate, a bridge or a sign on posts, on level ground or a hill;
      - people alone, for a room's shadows: their feet and their size, the disc that is theirs, and which polygons of the picture they are;
      - all of these close to each limit, on both sides of it.
    A made camera and a few bytes of texture memory: no game, no GPU.

        cmake --build <build> --target duotone-suncasters-tests && <build>/duotone-suncasters-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "SunCasters.h"

using namespace melonDS;
using Paint = SunCasters::Paint;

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

// Texture memory: 8 x 8 pictures, one after the other; palettes of 16 bytes and more.
struct Memory : TextureMemory
{
    std::vector<u8> texels;
    std::vector<u16> colours;

    void Read(u32 at, u8* to, u32 bytes) const override { for (u32 i = 0; i < bytes; i++) to[i] = at + i < texels.size() ? texels[at + i] : 0; }
    u16 Colour(u32 at) const override { return at / 2 < colours.size() ? colours[at / 2] : 0; }

    // A picture's TexParam: 8 x 8, a byte a texel (A3I5: 1, A5I3: 6, 256 colours: 4), `texel(x, y)`.
    u32 add(int format, const std::function<u8(int, int)>& texel, bool firstClear = false)
    {
        const u32 at = u32(texels.size());
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) texels.push_back(texel(x, y));
        return at >> 3 | u32(format) << 26 | u32(firstClear) << 29;
    }
};
constexpr int A3I5 = 1, I2 = 2, I4 = 3, I8 = 4, A5I3 = 6;
constexpr u32 Solid = 31 << 16;     // a polygon's Attr: its alpha
enum { Black, White, Brown };       // the palette's colours

u8 ThroughTexel(int alpha3, int index) { return u8(alpha3 << 5 | index); }      // A3I5

// The field's camera, looking down `degrees` at the origin from the south.
struct Camera
{
    GPU3D::Scene scene;

    // ... turned about it `turned` degrees, counter-clockwise from above
    explicit Camera(float degrees, float turned = 0)
    {
        const float r = degrees * 3.14159265f / 180, t = turned * 3.14159265f / 180, far = 400;
        const auto put = [](s32 to[3], float x, float y, float z) { to[0] = s32(std::lround(x * 4096)); to[1] = s32(std::lround(y * 4096)); to[2] = s32(std::lround(z * 4096)); };
        put(scene.Camera.Eye, far * std::cos(r) * std::sin(t), far * std::sin(r), far * std::cos(r) * std::cos(t));
        put(scene.Camera.Target, 0, 0, 0);
        put(scene.Camera.Up, 0, 1, 0);
        scene.Projection[0] = 4 * 4096;
        scene.Projection[5] = 5 * 4096;
        scene.Projection[10] = -4096;
        scene.Projection[11] = -4096;
        scene.Projection[14] = -4096;
    }

    // Where the game's matrices put a point of the world (x, y, z of the clip space, w).
    void clip(WorldVec at, s32 to[4]) const
    {
        const ScenePlaces view(scene);
        const WorldVec from = at - view.Eye;
        const float away = -Dot(from, view.Back);
        const float c[4] = {Dot(from, view.Right) * view.ScaleX, Dot(from, view.Up) * view.ScaleY, 0, away};
        for (int i = 0; i < 4; i++) to[i] = s32(std::lround(c[i] * 4096));
    }

    GPU3D::SentPolygon polygon(const std::vector<WorldVec>& corners, u32 attr, u32 texParam, u32 texPalette = 0) const
    {
        GPU3D::SentPolygon p {attr, texParam, texPalette, u32(corners.size())};
        for (size_t i = 0; i < corners.size(); i++) clip(corners[i], p.Position[i]);
        return p;
    }
};

std::vector<WorldVec> Ground(float half = 16) { return {{-half, 0, -half}, {-half, 0, half}, {half, 0, half}, {half, 0, -half}}; }
std::vector<WorldVec> Upright() { return {{-16, 32, 0}, {-16, 0, 0}, {16, 0, 0}, {16, 32, 0}}; }
std::vector<WorldVec> Raised(std::vector<WorldVec> corners, float by) { for (WorldVec& at : corners) at.y += by; return corners; }
// a square that comes down to the south, so many degrees from level
std::vector<WorldVec> Tilted(float half, float degrees, WorldVec middle)
{
    const float r = degrees * 3.14159265f / 180, y = half * std::sin(r), z = half * std::cos(r);
    return {middle + WorldVec {-half, y, -z}, middle + WorldVec {-half, -y, z}, middle + WorldVec {half, -y, z}, middle + WorldVec {half, y, -z}};
}
// a picture that faces the camera, its feet on the ground at the origin
std::vector<WorldVec> Facing(const Camera& camera)
{
    const ScenePlaces view(camera.scene);
    const WorldVec up = view.Up * 32, east = view.Right * 8, west = view.Right * -8;
    return {west + up, west, east, east + up};
}

Paint Asked(const Memory& memory, const Camera& camera, const std::vector<WorldVec>& corners, u32 attr, u32 texParam, u32 texPalette = 0)
{
    SunCasters casters;
    casters.Begin(memory, camera.scene);
    const GPU3D::SentPolygon p = camera.polygon(corners, attr, texParam, texPalette);
    const s32* const three[3] = {p.Position[0], p.Position[1], p.Position[2]};
    return casters.Painted(p.Attr, p.TexParam, p.TexPalette, three);
}

struct Pictures : Memory
{
    u32 shadow, faint, white, roots, mostlySolid, solidDark, window, card, four, sixteen, snow, tracks, veil, quarter, less;

    Pictures()
    {
        colours = {0x0000, 0x7FFF, 0x0CC8};
        // palette 1 of a 4-colour picture is colours 4-7, of a 16-colour one 8-23: one dark in each,
        // and bright wherever another step or another count of bits a texel would look
        colours.resize(256, 0x7FFF);
        colours[4 + 1] = colours[8 + 5] = 0x0000;
        const auto disc = [](int x, int y) { return (x - 3.5f) * (x - 3.5f) + (y - 3.5f) * (y - 3.5f) < 12; };
        shadow = add(A3I5, [&](int x, int y) { return disc(x, y) ? ThroughTexel(3, Black) : 0; });
        white = add(A3I5, [&](int x, int y) { return disc(x, y) ? ThroughTexel(3, White) : 0; });
        roots = add(A3I5, [&](int x, int y) { return x == 4 && y < 5 ? ThroughTexel(7, Brown) : disc(x, y) ? ThroughTexel(3, Black) : 0; });
        mostlySolid = add(A3I5, [&](int x, int) { return x < 5 ? ThroughTexel(7, Black) : ThroughTexel(3, Black); });
        faint = add(A5I3, [&](int, int) { return u8(1 << 3 | Black); });
        solidDark = add(I8, [](int, int) { return u8(Brown); });
        window = add(I8, [](int x, int y) { return u8((x == 2 || x == 3) && y >= 2 && y < 6 ? 0 : Brown); }, true);     // a wall's window: an eighth cut out
        four = add(I2, [](int, int) { return u8(0x55); });          // (colour 1 throughout)
        sixteen = add(I4, [](int, int) { return u8(0x55); });       // (colour 5 throughout)
        snow = add(A3I5, [&](int x, int y) { return ThroughTexel(x > 2 && x < 5 && y > 2 && y < 5 ? 7 : disc(x, y) ? 4 : 0, White); });
        tracks = add(I8, [](int x, int) { return u8(x == 2 || x == 6 ? Brown : 0); }, true);
        veil = add(A3I5, [](int, int) { return ThroughTexel(4, White); });
        quarter = add(I8, [](int x, int) { return u8(x == 2 ? 0 : Brown); }, true);     // (every second texel is looked at: 4 of 16)
        less = add(I8, [](int x, int y) { return u8(x == 2 && y > 0 ? 0 : Brown); }, true);     // (3 of 16)
        card = add(I8, [&](int x, int y) { return u8(disc(x, y) ? Brown : 0); }, true);
    }
};

void painted()
{
    const Pictures m;
    for (float down : {20.0f, 35.0f, 45.0f, 60.0f, 70.0f})
    {
        const Camera camera(down);
        const std::string at = " (camera " + std::to_string(int(down)) + " degrees down)";
        check(Asked(m, camera, Ground(), Solid, m.shadow) == Paint::Shadow, "dark and see-through on the ground: a shadow" + at);
        check(Asked(m, camera, Ground(), Solid, m.roots) == Paint::ShadowAndSolid, "a tree's roots and its shadow in one picture" + at);
        check(Asked(m, camera, Facing(camera), Solid, m.shadow) == Paint::None, "the same facing the camera: smoke, a silhouette" + at);
        check(Asked(m, camera, Upright(), Solid, m.shadow) == Paint::None, "the same upright" + at);
        check(Asked(m, camera, Ground(), Solid, m.white) == Paint::None, "bright: water, glass, snow" + at);
        check(Asked(m, camera, Ground(), Solid, m.solidDark) == Paint::None, "dark and solid: ground" + at);
    }
    const Camera camera(45);
    check(Asked(m, camera, Ground(), Solid, m.mostlySolid) == Paint::None, "solid for the most part: a thing with an edge");
    check(Asked(m, camera, Ground(), 12 << 16, m.solidDark) == Paint::Shadow, "a plain dark picture on a see-through polygon");
    check(Asked(m, camera, Ground(), 28 << 16, m.solidDark) == Paint::None, "... hardly see-through");
    check(Asked(m, camera, Ground(), 26 << 16, m.roots) == Paint::None, "roots on a see-through polygon: no part of it is drawn as solid");
    check(Asked(m, camera, Ground(), Solid, m.faint) == Paint::None, "the faintest cards are left alone");
    const std::vector<WorldVec> slope = {{-16, 16, -16}, {-16, 0, 16}, {16, 0, 16}, {16, 16, -16}};
    check(Asked(m, camera, slope, Solid, m.shadow) == Paint::Shadow, "a shadow on a slope");
    // (not at 45 degrees down: that camera faces this stair squarely, docs "Sun shadows")
    const std::vector<WorldVec> stair = {{-16, 32, -16}, {-16, 0, 16}, {16, 0, 16}, {16, 32, -16}};
    check(Asked(m, Camera(53), stair, Solid, m.shadow) == Paint::Shadow, "a shadow on the steepest stair, 45 degrees");
    check(Asked(m, camera, Ground(), 12 << 16, m.four, 1) == Paint::Shadow, "a dark 4-colour picture");
    check(Asked(m, camera, Ground(), 12 << 16, m.four, 2) == Paint::None, "... with a bright palette");
    check(Asked(m, camera, Ground(), 12 << 16, m.sixteen, 1) == Paint::Shadow, "a dark 16-colour picture");
    check(Asked(m, camera, Ground(), 12 << 16, m.sixteen, 2) == Paint::None, "... with a bright palette");
}

// The renderer's polygons have the corners the DS's clipping made.
void cut()
{
    const Pictures m;
    const Camera camera(45);
    SunCasters casters;
    casters.Begin(m, camera.scene);
    const std::vector<WorldVec> corners = {{-16, 0, -4}, {-7, 0, 16}, {16, 0, 16}, {16, 0, -16}, {-10, 0, -16}};
    std::vector<Vertex> vertices(corners.size());
    Polygon p {};
    p.Attr = Solid;
    p.TexParam = m.shadow;
    p.NumVertices = u32(corners.size());
    for (size_t i = 0; i < corners.size(); i++)
    {
        camera.clip(corners[i], vertices[i].Position);
        p.Vertices[i] = &vertices[i];
    }
    check(casters.Painted(p) == Paint::Shadow, "a shadow cut by the picture's edge");
    p.NumVertices = 2;
    check(casters.Painted(p) == Paint::None, "a line is none");
}

bool Near(float a, float b) { return std::abs(a - b) < 0.1f; }

void casters()
{
    const Pictures m;
    const Camera camera(45);
    SunCasters casters;
    SurfaceKinds kinds;
    kinds.Begin(m);
    const auto gather = [&](const std::vector<GPU3D::SentPolygon>& sent) { casters.Begin(m, camera.scene); return casters.Gather(sent, kinds); };

    check(gather({camera.polygon(Ground(), Solid, m.shadow)}).empty(), "a painted shadow casts none");
    check(gather({camera.polygon(Upright(), 8 << 16, m.solidDark)}).empty(), "glass casts none");
    std::vector<SunCasters::Corner> c = gather({camera.polygon(Upright(), Solid, m.solidDark)});
    check(c.size() == 6, "a wall: two triangles (" + std::to_string(c.size()) + " corners)");
    for (const SunCasters::Corner& k : c) check(Near(k.Shades, k.World.y), "a wall shades all that is below it");
    check(!c.empty() && Near(c[0].World.x, -16) && Near(c[0].World.y, 32) && Near(c[0].World.z, 0), "it stands where it stood in the world");
    for (const SunCasters::Corner& k : gather({camera.polygon(Upright(), Solid, m.window)})) check(Near(k.Shades, k.World.y), "a wall with a window is no card");

    float low = 1e9f, high = -1e9f, north = 1e9f, south = -1e9f;
    for (const SunCasters::Corner& k : gather({camera.polygon(Facing(camera), Solid, m.solidDark)}))
    {
        low = std::min(low, k.World.y); high = std::max(high, k.World.y);
        north = std::min(north, k.World.z); south = std::max(south, k.World.z);
    }
    check(Near(north, south) && Near(high - low, 32), "a person leaning back to the camera is stood up, as tall as drawn");
    check(low < 0 && low > -8 && south < 0 && south > -8, "... at their feet (" + std::to_string(low) + ", " + std::to_string(south) + ")");

    const std::vector<WorldVec> crown = {{-8, 24, -8}, {-8, 24, 8}, {8, 24, 8}, {8, 24, -8}};
    for (const SunCasters::Corner& k : gather({camera.polygon(Upright(), Solid, m.card)})) check(k.Shades <= 8.1f, "an upright card shades what lies at its foot");
    c = gather({camera.polygon(Upright(), Solid, m.card), camera.polygon(crown, Solid, m.card)});
    check(c.size() == 12, "a tree: its upright card and a layer of its crown");
    for (const SunCasters::Corner& k : c) check(k.Shades <= 8.1f, "a crown's layer has the foot of the card it hangs on");
    for (const SunCasters::Corner& k : gather({camera.polygon(crown, Solid, m.card)})) check(Near(k.Shades, 24), "a flat card alone: its own height");

    // the DS shows the picture again: nothing is worked out twice, and a new one starts afresh
    casters.Begin(m, camera.scene);
    check(casters.Gather({camera.polygon(Upright(), Solid, m.solidDark)}, kinds).size() == 6 && casters.Gather({}, kinds).size() == 6, "the same picture again keeps its casters");
    casters.Begin(m, camera.scene);
    check(casters.Gather({}, kinds).empty(), "a new one has its own");

    const DsPicture picture(m.solidDark);
    std::vector<u8> texels(picture.Bytes());
    m.Read(picture.At, texels.data(), picture.Bytes());
    kinds.Add(m.solidDark, SurfaceKinds::LookOf(picture, texels, [&](u32 i) { return m.Colour(picture.PaletteAt(0) + i * 2); }), 1);
    kinds.Begin(m);
    check(gather({camera.polygon(Upright(), Solid, m.solidDark)}).empty(), "water casts none");
    check(gather({camera.polygon(Upright(), Solid, m.window)}).size() == 6, "... what is beside it does");
}

Polygon Of(const Camera& camera, const std::vector<WorldVec>& corners, std::vector<Vertex>& vertices)
{
    vertices.assign(corners.size(), {});
    Polygon p {};
    p.NumVertices = u32(corners.size());
    for (size_t i = 0; i < corners.size(); i++)
    {
        camera.clip(corners[i], vertices[i].Position);
        p.Vertices[i] = &vertices[i];
    }
    p.Whole.Count = p.NumVertices;
    for (u32 i = 0; i < p.Whole.Count; i++) std::copy_n(vertices[i].Position, 4, p.Whole.At[i]);
    return p;
}

void people()
{
    const Pictures m;
    SurfaceKinds kinds;
    kinds.Begin(m);
    for (const float turned : {0.0f, 30.0f})
    {
        const Camera camera(50, turned);
        const ScenePlaces view(camera.scene);
        SunCasters casters;
        casters.Begin(m, camera.scene);
        const std::vector<SunCasters::Person>& all = casters.People({camera.polygon(Upright(), Solid, m.solidDark), camera.polygon(Ground(), Solid, m.solidDark),
            camera.polygon(Facing(camera), Solid, m.solidDark)}, kinds);
        check(all.size() == 1, "of a wall, the floor and a person: the person alone (" + std::to_string(all.size()) + ")");
        if (all.size() != 1) continue;
        const SunCasters::Person& person = all[0];
        check(person.Count == 4 && Near(person.Feet.y, 0) && Near(Dot(person.Feet, person.Feet), 9), "their feet are on the floor, where they are seen (a picture has 3 units below them)");
        float west = 1e9f, east = -1e9f, low = 1e9f, high = -1e9f;
        for (const SunCasters::Person::Corner& k : person.Corners)
        {
            west = std::min(west, k.Across);
            east = std::max(east, k.Across);
            low = std::min(low, k.Up);
            high = std::max(high, k.Up);
        }
        check(Near(west, -8) && Near(east, 8), "as wide as drawn, the feet in the middle (" + std::to_string(west) + " to " + std::to_string(east) + ")");
        check(Near(low, -3) && Near(high, 29), "as tall as drawn, from the feet up (" + std::to_string(low) + " to " + std::to_string(high) + ")");
        std::vector<WorldVec> small = Facing(camera);
        for (WorldVec& at : small) at = at * 0.7f;
        check(casters.People({}, kinds).size() == 1, "(asked again for the same picture: the same)");
        SunCasters little;
        little.Begin(m, camera.scene);
        check(little.People({camera.polygon(small, Solid, m.solidDark)}, kinds).empty(), "what is smaller than any of them is no person");
        // the disc under them, a little before their feet as a follower's is: theirs; one a tile away isn't
        std::vector<Vertex> disc;
        for (const auto& [z, theirs] : {std::pair {0.0f, true}, {2.0f, true}, {12.0f, false}})
        {
            std::vector<WorldVec> at = Raised(Ground(8), 1);
            for (WorldVec& corner : at) corner.z += z;
            const std::vector<GPU3D::SentPolygon> scene = {camera.polygon(Ground(), Solid, m.solidDark), camera.polygon(at, Solid, m.shadow), camera.polygon(Facing(camera), Solid, m.solidDark)};
            SunCasters under;
            under.Begin(m, camera.scene);
            Polygon p = Of(camera, at, disc);
            p.Attr = Solid;
            p.TexParam = m.shadow;
            check(under.UnderPerson(p, scene, kinds) == theirs, "a disc " + std::to_string(z) + " before their feet is " + (theirs ? "theirs" : "another's"));
        }
        std::vector<Vertex> kept;
        check(casters.Stands(Of(camera, Facing(camera), kept)), "a person stands");
        check(!casters.Stands(Of(camera, Upright(), kept)) && !casters.Stands(Of(camera, Ground(), kept)), "a wall, the floor don't");
        std::vector<WorldVec> large = Facing(camera);
        for (WorldVec& at : large) at = at * 10;
        check(!casters.Stands(Of(camera, large, kept)), "nor what is far too large");
        check(!casters.Stands(Of(camera, {{0, 0, 0}, {8, 0, 0}}, kept)), "nor a line");
        // cut by the picture's edge, a person's picture may be left as a sliver that seems to face anywhere: the whole one counts
        Polygon cut = Of(camera, Facing(camera), kept);
        std::copy_n(kept[0].Position, 4, kept[1].Position);
        check(casters.Stands(cut), "a person whom the picture's edge cuts stands");
        // a globe's side, just as it faces the camera
        const std::vector<WorldVec> card = Facing(camera);
        std::vector<WorldVec> side = card;
        const WorldVec in = (card[2] - card[1]) * 0.15f;
        side[1] = side[1] + in;
        side[2] = side[2] - in;
        check(!casters.Stands(Of(camera, side, kept)), "a side that narrows is no person");
        check(!casters.Stands(Of(camera, {card[0], card[1], card[2]}, kept)), "nor is one with three corners");
        SunCasters globe;
        globe.Begin(m, camera.scene);
        check(globe.People({camera.polygon(side, Solid, m.solidDark)}, kinds).empty(), "... and it has no shadow");
    }
}

// Sheets on the ground, over a solid square of it (6 corners).
void sheets()
{
    const Pictures m;
    const Camera camera(53);
    SurfaceKinds kinds;
    kinds.Begin(m);
    const std::vector<WorldVec> slope = {{-16, 16, -16}, {-16, 0, 16}, {16, 0, 16}, {16, 16, -16}};
    // the corners that cast, of `sheet` over a floor
    const auto corners = [&](const std::vector<WorldVec>& floor, const std::vector<WorldVec>& sheet, u32 picture, u32 floorPicture) {
        SunCasters casters;
        casters.Begin(m, camera.scene);
        return casters.Gather({camera.polygon(sheet, Solid, picture), camera.polygon(floor, Solid, floorPicture)}, kinds).size();
    };
    const auto over = [&](float height, u32 picture) { return corners(Ground(64), Raised(Ground(), height), picture, m.solidDark); };

    for (float height : {0.0f, 2.0f, 4.0f, 8.0f})
    {
        const std::string at = " " + std::to_string(height) + " over the ground";
        check(over(height, m.snow) == 6, "snow" + at + " casts none");
        check(over(height, m.tracks) == 6, "tracks" + at + " cast none");
        check(over(height, m.solidDark) == 12, "a slab" + at + " casts");
        check(over(height, m.window) == 12, "... with a small hole in it too");
    }
    check(over(9, m.snow) == 12 && over(9, m.tracks) == 12, "the same hung higher casts: a rail, an awning, a crown's layer");
    check(corners(Ground(64), Upright(), m.tracks, m.solidDark) == 12, "a fence on the ground casts");
    check(corners(Ground(64), Facing(camera), m.tracks, m.solidDark) == 12, "a person on the ground casts");
    check(corners(Raised(Ground(64), 40), Ground(), m.snow, m.solidDark) == 12, "a floor overhead is none it lies on");
    check(corners(slope, Raised(slope, 4), m.snow, m.solidDark) == 6, "snow on a roof casts none");
    check(over(4, m.veil) == 6, "see-through all over, clear nowhere: it casts none");
    check(over(4, m.quarter) == 6 && over(4, m.less) == 12, "a quarter of it cut out: it casts none; a little less: it casts");
    check(corners(Ground(64), Tilted(8, 15, {0, 4, 0}), m.snow, m.solidDark) == 6, "a drift, 15 degrees off the ground's slope, casts none");
    check(corners(Ground(64), Tilted(8, 25, {0, 4, 0}), m.snow, m.solidDark) == 12, "... 25 degrees off: it casts");
    const std::vector<WorldVec> steep = {{-16, 32, -16}, {-16, 0, 16}, {16, 0, 16}, {16, 32, -16}};
    check(corners(steep, Raised(Ground(8), 18), m.tracks, m.solidDark) == 12, "a level grating out of a steep slope casts");
    check(corners(Raised(Ground(), 1000), Raised(Ground(), 4), m.snow, m.solidDark) == 12, "nothing under it: it casts");

    SunCasters casters;
    casters.Begin(m, camera.scene);
    check(casters.Gather({camera.polygon(Raised(Ground(), 4), Solid, m.snow), camera.polygon(Ground(64), 8 << 16, m.solidDark)}, kinds).size() == 6, "over glass it casts");
    // (a picture that faces this camera is 37 degrees from level: the sheet lies nearly as it does)
    const WorldVec middle = ScenePlaces(camera.scene).Up * 16;
    check(corners(Facing(camera), Tilted(4, 27, middle + WorldVec {0, 4, 0}), m.snow, m.solidDark) == 12, "over a person it casts");

    // the next picture has another texture at the same address
    Pictures next = m;
    std::fill(next.texels.begin(), next.texels.end(), u8(Brown));
    const auto cast = [&](const TextureMemory& memory) {
        casters.Begin(memory, camera.scene);
        return casters.Gather({camera.polygon(Raised(Ground(), 4), Solid, m.tracks), camera.polygon(Ground(64), Solid, m.solidDark)}, kinds).size();
    };
    check(cast(m) == 6 && cast(next) == 12 && cast(m) == 6, "a texture's holes are looked for again in each picture");

    // foam on water: the water's own picture is as see-through as the foam
    check(corners(Ground(64), Raised(Ground(), 4), m.snow, m.white) == 12, "over something see-through it casts");
    const DsPicture picture(m.white);
    std::vector<u8> texels(picture.Bytes());
    m.Read(picture.At, texels.data(), picture.Bytes());
    kinds.Add(m.white, SurfaceKinds::LookOf(picture, texels, [&](u32 i) { return m.Colour(picture.PaletteAt(0) + i * 2); }), 1);
    kinds.Begin(m);
    check(corners(Ground(64), Raised(Ground(), 4), m.snow, m.white) == 0, "... unless that is water");
}

// People on ground the game draws lower than they walk on it (Castelia): their shadow starts where
// their feet are seen, whichever way the camera is turned.
void lowGround()
{
    const Pictures m;
    SurfaceKinds kinds;
    kinds.Begin(m);
    using Sent = std::vector<GPU3D::SentPolygon>;
    const auto same = [](WorldVec a, WorldVec b) { return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.z, b.z); };
    const auto moved = [](std::vector<WorldVec> corners, WorldVec by) { for (WorldVec& at : corners) at = at + by; return corners; };
    // the corners of the last thing sent, a square, as it casts
    const auto last = [&](SunCasters& casters, const Camera& camera, const Sent& sent) {
        casters.Begin(m, camera.scene);
        const std::vector<SunCasters::Corner>& c = casters.Gather(sent, kinds);
        check(c.size() >= 6, "the last thing sent casts");
        return c.size() < 6 ? std::vector<SunCasters::Corner>(6) : std::vector<SunCasters::Corner>(c.end() - 6, c.end());
    };

    for (const Camera& camera : {Camera(53), Camera(20, 45), Camera(20, 90), Camera(35, -120)})
    {
        const ScenePlaces view(camera.scene);
        const std::string turned = " (turned to " + std::to_string(view.Back.x) + ", " + std::to_string(view.Back.z) + ")";
        const auto ground = [&](float height, float half = 64) { return camera.polygon(Raised(Ground(half), height), Solid, m.solidDark); };
        const auto person = [&](float up) { return camera.polygon(Raised(Facing(camera), up), Solid, m.solidDark); };
        // a disc 16 wide (or `half` * 2), turned as the camera is
        const auto disc = [&](float height, WorldVec by = {}, float half = 8) {
            const WorldVec e = view.Right * half, n = Cross({0, 1, 0}, view.Right) * half;
            return camera.polygon(moved({n - e, WorldVec {} - n - e, e - n, e + n}, by + WorldVec {0, height, 0}), Solid, m.shadow);
        };
        // the middle of the edge the last one stands on
        const auto foot = [&](const Sent& sent) {
            SunCasters casters;
            const auto c = last(casters, camera, sent);
            return (c[1].World + c[2].World) * 0.5f;    // (Facing's corners 1 and 2)
        };
        const auto slid = [&](float down) { return view.Eye * (-down / view.Eye.y); };     // (the look at the origin, `down` lower)

        SunCasters stood;
        const auto c = last(stood, camera, {ground(0), person(0)});
        const WorldVec usual = foot({ground(0), person(0)}), across = c[2].World - c[1].World, tall = c[0].World - c[1].World;
        check(same(across, view.Right * 16) && same(tall, {0, 32, 0}), "a person stands upright and square to the camera" + turned);
        check(same(usual, Cross({0, 1, 0}, view.Right) * 3 - WorldVec {0, 3, 0}), "... at their feet" + turned);
        check(same(foot({ground(0), disc(1), person(0)}), usual), "level ground: with a disc as without" + turned);
        for (float down : {2.0f, 10.0f, 15.0f})
        {
            const std::string by = ", " + std::to_string(down) + " lower" + turned;
            check(same(foot({ground(-down), person(0)}), usual + slid(down)), "the shadow starts where the feet are seen" + by);
            check(same(foot({ground(-down), disc(1), person(0)}), usual + slid(down)), "... with a disc too" + by);
        }
        check(same(foot({ground(-16), person(0)}), usual), "a storey below: they stay where they are" + turned);
        check(same(foot({ground(2), person(0)}), usual), "feet that dip into the ground stay" + turned);
        check(same(foot({ground(-8), ground(2), person(0)}), usual), "... with a floor below it too" + turned);

        const WorldVec up {0, 8, 0};
        const auto slidUp = [&](float down) { const WorldVec look = up - view.Eye; return look * (down / -look.y); };
        check(same(foot({ground(0), disc(1), person(8)}), usual + up), "a hop, the disc on the ground: the shadow stays down there" + turned);
        check(same(foot({ground(-10), disc(1), person(8)}), usual + up + slidUp(10)), "a hop over low ground: down by the ground's depth alone" + turned);
        check(same(foot({ground(-10), ground(4, 12), disc(1), person(8)}), usual + up + slidUp(10)), "... past the ledge they hop off: its top isn't their ground" + turned);
        // whose disc it is: with it a hop stays, without it the feet are pulled down 8
        const WorldVec pulled = usual + up + slidUp(8);
        check(same(foot({ground(0), disc(1, view.Right * 0.8f), person(8)}), usual + up), "a disc 0.8 beside the feet is theirs" + turned);
        check(same(foot({ground(0), disc(1, view.Right * 2), person(8)}), pulled), "... 2 beside them it isn't" + turned);
        check(same(foot({ground(0), disc(1, {}, 9), person(8)}), pulled), "a shadow 18 wide is no disc" + turned);
        const WorldVec e = view.Right * 8, n = Cross({0, 1, 0}, view.Right) * 12, over {0, 1, 0};
        check(same(foot({ground(0), camera.polygon({over + n - e, over - n - e, over - n + e, over + n + e}, Solid, m.shadow), person(8)}), pulled), "... nor one 16 by 24" + turned);
        check(same(foot({ground(0), camera.polygon({over - n - e, over - n + e, over + n + e, over + n - e}, Solid, m.shadow), person(8)}), pulled), "... whichever side comes first" + turned);
        check(same(foot({ground(-40), disc(-39), ground(-10), disc(1), person(0)}), usual + slid(10))
              && same(foot({ground(-10), disc(1), ground(-40), disc(-39), person(0)}), usual + slid(10)), "of two discs the higher is theirs, whichever comes first" + turned);
        check(same(foot({ground(-10), disc(40), person(0)}), usual + slid(10)), "a disc over their head isn't theirs" + turned);

        SunCasters next;
        last(next, camera, {ground(0), disc(1), person(8)});
        const auto after = last(next, camera, {ground(0), person(8)});
        check(same((after[1].World + after[2].World) * 0.5f, pulled), "a picture's discs are not the next one's" + turned);

        const auto wide = [&](float half) {
            const WorldVec e = view.Right * half, high = view.Up * 40;
            SunCasters casters;
            casters.Begin(m, camera.scene);
            return casters.Gather({camera.polygon({high - e, WorldVec {} - e, e, e + high}, Solid, m.solidDark)}, kinds).size();
        };
        check(wide(60) == 6 && wide(62) == 0, "a picture 126 across that faces the camera casts, one 130 across doesn't" + turned);
    }

    // a level camera (Castelia's alley) faces the walls squarely: they cast as walls do, where they stand
    const Camera level(0);
    SunCasters alley;
    const auto wall = last(alley, level, {level.polygon({{-80, 96, 0}, {-80, 0, 0}, {80, 0, 0}, {80, 96, 0}}, Solid, m.solidDark)});
    check(same(wall[0].World, {-80, 96, 0}) && same(wall[1].World, {-80, 0, 0}) && same(wall[2].World, {80, 0, 0}), "a wide wall a level camera faces casts where it stands");

    // a camera under the feet: nothing to slide along
    const Camera below(-20);
    SunCasters casters;
    const auto c = last(casters, below, {below.polygon(Raised(Ground(64), -10), Solid, m.solidDark), below.polygon(Facing(below), Solid, m.solidDark)});
    check(std::abs(c[1].World.y) < 4, "seen from below they stay where they are");
}

// Boards over a roof that slopes south, 45 degrees, from 48 to 16 over the ground; its middle at 32.
void boards()
{
    const Pictures m;
    const Camera camera(53);
    SurfaceKinds kinds;
    kinds.Begin(m);
    const std::vector<WorldVec> roof = {{-32, 48, -16}, {-32, 16, 16}, {32, 16, 16}, {32, 48, -16}};
    const auto wide = [](float west, float east, float low, float high, float z = 0) { return std::vector<WorldVec> {{west, high, z}, {west, low, z}, {east, low, z}, {east, high, z}}; };
    const auto board = [&](float low, float high, float z = 0) { return wide(-16, 16, low, high, z); };
    // how low the thing casts from
    const auto reaches = [&](const std::vector<WorldVec>& floor, const std::vector<WorldVec>& thing, u32 picture) {
        SunCasters casters;
        casters.Begin(m, camera.scene);
        const auto corners = casters.Gather({camera.polygon(thing, Solid, picture), camera.polygon(floor, Solid, m.solidDark)}, kinds);
        float low = 1e9f;
        for (size_t i = 0; i < 6 && i < corners.size(); i++) low = std::min(low, corners[i].World.y);    // (its own come first)
        return low;
    };

    check(Near(reaches(roof, board(40, 60), m.solidDark), 32), "a board 8 over a roof reaches down to it");
    check(Near(reaches(roof, board(32, 52, 8), m.solidDark), 24), "... to where the roof is under it");
    check(Near(reaches(roof, board(40, 60), m.card), 40) && Near(reaches(roof, board(40, 60), m.snow), 40), "a railing or a net over it doesn't: the light goes through");
    check(Near(reaches(roof, board(40, 46), m.solidDark), 40), "a beam further over it than it is tall doesn't");
    check(Near(reaches(roof, board(40, 60, 40), m.solidDark), 40), "nor a board out past its edge");
    check(Near(reaches(roof, {{-16, 60, 0}, {-16, 36, 0}, {16, 44, 0}, {16, 60, 0}}, m.solidDark), 36), "nor one whose edge slopes: a gable");
    check(Near(reaches(Ground(64), board(8, 28), m.solidDark), 8), "a sign on posts over level ground: the light under it stays");
    check(Near(reaches(Ground(64), board(40, 48), m.solidDark), 40), "a gate's beam and a bridge's side: as well");

    check(Near(reaches(roof, wide(-100, 100, 40, 60), m.solidDark), 40), "a board out past both ends of the roof stays as it is");
    check(Near(reaches(roof, wide(-16, 48, 40, 60), m.solidDark), 40) && Near(reaches(roof, wide(-48, 16, 40, 60), m.solidDark), 40), "... and past one end, either");
    check(Near(reaches(Tilted(64, 20, {0, 0, 0}), board(50, 110), m.solidDark), 50), "a bridge's side high over a bank: the light under it stays");
    check(Near(reaches(Tilted(64, 17, {0, 0, 0}), board(14, 34), m.solidDark), 14), "a sign on posts on a hill: as well");

    // close to each limit, on both sides of it
    check(Near(reaches(roof, board(43, 73), m.solidDark), 32) && Near(reaches(roof, board(45, 75), m.solidDark), 45), "11 over the roof it reaches down, 13 over it doesn't");
    check(Near(reaches(roof, board(42, 53), m.solidDark), 32) && Near(reaches(roof, board(42, 51), m.solidDark), 42), "10 over it: a board 11 tall reaches down, one 9 tall doesn't");
    check(Near(reaches(Tilted(64, 20, {0, 32, 0}), board(40, 60), m.solidDark), 32), "a roof of 20 degrees: it reaches down");
    check(Near(reaches(Tilted(64, 10, {0, 32, 0}), board(40, 60), m.solidDark), 40), "ground of 10 degrees: it doesn't");
    const auto uneven = [&](float by) { return reaches(roof, {{-16, 60, 0}, {-16, 40, 0}, {16, 40 + by, 0}, {16, 60, 0}}, m.solidDark); };
    check(Near(uneven(0.5f), 31.75f) && Near(uneven(2), 40), "a lower edge off level by a half is level, by 2 it isn't");
    // (a slab is a floor itself, but by rounding the middle of its lower edge may not be on it: turned about, some aren't)
    for (int turn = 0; turn < 60; turn += 3)
    {
        const float r = turn * 3.14159265f / 180;
        std::vector<WorldVec> slab = Tilted(16, 50, {0, 0, 0});
        for (WorldVec& at : slab) at = {at.x * std::cos(r) + at.z * std::sin(r), at.y + 40, at.z * std::cos(r) - at.x * std::sin(r)};
        check(Near(reaches(Tilted(64, 20, {0, 20, 0}), slab, m.solidDark), slab[1].y), "a slab that lies over a roof isn't stretched to it, turned " + std::to_string(turn));
    }
}

bool Lies(const SunFloors& floors, WorldVec at, float height)
{
    const auto floor = floors.Under(at);
    return floor && Near(floor->Height, height);
}

void floors()
{
    SunFloors f;
    f.Clear();
    check(!f.Under({0, 0, 0}), "no floors: none");
    const std::vector<WorldVec> wide = {{-3000, 0, -3000}, {-3000, 0, 3000}, {3000, 0, 3000}, {3000, 0, -3000}};
    const std::vector<WorldVec> roof = {{-32, 48, -32}, {-32, 16, 32}, {32, 16, 32}, {32, 48, -32}};
    f.Add(wide.data(), 4);
    f.Add(roof.data(), 4);
    check(Lies(f, {0, 60, 0}, 32) && Lies(f, {0, 60, 16}, 24), "a roof, as high as it is there");
    check(Lies(f, {0, 31.5f, 0}, 32), "... a little over the place too");
    check(Lies(f, {0, 30.5f, 0}, 0), "... no more than a little");
    check(Lies(f, {0, 20, 0}, 0), "under the roof: the ground");
    check(Lies(f, {40, 60, 0}, 0) && Lies(f, {-1500, 5, 2900}, 0) && Lies(f, {2999, 5, -2999}, 0), "beside it, and far off: the ground");
    check(!f.Under({3100, 5, 0}), "past the ground's edge: none");
    const std::vector<WorldVec> corner = {{0, 8, 0}, {0, 8, 32}, {32, 8, 0}};
    f.Add(corner.data(), 3);
    check(Lies(f, {8, 10, 8}, 8) && Lies(f, {24, 10, 24}, 0), "a triangle has its own half only");
    const std::vector<WorldVec> wall = {{0, 0, 0}, {0, 64, 0}, {32, 64, 0}, {32, 0, 0}};
    f.Add(wall.data(), 4);
    check(Lies(f, {16, 64, 0}, 32), "a wall is no floor");
}
}

int main()
{
    painted();
    cut();
    casters();
    people();
    sheets();
    lowGround();
    boards();
    floors();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
