/*
    Duotone: the game's mosaic on a battle sprite, as it changes into another (GPL-3.0, same as
    melonDS; Duotone's docs/DRESS_UP.md "In battle"). The game writes the blocks into the sprite's
    sheet, one pixel larger than its strength says, and a flipbook's next picture goes over them, sharp:
    so whether there are any is read off the sheet.

    Pure: pixels in, a number out. BattleSprites.h has the game.
*/
#ifndef SPRITEMOSAIC_H
#define SPRITEMOSAIC_H

#include <algorithm>
#include <vector>

#include "types.h"

namespace SpriteMosaic
{
constexpr int SheetWidth = 256, SheetHeight = 128;
constexpr melonDS::u32 SheetBytes = SheetWidth * SheetHeight / 2;   // (two pixels a byte)

// A part of the sheet that is on the screen, in pixels. (The game leaves the others sharp.)
struct Piece { int left, top, right, bottom; };

// The side of the blocks these pieces are in, 1 when they are sharp. `sheet`: SheetBytes; `strength`: the
// game's (BattleSprites::Sprite::mosaic). Sharp or not is told by the runs of one colour along the rows: in
// blocks hardly any is a single pixel, and only at the edge of a hardware sprite, where a new block starts.
inline int BlockSide(const melonDS::u8* sheet, const std::vector<Piece>& pieces, int strength)
{
    int runs = 0, single = 0;
    for (const Piece& piece : pieces)
        for (int y = std::max(piece.top, 0); y < std::min(piece.bottom, SheetHeight); y++)
        {
            const auto pixel = [row = sheet + y * SheetWidth / 2](int x) { return row[x / 2] >> (x % 2 * 4) & 15; };
            const int right = std::min(piece.right, SheetWidth);
            for (int x = std::max(piece.left, 0), end; x < right; x = end)
            {
                for (end = x + 1; end < right && pixel(end) == pixel(x);) end++;
                if (!pixel(x)) continue;
                runs++;
                single += end - x == 1;
            }
        }
    // (a sharp picture's outlines: over half of its runs)
    return !runs || single * 4 >= runs ? 1 : strength + 1;
}

// The pixel shown at `at` in a row or column of `length`, in blocks `side` pixels long: its block's middle one.
constexpr int Shown(int at, int side, int length) { return std::min(at - at % side + side / 2, length - 1); }
}

#endif
