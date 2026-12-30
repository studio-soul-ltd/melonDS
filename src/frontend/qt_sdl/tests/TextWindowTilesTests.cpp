/*
    Duotone: which of the game's text windows are open: the unit tests (TextWindowTiles.h; Duotone
    docs/EMULATOR_OVERLAYS.md "Which windows are open", card xnoup05w):
      - a window whose tiles are in its place is open; a cleared place, or no columns to look at, isn't;
      - a call's picture over a closed message's place (the bug: the map's last message counted as open
        and covered the call's lines) isn't the window's, nor are its own tiles at another place;
      - a window partly under another is still open, also asked for only its uncovered columns, and
        with whole rows covered (why one tile in every row can't be asked for);
      - the rule's limit: a picture with one of its tiles at that tile's own spot opens it again;
      - palettes and flips don't matter, and tile 0 is never a window's.

        cmake --build <build> --target duotone-textwindow-tests && <build>/duotone-textwindow-tests
        (Duotone: make emulator-textwindow-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <array>
#include <cstdio>

#include "TextWindowTiles.h"

using TextWindow::Place;

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what);
}

// A layer's map, 32 x 24 entries (palette and flips over the tile's number).
struct Layer
{
    std::array<int, 32 * 24> entries{};

    int& at(int column, int row) { return entries[row * 32 + column]; }

    // the game's own way to open a window: its tiles' numbers row after row
    void open(const Place& win, int paletteAndFlips = 0x9000)
    {
        for (int row = 0; row < win.h; row++)
            for (int col = 0; col < win.w; col++) at(win.x + col, win.y + row) = paletteAndFlips | (win.firstTile + row * win.w + col);
    }

    void fill(const Place& where, int entry)
    {
        for (int row = 0; row < where.h; row++)
            for (int col = 0; col < where.w; col++) at(where.x + col, where.y + row) = entry;
    }

    bool shows(const Place& win, int columns) { return TextWindow::ShowsOwnTiles(win, columns, [this](int column, int row) { return at(column, row); }); }
    bool shows(const Place& win) { return shows(win, win.w); }
};

const Place Message{1, 19, 30, 4, 0x388};   // the map's message window, as the game has it

void testOpenAndClosed()
{
    Layer layer;
    check(!layer.shows(Message), "nothing in its place: closed");
    layer.open(Message);
    check(layer.shows(Message), "its tiles in its place: open");
    check(!layer.shows(Message, 0) && !layer.shows(Message, -2), "no columns to look at: closed");
    layer.fill(Message, 0);
    check(!layer.shows(Message), "cleared: closed");
}

void testAnotherPicture()
{
    Layer layer;
    layer.open({0, 0, 32, 24, 0x01});   // a picture over the whole screen
    check(!layer.shows(Message), "a picture on its layer, at its place: closed");
    Layer moved;
    moved.open({Message.x, Message.y - 2, Message.w, Message.h, Message.firstTile});
    check(!moved.shows(Message), "its tile numbers two rows up: closed");
}

void testPartlyCovered()
{
    Layer layer;
    const Place message{1, 19, 30, 4, 0x15A}, description{5, 18, 27, 6, 0x1D2};   // the Mart's
    layer.open(message);
    layer.open(description);
    check(layer.shows(message) && layer.shows(description), "one over the other's right side: both open");
    check(layer.shows(message, 3), "only its uncovered columns: open");
    layer.fill({message.x, message.y, 3, message.h, 0}, 0);
    check(!layer.shows(message, 3), "its uncovered columns cleared: closed");
    Layer lastRow;
    lastRow.at(message.x, message.y + 3) = message.firstTile + 3 * message.w;
    check(lastRow.shows(message, 3), "fewer columns: a row's tiles still start a whole width on");
}

// The Mart at "how many?" as it was read there (2026-12-30): the list is open, and the quantity's windows
// and frame lie over its last three rows from side to side.
void testWholeRowsCovered()
{
    Layer layer;
    const Place list{12, 1, 19, 16, 0x2AC};
    layer.open(list);
    layer.fill({list.x, list.y + 13, list.w, 3, 0}, 0x9001);
    check(layer.shows(list), "its last three rows covered from side to side: open");
    layer.fill({list.x, list.y, list.w, 13, 0}, 0);
    check(!layer.shows(list), "the rest of it cleared: closed");
}

// Known and accepted (no picture of the game is known to do it): what one tile being enough costs.
void testCoincidence()
{
    Layer layer;
    layer.open({0, 0, 32, 24, 0x01});
    layer.at(Message.x + 7, Message.y + 2) = Message.firstTile + 2 * Message.w + 8;
    check(!layer.shows(Message), "a picture with one of its tiles, a column off: closed");
    layer.at(Message.x + 7, Message.y + 2) = Message.firstTile + 2 * Message.w + 7;
    check(layer.shows(Message), "a picture with one of its tiles at its own spot: counts as open (the rule's limit)");
}

void testEntries()
{
    Layer layer;
    layer.open(Message, 0xF000 | 0x0C00);
    check(layer.shows(Message), "another palette, flipped: open");
    const Place fromZero{2, 2, 1, 1, 0};
    layer.fill(fromZero, 0x9000);
    check(!layer.shows(fromZero), "tile 0 is nothing");
}
}  // namespace

int main()
{
    testOpenAndClosed();
    testAnotherPicture();
    testPartlyCovered();
    testWholeRowsCovered();
    testCoincidence();
    testEntries();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
