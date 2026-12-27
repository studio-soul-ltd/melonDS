/*
    Duotone: the dressing room's interface: where its parts are and how they are drawn (GPL-3.0, same
    as melonDS). Duotone's docs/DRESS_UP.md "The room's screen"; the page itself: MenuDressing.cpp.

    The layout is worked out from the window alone, once per paint; Targets() lists what can be
    touched, and the controller's focus walks the same list. Shown is everything the interface says:
    the page fills it in, nothing here knows a prop's rules or the save.
*/
#ifndef DRESSINGINTERFACE_H
#define DRESSINGINTERFACE_H

#include <array>
#include <optional>
#include <vector>

#include <QImage>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>

#include "MenuScreens.h"
#include "MenuScroll.h"

namespace DressingInterface
{
enum Tab { TabHead, TabFace, TabEars, TabBody, TabWaist, TabHands, TabCount };
extern const char* const TabNames[TabCount];

// Something that can be pressed. n: the tab, or the prop's place on the shelf.
enum class Control { None, Back, Form, Everyday, Figure, TiltLeft, TiltRight, Turn, Hide, Undo, Tab, Prop, Other, TakeOff };
struct Target
{
    Control is = Control::None;
    int n = 0;
    bool operator==(const Target& o) const { return is == o.is && n == o.n; }
};
const char* Name(Control c);

struct Item
{
    int prop = 0;
    QImage picture;
    QString line;       // "2 free", "Worn"
    bool on = false;    // this Pokemon wears it
    bool open = true;   // it can be put on
};

struct Shown
{
    QString name, side;            // "Lucario", "Seen from the front"
    QString form;                  // the form being dressed, when there are others: the card is a button then
    bool everyday = false;         // this form has a look of its own to give up
    QString count;                 // "3 props on"
    int tab = TabHead;
    std::array<QImage, TabCount> tabPictures;
    std::array<bool, TabCount> tabOn{};
    std::vector<Item> shelf;
    QString nothing;               // what an empty shelf says
    // the prop chosen (picture null: none), or what the screen has to say
    QImage chosen;
    QString title, line;
    bool takeOff = false;
    QString other;                 // "Other ear": empty = no such button
    bool canOther = false;         // ... and it does something
    bool canChange = false;        // the chosen prop can be tilted here
    bool hidden = false, canHide = false, canUndo = false;
    int tilt = 0;                  // degrees, clockwise
};

struct Layout
{
    qreal s = 1;                   // window pixels per pixel of the design (1920 x 1080, a phone 2400 x 1080)
    bool phone = false;
    QRectF window;
    QRectF stage;                  // the part of the window the Pokemon has to itself
    QPointF feet;                  // where it stands
    qreal zoom = 1;                // the room's: smaller where the window is narrower than the design
    QRectF panel, title, shelf, strip, takeOff, other, picture, words;
    std::array<QRectF, TabCount> tabs;
    QRectF back, name, everyday;
    QRectF tiltLeft, tilted, tiltRight, turn, hide, undo;
    qreal row = 1;                 // one row of the shelf, with its gap
    static const int Columns = 4, Rows = 3;
    // A prop's tile, `moved` pixels of the shelf scrolled away
    QRectF tile(int n, qreal moved) const;
};
// everyday: with the button that gives a form's own look up
Layout MakeLayout(const MenuStyle::Canvas& c, bool everyday);
// What can be pressed now; the shelf's tiles only as far as they are in view
std::vector<std::pair<Target, QRectF>> Targets(const Layout& l, const Shown& s, const MenuScroll& scroll);
void Paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const Layout& l, const Shown& s,
           const MenuScroll& scroll, const std::optional<Target>& focus);
// The mirror's glass over what it shows: a cool veil, two soft streaks, the dark edge under the wood
void PaintGlass(QPainter& p, const MenuStyle::Theme& t, const QPolygonF& glass);
}

#endif
