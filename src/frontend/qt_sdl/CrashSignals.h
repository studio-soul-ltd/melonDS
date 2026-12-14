/*
    Duotone crash reports: the native crash handler (Duotone docs/CRASH_REPORTS.md "The native
    crash handler"). CrashGuard's own part, kept apart because it is the platform's code:
    POSIX signals on the Mac, Linux and Android, an unhandled exception filter on Windows.

    When the app crashes, the handler writes into the run's folder, with only calls that are safe
    there (open / write, or CreateFile / WriteFile; no malloc, no locks):
        crash.txt          what happened (signal / exception, address, the thread, the scene) and
                           the call stack as module+offset lines
        ram.<n>.bin        each registered player's main RAM, dtcm.<n>.bin its DTCM
    then hands the crash on to whatever handled it before (the system's own crash report: macOS's,
    Android's tombstone). SIGTERM / SIGINT (and Windows' console close) write `terminated`
    instead: a quit asked for, not a crash.

    Chaining: melonDS's JIT installs its own SIGSEGV / SIGBUS handler for fast memory later (it
    keeps ours as the one before it and passes on what isn't its own); on Android ART's sigchain
    asks its own handlers first. Install() is called once, early in main.

    GPL-3.0, like melonDS.
*/
#ifndef CRASHSIGNALS_H
#define CRASHSIGNALS_H

#include <cstddef>

namespace CrashSignals
{
// The handlers, writing into `runDir` (copied; at most 1000 bytes).
void Install(const char* runDir);
// The scene crash.txt names (copied into a fixed buffer; a torn read only garbles one word).
void SetScene(const char* scene);
// The thread calling this is the GUI (0) or the emulator (1) thread.
void NameThisThread(int which);
// Each registered player's RAM, DTCM and registers into the run's folder now, as the handler
// writes them (the freeze watchdog: the app is hung, its memory still readable).
void WriteRamNow();
// Player `instance`'s memory (0-3; nullptr = gone) and its ARM9's r0-r15 and CPSR (`regs`, `cpsr`;
// nullptr = not written): plain stores the handler reads.
void SetRam(int instance, const void* ram, std::size_t ramSize, const void* dtcm, std::size_t dtcmSize,
            const unsigned* regs, const unsigned* cpsr);
}

#endif
