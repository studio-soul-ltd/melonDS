/*
    Duotone: what the new Pokedex's pages are made of (GPL-3.0, same as melonDS): its colours, its words, the grids,
    the see-through boxes, the white cards, the grey stage, the black bar at the top and the one at the foot. For the
    MenuPokedex*Look.cpp files alone. Places are in the game's pixels, from the window's corner (UiDots::At).
*/
#ifndef MENUPOKEDEXSHAPES_H
#define MENUPOKEDEXSHAPES_H

#include <functional>

#include "MenuPokedexLook.h"
#include "UiDots.h"

namespace PokedexColours
{
constexpr QRgb Rim = 0xFF7A1810, Black = 0xFF181818, Edge = 0xFF302820;
constexpr QRgb Gold = 0xFFFBCB38, GoldLine = 0xFFFBCB28, Yellow = 0xFFEBD318, Handle = 0xFFFBCB38, HandleEdge = 0xFF282828, Groove = 0xFFBABABA;
constexpr QRgb Stripe = 0xFFFBEB18, StripeSoft = 0xFF9A8218;
constexpr QRgb CardLine = 0xFFAAAAAA, Card = 0xFFEBEBEB, CardSoft = 0xFFDBDBDB, Panel = 0xFF383838;
constexpr QRgb BoxRim = 0xFFE3B651, BoxLight = 0xFFE8E8E8;
// a page's grid: its face, its lines; the stripes on its black bar
struct Paper { QRgb face, line, stripe, shade; };
constexpr Paper Red = {0xFFBA2010, 0xFF821808, 0xFFD32828, 0xFF692018}, Orange = {0xFFFB8218, 0xFFBA5910, 0xFFD38210, 0xFF714108},
                Purple = {0xFFAA59F3, 0xFF8230CB, 0xFF9A41E3, 0xFF493059}, Blue = {0xFF30A2FB, 0xFF0071CB, 0xFF188AE3, 0xFF20418A},
                Pink = {0xFFEB599A, 0xFFB2286D, 0xFFD5518C, 0xFF813155};
// the letters
constexpr UiInk Head = {0xFFDBDBDB, 0xFF8A8A8A}, PageName = {0xFFFBFBFB, 0xFF717171}, Dark = {0xFF303030, 0xFF8A8A8A}, OnCard = {0xFF595151, 0xFFA2A2AA};
constexpr UiInk OnRow = {0xFFDBDBDB, 0xFF8A8A8A}, OnPicked = {0xFFFBEB61, 0xFFA27910}, Words = {0xFFFBFBFB, 0xFFA2A2AA}, Artists = {0xFFA8A8A8, 0xFF202020};
constexpr UiInk OnBox = {0xFFFBFBFB, 0xFF4A4A52}, OnBoxDim = {0xFFC0C0C8, 0xFF3C4048}, SeasonOn = {0xFFFBEB61, 0xFF6A5010};
constexpr UiInk OnPill = {0xFFE0E0E0, 0xFF505050}, OnChoice = {0xFFDBDBDB, 0xFF616161}, Undiscovered = {0xFF929292, 0xFF414141}, OnButton = {0xFFB2B2B2, 0xFF383838};
}

namespace PokedexShapes
{
using D = UiDots;
constexpr int Dot = UiDots::Dot, Wide = 460, HeadHigh = 24, FootTop = 226;

// Words by the row their capitals begin on: as large as the game's; the smallest
int large(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiPainter::Align align = UiPainter::Left);
int note(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiPainter::Align align = UiPainter::Left);
// ... as large as they have room for: the game's size, else the next one, else the smallest
void fitted(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiPainter::Align align = UiPainter::Left);
// ... on as many lines as `high` has room for; one line stands like large()
void block(UiPainter& ui, int x, int y, int wide, int high, const QString& words, UiInk ink);
void sign(UiPainter& ui, int x, int y, int type);                     // a type's

// ---- grounds ----
void grid(UiDots& d, int x0, int y0, int x1, int y1, const PokedexColours::Paper& c);
void box(UiDots& d, int x0, int y0, int x1, int y1, bool gold, double strength = .7);   // the game's see-through one
void plate(UiDots& d, int x, int y, int wide, int high, int tab, int stripes);          // a white card, its black tab over it (6 rows more)
void rail(UiDots& d, int x0, int x1, int y);                          // the soft bar behind a card's line
void raster(UiDots& d, int x0, int y0, int x1, int y1);               // a card's little squares
void panel(UiDots& d, int top, int foot);                             // the words' dark one, across the page
void listHead(UiDots& d);                                             // the list's and the search's black bar, its gold line steps up at the right, and the white band under it
// The grey stage between two gold lines, `top` and `foot` their first rows
struct Stage { QRgb edge, line, light, lightDot, dark, darkDot; int from; bool narrow; };   // from: where the first arrow's point stands; narrow: the light one is, not the dark one
void stage(UiDots& d, int top, int foot, const Stage& c);

// ---- a page's pieces ----
QRect piece(int x, int y, int wide, int high);                        // in grid pixels; at the page's sides with the window's edge
// A piece of the ground: the window, and what `draw` puts on it
void ground(UiPage& page, const QRect& r, const PictureKey& key, QRgb face, const std::function<void(UiDots&)>& draw, const std::function<void(UiPainter&)>& over = {});
void begin(UiPage& page);                                            // every page's first: the game behind it is dimmed, and its window is felt
void entryHead(UiPage& page, const PokedexEntryView& e);
void entryFoot(UiPage& page, const PokedexEntryView& e, const UiPrompts& tips);
void tips(UiPage& page, const UiPrompts& tips, int from, int to);
void signs(UiPage& page);                                             // close and back can be tapped
void bar(UiPainter& page, int high);                                  // the one at the foot, with those two
void pill(UiPainter& ui, int x, int y, const char* part, const QString& words);
void sprite(UiPage& page, const PokedexSprite& s, const QRect& room, int middle, bool turned);   // its feet on room's last row; turned: it looks to the right
const PokedexColours::Paper& paperOf(PokedexPage page);

// A list on its way: its pieces, cut off at `view`; what is tapped, as far as it is in it
void moving(QPainter& p, UiPage& page, const QRect& view, double pushed, const std::function<void()>& draw);
void touchMoving(UiPage& page, const QString& name, const QRect& row, int up, const QRect& view);
struct Hold { int from, high; };                                       // a scroll bar's handle on `rows` rows
Hold holdOf(int rows, double first, int seen, int all);
}

#endif
