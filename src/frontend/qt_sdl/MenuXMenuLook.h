/*
    Duotone: the X menu in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved picture: the mock-ups' groupA/xmenu.html. The "!" corner is BugCornerLook.h's.

    The paint alone. MenuXMenu.cpp keeps the data, the input and the state and says here what to show;
    what can be tapped goes to the page: "xmenu.list" and in it "xmenu.<key>" of each row and button
    ("xmenu.bag", "xmenu.coop"); "account.button", "account.label" (while it is picked); "corner.button", "corner.card", "corner.<key>" ("corner.save").
*/
#ifndef MENUXMENULOOK_H
#define MENUXMENULOOK_H

#include <string>
#include <vector>

#include <QString>

#include "AccountDoor.h"
#include "BugCornerLook.h"
#include "UiPage.h"
#include "UiPrompts.h"

struct XMenuView
{
    enum class Tone { Dim, White, Gold };
    struct Word { QString text; Tone tone; };
    using Line = std::vector<Word>;                    // one word, or a name and its number
    struct Row { QString key; std::string icon; QString label; std::vector<Line> info; bool named = false; };   // info: none or two lines; named: the label is the player's name
    struct Button { QString key, label; };
    struct Mon { int icon = 0, hp = 0, most = 0; bool egg = false; };

    std::vector<Row> rows;                             // the game's entries
    std::vector<Button> buttons;                       // Duotone's own, side by side under them (two)
    int picked = -1;                                   // a row, or rows.size() + a button; -1 none
    QString clock, money;
    bool moneyAlone = false;                           // the camera bar says the clock, CO-OP and the battery (CameraBar.h)
    bool battery = false, batteryLow = false;          // battery: the device has one
    bool coop = false;                                 // in a co-op room now
    std::vector<Mon> party;                            // icon: GameData::MonIconSheet's number (an egg's: EggIcon)
    QString message;                                   // the game said no to something: over the list's foot, empty = none
    AccountDoor account;                               // its button before the "!" corner, with that corner
    bool accountPicked = false;                        // (nothing of the list is, then)
    // the "!" corner and its menu
    using CornerRow = BugCornerView::Row;
    bool corner = true, cornerOpen = false;            // corner false: not in this picture (a video)
    std::vector<CornerRow> cornerRows;
    int cornerPicked = -1;
};

namespace XMenuLook
{
// The fewest rows the list stands on (UiRoom's `low`, on a phone): the approved layout with its parts closer
// together. It fills the height, so its words grow as far as those gaps give way, not as far as the width would
constexpr int Low = 920;
// What to press: the row beside the list; what opens the "!" corner, and the account pages
struct Prompts { UiPrompts tips, corner, account; };
// `slide` 0..1: how far the list is in
QRectF ListAt(const UiPage& page);   // where the list stands once it is in
void Paint(UiPage& page, const XMenuView& v, const Prompts& prompts, qreal slide);
}

#endif
