/*
    Duotone: whether the DS touch screen has anything on it (GPL-3.0, same as melonDS). Duotone
    docs/EMULATOR_UI.md "An empty touch screen". No NDS, no Qt (tests/TouchBlankTests.cpp).

    With the touch screen switched on over the top screen, a game that leaves it black (a Pokemon
    evolving) put a black box over what the player watches. While its picture is black the window
    leaves it out (ScreenPanel::setupScreenLayout); the player's setting stays.
*/
#ifndef TOUCHBLANK_H
#define TOUCHBLANK_H

#include "types.h"

class TouchBlank
{
public:
    // Black this many frames in a row before it counts: a page changing is black for a few
    static constexpr int Patience = 10;

    // Every frame, `black` = its picture is. True when blank() changed.
    bool step(bool black)
    {
        const bool was = blank();
        frames = black ? (frames < Patience ? frames + 1 : frames) : 0;
        return blank() != was;
    }
    bool blank() const { return frames >= Patience; }

    // A DS screen's picture (GPU::Framebuffer) is black all over. accelerated: a line is what the
    // graphics card puts together (GPU2D_Soft DrawScanline), three planes of 256 and a word with
    // the screen's fade, not 256 finished pixels.
    static bool Black(const melonDS::u32* picture, bool accelerated)
    {
        for (int y = 0; y < 192; y++)
            if (!(accelerated ? LayersBlack(picture + y * LayersStride) : PixelsBlack(picture + y * 256))) return false;
        return true;
    }

private:
    static constexpr int LayersStride = 256 * 3 + 1;
    int frames = 0;

    static bool PixelsBlack(const melonDS::u32* line)
    {
        for (int x = 0; x < 256; x++)
            if (line[x] & 0xFFFFFF) return false;
        return true;
    }

    static bool LayersBlack(const melonDS::u32* line)
    {
        const melonDS::u32 screen = line[256 * 3];   // MASTER_BRIGHT, and DISPCNT's display mode
        const melonDS::u32 display = (screen >> 16) & 3, fade = (screen >> 14) & 3, factor = screen & 0x1F;
        if (display != 0 && fade == 2 && factor >= 16) return true;
        if (display != 0 && fade == 1 && factor > 0) return false;
        if (!PixelsBlack(line)) return false;
        if (display != 1) return true;
        // the third plane says how the 3D picture goes in; it isn't here to be looked at
        for (int x = 0; x < 256; x++)
            if (((line[256 * 2 + x] >> 24) & 0xF) <= 4) return false;
        return true;
    }
};

#endif
