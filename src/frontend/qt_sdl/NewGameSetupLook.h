/*
    Duotone: the new-game setup page in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/setup.html.

    The paint alone. NewGameSetup.cpp keeps the choices, the input and the state and says here what to show.
    What can be tapped goes to the page by the name each thing has here (`name`), and NewGameLook::Start.
*/
#ifndef NEWGAMESETUPLOOK_H
#define NEWGAMESETUPLOOK_H

#include <utility>
#include <vector>

#include <QImage>
#include <QString>
#include <QStringList>

#include "BeforeGameLook.h"

struct NewGameView
{
    struct Choice { QString name, words; QString line; };                     // line: a preset's second one
    struct Mon { QString name, words; QImage icon; };                         // icon: the PC's (its first frame shows)
    struct Rule
    {
        QString name, words, line;
        bool on = true, canSwitch = false;
        bool unfinished = false;                                              // the WIP tag
    };

    std::vector<Choice> presets;
    int preset = 0;
    std::vector<Choice> starts;                                               // how the story starts
    int start = 0;
    QString startTitle;                                                       // of the box that tells of it, its lines
    QStringList startLines;
    // Instead of the box: a line, and the Pokemon to pick ("YOUR FIRST POKÉMON": three)
    struct Picks { QString heading; std::vector<Mon> mons; int picked = 0; };
    std::vector<Picks> picks;
    QString picksLine;

    QString summary;                                                          // "All on", "Off: Level cap"
    std::vector<Rule> rules;                                                  // more than there is room for: they scroll
    // How far the two parts are scrolled (NewGameLook::Places): the rules in rows, the left column in grid pixels
    qreal rulesAt = 0, columnAt = 0;

    QString cursor;                                                           // the name of what the controller is on; empty: nothing
    bool starting = false;                                                    // START was pressed
    BeforeGame::Behind behind;
    QImage logo;
};

namespace NewGameLook
{
inline constexpr int Seen = 5;                                                // rules at once on the whole page
inline constexpr const char* Start = "newgame.start";

// Where things are, on the page's rows. A phone's page of fewer rows shows less of the left column, which scrolls
// freely, and of the rules, which scroll by rows; each with its sign (UiScroll) at the right end of its `view`.
// `r`, `all`: as if nothing was scrolled
struct Places
{
    struct Part { QRect view; int all = 0, shown = 0; bool scrolls = false; };   // scrolls: with the sign, as a finger pulls it
    Places(const UiPage& page, int rules);

    static constexpr int RuleStep = 126, ColumnHigh = 746;                    // the whole column
    int high;
    Part column, rules;                                                       // all, shown: grid pixels; rules: rows
    QRect card;                                                               // round the rules

    QRect preset(int i) const;
    QRect start(int i) const;
    QRect mon(int row, int i) const;
    QRect rule(int i) const;
    // From where to where in the column the thing of that name goes, from its top; empty: it isn't in it
    static std::pair<int, int> inColumn(const NewGameView& v, const QString& name);
};
void Paint(QPainter& p, UiPage& page, const NewGameView& v, const UiPrompts& tips);
}

#endif
