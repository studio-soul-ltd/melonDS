/*
    Duotone: "Keys and buttons" in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the approved
    pictures: the mock-ups' groupA/keys-*. A computer only, as the page is.

    The paint alone. KeyBindingsPage.cpp keeps the bindings, the input and the questions and says here what to show; what
    can be tapped goes to the page: "keys.slot.<n>", "keys.tab.<n>" (0 the keyboard, 1 the controller), "keys.yes",
    "keys.no", "keys.cross", "keys.arrow".
*/
#ifndef KEYBINDINGSPAGELOOK_H
#define KEYBINDINGSPAGELOOK_H

#include <vector>

#include <QImage>
#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"

namespace KeysLook
{
// What can be tapped once: the names in the page's targets (UiTargets)
constexpr const char *Yes = "keys.yes", *No = "keys.no", *Cross = "keys.cross", *Arrow = "keys.arrow";
constexpr int LeftRows = 9, Slots = 19;          // the left column's, the last of them Reset; then the right one's

struct Slot
{
    enum State { Plain, Picked, Waits, Same } state = Plain;   // Waits: picked, for its new key; Same: what a question is about too
    QString name;
    QString value;                                // its key or button; empty: none. Reset: what A does
    std::vector<QImage> pictures;                 // a controller's button; none: its name on a cap, as a key's
    bool shared = false;                          // another action has it too
};

struct View
{
    std::vector<Slot> places;                     // Slots of them
    int tab = 0;
    QString found;                                // the Controller tab: which there is, or that there is none
    bool there = false;
    QString help;                                 // one line or two
    int answer = -1;                              // a question's: 0 YES, 1 NO; -1: none is asked
    QString foot;                                 // while it waits: what to press, in words (no prompts then)
};

QRect SlotAt(int slot);
void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips);
}

#endif
