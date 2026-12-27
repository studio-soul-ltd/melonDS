/*
    Duotone: the Pal Pad in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved pictures: the mock-ups' groupC/gad2-palpad*.

    The paint alone. MenuPalPad.cpp keeps the data, the input and the state and says here what to show; what
    can be tapped goes to the page: "palpad.page" and in it "palpad.coop", "palpad.game", "palpad.key.<n>"
    (the keys 1 to 4 at the foot, only those that have a page), "palpad.close", "palpad.back". The partners
    are only read: nothing happens on one.

    A phone has the sign that the list scrolls (UiScroll.h) for the keys. Where it has fewer rows it shows fewer
    partners, and the two buttons stand at the foot.
*/
#ifndef MENUPALPADLOOK_H
#define MENUPALPADLOOK_H

#include <vector>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UiScroll.h"

namespace PalPadLook
{
constexpr int Seen = 6;       // partners on a page
int SeenOn(int high);         // ... of so many rows (UiPage::high)
constexpr int PhoneRows = 848; // the fewest rows it stands on: the game's frame doesn't get lower
constexpr int MostPages = 4;  // (the list keeps 24)

struct Partner { QString name, last, sessions, battles; bool here = false; };

struct View
{
    std::vector<Partner> partners;        // from the first in sight on, one more than is seen while the list moves
    int first = 0;                        // grid pixels the list is moved up by
    int picked = -1;                      // one of partners
    int pages = 1, page = 0;
    UiScroll::Length list;                // in partners
    QString name, id, count, sessions, battles;
    bool now = false;                     // co-op is on
    QString with;                         // ... with whom
    UiState coop = UiState::Plain, game = UiState::Plain;
    QString none;                         // nobody yet: said in the first place
    QString says;                         // over the card: what a button does, what went wrong
    bool warns = false;                   // ... the latter
};

QRect ListAt(int high);
constexpr int Step = 30 * 4;              // from one partner to the next, grid pixels

void Paint(UiPage& page, const View& v, const UiPrompts& tips);
}

#endif
