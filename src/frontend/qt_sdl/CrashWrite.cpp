/*
    Duotone crash reports: what the crash handler's parts share (see CrashWrite.h): the probe pipe
    and ReadSafely.

    GPL-3.0, like melonDS.
*/
#include "CrashWrite.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace CrashWrite
{
namespace
{
#ifndef _WIN32
int g_probe[2] = {-1, -1};   // a pipe: memory written into it first is memory that can be read
#endif
}  // namespace

void Prepare()
{
#ifndef _WIN32
    if (g_probe[1] >= 0 || pipe(g_probe) != 0) return;
    for (int fd : g_probe)
    {
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
        fcntl(fd, F_SETFD, FD_CLOEXEC);
    }
#endif
}

bool ReadSafely(std::uintptr_t at, void* out, std::size_t size)
{
#ifdef _WIN32
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(at), out, size, &got) && got == size;
#else
    // write() into the probe pipe fails with EFAULT on memory that isn't mapped, where reading it
    // would fault; what went in is read back out
    if (g_probe[1] < 0) return false;
    if (write(g_probe[1], reinterpret_cast<const void*>(at), size) != ssize_t(size)) return false;
    return read(g_probe[0], out, size) == ssize_t(size);
#endif
}
}  // namespace CrashWrite
