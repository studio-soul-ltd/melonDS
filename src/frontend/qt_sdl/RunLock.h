/*
    Duotone crash reports (Duotone docs/CRASH_REPORTS.md "The running mark"): how one start tells
    a run that is still going from one that died.

    Each run holds an exclusive lock on its own lock file (crash/run-<id>.lock) for its whole life:
    flock on POSIX, LockFileEx on Windows. The system releases it however the process ends (a
    crash, a kill, the power going is a fresh boot), so a later start that *can* take a run's lock
    knows that run is over, and holds the lock while it turns the run into a report: two starts at
    once never both take the same dead run, and a process id used again by the system never matters.

    (Android: the app's data folder is FUSE; Linux locks a FUSE file in the kernel when the file
    system doesn't, so flock works between processes there too. An error other than "held by
    another" counts as free: Android runs one process per app, so there is no other live run to
    mistake.)

    Plain C++ and the system's calls (no Qt): DeadRuns' unit tests link it alone.

    GPL-3.0, like melonDS.
*/
#ifndef RUNLOCK_H
#define RUNLOCK_H

#include <filesystem>

class RunLock
{
public:
    RunLock() = default;
    ~RunLock();
    RunLock(const RunLock&) = delete;
    RunLock& operator=(const RunLock&) = delete;
    RunLock(RunLock&& other) noexcept;
    RunLock& operator=(RunLock&& other) noexcept;

    // Takes the lock on `file` (made if missing) without waiting: false when another process holds it.
    bool tryLock(const std::filesystem::path& file);
    bool held() const { return handle != Invalid; }
    // Lets it go and closes the file; `remove`: the lock file goes too (its run is finished).
    void release(bool remove = false);

private:
#ifdef _WIN32
    using Handle = void*;
    static constexpr Handle Invalid = nullptr;
#else
    using Handle = int;
    static constexpr Handle Invalid = -1;
#endif
    Handle handle = Invalid;
    std::filesystem::path path;
};

#endif
