/*
    Duotone: the Pokemon storage PC in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved pictures: the mock-ups' groupC/pc2-*. After Black 2's own box screens, their parts read from the ROM.

    The paint alone, of the game's boxes (the Pocket Dimension's store and island keep today's look). MenuPCPage.cpp
    says what to show. What can be tapped has a name whose last part is the number it has in the page's code
    ("pc.cell.3", "pc.win.1021": MenuPC.h's Hit...). "pc.page" is the whole window, "pc.dialog" what is open over
    the boxes: a tap beside it closes it.
*/
#ifndef MENUPCLOOK_H
#define MENUPCLOOK_H

#include <array>
#include <vector>

#include <QImage>
#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UiScroll.h"

namespace PcLook
{
// A Pokemon in a space: its icon, or an Egg
struct Slot
{
    bool there = false, egg = false;
    QImage icon;
    int tier = 0;            // 0 plain, 1-4
    bool item = false;       // holds one
    bool dim = false;        // the search didn't find it, or a question is about another
    bool lifted = false;     // on its way: only a trace of it stays
};

// A button: what it is to a tap, its words, how it stands
// (pointed: the pad is on it, where lit already says something else: a tab)
struct Button { QString target, words; UiState state = UiState::Plain; bool pointed = false; };

// The one that is picked
struct Facts
{
    bool there = false, egg = false, shiny = false;
    QString number, species, name, nature, ability, item, level;
    int gender = 2;          // 0 male, 1 female, 2 neither
    std::vector<QImage> types;
    int marks = 0;           // a bit each
    int tier = 0;
    QString tierName;
    QImage sprite;           // cut to what is drawn of it
};

struct View
{
    enum class Over { None, Details, Items, Jump, Rename, Wallpaper, Marks, Ask, Search };

    bool rosa = false, phone = false, shade = true;   // shade: the map behind it darker
    QString title, aside;                       // aside: "LOCKED"
    struct Member { Slot slot; QString name, level; int hp = 0, most = 0; };
    std::array<Member, 6> party;
    std::array<Slot, 30> cells;
    int picked = -1;                            // the space with the pointer: a cell, or 100 + a party row; -1: none
    int put = -1;                               // where the lifted one would go down (the same numbers)
    int wall = 0;
    QString box, count, where;                  // where: "1 of 8"
    int boxFocus = 0;                           // the pad on: 1 the left arrow, 2 the right one, 3 the box's name
    std::array<Button, 6> actions;
    Button search, boxes;
    Facts facts;
    QString message;

    // the lifted one: over the space `put`, or under the finger
    Slot carried;
    bool byFinger = false;
    QPointF finger;                             // the window's units

    Over over = Over::None;
    std::vector<Button> buttons;                // the open one's, in the order it draws them
    // Details
    struct Affix { QString name, text, plain, numbers, subtitle, otherName; };   // text, name: the one of the two that shows now; the room is for both, so nothing moves as they change
    std::vector<Affix> affixes;
    QString help;                               // how to see their numbers
    // Items, two in a row
    struct Item { QString target, name, count; QImage icon; bool picked = false; };
    std::vector<Item> items;                    // those in sight, from a row's first
    int itemsUp = 0;                            // grid pixels the first row is moved up
    int itemRows = 0;                           // ... of how many rows in all, and how far down it is, in rows
    qreal itemsAt = 0;
    QString heading;                            // Items, Marks
    // Jump
    struct Box { QString target, name, count, found; int wall = 0; bool now = false, focus = false, empty = false; std::vector<QRgb> dots; };   // dots: a space each, 0 = empty
    std::vector<Box> all;
    // Rename
    QString typed, room;                        // "5 / 8"
    // Wallpaper
    struct Wall { QString target, name; bool now = false, focus = false; };
    std::vector<Wall> walls;
    // Marks
    int marks = 0, markFocus = -1;
    // Search
    QString wanted, found;
    bool wantedFocus = false;
    std::vector<Button> tiers;                  // state Picked: chosen
    struct Type { QString target; QImage sign; bool chosen = false, focus = false; };
    std::vector<Type> types;
    int tierFocus = -1;
};

constexpr int ItemRows = 4;     // the list of items: rows in sight
constexpr int LowRows = 932;    // a phone's fewest rows for this page (UiRoom's low)

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips);
void PaintSign(UiPage& page, const View& v, UiScroll& sign, qint64 nowMs, bool keep);   // the list of items': after Paint
QRectF Window(UiPage& page);           // window units
QRectF ItemsAt(UiPage& page);          // the list of items, which a finger moves
int ItemStep(const UiPage& page);      // a row's height in it, grid pixels
}

#endif
