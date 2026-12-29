/*
    Duotone: the caught page in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_CARDS.md; the approved
    picture: 23-caught-dex (the mock-ups' groupB/ask23-caught-dex), after the game's own registration page.

    The paint alone: CaughtScreenLook.cpp has the words and the input.
*/
#ifndef CAUGHTLOOK_H
#define CAUGHTLOOK_H

#include <vector>

#include <QImage>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QStringList>

#include "UiPage.h"

namespace CaughtLook
{
struct View
{
    QString head;                     // "Pokédex registration completed.", "Gotcha! Patrat was caught!"
    bool lit = false;                 // the yellow band: a new entry
    // the Pokemon, a pixel of its own a pixel, facing left as the game has it (drawn turned to the card)
    QImage figure;
    QPoint at;                        // its corner, seen from its feet
    QRect room;                       // all that its frames may take
    int light = LightMost;            // 0: its black shape only
    static constexpr int LightMost = 8;
    // the card
    QString number, name, kind;       // "010", "Patrat", "Scout Pokémon"
    int gender = 2;                   // 0, 1, or none
    QString level;                    // "Lv. 5"
    std::vector<QImage> types;
    QString tall, heavy;              // "1'08"", "25.6 lbs."
    int rarity = -1;                  // -1: not said (a game without affixes)
    QString rarityWord, affix;
    bool anyAffix = false;
    QImage foot;                      // null: it leaves none
    // the words under it
    QString words;                    // the entry; or what the game is doing (`waits`)
    QString goes;                     // where it goes when it doesn't join the party
    bool waits = false;               // the buttons are locked
    QString nickname, details, done;
    int picked = 0;                   // of the three
};

constexpr const char* Buttons[] = {"caught.nickname", "caught.details", "caught.done"};
constexpr const char *Card = "caught.card", *Words = "caught.words", *Figure = "caught.figure";

// `window`: the whole of it; a phone's page is only its clear area, the ground goes on
void Paint(UiPage& page, const QRectF& window, const View& v, bool rosa);
}

#endif
