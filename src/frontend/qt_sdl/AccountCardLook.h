/*
    Duotone: the pictures /team shows on Discord, drawn (GPL-3.0, same as melonDS). Duotone docs/ACCOUNT_CLIENT.md "The
    team's pictures"; approved as build/mockups-b2/groupC/discordteam.html.

    A picture of the whole team, and one of each Pokemon, that one drawn as its summary is (MonShapes, MonTables): in the
    new look, with the parts and letters of the player's own game, on a picture of its own instead of the window. Nothing of the game is read here; AccountCards.h gathers what
    they show. Any thread.
*/
#ifndef ACCOUNTCARDLOOK_H
#define ACCOUNTCARDLOOK_H

#include <array>
#include <vector>

#include <QImage>
#include <QSize>
#include <QString>

#include "MonShapes.h"
#include "MonTables.h"
#include "RomArt.h"

namespace AccountCardLook
{
constexpr QSize Size{1202, 926};   // Team's
constexpr int OneWide = 1236, OneMost = 2048;   // One's: as high as what it says needs, at most what the service takes

struct Mon
{
    MonPlate plate;                  // rarity -1: not shown
    bool affixesOn = true;           // this save plays with them
    std::vector<MonAffix> affixes;   // prefixes first
    std::array<QImage, 2> types;
    QImage icon;                     // its small picture (Team's)

    // One's alone
    MonFigure figure;
    MonStrips strips;
    int nature = 0;
    struct Move { QString name; QImage sign; };   // no name: none
    std::array<Move, 4> moves;
    struct Stat { int own = 0, trained = 0, now = 0, evs = 0; };   // without its EVs, with them, and with its affixes
    std::array<Stat, 6> stats;       // HP, Attack, Defense, Speed, Sp. Atk, Sp. Def
};
struct Who { QString player, trainer; bool rosa = false; };   // at Discord; in the game

QImage Team(const RomArt& art, const Who& who, const std::vector<Mon>& mons);   // 1 to 6
QImage One(const RomArt& art, const Who& who, const std::vector<Mon>& mons, int at);
}

#endif
