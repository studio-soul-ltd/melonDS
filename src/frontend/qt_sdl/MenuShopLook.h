/*
    Duotone: the Poke Mart in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md "The
    Shop"; the approved pictures: the mock-ups' groupA/shop.html.

    The paint alone. MenuShop.cpp keeps the data, the input and the state and says here what to show. What can
    be tapped goes to the page, by the names MenuShopPage.h lists: on the clerk's menu "shop.menu.<answer>"; on
    the page "shop.window" and in it the filters, the pockets, each row's own name, "shop.close" and
    "shop.back"; while something is asked only that: "shop.ask.say", and a number's ".panel", ".plus", ".minus",
    ".ok", the answers' own names, or the types' (MenuFilters.h).

    Buying, the left side is a window onto the map: the game has moved its camera to the counter by then, and
    nothing is painted there, so it is the game itself that shows, live.
*/
#ifndef MENUSHOPLOOK_H
#define MENUSHOPLOOK_H

#include <vector>

#include <QImage>
#include <QString>

#include "MenuFilterLook.h"

// The clerk's menu, on the map
struct ClerkView
{
    QString words, money;            // what the clerk says, its own line breaks kept
    int picked = 0;                  // BUY, SELL, NO THANKS!
};

struct ShopView
{
    enum class Side { Counter, Pockets } side = Side::Counter;   // what the left side shows: buying, or selling
    QString title, right, money;     // right: beside the title's line (the player's name; when the dealer has new goods)
    QString place;                   // Counter: under the view

    FilterView filters;              // over the list, always: the counter's kinds, or the pocket's
    BagPocket pocket = BagPocket::Items;
    QString pocketName;              // Pockets: on the black plate
    std::vector<std::pair<QString, BagPocket>> pockets;   // Pockets: those that can be opened, with their targets

    std::vector<BagRow> rows;        // the rows in view, from the list's row `top` on: two items each
    int top = 0, all = 0;            // all: the list's rows
    qreal pushed = 0;                // 0..1: how far the first row is scrolled out
    int picked = -1;                 // in `rows`; -1: none in view

    QString name, words;             // of the picked item, in its box; no name: nothing is picked
    QString left, corner;            // beside its name: when it is back; how many are in the Bag, or its price
    QImage icon;
    QString said;                    // the white box's

    BagAsk ask;                      // how many, whether that is right, or which types; or what the clerk says after a deal
    struct Sums { QString bagNow, bagThen, moneyNow, moneyThen, bonus, most; } sums;   // ... what the number changes, and the most there can be ("MAX 16")
};

namespace ShopLook
{
// The page's places with a list of `all` rows, the filters always over it. On a phone its sign (UiScroll) is the screen's,
// at Places::scroll, unless something is asked
BagShapes::Places PlacesOf(const UiPage& page, int all);

void PaintClerk(QPainter& p, UiPage& page, const RomArt& art, const ClerkView& v, const UiPrompts& tips);
void Paint(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const ShopView& v, const UiPrompts& tips);
}

#endif
