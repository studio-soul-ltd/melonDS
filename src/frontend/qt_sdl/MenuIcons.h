/*
    Duotone: the X menu's icons (GPL-3.0, same as melonDS). docs/MENUS.md "The icons".

    The game's own: read in place from the ROM the emulator runs (as PokeSprite.h reads the battle
    sprites: nothing exported, shipped or copied), from the field menu's graphics archive a/0/7/0:
      - palette file 2 (NCLR, 4 bit): row pairs per colour, the first of a pair = the icon as it
        normally looks (outline 181818, dark, bright), the second = on the selected button (navy
        outline 103952, a mid shade, pale); Rosa's Bag / Pokedex take spare columns (8-11, 9-10)
      - one NCGR per icon (4 bit, 1D mapped): two 32 x 32 frames, tiles 0-15 normal, 16-31 the
        selected look (the game's cells a/0/7/0 22-30 use frame 1 with the pair's second row)
      - which file / row (cells 22-30 name the palette row, the pictures were matched by look):
          Pokemon 9 row 2, Pokedex 13 row 2 (Nate, red) / 14 row 0 (Rosa, pink), Bag 7 row 4
          (Nate, blue) / 8 row 4 (Rosa, coral), Trainer Card 12 row 6, Save 10 row 0, Options 6
          row 8, Retire 11 row 4 (a door)
    Duotone's own entries (Route Pokedex, Stat training, Co-op, Settings) are drawn in code at the
    same 32 x 32 in the same style: a shape in two tones with a one-pixel outline, and the pale
    look for the selected button.

    Every icon is a 32 x 32 ARGB32 picture; Draw() puts it on screen at the largest whole-pixel
    scale that fits, with sharp pixels.
*/
#ifndef MENUICONS_H
#define MENUICONS_H

#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>

#include "types.h"

namespace MenuIcons
{
struct Icon
{
    QImage normal, selected;   // 32 x 32
    bool ok() const { return !normal.isNull(); }
};

// The game's icons by X-menu entry (field_menu.cpp: 1 Pokemon, 2 Pokedex, 3 Bag, 4 Trainer
// Card, 5 Save, 6 Options, 8 Retire; 0 / 7 stay empty), for Nate or Rosa
struct GameSet
{
    Icon items[9];
    bool loaded = false, rosa = false;
    const melonDS::u8* rom = nullptr;   // what it was read from (read again when the ROM changes)
};
// Reads the set from the ROM in memory. false when the archive isn't there or isn't as expected
// (the tiles then keep their coloured badges).
bool LoadGame(const melonDS::u8* rom, melonDS::u32 len, bool rosa, GameSet& out);

// Duotone's own
enum Own { OwnRouteDex = 0, OwnStatTraining, OwnCoop, OwnSettings, OwnCount };
const Icon& OwnIcon(int which, bool rosa = false);   // (the colours: MenuStyle::OwnColours)

// The Debug corner's "!" (MenuDebugCorner.h): red on the dark tile (the lead's pick, 2026-12-21:
// "Black / Red ! in a rounded square, the style of the icons"), the same for both players.
// DebugRed: its bright red, the tile's border (DrawApp's accent) and the corner's red line: the
// one colour of its own the Debug corner has, as each of Duotone's own icons has its bright one
const QColor DebugRed(0xff, 0x4d, 0x5e);
const Icon& DebugIcon();

// `img` centred in `box` at the largest whole-pixel scale that fits (at least 1), sharp. The scale
// comes from the whole frame (so a set of icons stays one size); the place from its VISIBLE pixels
// (Visible): the game's frames are not centred on their drawing (an X-menu icon or an item sits
// off-centre in its 32 x 32, a PC icon in the bottom of its frame), which looked pushed towards
// the top right of their tiles (the lead, 2026-12-02).
void Draw(QPainter& p, const QRectF& box, const QImage& img);
// The bounding box of `img`'s non-clear pixels inside `src` (null src = the whole image); src
// itself when nothing is drawn. Worked out once per picture and kept (keyed by the image's cache
// key + src), so call it every frame. GUI thread.
QRect Visible(const QImage& img, const QRect& src = QRect());
// `src` of `img` at `scale` (whole device pixels: the painter's device pixel ratio is counted)
// with its visible pixels' centre on `centre`. Returns where the whole src went.
QRectF DrawCentred(QPainter& p, const QPointF& centre, int scale, const QImage& img, const QRect& src = QRect());
// App icons (the lead, 2026-12-03, style "B, tinted tile, 104"; docs/MENUS.md "The icons"): every
// X-menu icon (the game's six / seven and Duotone's row) sits on a rounded SQUARE tile: a soft
// vertical gradient of charcoal navy with a faint touch of the icon's colour, a border in the
// icon's colour (5 % of the side), corners 24 % of the side. The game's pictures are cut off on
// their LEFT, so the icon sits flush left: its 32 x 32 frame k picture pixels left of a 6 % inset
// (the cut side meets the border; anything outside the inner rounded rect clipped), centred
// vertically by its frame, a little room on the right. Side = 104/96 x the frame at whole-pixel
// scale k (34.67 k device pixels).
// The accent = the picture's most saturated bright colour (max saturation x lightness with
// lightness < 0.8), worked out once per picture.
QColor Accent(const QImage& img);
// Duotone's own row's accents (Route Pokedex green, Stat training amber, Co-op pink, Settings
// blue: the Duotone tokens, softer than the game's six so they read as one family of ours)
QColor OwnAccent(int which, bool rosa = false);
// The tile with `img` on it, as large as fits `box` (k = the largest whole device-pixel scale whose
// tile fits), centred in it on whole device pixels. `selected` = a brighter border and a soft glow
// in the accent round it (outside the tile: leave a little room). The whole tile (shape, icon,
// glow) is made once per picture + size + look and kept (no scaling per frame). Returns the tile.
QRectF DrawApp(QPainter& p, const QRectF& box, const QImage& img, const QColor& accent, bool selected);
// Tests (control port menu_state -> menus.icons): while a menu screen paints (MenuScreens::paint
// brackets it with LogBegin / LogEnd) every Draw / DrawCentred is noted: the cell it was given
// (Draw's box; DrawCentred's centre as a src-sized rect) and where its visible pixels went, in
// painter units (window pixels). tools/debug/menus.py / menu_bag.py check the centres agree.
void LogBegin();
void LogEnd(int w, int h);   // the paint's size (the window's, a screenshot's, panel_shot's)
QJsonObject LogJson();       // "WxH" -> the last paint at that size's pictures (any thread)
}

#endif
