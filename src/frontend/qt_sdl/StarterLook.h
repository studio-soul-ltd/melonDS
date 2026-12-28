/*
    Duotone: the starter choice and Bianca's support gift in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupB/starter-*, partner-* and ask26-*.

    Three slanted panels, the picked Pokemon in its colours; a window at the bottom left with who it is, what it
    does and its moves. MORE makes the window higher: evolution, ability, base stats. The question (Yes, No)
    is asked in the same window. The paint alone: TextUIStarter.cpp reads the game and keeps the choice. What
    can be tapped goes to the page: "starter.mon.0" to ".2", "starter.more", "starter.yes", "starter.no";
    "starter.paper" is the window, which keeps a tap from what is behind it. A later one lies over an earlier one.
*/
#ifndef STARTERLOOK_H
#define STARTERLOOK_H

#include <array>
#include <functional>
#include <vector>

#include <QImage>
#include <QRectF>
#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UiRoom.h"

namespace StarterLook
{
enum class Theme { Grass, Fire, Water, Dark, Fighting, Fairy };

struct Move { QString name; int type = 0; };                                      // no name: a free place
struct Stage { QString name, how; QImage picture; std::vector<QImage> types; };   // how: the step to it ("Lv 17"); types: 32 x 16
struct Ability { QString name, words; };

struct Mon
{
    Theme theme = Theme::Grass;
    QString name, role;
    QString kind, after;                  // "The Grass-type Pokémon": "Grass" in its colour, "-type Pokémon"
    std::array<Move, 4> moves;
    std::vector<Stage> stages;            // from itself on
    Ability ability, hidden;
    std::array<int, 6> base{};            // HP, Attack, Defense, Sp. Atk, Sp. Def, Speed
};

// ---- where everything is at a moment ----
struct Goal
{
    int picked = 0;
    bool open = false, asking = false;    // open: MORE. asking: it was chosen, the others are gone
    bool operator==(const Goal& o) const { return picked == o.picked && open == o.open && asking == o.asking; }
};

struct Panel { qreal left = 0, right = 0, zoom = 0, light = 0, across = 0, down = 0; };   // the approved picture's pixels; light: 0 a shadow, 1 in colour
struct Moment { std::array<Panel, 3> panels; qreal open = 0; int shown = 0; };           // shown: whose colours and words

// The way from one state to the next. Milliseconds are passed in; it asks no clock
class Motion
{
public:
    void aim(const Goal& next, bool phone, qint64 now);   // the first time it is there at once
    Moment at(qint64 now) const;
    bool moving(qint64 now) const;
    void reset() { *this = Motion(); }

private:
    bool begun = false, phone = false;
    Goal goal;
    Moment from, to;
    qint64 panelsFrom = 0, windowFrom = 0;
};

enum class Answer { None, Yes, No };

struct View
{
    std::array<Mon, 3> mons;
    std::array<QImage, 3> pictures;       // this moment's, the game's pixels
    struct Stance { QRect still, now; };  // what it fills of its picture: standing still, and at this moment
    std::array<Stance, 3> stances;        // (empty: the whole picture)
    Moment moment;
    Goal goal;
    Answer answer = Answer::None;         // which one is lit; None: nothing is asked
    QStringList question;                 // its two halves: on one line where they fit
    QString received;                     // "Hilda received Cleffa!": alone in the window
    qreal hop = 0, tilt = 0;              // the chosen one is happy: up by this part of its height, turned by degrees
};

int Low();   // its room's fewest rows: the open window's height
constexpr const char* MonTarget = "starter.mon.", *PaperTarget = "starter.paper", *MoreTarget = "starter.more", *YesTarget = "starter.yes", *NoTarget = "starter.no";
void Paint(QPainter& p, UiPage& page, const View& v, bool rosa, QSizeF glass, const std::function<KeyBindings::Hint(int)>& hint);
}

#endif
