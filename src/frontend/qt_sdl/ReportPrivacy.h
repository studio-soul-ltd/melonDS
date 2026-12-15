/*
    Duotone crash reports (Duotone docs/CRASH_REPORTS.md "What a .duoreport holds", "Scrubbed"):
    what is taken out of a report before it leaves the device. DuoReport::Make runs both on every
    file it zips; tests/ReportTests.cpp checks them on cases of its own.

    QtCore only (its regular expressions): the unit tests link it without the GUI.

    GPL-3.0, like melonDS.
*/
#ifndef REPORTPRIVACY_H
#define REPORTPRIVACY_H

#include <cstddef>
#include <string>

namespace ReportPrivacy
{
// `text` with personal bits taken out: `home` and any home folder (/Users/<name>, /home/<name>,
// <drive>:\Users\<name> or <drive>:/Users/<name>, a name with spaces too) -> "~"; IPv4 / IPv6
// addresses and MAC addresses (aa:bb:..., AA-BB-...) -> "<address>".
std::string Scrub(const std::string& text, const std::string& home);

// The DS firmware's user settings, as the firmware (or melonDS's direct boot) copies them into main
// RAM at 0x027FFC80, 0x70 bytes: the owner's DS name, birthday, favourite colour, message, alarm,
// touch screen calibration, language. From the player's own melonDS settings, so never sent:
// zeroed in a RAM dump (`ram`, a dump of main RAM from 0x02000000, its size a power of two:
// 4 MB -> bytes 0x3FFC80-0x3FFCEF of the file). The game's own data (the trainer's name, team) stays.
constexpr unsigned FirmwareUserAddress = 0x027FFC80;
constexpr std::size_t FirmwareUserSize = 0x70;
void BlankFirmwareUser(std::string& ram);
}

#endif
