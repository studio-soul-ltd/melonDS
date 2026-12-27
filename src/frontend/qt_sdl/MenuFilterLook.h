/*
    Duotone: the filters over a list of items in the new look (GPL-3.0, same as melonDS): the Bag's and the
    Shop's. Duotone docs/UI_LOOK_BUILD.md "The filters"; the approved pictures: the mock-ups' groupA/bag.html
    and shop.html.

    A row of toggles, the list a row shorter under it (BagShapes::Places: `under`), and the page that asks for a move's types: 18 more
    toggles in the list's place. Only drawing and places; what they do is MenuFilters.h's.
*/
#ifndef MENUFILTERLOOK_H
#define MENUFILTERLOOK_H

#include <vector>

#include <QImage>
#include <QRect>
#include <QString>

#include "MenuBagShapes.h"

struct FilterToggle
{
    QString target, words;     // target: what a tap on it is called, "bag.filter.balls"
    QImage icon;
    bool on = false;
    bool category = false;     // the icon is a move category's sign, wider than an item's
    bool opens = false;        // the types': with the sign that there is more under it while none is chosen
    std::vector<int> types;    // their signs: a type's own toggle, before its words; or those that are chosen
    int wide = 0;              // grid pixels; 0: as the others of its row
    void add(PictureKey& key) const;
};

// What a page shows of its filters; no row: it has none
struct FilterView
{
    std::vector<FilterToggle> row, types;   // types: while they are asked for
    int at = -1, typeAt = -1;               // the cursor's place in each; -1: not there
    bool phone = false;                     // the types stand a finger apart
    void add(PictureKey& key) const;        // the row, for a piece that has all of it
};

namespace FilterLook
{
// The page's places with a list of `all` rows, the filters over it or not
BagShapes::Places PlacesOf(const UiPage& page, int all, bool filters);

void DrawRow(UiPainter& ui, const FilterView& v, const BagShapes::Places& at);     // into a piece that has more in it
void Paint(UiPage& page, const FilterView& v, const BagShapes::Places& at);        // each a piece of its own, with what can be tapped
void PaintTypes(UiPage& page, const FilterView& v, const BagShapes::Places& at);   // over the dimmed page: the row once more, bright, and the types in the list's place
}

#endif
