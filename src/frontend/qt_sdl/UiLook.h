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
        IRON_UI_LOOK=xmenu,bag:phone,-bag     changes Released: on; on with a phone's layout; today's look
        control ui_look {"on": [...]}         exactly these are on, while running (without "on": how it is)
    (-bag: today's look on a computer; -bag:phone: with a phone's layout.)
    A name that isn't in the list of screens is refused with a message, and nothing changes.
*/
#ifndef UILOOK_H
#define UILOOK_H

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "RomArt.h"

namespace UiLook
{
// The screens that have the new look; a screen's branch adds its own, and its name in UiLook.cpp
enum class Screen { XMenu, Bag, Credits, RoundMenu, PC, Report, PalPad, Xtransceiver, Medals, Coop, Account, Keys, Vs, Count };

// The game's file, whenever a window loads one (it is only noted)
void SetGame(const QString& romFile);

// The parts to draw `screen` with, or null: paint it as it is today. Any thread; the parts stay for good
const RomArt* For(Screen screen, bool phone);

// Developers and tests: exactly these are on ("" or why not: then nothing changed); how it is now
// {"on", "rom", "reads", and RomArt::report()'s}
QString Switch(const QStringList& screens);
QJsonObject State();
}

#endif
