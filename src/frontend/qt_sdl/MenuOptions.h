/*
    Duotone: the Options screen's links to the rest of the emulator (GPL-3.0, same as melonDS).
    MenuOptions.cpp draws one page with the game's options and every Duotone setting; Duotone's
    settings keep their old code (AppShell::applySetting: volumes, video, the battle panel's
    switches, the stick), which AppShell hands over here once (MenuOptionsBridge::change).
*/
#ifndef MENUOPTIONS_H
#define MENUOPTIONS_H

#include <functional>

#include <QString>

class FastForward;

namespace MenuOptionsBridge
{
// One of the old Settings page's rows changed as that page does (tab 0 Audio, 1 Video, 2 Game,
// 3 Controls, 4 More; dir -1 / +1). Set by AppShell; called with its mutex held.
extern std::function<void(int tab, int row, int dir)> change;
// This game has follower Pokemon (FollowerCard::known): the page has their switch. Set by AppShell each
// frame, read by the page, both with its mutex held.
extern bool followers;
// This game has outfits (BattlePicture::hasOutfits): the page has whose are shown. As `followers`.
extern bool outfits;
// This game was built with Mega Evolution's scene (MegaCutIn::inGame): the same way.
extern bool megaScene;
// That game's fast forward: a co-op guest's speed is the host's, not the config's. Set by AppShell with `change`.
extern std::function<const FastForward*()> fastForward;
// The window of the game whose settings `change` changes fills the screen; the name of the key or button
// that switches it ("" when it has none). Set by AppShell with `change`.
extern std::function<bool()> fullScreen;
extern std::function<QString()> fullScreenKey;
}

// X -> Options (and the X menu's Duotone "Settings") opens our Options screen (else the game's)
bool MenuOptionsWanted();
void MenuOptionsSetWanted(bool on);

#endif
