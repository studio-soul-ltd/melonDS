/*
    Duotone: the pictures /team shows on Discord, drawn (GPL-3.0, same as melonDS). Duotone docs/ACCOUNT_CLIENT.md "The
    team's pictures"; approved as build/mockups-b2/groupC/discordteam.html.

    A picture of the whole team, and one of each Pokemon: in the new look, with the parts and letters of the player's own
    game, on a picture of its own instead of the window. Nothing of the game is read here; AccountCards.h gathers what
    they show. Any thread.
*/
#ifndef ACCOUNTCARDLOOK_H
#define ACCOUNTCARDLOOK_H

#include <array>
#include <vector>

#include <QImage>
#include <QSize>
#include <QString>

#include "RomArt.h"

namespace AccountCardLook
{
constexpr QSize Size{1202, 926};
constexpr int MostAffixes = 6;       // of one Pokemon, with their texts

struct Affix { bool prefix = true; QString name, text; };
struct Mon
{
    QString name;                    // what the player calls it, else its species
    int gender = 2, level = 1;       // 0 male, 1 female, 2 none
    int rarity = -1;                 // 0 to 4; -1: not shown
    bool affixesOn = true;           // this save plays with them
    std::vector<Affix> affixes;      // prefixes first
    std::array<QImage, 2> types;
    QImage icon, front;              // its small picture, and in battle from the front (One's)
};
struct Who { QString player, trainer; bool rosa = false; };   // at Discord; in the game

QImage Team(const RomArt& art, const Who& who, const std::vector<Mon>& mons);   // 1 to 6
QImage One(const RomArt& art, const Who& who, const std::vector<Mon>& mons, int at);
}

#endif
