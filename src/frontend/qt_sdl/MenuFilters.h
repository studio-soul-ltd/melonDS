/*
    Duotone: the filters over a list of items (GPL-3.0, same as melonDS): what each pocket offers, what is on,
    and the cursor on them. The Bag (MenuBag.cpp) and the Shop (MenuShop.cpp) have one MenuFilters for each of
    their lists. Only in the new look (docs/UI_LOOK_BUILD.md "The filters"); its drawing: MenuFilterLook.h.

    Nothing on = everything is shown. Toggles add up; with a move's types chosen a TM must be of one of them
    too. What kind an item is, is data: the engine library's duo_item_kind (Duotone src/ui/item_kinds.json).

    X goes to the toggles and back to the list, A turns one on or off. The types have a page of their own.
*/
#ifndef MENUFILTERS_H
#define MENUFILTERS_H

#include <functional>
#include <vector>

#include <QJsonObject>
#include <QRectF>
#include <QString>
#include <QStringList>

#include "MenuFilterLook.h"
#include "MenuPad.h"

struct ItemFilter
{
    QString key, words;         // "balls", "POKÉ BALLS"
    int item = 0;               // the item it shows; or
    QString category;           // ... a move's category, as its sign
    int wide = 0;               // FilterToggle's
    QString title, says;        // what it shows, for the item's box; none: the box keeps the picked item
};

// What a screen's targets begin with: "bag.filter." and "bag.ask."
struct FilterNames { QString row, ask; };

class MenuFilters
{
public:
    // A pocket's, from the approved pictures (none: Key Items, Materials), and an item's kind in it: `its` = the
    // pocket the item goes into, `category` a TM's move's
    static const std::vector<ItemFilter>& Of(BagPocket pocket);
    static QString KindOf(BagPocket pocket, int item, BagPocket its, const QString& category);

    // What can be turned on; what is on and no longer offered goes off
    void offer(const std::vector<ItemFilter>& filters);
    bool empty() const { return offered.empty(); }
    bool any() const { return !on.isEmpty() || !types.empty(); }
    bool shows(const QString& kind, int type = -1) const;
    void clear();                                    // all off, the cursor in the list
    void leave() { at = typeAt = -1; asks = false; } // the cursor back to the list

    bool inRow() const { return at >= 0; }           // the cursor is on a toggle, not in the list
    bool asksTypes() const { return asks; }
    // True: the press was the filters', and what is shown may have changed. False: it is the screen's (L, R, B,
    // Start with the cursor on a toggle; everything but X in the list)
    bool pad(const MenuPad& p);
    bool tap(const FilterNames& names, const QString& name, bool beside);   // beside: nothing of the page's

    FilterView view(const FilterNames& names, bool phone) const;
    BagAsk ask(const FilterNames& names) const;      // the types' question; none: not asked
    std::vector<UiPrompt> prompts() const;           // ... of the toggles and the types; B on a toggle is the screen's to name
    const ItemFilter* told() const;                  // the toggle the cursor is on, when it has words
    static QImage IconOf(const ItemFilter& f);
    QJsonObject state(const FilterNames& names, const std::function<QRectF(const QString&)>& placeOf) const;

private:
    void flip(int filter, bool byPad);
    void flipType(int type);
    void stepTypes(const MenuPad& p);

    std::vector<ItemFilter> offered;
    QStringList on;                  // their keys
    std::vector<int> types;          // as they were chosen, the first first
    int at = -1;                     // the cursor's toggle; -1: it is in the list
    bool asks = false;               // the types' page is up
    int typeAt = -1;                 // the cursor's place on it: a type, then ALL TYPES and DONE; -1: a finger opened it
};

#endif
