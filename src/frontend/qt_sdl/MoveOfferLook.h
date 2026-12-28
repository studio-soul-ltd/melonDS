/*
    Duotone: the move offer's card in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupB/ask08-newmove and ask17-phonecards.

    The new move on paper, the four known ones as the battle's buttons, what is forgotten, Learn and Skip.
    The paint alone: MoveOfferScreen.cpp keeps the choice and its input. The same card stands at the right of
    a battle and in the middle of the map. What can be tapped goes to the page: "offer.move.0" to ".3",
    "offer.learn", "offer.skip".
*/
#ifndef MOVEOFFERLOOK_H
#define MOVEOFFERLOOK_H

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QString>
#include <array>

#include "UiPage.h"

namespace MoveOfferLook
{
struct Move
{
    QString name;                         // empty: a free place
    int type = 0, power = 0, accuracy = 0, pp = 0, maxPp = 0;   // power 0: none; accuracy over 100: it never misses
    QString category;                     // "status", "physical", "special"
    QImage typeSign, categorySign;        // 32 x 16
};

struct View
{
    Move offered;
    QString about;                        // what the offered one does
    std::array<Move, 4> known;
    int picked = -1;                      // the place it would take; -1: none yet
    bool cursor = false;                  // the controller's corners: round it,
    bool onLearn = false;                 // ... or round Learn
    QString said;                         // what happens on Learn
};

// Where things are on the card, grid pixels from its corner
struct Places
{
    QSize size, button;                   // button: a move's, the game's pixels
    QRect head, paper, below, learn, skip;
    std::array<QRect, 4> moves;
    int belowIdle;                        // `below` is only this high while no known move is picked
};
const Places& PlacesOf(bool phone);

// Where the card's corner is on a page: at the right of a battle; in the middle of the map
QPoint InBattle(bool phone);
QPoint OnMap(bool phone);

// The room to give the page in a battle: its side panel's corner, and the battle screen's units for a grid pixel
QRectF BattleRoom(QPointF sidePanel, qreal unit);

const char* MoveTarget(int slot);
constexpr const char* LearnTarget = "offer.learn", *SkipTarget = "offer.skip";
void Paint(UiPage& page, const View& v, bool rosa, QPoint at);
}

#endif
