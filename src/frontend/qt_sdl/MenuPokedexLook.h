/*
    Duotone: the Pokedex in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md "The Pokedex"; the
    approved pictures: the mock-ups' groupA/pokedex.html, after the game's own Pokedex.

    The paint alone, a function for each page: the list and INFO (MenuPokedexLook.cpp), AREA, CRY, FORMS and MEGA
    (MenuPokedexPagesLook.cpp), the search (MenuPokedexSearchLook.cpp); what they share: MenuPokedexShapes.h.
    MenuPokedexView.cpp says what to show. What can be tapped goes to the page by the names MenuPokedex::tap knows.
*/
#ifndef MENUPOKEDEXLOOK_H
#define MENUPOKEDEXLOOK_H

#include <vector>

#include <QImage>
#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UnovaMapLook.h"

// A battle sprite as it is now, and the part of it all its frames stay in
struct PokedexSprite { QImage image; QRect from; };

struct PokedexListView
{
    QString title, said;               // said: at the left of the white band ("Found 2", what went wrong)
    QString other;                     // the list there is besides this one: its button on a phone, which has no L and R
    int seen = 0, caught = 0;
    struct Row
    {
        QString target, number, name;  // name empty: not seen yet
        QImage picture;
        std::vector<int> types;
        bool caught = false, picked = false;
    };
    std::vector<Row> rows;             // those in view (one more while it moves)
    int first = 0, all = 0;            // the first of `rows` in the list, and how long that is
    double pushed = 0;                 // how much of a row it is moved up
    // The picked one. Not known: it hasn't been seen
    bool known = false;
    PokedexSprite sprite;
    QString category, height, weight;
    QString empty;                     // no rows: why
};

enum class PokedexPage { Info, Area, Cry, Forms, Mega };

// What every page of an entry has
struct PokedexEntryView
{
    PokedexPage page = PokedexPage::Info;
    bool mega = false;                 // it has a Mega form: the page is there
    QString said;                      // on the black bar: what went wrong
    QString name;
    QImage icon;
    PokedexSprite sprite;
};

struct PokedexInfoView
{
    QString number, category, height, weight, seen, words, artists;
    std::vector<int> types;
    bool caught = false;
    QImage footprint;                  // null: none, or it isn't caught
    struct Look { QString target, words; bool there = true, on = false; };
    std::vector<Look> looks;           // four: male, female, shiny, the back
};

struct PokedexAreaView
{
    int season = 0;
    GameMapView map;
    struct Place { QString name, how, levels, chance; };
    std::vector<Place> places;         // those in view (one more while it moves)
    int first = 0, all = 0;
    double pushed = 0;
    bool more = false;                 // it lives in places not reached yet, too (or only)
};

struct PokedexCryView
{
    bool can = true;                   // this game has its cry
    std::vector<float> loud;           // how loud it is, 0 to 1, CrySteps a second; as far as it has been played
};

struct PokedexFormsView
{
    QString look;                      // what the picture shows: "Autumn Form"; empty: no Mega of it was seen
    bool shiny = false;
    int seen = 0, shinySeen = 0;       // forms
    struct Row { QString target, name; bool shiny = false, picked = false; };   // target empty: not seen yet
    std::vector<Row> rows;             // those in view (one more while it moves)
    int first = 0, all = 0;
    double pushed = 0;
    QString artists;
    // MEGA's
    std::vector<int> types;
    QString ability, stone;
};

struct PokedexSearchView
{
    enum Row { Order, Name, Type, Color, Shape, Rows };
    QString title, asks;
    int found = 0;
    Row row = Order;                   // whose choices are at the right
    QString focus;                     // the choice the D-pad is on, by its target; empty: it is on the rows
    int order = 0;
    QString name;                      // typed
    std::vector<int> types;
    int color = -1, shape = -1;        // -1: any; the shape by the game's number
    struct Found { QString target, name; QImage picture; };
    std::vector<Found> first;          // the first ones the name finds, PokedexLook::Search::results at most
    bool keys = true;                  // the letters stand on the page (a phone's slide up)
    bool typing = false;               // the name's line shows where the next letter goes
};

namespace PokedexLook
{
constexpr int CrySteps = 200;          // PokedexCryView::loud's, a second
constexpr const char* Orders[] = {"Number", "A to Z", "Heavy to Light", "Light to Heavy", "Tall to Short", "Short to Tall"};
// The shapes as the game's own search page has them, each by its number in the ROM's list (a/0/9/7 #2)
constexpr int Shapes[] = {0, 8, 1, 7, 5, 12, 13, 3, 6, 4, 2, 9, 11, 10};
constexpr const char* Colors[] = {"Red", "Blue", "Yellow", "Green", "Black", "Brown", "Purple", "Gray", "White", "Pink"};

// Where the lists stand on a page of `high` rows, the game's pixels. 1080: as approved; a phone's low page has fewer
struct Rows
{
    Rows(int high, bool phone);
    int foot;                          // where the bar at the foot begins; 226 on the approved page
    bool low, phone;
};
struct List : Rows
{
    List(int high, bool phone);
    QRect row(int i) const { return QRect(216, top + i * step, 230, 21); }
    QRect view() const { return QRect(216, top, phone ? 244 : 230, rows * step - 2); }   // where a finger pulls it; with the sign that it scrolls
    int top, step, rows;
};
struct Places : Rows                   // AREA's
{
    Places(int high, bool phone, bool more);
    QRect row(int i) const { return QRect(274, top + i * step, wide, step - 2); }
    QRect view() const { return QRect(274, top, 179, rows * step - 2); }
    QRect more() const { return QRect(274, foot - (low ? 32 : 33), 179, 30); }           // "Also found in ..."
    QRect map() const { return QRect(8, low ? 48 : 51, 256, low ? (foot - 51) / 2 * 2 : 168); }
    int top, step, rows, wide;
};
struct Looks : Rows                    // FORMS' and MEGA's
{
    Looks(int high, bool phone, bool mega, int all);
    static constexpr int Step = 21;
    QRect row(int i) const { return QRect(244, top + i * Step, wide, 18); }
    QRect view() const { return QRect(244, top, 201, rows * Step - 3); }
    int top, rows, wide;
};
struct Search : Rows
{
    Search(int high, bool phone);
    QRect row(int i) const;            // a row's label and its value
    QRect order(int i) const, type(int i) const, color(int i) const, shape(int i) const, letter(int i) const, erase() const, result(int i) const;
    QRect field() const { return QRect(266, 49, 184, 24); }
    int apart(int rows, int most) const;   // from one of so many choices under each other to the next
    int results, step;
};

// For PokedexAreaView::map (red, with this as its line): all these places of the map in the game's red at once
QImage LitPlaces(UnovaMap& map, const std::vector<int>& places);

void PaintList(QPainter& p, UiPage& page, const PokedexListView& v, const UiPrompts& tips, const UiPrompts& opens);   // opens: what opens the picked one, under its picture
void PaintInfo(UiPage& page, const PokedexEntryView& e, const PokedexInfoView& v, const UiPrompts& tips);
void PaintArea(QPainter& p, UiPage& page, const RomArt& art, const PokedexEntryView& e, const PokedexAreaView& v, const UiPrompts& tips);
void PaintCry(UiPage& page, const PokedexEntryView& e, const PokedexCryView& v, const UiPrompts& tips);
void PaintForms(QPainter& p, UiPage& page, const PokedexEntryView& e, const PokedexFormsView& v, const UiPrompts& tips);   // and MEGA
void PaintSearch(UiPage& page, const PokedexSearchView& v, const UiPrompts& tips);
}

#endif
