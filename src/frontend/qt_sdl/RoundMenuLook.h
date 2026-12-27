/*
    Duotone: the round button and its menu in battle, in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/round2-*.

    The paint alone. RoundMenu.cpp keeps the items, the input and the state and says here what to show; what
    can be tapped goes to the page: "round.button", and with the menu open "round.card", in it "round.close"
    (a phone's) and "round.<key>" of each row ("round.save").
*/
#ifndef ROUNDMENULOOK_H
#define ROUNDMENULOOK_H

#include "DebugCardLook.h"
#include "UiPrompts.h"

struct RoundMenuView
{
    bool inBattle = true;   // the button stands top left; on a phone's map bottom right
    bool open = false;
    bool phone = false;     // the open menu: larger, in the middle, everything behind it dimmed
    bool rosa = false;
    DebugCard card;
};

namespace RoundMenuLook
{
void Paint(UiPage& page, const RoundMenuView& v, const UiPrompts& tips);
}

#endif
