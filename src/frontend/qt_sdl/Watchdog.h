/*
    Duotone crash reports (Duotone docs/CRASH_REPORTS.md "The freeze watchdog"): the guard's own
    thread. It wakes once a second and:
      - looks for a thread that stopped (the GUI thread, or the emulator thread while it emulates,
        silent for 10 s): flushes the events, writes the players' RAM (CrashSignals::WriteRamNow:
        where the game was), then freeze.txt in the run's folder (last: once it is there, the
        record is whole); if the beats come back, freeze.txt and that RAM go again;
      - every 3 s appends the flight recorder's new lines to events.log (IronDebug::TakeNewLines,
        which never waits for the recorder's lock: a thread stuck holding it can't stop this one);
      - runs the guard's own once-a-second work (CrashGuard: the mark, the background marker, the
        module list).
    Nothing waits while the app is in the background (Android pauses it there).

    Beat and SetForeground are atomics only: any thread, also Android's UI thread before the guard
    has begun.

    GPL-3.0, like melonDS.
*/
#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <filesystem>
#include <functional>

namespace Watchdog
{
constexpr int FreezeSeconds = 10;      // a thread silent this long has stopped (pick 5)
constexpr int FlushEverySeconds = 3;   // the events' flush (pick 3)

// The thread, watching `runDir`; `everySecond` runs on it after each look.
void Start(const std::filesystem::path& runDir, std::function<void()> everySecond);
// Stops it and waits for it (a clean quit).
void Stop();

// A sign of life from thread `which` (0 = the GUI, 1 = the emulator); `running` = it is emulating
// (the emulator thread paused or stopped: its silence isn't a freeze).
void Beat(int which, bool running);
// The app went to the background / came back (Android): the time away isn't silence.
void SetForeground(bool foreground);
bool Foreground();
}

#endif
