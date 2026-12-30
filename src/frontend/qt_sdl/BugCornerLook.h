/*
    Duotone: the red "!" and its menu in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md;
    the approved pictures: the mock-ups' groupC/bug.html (the X menu) and battle-report/page.html (battles).

    The paint alone, for each screen that has the button: the X menu (MenuXMenuLook.h) and battles
    (BattleBugButton.h). BugCorner.h decides what is shown. Its tap names: "corner.button", and while it is open
    "corner.card" with "corner.<key>" of each row in it.
*/
#ifndef BUGCORNERLOOK_H
#define BUGCORNERLOOK_H

#include <string>
#include <vector>

#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"

struct BugCornerView
{
    struct Row { std::string key; QString label, sub; bool check = false, on = false; };   // check: a checkbox, `on` = ticked
    bool open = false;
    bool words = true;                                 // "FOUND AN ISSUE?" beside the "!"
    std::vector<Row> rows;
    int picked = -1;                                   // the controller's row, -1 none
};

namespace BugCornerLook
{
constexpr QRect Button(34, 34, 104, 104);              // the "!"; the rest stands by it, the whole moved with a page's shift
constexpr QRect Words(130, 46, 344, 80);               // the plate, from under the "!"
constexpr int Gap = 14;                                // between the open menu's rows
int GapOn(const BugCornerView& v, int high);           // ... smaller where the menu has only `high` rows of the page, from its shift on
QRect Card(const BugCornerView& v, int gap = Gap);     // the open menu
QRect RowAt(const BugCornerView& v, int i, int gap = Gap);
// key: what opens it, under the closed button. shift: where it stands; drawn: where its picture is now (an X
// menu's slides in, what can be tapped waits in its place)
void Paint(UiPage& page, const BugCornerView& v, const UiPrompts& key, UiPlace place, QPointF shift, QPointF drawn);
}

#endif
