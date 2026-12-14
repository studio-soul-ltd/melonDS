/*
    Duotone crash reports (Duotone docs/CRASH_REPORTS.md): the process's guard.

    A run leaves a trace on disk while it lives, so that the next start knows how it ended:

        <config dir>/crash/
            run-<pid>/             this run (removed by a clean quit, End())
                mark.txt           pid, start time, app version, the reports folder, the scene
                events.log         the flight recorder's lines, appended every 3 s (IronDebug)
                crash.txt          written by the native crash handler (CrashSignals.cpp)
                ram.<n>.bin ...    each player's main RAM and DTCM, by the crash handler
                freeze.txt         the app stopped (a thread didn't beat for 10 s); gone if it came back
                terminated         a quit was asked for (SIGTERM / SIGINT / console close): not a crash
                background         Android: the app is in the background (a kill then isn't ours)
                exit-info.txt      Android: why the system says it ended (DuotoneReports.java)
            pending.txt            the report folder the "Something went wrong" screen offers

    ReportDeadRuns() looks at the runs that died (their pid is gone), decides what happened (Classify) and
    turns each one that needs the screen into a report folder (<reports>/<date>-<time>-<kind>/);
    the newest is pending. A game crash or freeze noticed while the app runs (IronDebug::Watch)
    is offered at once (Offer: the GUI's handler shows the screen over the game).

    Threads: Begin / End / the pending calls on the GUI thread; Beat, SetScene, SetReportDir,
    RegisterRam from any thread. The guard's own thread wakes once a second (the watchdog) and
    flushes the events every 3 s. The crash handler reads only what RegisterRam / Begin put in
    plain globals (no lock in a signal handler).

    GPL-3.0, like melonDS.
*/
#ifndef CRASHGUARD_H
#define CRASHGUARD_H

#include <cstddef>
#include <functional>
#include <string>

namespace melonDS { class NDS; }

namespace CrashGuard
{
// The threads whose beat the watchdog listens to.
enum class Thread { Gui = 0, Emu = 1 };

// What happened to a run (a report folder's kind; docs/CRASH_REPORTS.md "At the next start").
namespace Kind
{
constexpr const char* AppCrash = "app-crash";            // the native handler ran
constexpr const char* AppFreeze = "app-freeze";          // stopped responding, then closed
constexpr const char* AppGone = "app-gone";              // ended with no trace (killed, power, a missed crash)
constexpr const char* AndroidCrash = "android-crash";    // Android says: a crash (native or Java)
constexpr const char* AndroidAnr = "android-anr";        // Android says: not responding
constexpr const char* AndroidMemory = "android-memory";  // Android closed it for memory, in the foreground
constexpr const char* GameCrash = "crash";               // the game's CPU crashed (IronDebug::Watch), app alive
constexpr const char* GameFreeze = "freeze";             // the game stopped waiting for frames, app alive
}

// One line a player reads, for a kind ("Duotone crashed last time.").
std::string Describe(const std::string& kind);

// main(), after pathInit: the crash folder in `configDir`, this run's mark, the handlers, the
// thread. appVersion: shown in version.txt.
void Begin(const std::string& configDir, const std::string& appVersion);
// main(), once the config is loaded (device.txt reads the renderer and JIT from it): the runs that
// died are made into report folders; the newest is pending.
void ReportDeadRuns();
// A clean quit (main's end): this run's folder goes, the thread stops.
void End();

// Where this run's reports go (IronDebug::SetReportDir passes it on).
void SetReportDir(const std::string& dir);
// What the game is doing, one word (the title, field, battle ...), for the mark and crash.txt.
void SetScene(const char* scene);
// The scene last set (IronDebug's summary.txt names it).
std::string Scene();
// Android: the activity went to the background / came back (DuotoneActivity's onPause / onResume).
void SetForeground(bool foreground);

// The calling thread is this one (crash.txt names the thread that crashed).
void NameThisThread(Thread t);
// A sign of life: the GUI thread from a 1 s timer; the emulator thread each pass of its loop,
// `running` = it is emulating (paused or stopped: its silence isn't a freeze).
void Beat(Thread t, bool running = true);

// The emulator thread: player `instance`'s DS for the crash handler (its RAM, DTCM and ARM9
// registers; nullptr: gone).
void RegisterDs(int instance, melonDS::NDS* nds);

// The report the screen should offer: its folder and kind ("" when none).
struct Pending
{
    std::string folder, kind;
    bool any() const { return !folder.empty(); }
};
Pending PendingReport();
// The screen is done with it (sent, or the player said no).
void ClearPending();

// A report written while the app runs (the game crashed or froze): `handler` (set by the GUI,
// called on the caller's thread: it must queue to the GUI) shows the screen.
void SetOfferHandler(std::function<void(const std::string& folder, const std::string& kind)> handler);
void Offer(const std::string& folder, const std::string& kind);

// The emulator thread, each frame before the game runs: a developer's crash_now waiting (below).
void EmuFrame(melonDS::NDS* nds);

// Developers only (the control port's crash_now; the player build has no control port): make one
// path happen. kind: segv, abort, emu-freeze, gui-freeze, game-freeze, game-crash, exit.
// CrashNowCheck: "" when `kind` is one of them, else why not. CrashNow: queues it (the emulator
// thread's next frame, or the GUI thread a moment later), so the caller can answer first.
std::string CrashNowCheck(const std::string& kind);
void CrashNow(const std::string& kind);

// For tests and the pure logic (CrashGuardFiles.cpp): what happened to a dead run's folder, from
// its files; "" = nothing to show (a quit asked for, or Android says it wasn't ours).
std::string Classify(const std::string& runFolder);
}

#endif
