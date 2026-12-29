/*
    Duotone: the route Pokedex in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md "The route
    Pokedex"; the approved pictures: the mock-ups' groupC/routedex.html, after the game's Habitat List.

    The paint alone, for its two pages: the map with the list of places, and one place's Pokemon. MenuRouteDex.cpp
    keeps the data, the input and the state and says here what to show. What can be tapped goes to the page, by the
    names MenuRouteDexPage.h lists.
*/
#ifndef MENUROUTEDEXLOOK_H
#define MENUROUTEDEXLOOK_H

#include <vector>

#include <QImage>
#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UnovaMapLook.h"

struct RouteDexMapView
{
    QString season, total;             // the title's right end: "Winter", "Caught 2 / 41"
    GameMapView map;
    bool closeUp = false;
    // The list: the places reached that have wild Pokemon, those in view (one more while it moves)
    struct Place
    {
        QString target, name;          // target: what a tap on it is called
        enum class Mark { None, New, Seen, Caught } mark = Mark::None;   // something new there; all of it seen; all caught
        bool picked = false;
    };
    std::vector<Place> places;
    int first = 0, all = 0;            // the first of `places` in the list, and how long that is
    double pushed = 0;                 // how much of a row it is moved up
    // The picked place
    QString name, words;               // no name: nothing is picked, and the words stand alone
    bool can = false;                  // it has Pokemon to see
    int caught = 0, kinds = 0;
    struct Line { QString what, value; bool waits = false; };   // waits: for its Trainers to be beaten
    std::vector<Line> lines;           // RouteDexLook::Lines at most
    struct Kind { QImage picture; bool caught = false; };       // picture null: not seen yet
    std::vector<Kind> some;            // the first RouteDexLook::Kinds of them: all, or one fewer and "and 12 more"
};

struct RouteDexPlaceView
{
    QString name, season;
    int seen = 0, caught = 0, kinds = 0;
    QString words;                     // where these Pokemon live
    QString oddsOf;                    // whose odds these are, over them
    struct Odds { int tier; QString chance; };
    std::vector<Odds> odds;
    enum class Stamp { None, Seen, Caught } stamp = Stamp::None;
    struct Tab { QString target, words; bool there = true, on = false; };
    std::vector<Tab> tabs;             // four; not there: no Pokemon live so
    bool water = false;                // what they stand on
    struct Cell
    {
        QString target, name, level, chance;
        QString more;                  // under the level: "Dark grass", a tier
        int tier = 0, moreTier = 0;    // the tier whose colour the name, or `more`, has (0: plain)
        QImage picture;                // null: not seen yet, a "?"
        bool caught = false, fresh = false, picked = false;
    };
    std::vector<Cell> cells;           // those in view, whole rows of them
    int first = 0, rows = 0;           // the first row in view, and how many there are
    double pushed = 0;
    // Its shaking grass before the Trainers are beaten: words in a box instead of the cells
    QStringList locked;
    int beaten = 0, trainers = 0;
    // The picked one
    QString title;
    std::vector<int> types;            // none: not seen yet
    struct Fact { QString what, value, brief; };   // brief: instead of a value too long for the card
    std::vector<Fact> facts;           // four at most
    bool known = false;                // it was seen: its sprite stands there (`sprite`), else "Undiscovered"
    QImage sprite;
    QRect spriteFrom;                  // the part of it all its frames stay in
};

namespace RouteDexLook
{
constexpr int Lines = 5, Kinds = 5;               // what the map's page has room for
constexpr int Across = 3;                         // a place's cells beside each other

// Where a page's lists stand on `high` rows. 1080: as approved; a phone's low page has fewer rows of them
struct Places                                     // the map's page
{
    explicit Places(int high);
    QSize shown(bool closeUp) const { const int pixel = closeUp ? 8 : 4; return QSize(map.width() / pixel, map.height() / pixel); }   // the map pixels in view
    QRect row(int i) const { return QRect(list.x(), list.y() + i * Step, list.width(), 92); }
    static constexpr int Step = 96;
    int less;                                     // how many rows the page is lower than approved, in eights
    int rows;                                     // of the list, in view
    QRect map, list, bar;                         // list: where a finger pulls it; bar: and where its bar is felt
    int field;                                    // the top of what is under the list
};
struct Cells                                      // a place's
{
    Cells(int high, bool phone);                  // phone: beside them stands the sign that they scroll
    QRect at(int i) const { return QRect(left + i % Across * across, first + i / Across * step, wide * 4, (step - 8) / 4 * 4); }
    int less, squeeze;                            // squeeze: how much of that the white plate gives, the game's pixels
    int rows, step;
    QRect list, bar;

private:
    int left, across, wide, first;
};
void PaintMap(QPainter& p, UiPage& page, const RomArt& art, const RouteDexMapView& v, const UiPrompts& tips);
void PaintPlace(QPainter& p, UiPage& page, const RouteDexPlaceView& v, const UiPrompts& tips);
}

#endif
