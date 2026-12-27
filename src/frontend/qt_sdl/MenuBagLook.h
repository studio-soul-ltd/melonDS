/*
    Duotone: the Bag in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the approved
    pictures: the mock-ups' groupA/bag.html, and bagmats.html for the Materials.

    The paint alone. MenuBag.cpp keeps the data, the input and the state and says here what to show. What can be
    tapped goes to the page. While nothing is asked: "bag.window" and in it "bag.pocket.<key>", "bag.prev" and
    "bag.next" (the arrows at the pocket's name), each row's own name, "bag.close" and "bag.back". While
    something is asked, only that: "bag.ask.say" and the answers. The filters over the list (MenuFilterLook.h)
    go by their own names; while a move's types are asked for they and the types can be tapped too.
    The list's sign on a phone (UiScroll) is the screen's: it comes over the page, at BagShapes::Places::scroll.
*/
#ifndef MENUBAGLOOK_H
#define MENUBAGLOOK_H

#include <vector>

#include <QImage>
#include <QString>

#include "MenuFilterLook.h"

struct BagView
{
    using Pocket = BagPocket;        // as MenuBag's pockets
    struct Side { QString key; Pocket pocket; };
    std::vector<Side> pockets;       // those that can be opened: "bag.pocket.<key>"
    Pocket pocket = Pocket::Items;
    QString pocketName;              // on the black plate
    QString name, money;

    FilterView filters;              // over the list; none: the list has their room too
    std::vector<BagRow> rows;        // the rows in view, from the list's row `top` on: two items each
    int top = 0, all = 0;            // all: the list's rows
    qreal pushed = 0;                // 0..1: how far the first row is scrolled out
    int picked = -1;                 // in `rows`; -1: none in view
    bool moving = false;             // the picked one is carried

    QString title, words;            // of the picked item (it may be out of view); no title: nothing is picked
    QImage icon;
    bool isMove = false;
    BagShapes::Move move;            // a TM's
    QString said, names;             // the white box's words, and names after them ("Can learn: ", ...)
    BagAsk ask;
};

namespace BagLook
{
// The page's places for what `v` shows
BagShapes::Places PlacesOf(const UiPage& page, const BagView& v);
void Paint(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const BagView& v, const UiPrompts& tips);
}

#endif
