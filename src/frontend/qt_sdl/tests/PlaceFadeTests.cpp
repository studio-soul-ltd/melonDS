/*
    Duotone: the unit tests of the game's fades of a battle's surroundings (PlaceFade.h; Duotone docs/BATTLE_PLACES.md):
      - a fade to black and to red, and back; one that ends all black, with nothing of the surroundings sent any more;
      - a start in the middle of one; colours that change in another way; a picture that comes during one;
      - what is not looked at: the fighters' polygons, and colours a texture has but doesn't use.
    A few bytes of texture memory: no game, no GPU.

        cmake --build <build> --target duotone-placefade-tests && <build>/duotone-placefade-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "PlaceFade.h"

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
bool near(float a, float b) { return std::abs(a - b) < 0.03f; }

struct Rgb { int r, g, b; };
constexpr Rgb Black {0, 0, 0}, Red {22, 11, 11};
constexpr int Colours = 16;

// Two textures of 8 x 8 texels, 16 colours each; the second uses the first eight of them alone.
struct Memory : TextureMemory
{
    std::vector<u8> texels = std::vector<u8>(0x100);
    std::vector<u16> palettes = std::vector<u16>(0x100);
    Memory()
    {
        for (int i = 0; i < 32; i++)
        {
            texels[i] = u8((i * 2 % 16) | (i * 2 + 1) % 16 << 4);
            texels[0x20 + i] = u8((i * 2 % 8) | (i * 2 + 1) % 8 << 4);
        }
        fade(Black, 0);
    }
    void Read(u32 at, u8* to, u32 bytes) const override { std::memcpy(to, &texels[at], bytes); }
    u16 Colour(u32 at) const override { return palettes[at / 2]; }

    static Rgb unfaded(int i) { return {(i * 7 + 3) % 32, (i * 5 + 9) % 32, (i * 3 + 1) % 32}; }
    // Both palettes `k` of the way to `other`, rounded as the game does.
    void fade(Rgb other, float k)
    {
        const auto toward = [k](int c, int o) { return int(c + (o - c) * k); };
        for (int i = 0; i < Colours * 2; i++)
        {
            const Rgb c = unfaded(i);
            palettes[i] = u16(toward(c.r, other.r) | toward(c.g, other.g) << 5 | toward(c.b, other.b) << 10);
        }
    }
};

GPU3D::SentPolygon polygon(int texture, u32 attr = 0x1F0001)
{
    GPU3D::SentPolygon p {};
    p.Attr = attr;
    p.TexParam = 3u << 26 | u32(texture * 0x20 >> 3);
    p.TexPalette = u32(texture * 2);
    p.NumVertices = 4;
    return p;
}
using Sent = std::vector<GPU3D::SentPolygon>;

bool shows(const PlaceFade& fade, Rgb other, float k)
{
    return near(fade.Keep, 1 - k) && near(fade.Add[0], other.r * k / 31) && near(fade.Add[1], other.g * k / 31)
        && near(fade.Add[2], other.b * k / 31);
}

void fades()
{
    Memory memory;
    PlaceFade fade;
    const Sent place = {polygon(0), polygon(1)};
    fade.Gather(memory, {});
    check(shows(fade, Black, 0), "nothing sent: as it is");
    fade.Gather(memory, place);
    check(shows(fade, Black, 0), "as it is");
    for (const Rgb other : {Black, Red})
    {
        for (const float k : {0.25f, 0.5f, 0.9f, 1.0f, 0.5f, 0.0f})
        {
            memory.fade(other, k);
            fade.Gather(memory, place);
            check(shows(fade, other, k), "faded " + std::to_string(k) + (other.r ? " to red" : " to black"));
        }
    }
    memory.fade(Black, 1);
    fade.Gather(memory, {});
    check(shows(fade, Black, 1), "all black, and the game draws it no longer");
    memory.fade(Black, 0);
    fade.Gather(memory, place);
    check(shows(fade, Black, 0), "back");
}

void late()
{
    Memory memory;
    const Sent place = {polygon(0), polygon(1)};
    for (const float k : {0.5f, 1.0f})
    {
        PlaceFade fade;
        memory.fade(Black, k);
        fade.Gather(memory, place);
        check(shows(fade, Black, 0), "it starts in the middle of a fade: what there is counts as unfaded");
        for (const float back : {k * 0.6f, 0.0f})
        {
            memory.fade(Black, back);
            fade.Gather(memory, place);
        }
        check(shows(fade, Black, 0), "... until the colours are back");
        memory.fade(Black, 0.5f);
        fade.Gather(memory, place);
        check(shows(fade, Black, 0.5f), "... and the next fade is a whole one");
    }

    PlaceFade fade;
    memory.fade(Black, 0);
    fade.Gather(memory, {place[0]});
    memory.fade(Red, 0.5f);
    fade.Gather(memory, place);
    memory.fade(Red, 0);
    fade.Gather(memory, place);
    check(shows(fade, Red, 0), "a picture first seen during a fade isn't learned from it");
}

void others()
{
    Memory memory;
    PlaceFade fade;
    fade.Gather(memory, {polygon(1), polygon(0, 0x1F0000)});
    for (int i = 0; i < Colours; i++) memory.palettes[i] = u16(i);
    for (int i = 8; i < Colours; i++) memory.palettes[Colours + i] = 0x7FFF;
    fade.Gather(memory, {});
    check(shows(fade, Black, 0), "a fighter's colours, and ones the texture doesn't use");

    for (int i = 0; i < 8; i++) memory.palettes[Colours + i] = u16(Memory::unfaded(i * 5 + 2).g << 5);
    fade.Gather(memory, {polygon(1)});
    check(shows(fade, Black, 0), "another palette in the same place is no fade");
}
}

int main()
{
    fades();
    late();
    others();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
