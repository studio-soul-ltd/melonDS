/*
    Duotone debugging (docs/DEBUGGING.md): a flight recorder and problem reports.

    Every part of our emulator code can record short events (one line each: link traffic, rooms,
    battles, the battle panel, the overlays). They are kept in memory only (the last ~20,000
    lines, for every player window in this process). When something goes wrong (the game crashes,
    a battle together stalls, the screen stays white or black, a battle together ends with a link
    error) or the player asks (F11, or the feature menu), a report folder is written:

        <ROM dir>/debug/<date>-<time>-<reason>/
            summary.txt        why, when, each player's registers and state
            events.log         the recorder's lines, oldest first, every player
            ram.<n>.bin        each player's main RAM (4 MB), dtcm.<n>.bin (16 KB)
            regs.<n>.txt       each player's ARM9 registers (all modes)
            battle-<n>.json    the last engine battles (Engine 11: setup, seed, choices, log; replayable)

    tools/debug/analyze.py turns a report into readable text (addresses to function names,
    the game-side mailboxes decoded, the link history). GPL-3.0, like melonDS.
*/
#ifndef IRON_DEBUG_H
#define IRON_DEBUG_H

#include <string>

#include "types.h"

namespace melonDS { class NDS; }

namespace IronDebug
{
// A player window's emulated DS (instance 0, 1...), so a report can save every player's state.
// `name` is shown in the events ("P1", "P2"). Call again with nullptr when it goes away.
void RegisterInstance(int instance, melonDS::NDS* nds, const std::string& name);

// The emulator thread, every frame: the frame counter events are stamped with.
void SetFrame(int instance, melonDS::u32 frame);

// Records one event: "category: text" (printf style). Cheap; any thread.
void Event(int instance, const char* category, const char* fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 3, 4)))
#endif
    ;

// Writes a report folder now (reason: a short word, e.g. "crash", "stall", "manual"; detail: a
// sentence for summary.txt). The same reason is written at most once a minute, except the ones the
// player asks for ("manual", ReportKind::Bug: each press is one report). Returns the
// folder, or "" when skipped or failed. Any thread (it reads every player's RAM as it is).
std::string Report(int instance, const std::string& reason, const std::string& detail);

// A new folder next to the reports, <date>-<time>-<name> (for frame captures); "" when there's no
// report folder or it can't be made.
std::string NewFolder(const std::string& name);

// A mailbox (docs/MAILBOXES.md) whose version this app doesn't read: the reader refuses it (the
// game's own screens show) and calls this. The first time for each magic in this process it
// logs one line (stderr + an event) and writes a report ("mailbox-version"); later calls do nothing.
void MailboxRefused(const char* magic, melonDS::u32 version, melonDS::u32 known);

// Where reports go: <ROM dir>/debug (set once the ROM directory is known; CrashGuard is told too).
void SetReportDir(const std::string& dir);

// The emulator thread, every frame, for each instance: watches for a crash (the CPU in its abort /
// undefined-instruction handler), a screen left white or black (master brightness at full for
// 15 s) and a game that froze (its CPU never halted to wait for a frame for 600 frames: Duotone
// docs/CRASH_REPORTS.md "The freeze watchdog") and writes a report the first time each happens.
// A crash or a freeze is offered to the player (CrashGuard::Offer: the "Something went wrong"
// screen over the game).
void Watch(int instance, melonDS::NDS* nds);

// The crash guard's flusher (CrashGuard.cpp): the recorder's lines added since the last call,
// one per line, appended to `out`. Never waits for the recorder's lock (a thread stuck holding it
// must not stop the watchdog): false when it was busy, try again later.
bool TakeNewLines(std::string& out);
}

#endif
