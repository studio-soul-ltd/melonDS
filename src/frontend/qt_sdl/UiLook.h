/*
    Duotone: which screens draw themselves in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md.

    A screen's data, input and state are the same in both looks; only its paint differs. Where it paints
    it asks one question:

        if (const RomArt* art = UiLook::For("xmenu", host.phone())) paintLook(...); else paintToday(...);

    The answer is null, so today's look, unless the screen is switched on for this kind of device and every
    part of the game's could be read from the ROM. The ROM is read at the first screen that is on: while
    none is, nothing is read or kept.

    A screen is on for players when Released names it. Developers have a switch (not in a player build):
        IRON_UI_LOOK=xmenu,bag,bag:phone      on a computer; ":phone" on a phone's layout
        control ui_look {"on": [...]}         the same while running (without "on": only says how it is)
*/
#ifndef UILOOK_H
#define UILOOK_H

#include <QJsonObject>
#include <QString>

#include "RomArt.h"

namespace UiLook
{
// The game's file and the app's folder of our own parts, once they are known (they are only noted)
void SetGame(const QString& romFile);

// The parts to draw `screen` with, or null: paint it as it is today. Any thread; the parts stay for good
const RomArt* For(const char* screen, bool phone);

// Developers and tests: change which are on; how it is now {"on", "rom", "read", and RomArt::report()'s}
void Switch(const QStringList& screens);
QJsonObject State();
}

#endif
