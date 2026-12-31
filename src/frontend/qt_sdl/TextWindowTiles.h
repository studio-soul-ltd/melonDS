/*
   Duotone: whether one of the game's text windows is on the screen (Duotone docs/EMULATOR_OVERLAYS.md
   "Which windows are open"). A GFL text window (BMPWIN) owns a run of tiles, and opening it writes their
   numbers into its place in the layer's map, row after row; closing it clears them. Its record in memory
   says nothing about that and outlives it: the next scene draws its own picture on the same layer, at
   the same place, with other tiles. So a window is open when its place shows its own tiles.
   Pure: the map is a function, so tests/TextWindowTilesTests.cpp runs it on maps of its own.

    GPL-3.0, same as melonDS.
*/
#ifndef TEXTWINDOWTILES_H
#define TEXTWINDOWTILES_H

namespace TextWindow
{
constexpr int TileBits = 0x3FF;   // a map entry's tile number; the rest is its palette and flips

// A window's place in its layer's map, in tiles, and the first tile it owns.
struct Place { int x = 0, y = 0, w = 0, h = 0, firstTile = 0; };

// Any one of its own tiles is enough: a window over a part of it replaces those, sometimes whole rows of
// them. So it can't ask for one in every row: the Mart's list, still open at "how many?", has the
// quantity's windows over its last three. The cost of that: a later picture that has one of these tiles,
// by chance, at the tile's own spot reopens a closed window.
// `columns` = how many of its columns to look at, from the left. `entryAt(column, row)` = the map's entry.
template <class EntryAt>
bool ShowsOwnTiles(const Place& win, int columns, EntryAt entryAt)
{
    for (int row = 0; row < win.h; row++)
        for (int col = 0; col < columns; col++)
        {
            const int own = (win.firstTile + row * win.w + col) & TileBits;
            if (own != 0 && (entryAt(win.x + col, win.y + row) & TileBits) == own) return true;   // (0 = nothing there)
        }
    return false;
}
}

#endif
