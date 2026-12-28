/*
    Duotone: "Nate or Rosa" in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved pictures: the mock-ups' groupC/picker.html.

    The paint alone (CharacterPicker.cpp keeps the choice). To tap: "picker.nate", "picker.rosa",
    "picker.start". The page's player is the one that is picked: paint it with rosa = v.rosa.
*/
#ifndef CHARACTERPICKERLOOK_H
#define CHARACTERPICKERLOOK_H

#include "BeforeGameLook.h"
#include "PlayerArt.h"

struct PickerView
{
    bool rosa = false;       // the one that is picked
    int step = 0;            // which of the running pictures shows, on the picked card
    bool starting = false;
    const PlayerArt* art = nullptr;   // the players' pictures; one that isn't there leaves its place empty
    BeforeGame::Behind behind;
    QImage logo;
};

namespace PickerLook
{
void Paint(UiPage& page, const PickerView& v, const UiPrompts& tips);
}

#endif
