/*
    Duotone: the new-game setup page in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/setup.html.

    The paint alone. NewGameSetup.cpp keeps the choices, the input and the state and says here what to show.
    What can be tapped goes to the page by the name each thing has here (`name`), and NewGameLook::Start.
*/
#ifndef NEWGAMESETUPLOOK_H
#define NEWGAMESETUPLOOK_H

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
    std::vector<Rule> rules;                                                  // more than Seen: they scroll
    int first = 0;                                                            // the first that is seen

    QString cursor;                                                           // the name of what the controller is on; empty: nothing
    bool starting = false;                                                    // START was pressed
    BeforeGame::Behind behind;
    QImage logo;
};

namespace NewGameLook
{
inline constexpr int Seen = 5;                                                // rules at once
inline constexpr const char* Start = "newgame.start";
void Paint(UiPage& page, const NewGameView& v, const UiPrompts& tips);
}

#endif
