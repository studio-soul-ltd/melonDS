/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).
    The starter choice and Bianca's support gift: the presses the game would lose. TextUI.h; what the screen is:
    TextUIStarter.cpp.
*/
#include "TextUI.h"
#include "TextUIShared.h"
#include "TouchControls.h"

using namespace melonDS;
using namespace TextUIShared;

// The game takes the player's first key only to show its cursor, and shows it on Tepig: a press lost, and not the one
// shown as picked here. So it is told, as soon as the choice was read, what that key would tell it, on the one shown.
// In both looks
void TextUI::tellStarterCursor(NDS* nds, const Starter& st)
{
    constexpr u32 ShowsCursor = 3;
    if (Rd32(nds, pselWork + PselStep) != PselChoose || !Rd32(nds, pselWork + PselTouched)) return;
    Wr32(nds, pselWork + PselCursor, (u32)st.sel);
    Wr32(nds, pselWork + PselTouched, 0);
    Wr32(nds, pselWork + PselStep, ShowsCursor);
    pselBacking = true;   // (step 3 again: still the choice)
}

bool TextUI::starterKeeps() const { return state.starter.waits && starterLook.now(TouchControls::PhoneLayout()); }

// The gift's list isn't there yet: the game would lose these to her message, so they go to the menu when it is
void TextUI::keepStarterPresses(u32& mask, u32 pad)
{
    for (const u32 b : {BtnLeft, BtnUp, BtnRight, BtnDown, BtnA})
    {
        const bool asked = !presses.empty() && presses.back() == BtnA;
        if (!(pad & b) && (starterLastPad & b) && !asked) presses.push_back(b == BtnLeft ? BtnUp : b == BtnRight ? BtnDown : b);
        mask |= b;
    }
}
