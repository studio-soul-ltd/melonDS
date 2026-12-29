/*
    Duotone: Save in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the approved pictures:
    the mock-ups' groupA/save.html.

    The paint alone, from what MenuSave.cpp gives it: a card over the player's head with the facts of the game's own
    save screen, YES and NO on it while it asks. How far the save is, only the ring of lights at the player's feet
    says (the game draws it). What can be tapped: "save.card", on it "save.yes" and "save.no".
*/
#ifndef MENUSAVELOOK_H
#define MENUSAVELOOK_H

#include <optional>
#include <vector>

#include <QImage>
#include <QPointF>
#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UiRoom.h"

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
struct Form
{
    bool close = false;                // the parts stand closer together
    bool under = false;                // under the player: the tail points up
    const char* name() const { return under ? "under" : close ? "close" : "large"; }   // for the tests
};
Form FormFor(const UiPage& page, const SaveSpot& player);

// The form while the page is up: YES and NO never change places under a finger because the player's place came out a
// pixel higher. The page that shows the card holds it
class KeptForm
{
public:
    void forget() { form.reset(); }    // the page opens
    // The kept one, for as long as there is the same room; else what fits there now. settled: this is the window's own
    // paint and the player's place is at rest, so from here on that one is kept
    Form in(const UiRoom& room, const UiPage& page, const SaveSpot& player, bool settled);

private:
    std::optional<Form> form;
    QRectF at;                         // the room it was chosen for
    bool phone = false;
};

struct Places
{
    Places(const UiPage& page, const SaveSpot& player, const Form& form);
    Form form;                         // as given; without a player always as large as approved
    QRect card;                        // without its tail
    int tail = 0, tailAt = 0;          // how long, the game's pixels (0: none); its point, from the card's left edge
    QRect all() const;                 // with the tail
};

// from 0 to 1: how far the card is there
void Paint(QPainter& p, UiPage& page, const MenuSaveView& v, const Places& at, const UiPrompts& tips, qreal shown = 1);
}

#endif
