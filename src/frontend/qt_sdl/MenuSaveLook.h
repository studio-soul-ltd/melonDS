/*
    Duotone: Save in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the approved pictures:
    the mock-ups' groupA/save.html.

    The paint alone, from what MenuSave.cpp gives it: a card over the player's head with the facts of the game's own
    save screen, YES and NO on it while it asks. How far the save is, only the ring of lights at the player's feet
    says (the game draws it). What can be tapped: "save.card", on it "save.yes" and "save.no".
*/
#ifndef MENUSAVELOOK_H
#define MENUSAVELOOK_H

#include <vector>

#include <QImage>
#include <QPointF>
#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"

struct MenuSaveView
{
    QString title, aside;              // aside: after the title, paler
    bool warns = false;                // the title is a warning: in gold, over two lines when it is long
    QString reason;                    // of a warning, in words that aren't ours: instead of the place
    QString note, why;                 // what the last save still waits for, beside another title: in gold, and why under it, instead of the party and the facts
    bool theirs = false;               // ... why is in words that aren't ours
    QString date, clock, place, badges, dex, time;
    std::vector<QImage> party;
    QImage player;                     // the game's own picture of who plays
    bool whole = true;                 // ... from head to foot; else only a small one, shown as it is
    bool asks = false;
    int picked = 0;                    // 0 YES, 1 NO, -1 none
    QString refused;                   // the game said no: instead of the facts at the foot
};

// Where the player stands on the window; none: the map isn't shown
struct SaveSpot { bool known = false; QPointF head; qreal dot = 0; };   // dot: window units a DS pixel

namespace MenuSaveLook
{
// The card as large as approved, over the head with its tail on it; closer together where there is less room over the
// head, and where that isn't enough either, under the feet
struct Places
{
    Places(const UiPage& page, const SaveSpot& player);
    QRect card;                        // without its tail
    bool close = false;                // the parts stand closer together
    bool under = false;                // under the player: the tail points up
    int tail = 0, tailAt = 0;          // how long, the game's pixels (0: none); its point, from the card's left edge
    QRect all() const;                 // with the tail
};

// from 0 to 1: how far the card is there
void Paint(QPainter& p, UiPage& page, const MenuSaveView& v, const SaveSpot& player, const UiPrompts& tips, qreal shown = 1);
}

#endif
