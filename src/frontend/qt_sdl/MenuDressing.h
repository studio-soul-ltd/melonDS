/*
    Duotone: the dressing room's page, for the screens that open it (GPL-3.0, same as melonDS):
    MenuDressing.cpp, docs/MENUS.md "The dressing room".

        const QString no = Dressing::Open(host, party, slot, playerState);
        if (!no.isEmpty()) show(no);                      // why not, in the player's words
*/
#ifndef MENUDRESSING_H
#define MENUDRESSING_H

#include <QString>

#include "types.h"

class MenuHost;

namespace Dressing
{
constexpr melonDS::u16 ScreenId = 42;   // (one of our own pages: MenuScreens::openOver)

// The page over `host`'s screen, for the Pokemon at `slot` of the party at `party` in RAM. An Egg can't
// be dressed: `egg`. Only for a ROM with outfits (OutfitDraw::props). What it answers is why it didn't open (empty: it did). Any thread, the shell's lock held.
QString Open(MenuHost& host, melonDS::u32 party, int slot, bool egg, melonDS::u32 playerState);
}

#endif
