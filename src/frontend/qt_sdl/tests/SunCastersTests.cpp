/*
    Duotone: the sun's casters' unit tests (SunCasters.h; Duotone docs/WORLD_EFFECTS.md "Sun shadows"):
      - what counts as a shadow the game painted, and is taken out of its picture: a dark see-through
        picture on the ground, whole or cut by the picture's edge, with solid roots in it or not;
      - what never does: the same upright, facing the camera at any angle it looks down, bright (water,
        glass, snow), solid, or too faint;
      - what casts, and how: a person stood up at their feet, a card down to its foot and no further.
    A made camera and a few bytes of texture memory: no game, no GPU.

        cmake --build <build> --target duotone-suncasters-tests && <build>/duotone-suncasters-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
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

    explicit Camera(float degrees)
    {
        const float r = degrees * 3.14159265f / 180, far = 400;
        const auto put = [](s32 to[3], float x, float y, float z) { to[0] = s32(std::lround(x * 4096)); to[1] = s32(std::lround(y * 4096)); to[2] = s32(std::lround(z * 4096)); };
        put(scene.Camera.Eye, 0, far * std::sin(r), far * std::cos(r));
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
// a picture that faces the camera, its feet on the ground at the origin
std::vector<WorldVec> Facing(const Camera& camera)
{
    const WorldVec up = ScenePlaces(camera.scene).Up * 32;
    return {WorldVec {-8, 0, 0} + up, {-8, 0, 0}, {8, 0, 0}, WorldVec {8, 0, 0} + up};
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
    u32 shadow, faint, white, roots, mostlySolid, solidDark, window, card, four, sixteen;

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
}

int main()
{
    painted();
    cut();
    casters();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
