/*
    Duotone crash reports (Duotone docs/CRASH_REPORTS.md): the process's guard.

    A run leaves a trace on disk while it lives, so that the next start knows how it ended:

        <config dir>/crash/
            run-<pid>-<ms>.lock    this run's lock, held for its life (RunLock.h): a run whose lock
                                   is free has ended
            run-<pid>-<ms>/        this run (removed by a clean quit, End())
                mark.txt           pid, start time, app version, the reports folder, the scene
                modules.txt        the loaded modules' address ranges (the crash's stack: analyze.py)
                events.log         the flight recorder's lines, appended every 3 s (Watchdog)
                crash.txt          written by the native crash handler (CrashSignals.cpp)
                ram.<n>.bin ...    each player's main RAM and DTCM, by the crash handler
                freeze.txt         the app stopped (a thread didn't beat for 10 s); gone if it came back
                terminated         a quit was asked for (SIGTERM / SIGINT / console close / Windows
                                   ending the session): not a crash
                background         Android: the app is in the background (a kill then isn't ours)
                exit-info.txt      Android: why the system says it ended (DuotoneReports.java)
            pending.txt            the report folder the "Something went wrong" screen offers

    The parts: DeadRuns (the runs that died made into report folders: pure, unit-tested),
    Watchdog (the guard's thread: freezes, the events' flush), CrashSignals (the native handler),
    ReportKind (what happened, in words); CrashNow (developers' test switch) is not in the player build.
    This file ties them to the app: begin / end, the mark, the pending report, offers.

    Threads: Begin / End / ReportDeadRuns / the pending calls on the GUI thread; Beat, SetScene,
    SetReportDir, RegisterDs, SetForeground from any thread (SetForeground and Beat only store
    atomics: Android's UI thread may call them before Begin).

    GPL-3.0, like melonDS.
*/
#ifndef CRASHGUARD_H
#define CRASHGUARD_H

#include <functional>
#include <string>

namespace melonDS { class NDS; }

namespace CrashGuard
{
// The threads whose beat the watchdog listens to.
enum class Thread { Gui = 0, Emu = 1 };

// The guard for main()'s life: End() when it goes (a return from main), as std::atexit does for
// exit() (QCommandLineParser's --help, the command line's errors). Only a crash, a kill or _exit
// leave the run behind.
class [[nodiscard]] Session
{
public:
    explicit Session(bool active) : active(active) {}
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&& other) noexcept : active(other.active) { other.active = false; }
    Session& operator=(Session&&) = delete;

private:
    bool active;
};

// main(), after pathInit: the crash folder in `configDir`, this run's lock and mark, the handlers,
// the watchdog. appVersion: shown in version.txt.
Session Begin(const std::string& configDir, const std::string& appVersion);
// main(), once the config is loaded (device.txt reads the renderer and JIT from it): the runs that
// died are made into report folders; the newest is pending.
void ReportDeadRuns();
// A clean quit: this run's folder and lock go, the thread stops (Session's destructor, atexit; once).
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
// The screen is done with `folder` (sent, or the player said no): no longer pending, unless another
// report has been made pending since.
void ClearPending(const std::string& folder);

// A report written while the app runs (the game crashed or froze): `handler` (set by the GUI,
// called on the caller's thread: it must queue to the GUI) shows the screen.
void SetOfferHandler(std::function<void(const std::string& folder, const std::string& kind)> handler);
void Offer(const std::string& folder, const std::string& kind);
// A report the player asked to send (ReportKind::Bug: the Debug corner's Send a bug report): the
// same screen through the same handler, but nothing is made pending (the app closing with it up
// doesn't offer it again at the next start)
void Show(const std::string& folder, const std::string& kind);
}

#endif
