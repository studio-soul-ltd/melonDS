/*
    Duotone: the Options screen's links to the rest of the emulator (GPL-3.0, same as melonDS).
    MenuOptions.cpp draws one page with the game's options and every Duotone setting; Duotone's
    settings keep their old code (BattlePanel::changeSetting: volumes, video, the battle panel's
    switches, the stick), which BattlePanel hands over here once (MenuOptionsBridge::change).
*/
#ifndef MENUOPTIONS_H
#define MENUOPTIONS_H

#include <functional>

namespace MenuOptionsBridge
{
// One of the old Settings page's rows changed as that page does (tab 0 Audio, 1 Video, 2 Game,
// 3 Controls, 4 More; dir -1 / +1). Set by BattlePanel; called with its mutex held.
extern std::function<void(int tab, int row, int dir)> change;
// BattlePanel::menuActivate's number for "the Credits page" (after the menu has closed)
constexpr int PageCredits = 100;
}

// X -> Options (and the X menu's Duotone "Settings") opens our Options screen (else the game's)
bool MenuOptionsWanted();
void MenuOptionsSetWanted(bool on);

#endif
