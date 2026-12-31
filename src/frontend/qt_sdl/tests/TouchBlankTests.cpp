/*
    Duotone: whether the DS touch screen has anything on it, the unit tests (TouchBlank.h; Duotone
    docs/EMULATOR_UI.md "An empty touch screen"): how long it must be black, and what counts as black
    in each of the two forms a picture comes in.

        cmake --build <build> --target duotone-touchblank-tests && <build>/duotone-touchblank-tests
        (Duotone: make emulator-touchblank-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <vector>

#include "TouchBlank.h"

namespace
{
using melonDS::u32;

int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what);
}

constexpr int Line = 769;                                    // a line of layers
constexpr u32 No3D = 0x07000000, Shown = 1 << 16;            // the third plane's "no 3D here"; the normal display mode
constexpr u32 ToWhite = 1 << 14, ToBlack = 2 << 14;

void patience()
{
    TouchBlank b;
    bool changed = false;
    for (int i = 0; i < 9; i++) changed |= b.step(true);
    check(!changed && !b.blank(), "nine black frames: still shown");
    check(b.step(true) && b.blank(), "the tenth: left out");
    check(!b.step(true) && b.blank(), "more of them: said once");
    check(b.step(false) && !b.blank(), "one picture: back at once");
    for (int i = 0; i < 9; i++) b.step(true);
    b.step(false);
    for (int i = 0; i < 9; i++) b.step(true);
    check(!b.blank(), "the count starts over at a picture");
}

void pixels()
{
    std::vector<u32> p(256 * 192, 0xFF000000);               // (the finished pixels are opaque)
    check(TouchBlank::Black(p.data(), false), "finished pixels, all black");
    p.back() = 0xFF000004;
    check(!TouchBlank::Black(p.data(), false), "... but the last one");
}

std::vector<u32> layers(u32 screen)
{
    std::vector<u32> p(Line * 192, 0);
    for (int y = 0; y < 192; y++)
    {
        for (int x = 0; x < 256; x++) p[y * Line + 512 + x] = No3D;
        p[y * Line + 768] = screen;
    }
    return p;
}

void layered()
{
    std::vector<u32> p = layers(Shown);
    check(TouchBlank::Black(p.data(), true), "layers, all black");
    p[191 * Line + 255] = 0x01;
    check(!TouchBlank::Black(p.data(), true), "... but the last pixel");
    for (int y = 0; y < 192; y++) p[y * Line + 768] = Shown | ToBlack | 15;
    check(!TouchBlank::Black(p.data(), true), "fading to black, not there yet");
    for (int y = 0; y < 192; y++) p[y * Line + 768] = Shown | ToBlack | 16;
    check(TouchBlank::Black(p.data(), true), "a picture faded to black");

    p = layers(Shown | ToWhite | 1);
    check(!TouchBlank::Black(p.data(), true), "black, on the way to white");

    for (const u32 how : {0u, 1u, 2u, 3u, 4u})
    {
        p = layers(Shown);
        p[100 * Line + 512 + 100] = how << 24;
        check(!TouchBlank::Black(p.data(), true), "a 3D pixel, which the graphics card puts in");
    }
    p = layers(2 << 16);
    p[512] = 0;
    check(TouchBlank::Black(p.data(), true), "the memory shown as a picture has no layers");
}
}

int main()
{
    patience();
    pixels();
    layered();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
