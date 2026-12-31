/*
    Duotone: the unit tests of who fights in a picture of a battle (BattleFighters.h; Duotone docs/BATTLE_PLACES.md):
      - which polygons are a fighter's picture, which its shadow, which neither;
      - where one of several quads stands (on the ground, in the air), how wide it is, and its place in the picture;
      - its cards: upright on its feet, none once it has nearly faded or the game gives it no shadow;
      - the mask: solid where the picture is, a new number only when something in it is another.
    A made camera and a few bytes of texture memory: no game, no GPU.

        cmake --build <build> --target duotone-battlefighters-tests && <build>/duotone-battlefighters-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "BattleFighters.h"

using namespace melonDS;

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
bool near(float a, float b) { return std::abs(a - b) < 0.02f; }

constexpr u32 Picture = 0x6e5f4800, Step = 0x800, Palette = 0x100, Shadow = 0x110;     // as the battle sends them
u32 pictureOf(int n) { return Picture + n * Step; }
u32 paletteOf(int n) { return Palette + n * 2; }

struct Memory : TextureMemory
{
    std::vector<u8> texels = std::vector<u8>(0x80000);
    void Read(u32 at, u8* to, u32 bytes) const override { std::memcpy(to, &texels[at], bytes); }
    u16 Colour(u32) const override { return 0; }
};

// The battle's camera, more or less: up, and to the side.
GPU3D::Scene Camera()
{
    GPU3D::Scene scene {};
    const float eye[3] = {5.7f, 5.2f, 17.3f}, target[3] = {0, 1.5f, 0};
    for (int i = 0; i < 3; i++)
    {
        scene.Camera.Eye[i] = s32(eye[i] * 4096);
        scene.Camera.Target[i] = s32(target[i] * 4096);
    }
    scene.Camera.Up[1] = 4096;
    scene.Projection[0] = 2 * 4096;
    scene.Projection[5] = 3 * 4096;
    scene.Projection[10] = scene.Projection[11] = scene.Projection[14] = -4096;
    return scene;
}

using Sent = std::vector<GPU3D::SentPolygon>;

// Flat on the picture as the game sends a fighter: what stands `left`..`right` and `low`..`high` from `feet`, facing the
// camera; its picture from texel (0, 0), 16 a unit.
GPU3D::SentPolygon quad(const GPU3D::Scene& scene, WorldVec feet, float left, float right, float low, float high, int n, u32 alpha = 31)
{
    const ScenePlaces view(scene);
    GPU3D::SentPolygon p {alpha << 16, pictureOf(n), paletteOf(n), 4};
    const float at[4][2] = {{left, high}, {left, low}, {right, low}, {right, high}};
    const float distance = -Dot(feet - view.Eye, view.Back);
    for (int i = 0; i < 4; i++)
    {
        const WorldVec from = feet + view.Right * at[i][0] + view.Up * at[i][1] - view.Eye;
        const float clip[4] = {Dot(from, view.Right) * view.ScaleX / distance, Dot(from, view.Up) * view.ScaleY / distance, 0, 1};
        for (int c = 0; c < 4; c++) p.Position[i][c] = s32(std::lround(clip[c] * 4096));
        p.TexCoords[i][0] = s16((at[i][0] - left) * 256);
        p.TexCoords[i][1] = s16((high - at[i][1]) * 256);
    }
    return p;
}

// The game's shadow of `n`, in perspective: on the ground from `near` away from the camera.
GPU3D::SentPolygon shadow(const GPU3D::Scene& scene, WorldVec near, int n)
{
    const ScenePlaces view(scene);
    GPU3D::SentPolygon p {15u << 16, pictureOf(n), Shadow, 4};
    const WorldVec away = Unit({-view.Back.x, 0, -view.Back.z});
    const WorldVec at[4] = {near + away * 2 - view.Right, near - view.Right, near + view.Right, near + away * 2 + view.Right};
    for (int i = 0; i < 4; i++)
    {
        const WorldVec from = at[i] - view.Eye;
        const float clip[4] = {Dot(from, view.Right) * view.ScaleX, Dot(from, view.Up) * view.ScaleY, 0, -Dot(from, view.Back)};
        for (int c = 0; c < 4; c++) p.Position[i][c] = s32(std::lround(clip[c] * 4096));
    }
    return p;
}

void whose()
{
    for (int n = 0; n < BattleFighters::Most; n++)
    {
        check(BattleFighters::Of(pictureOf(n), paletteOf(n)) == n, "a fighter's picture");
        check(BattleFighters::Of(pictureOf(n), Shadow) == -1 && BattleFighters::IsShadow(pictureOf(n), Shadow), "its shadow");
        check(!BattleFighters::IsShadow(pictureOf(n), paletteOf(n)), "a picture is no shadow");
    }
    check(BattleFighters::Of(pictureOf(1), paletteOf(2)) == -1, "with another's colours: an effect");
    check(BattleFighters::Of(pictureOf(8), paletteOf(8)) == -1 && !BattleFighters::IsShadow(pictureOf(8), Shadow), "there are eight");
    check(BattleFighters::Of(Picture - Step, Palette) == -1, "before the first");
    check(BattleFighters::Of(Picture + 1, Palette) == -1, "not where a picture begins");
    check(BattleFighters::Of(Picture ^ 7 << 26, Palette) == -1, "another format");
    check(BattleFighters::Of(Picture - (1 << 20), Palette) == -1, "another size");
}

void stands()
{
    Memory memory;
    std::fill(memory.texels.begin(), memory.texels.end(), 0x11);
    const GPU3D::Scene scene = Camera();
    const WorldVec feet {-3, 0, 2}, flying {4, 1.5f, -6}, below {4, 0, -6};
    BattleFighters s;
    const Sent bodies = {quad(scene, feet, -1, 1, 0, 1, 3), quad(scene, feet, -0.5f, 0.5f, 1, 3, 3), quad(scene, flying, -2, 2, 0, 2, 1, 20)};
    const Sent shadows = {shadow(scene, feet + WorldVec {0, 0, -0.5f}, 3), shadow(scene, below, 1)};
    s.Gather(memory, scene, bodies, shadows);
    check(s[3].Grounded && s[1].Grounded && !s[0].There && !s[2].There, "who is there");
    check(near(s[3].Feet.x, -3) && near(s[3].Feet.y, 0) && near(s[3].Feet.z, 2), "the feet of all its quads, on the ground");
    check(near(s[1].Feet.x, 4) && near(s[1].Feet.y, 1.5f) && near(s[1].Feet.z, -6), "one in the air, over its shadow");
    check(near(s[3].Half, 1) && near(s[1].Half, 2), "half as wide as the widest");
    check(s[3].Shown == 1 && near(s[1].Shown, 20 / 31.0f), "how much of it there is");
    check(s[3].Top > s[3].Bottom && s[3].TexelW > 0 && s[3].TexelH > 0, "its place in the picture");

    check(s.Cards().size() == 3, "a card a quad");
    const BattleFighters::Card& upper = s.Cards()[1];
    check(near(upper.Corners[0].At.y, 3) && near(upper.Corners[1].At.y, 1), "upright: as high as the picture");
    check(near(upper.Corners[0].At.x, upper.Corners[1].At.x) && near(upper.Corners[0].At.z, upper.Corners[1].At.z), "... and straight up");
    check(near(upper.Corners[0].V, 3 / 8.0f) && near(upper.Corners[2].U, 16 / 256.0f), "its place in the mask");

    s.Gather(memory, scene, bodies, {shadows[1]});
    check(s[3].There && !s[3].Grounded && s[3].Top > s[3].Bottom, "without a shadow of the game's: lit all the same");
    check(s.Cards().size() == 1, "... and throws none");
    s.Gather(memory, scene, {quad(scene, feet, -1, 1, 0, 1, 3, 10)}, shadows);
    check(s[3].There && !s[1].There && s.Cards().empty(), "nearly faded: no shadow");
    s.Gather(memory, scene, {}, shadows);
    check(!s[3].There, "gone");

    // the lowest rows of its picture are clear: 16 texels a unit, and two of them a byte
    for (int row = 12; row < 16; row++) std::fill_n(&memory.texels[0x24000 + 3 * 0x4000 + row * 128], 128, 0);
    s.Gather(memory, scene, {quad(scene, feet + WorldVec {0, -0.25f, 0}, -1, 1, 0, 1, 3)}, {shadow(scene, feet + WorldVec {0, 0, -0.5f}, 3)});
    check(near(s[3].Feet.y, 0) && std::abs(s[3].Feet.z - 2) < 0.1f, "it stands on what is solid");
}

void mask()
{
    Memory memory;
    const GPU3D::Scene scene = Camera();
    const Sent sent = {quad(scene, {}, -1, 1, 0, 1, 2)};
    memory.texels[0x24000 + 2 * 0x4000] = 0x50;     // the second texel
    BattleFighters s;
    check(s.MaskNumber() == 0, "none yet");
    s.Gather(memory, scene, sent, {});
    const u32 first = s.MaskNumber();
    const size_t at = 2 * 256 * 128;
    check(first != 0 && s.Mask().size() == size_t(BattleFighters::MaskW * BattleFighters::MaskH), "there");
    check(s.Mask()[at] == 0 && s.Mask()[at + 1] == 255 && s.Mask()[at + 2] == 0, "solid where it has a colour");
    s.Gather(memory, scene, sent, {});
    check(s.MaskNumber() == first, "the same picture again");
    memory.texels[0x24000 + 2 * 0x4000] = 0x05;
    s.Gather(memory, scene, sent, {});
    check(s.MaskNumber() != first && s.Mask()[at] == 255 && s.Mask()[at + 1] == 0, "it moved");
}
}

int main()
{
    whose();
    stands();
    mask();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
