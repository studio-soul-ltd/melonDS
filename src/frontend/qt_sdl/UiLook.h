/*
    Duotone: which screens draw themselves in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md.

    A screen's data, input and state are the same in both looks; only its paint differs. Once a frame, where
    it reads the game, it asks one question and keeps the answer for its paint, its input and its state:

        look = UiLook::For(UiLook::Screen::XMenu, TouchControls::PhoneLayout());      // const RomArt* look

    The answer is null, so today's look, unless the screen is switched on for this kind of device and every
    part of the game's could be read from the ROM. While none is on, nothing is read or kept.

    The ROM's file is read once, by the thread that first asks for a screen that is on (some milliseconds),
    into memory of our own: the running cart isn't touched (no CartLease). A file that is gone, half
    written or another game's gives today's look and one line in the log, unless another window's game can
    be used; it is tried again when a game is next loaded. Once every part was read, that one set is the whole program's for good, whatever any
    window loads later: a whole set is always the same pictures. (So a foreign ROM loaded after Duotone in
    the same run is given them too. Only Duotone's own screens ask.)

    A screen is on for players when Released names it. Developers have a switch (not in a player build):
        IRON_UI_LOOK=-bag,-bag:phone          changes Released, word by word: today's look for the Bag
        IRON_UI_LOOK=none,xmenu,bag:phone     "none": today's look everywhere; then these are on
        control ui_look {"on": [...]}         exactly these are on, while running (without "on": how it is)
    (bag, -bag: on a computer; bag:phone, -bag:phone: with a phone's layout.)

    A page that is drawn for a sideways window only asks through UiLook::Sideways: in an upright window it is
    today's page as a whole: its paint, its input and its state. No page decides that by itself.
    A name that isn't in the list of screens is refused with a message, and nothing changes.
*/
#ifndef UILOOK_H
#define UILOOK_H

#include <QJsonObject>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include "RomArt.h"

namespace UiLook
{
// The screens that have the new look; a screen's branch adds its own, and its name in UiLook.cpp
enum class Screen { XMenu, Bag, Shop, Party, Options, TownMap, RouteDex, Summary, Stats, NewGame, Picker, Saves, Loading, Title, FirstStart, Opening, Naming, Touch, Credits, RoundMenu, PC, Report, PalPad, Xtransceiver, Medals, Coop, Account, Keys, Vs, Pokedex, Save, Card, LevelUp, MoveOffer, Places, Run, TierDeck, Beaten, Caught, Moves, Starter, Preview, Popups, CameraBar, Battle, Count };

// The game's file, whenever a window loads one (it is only noted)
void SetGame(const QString& romFile);

// The parts to draw `screen` with, or null: paint it as it is today. Any thread; the parts stay for good
const RomArt* For(Screen screen, bool phone);
// The same for a page that is up before any game is: where the parts can't be read it gets RomArt::StandIn(),
// so it has its new look all the same. Null only when the screen isn't on.
// (developers: IRON_UI_STAND_IN=1 gives them that also where the parts could be read)
const RomArt* ForAny(Screen screen, bool phone);
// A page that may have nothing of the game's (the first start): RomArt::StandIn() whatever could be read, or null
const RomArt* Ours(Screen screen, bool phone);

// A page whose new look is drawn for a sideways window: For's answer, and null while the window is upright. Its owner
// keeps one, under the owner's lock. The paint says which window it draws; input and state follow the last one that counts
class Sideways
{
public:
    explicit constexpr Sideways(Screen screen) : screen(screen) {}
    // In a paint, before anything of it depends on the look. keep: the player's window (AppView::keeps), not a picture
    // of it in another size
    const RomArt* at(QSizeF window, bool phone, bool keep);
    // Outside a paint
    const RomArt* now(bool phone) const;

private:
    Screen screen;
    bool upright = false;   // the player's window, as last painted
};

// Developers and tests: exactly these are on ("" or why not: then nothing changed); how it is now
// {"on", "rom", "reads", and RomArt::report()'s}
QString Switch(const QStringList& screens);
QJsonObject State();
}

#endif
