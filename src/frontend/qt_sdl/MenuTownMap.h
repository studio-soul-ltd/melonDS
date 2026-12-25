/*
    Duotone: the Town Map (GPL-3.0, same as melonDS). docs/MENUS.md "The Town Map".

    Our own Town Map page (menu screen 41, MenuTownMap.cpp), drawn with the Unova map component
    (UnovaMap). What other files need of it:

    - Opening it. Over a screen of ours that is up (the Bag's "Use" on the Town Map, the
      party screen's Fly, MenuParty.cpp): `host.openOver(TownMap::ScreenId)`; closing it shows that screen again.
      By itself over the map: `MenuScreens::openLocal(TownMap::ScreenId)` (AppShell::
      openTownMap, the control port's `town_map`).
    - **Choosing where to fly** (the party screen's Fly: MenuParty::uncovered sends the row, party_screen.h "Fly"): call
      `TownMap::SetMode(TownMap::Fly)` right before opening it. The page then walks only the
      places the player can fly to (the table's "can be flown to" + the game's arrive flag set),
      A / "Fly here" notes the choice and closes the page; B closes it with no choice. The
      opener then reads `TownMap::TakeFlyChoice(choice)` (true once per choice): `zone` = the
      Town Map table's zone for that place (a/0/8/5 #0 field 0), `row` = its row in the table
      (what the game's own fly code is given), `name`. The mode is Browse again after each
      opening.
    - `TownMap::Wanted()`: false = the game's own Town Map (IRON_NO_MENU_TOWNMAP=1, or
      menu_act {"act": "townmap_screen", "on": false}).
*/
#ifndef MENUTOWNMAP_H
#define MENUTOWNMAP_H

#include <string>

#include "types.h"
#include "IRONMENU_reader.h"

namespace TownMap
{
const melonDS::u16 ScreenId = IronMailbox::Menu::ScreenTownMap;
const int ItemId = 442;   // the Town Map key item

enum Mode { Browse = 0, Fly = 1 };
struct FlyChoice
{
    int zone = -1;   // the table's zone of the place chosen
    int row = -1;    // its row in a/0/8/5 #0
    std::string name;
};

bool Wanted();
void SetWanted(bool on);
// The ROM the game runs (any thread that holds the battle panel's mutex): reads the Town Map's
// table and text once per ROM. Usable() = wanted, and that ROM has them (else: the game's app).
void NoteRom(const melonDS::u8* rom, melonDS::u32 len);
bool Usable();
// The mode the next opening takes (it goes back to Browse once taken)
void SetMode(Mode mode);
// The place chosen in Fly mode since the last call (false = none)
bool TakeFlyChoice(FlyChoice& out);

// The zone where today's Rift is open, -1 = nowhere (RiftLink.cpp, emulator thread): the place it is in is marked
void SetRift(int zone);

// "Wild Pokemon here": the place the route Pokedex's page (screen 40) opens at when it is
// shown next (MenuRouteDex.cpp takes it in opened(); empty = none)
void AskRouteDexPlace(const std::string& place);
std::string TakeRouteDexPlace();
}

#endif
