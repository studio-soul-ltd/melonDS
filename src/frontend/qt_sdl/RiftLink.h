/*
    Duotone: the day's Rift from the app's side (GPL-3.0, same as melonDS). Duotone's docs/RIFTS_PLAN.md
    "Built: the day"; the game's side is Duotone's src/code/rift/day.cpp.

    The game owns the Rift (record 5 of its save block, RiftRecord) and every rule about going in; the engine owns the
    draw (duo_rift_offer); the app knows the date and carries. One per game (AppShell::rift), stepped every
    emulated frame:
      - finds the game's IRONRIFT mailbox (Duotone's src/mailboxes/IRONRIFT.json, version 2 or later; a build without the
        Rifts has none, and then nothing here does anything) and writes today's date into it, the device's own;
      - answers when the game has asked (`ask`) or the date has changed since: that day's Rift for the player it asks for,
        then `request` = RiftOffer (last). A developer's own request is never written over;
      - tells the Town Map which zone has an open Rift (RouteDex::riftZone, one per game);
      - says once a save that there are Rifts now, when the first one opens, and notes it in the record.

    Threads: step() on the emulator thread; state(), setTestDay(), forgetGame() with the shell's lock held (the shell
    steps it inside its frame(), under that lock).
*/
#ifndef RIFTLINK_H
#define RIFTLINK_H

#include <optional>

#include <QJsonObject>
#include <QString>

#include "DsRam.h"
#include "types.h"

class FieldPopups;
class RouteDex;

class RiftLink
{
public:
    void step(melonDS::NDS* nds, FieldPopups& popups, RouteDex& places);
    // The game in memory is another one (a new boot, the game's own soft reset too: AppSignal.h; a save state loaded):
    // what it asked counts as not answered.
    void forgetGame() { answered.reset(); }
    // Developer builds (control port rift_day; at start IRON_RIFT_DAY): this day instead of the device's, 0 = as with no
    // app that knows the Rifts; none = the device's again.
    void setTestDay(std::optional<melonDS::u32> day) { testDay = day; }
    // The day written last (a developer's when set), in days since 1970-01-01.
    melonDS::u32 day() const { return today; }

    // control port: state.rift {found, day, ask, offers, open, spot {key, name, zone, x, z}, notes}
    QJsonObject state() const;

private:
    // An ask of the game's, and the day it was answered for.
    struct Asked
    {
        melonDS::u32 box, ask, day;
        bool operator==(const Asked& o) const { return box == o.box && ask == o.ask && day == o.day; }
    };
    static std::optional<melonDS::u32> StartDay();
    void offer(melonDS::NDS* nds, melonDS::u32 record, const Asked& now);
    void see(melonDS::NDS* nds, melonDS::u32 record, FieldPopups& popups, RouteDex& places);

    MailboxWatch watch;
    std::optional<melonDS::u32> testDay = StartDay();
    std::optional<Asked> answered;
    melonDS::u32 today = 0;         // the day written last
    int offers = 0, notes = 0;      // since start (tests)
    int spotId = 0;                 // where today's Rift is open; 0: none is
    QJsonObject spot;               // duo_rift_spot's words for it
};

#endif
