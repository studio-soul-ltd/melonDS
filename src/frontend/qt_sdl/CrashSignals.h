/*
    Duotone crash reports: the native crash handler (Duotone docs/CRASH_REPORTS.md "The native
    crash handler"). CrashGuard's own part, kept apart because it is the platform's code:
    POSIX signals on the Mac, Linux and Android, an unhandled exception filter on Windows (+ the C
    runtime's invalid parameter handler and std::terminate's).

    When the app crashes, the handler writes into the run's folder, with only calls that are safe
    there (open / read / write / rename / nanosleep, or CreateFile / WriteFile / MoveFileEx /
    VirtualQuery / ReadProcessMemory / K32GetMappedFileName / Sleep; no malloc, no locks, nothing
    that takes the dynamic loader's lock: no dladdr, no _Unwind_Backtrace, no GetModuleHandleEx):
        crash.txt          what happened (signal / exception, address, the thread, the scene)
        ram.<n>.bin        each registered player's main RAM, dtcm.<n>.bin its DTCM, regs.<n>.txt
        crash.txt (end)    the call stack as raw addresses ("stack:" lines), last: a walk that meets a
                           broken stack can't lose what came before
        modules.txt        each loaded module's address range and file name (never its folder), from
                           the loader's own records read in place (the Mac's dyld_all_image_infos,
                           /proc/self/maps; Windows: the address space's images, VirtualQuery, and
                           their mapped files' names; no loader lock), written beside and moved
                           over the one CrashGuard keeps (ModuleList, written whenever
                           ModulesStamp changes), so a library that crashed the moment it loaded
                           (a GPU driver making its context) is named too
    so Duotone's analyze.py turns the addresses into module+offset later.

    Then it hands the crash on to whatever handled it before (the system's own crash report:
    macOS's, Android's tombstone). SIGTERM / SIGINT (and Windows' console close) write
    `terminated` instead: a quit asked for, not a crash.

    Two threads crashing at once: the second waits (up to 5 s) while the first writes, then the
    process ends with the first; a crash inside the handler (the same thread again) goes straight
    to the handler before ours.

    Chaining: melonDS's JIT installs its own SIGSEGV / SIGBUS handler for fast memory later (it
    keeps ours as the one before it and passes on what isn't its own); on Android ART's sigchain
    asks its own handlers first. Install() is called once, early in main.

    GPL-3.0, like melonDS.
*/
#ifndef CRASHSIGNALS_H
#define CRASHSIGNALS_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace CrashSignals
{
// The handlers, writing into `runDir` (copied; at most 1000 bytes).
void Install(const char* runDir);
// The scene crash.txt names (copied into a fixed buffer; a torn read only garbles one word).
void SetScene(const char* scene);
// The thread calling this is the GUI (0) or the emulator (1) thread: crash.txt names it; POSIX gives
// it its own signal stack, Windows a stack guarantee (a stack overflow still writes its report).
void NameThisThread(int which);
// Each registered player's RAM, DTCM and registers into the run's folder now, as the handler
// writes them (the freeze watchdog: the app is hung, its memory still readable).
void WriteRamNow();
// modules.txt from the loader's records, as the handler writes it. For tests.
void WriteModulesNow();
// Player `instance`'s memory (0-3; nullptr = gone) and its ARM9's r0-r15 and CPSR (`regs`, `cpsr`;
// nullptr = not written). Lock-free: the handler sees either the old slot or the new one, never half.
void SetRam(int instance, const void* ram, std::size_t ramSize, const void* dtcm, std::size_t dtcmSize,
            const unsigned* regs, const unsigned* cpsr);
// A number that changes when a module loads or unloads (cheap: CrashGuard asks it every second and
// writes modules.txt again when it changed). Not for the handler.
std::uint64_t ModulesStamp();
// Every loaded module as "<start> <end> <file name>" lines (hex addresses; the file's name only):
// modules.txt. Not for the handler (it asks the loader).
std::string ModuleList();
}

#endif
