/*
    Duotone crash reports: a run's lock (see RunLock.h). GPL-3.0, like melonDS.
*/
#include "RunLock.h"

#include <utility>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

RunLock::~RunLock()
{
    release();
}

RunLock::RunLock(RunLock&& other) noexcept : handle(std::exchange(other.handle, Invalid)), path(std::move(other.path)) {}

RunLock& RunLock::operator=(RunLock&& other) noexcept
{
    if (this != &other)
    {
        release();
        handle = std::exchange(other.handle, Invalid);
        path = std::move(other.path);
    }
    return *this;
}

bool RunLock::tryLock(const fs::path& file)
{
    release();
#ifdef _WIN32
    // every share mode: other starts must be able to open it to try the lock, and delete it once free
    HANDLE h = CreateFileW(file.wstring().c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    OVERLAPPED at{};
    if (!LockFileEx(h, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &at))
    {
        CloseHandle(h);
        return false;
    }
    handle = h;
#else
    const int fd = open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    if (flock(fd, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK)
    {
        close(fd);
        return false;
    }
    handle = fd;
#endif
    path = file;
    return true;
}

void RunLock::release(bool remove)
{
    if (handle == Invalid) return;
#ifdef _WIN32
    OVERLAPPED at{};
    UnlockFileEx(handle, 0, 1, 0, &at);
    CloseHandle(handle);
#else
    // (POSIX: removed while still locked, so no other start can lock this file in between)
    if (remove) unlink(path.c_str());
    flock(handle, LOCK_UN);
    close(handle);
#endif
    handle = Invalid;
#ifdef _WIN32
    if (remove)
    {
        std::error_code ec;
        fs::remove(path, ec);
    }
#endif
    path.clear();
}
