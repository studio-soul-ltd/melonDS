/*
    Duotone crash reports (Duotone docs/CRASH_REPORTS.md "At the next start"): the runs that died,
    found at a start and made into report folders. The pure part of CrashGuard: files in, files
    out, no Qt and no threads, so its unit tests (tests/ReportTests.cpp) run it on folders they make.

        <config dir>/crash/
            run-<pid>-<start ms>/      a run's folder (CrashGuard.h lists its files)
            run-<pid>-<start ms>.lock  its lock, held for the run's life (RunLock.h)

    A run whose lock can be taken has ended (one whose lock can't be tried: Collectable). Classify
    reads its files and says what happened (a kind, ReportKind.h), or nothing (a quit asked for, or
    Android says it wasn't ours); one that needs the screen becomes a report folder
    <reports>/<yyyymmdd>-<hhmmss>-<kind>/ with the run's files, summary.txt, version.txt and
    device.txt. Only the newest `keep` crash folders stay.

    GPL-3.0, like melonDS.
*/
#ifndef DEADRUNS_H
#define DEADRUNS_H

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "ReportKind.h"
#include "RunLock.h"

namespace DeadRuns
{
// A run's name, its folder's: run-<pid>-<start, ms since 1970> (unique even when the system gives
// a later process the same id).
std::string RunName(long pid, long long startMs);
// Its lock file, beside the folder: crash/<run name>.lock.
std::filesystem::path LockFile(const std::filesystem::path& crashDir, const std::string& runName);

// Whether a run whose lock gave `r` can be collected by a later start: Taken, or Unavailable when
// `unavailableLockMeansEnded` (Settings). One rule for both ends: CrashGuard::Begin guards its own
// run only when this is true (else its folder would never be collected), and ProcessAll counts a
// run as ended only when this is true.
bool Collectable(RunLock::Result r, bool unavailableLockMeansEnded);

// What happened to a run that ended, from its folder's files: a kind (ReportKind.h), or "" =
// nothing to show (a quit asked for, Android closing it on purpose or in the background).
std::string Classify(const std::filesystem::path& run);

struct Settings
{
    std::filesystem::path crashDir;      // <config dir>/crash
    std::string ownRun;                  // this run's name (never touched)
    std::string fallbackReports;         // the reports folder for a run that didn't name one
    std::size_t keep = 5;                // crash folders kept (pick 6)
    // A run whose lock can't be tried (RunLock::Result::Unavailable: no locks on this file system)
    // has ended. False: such a run is left alone, as if it were still going (it may be: another
    // copy of the app on this config). Only a platform where no other copy can be running sets it.
    bool unavailableLockMeansEnded = false;
    // device.txt for a dead run's report: this device now, with the dead run's GPU (its mark's
    // gpu / gpu_driver: this start hasn't made its GL context yet)
    std::function<std::string(const std::string& gpu, const std::string& gpuDriver)> deviceText;
};

struct Made
{
    std::string folder, kind;
};

// Every run in settings.crashDir that ended, oldest first: each that needs the screen becomes a
// report folder (in the list), the others are removed; then the crash folders are pruned.
std::vector<Made> ProcessAll(const Settings& settings);

// One dead run's report folder (its files moved in; the run folder is left for the caller).
// Returns the folder, or "" when it couldn't be made.
std::string MakeReportFolder(const std::filesystem::path& run, const std::string& kind, const Settings& settings);

// Bug-report folders kept (AppShell::sendBugReport: a report made then not sent stays behind, 1-2 MB);
// crash folders: Settings::keep.
constexpr std::size_t KeptBugReports = 5;

// Only the newest `keep` folders of `which` in `reports` stay (the crash folders, or the bug reports;
// manual and screen reports are never touched).
void Prune(const std::filesystem::path& reports, std::size_t keep, ReportKind::Folders which = ReportKind::Folders::Crash);
}

#endif
