/*
    Duotone crash reports: what the crash handler's parts share (CrashSignals, CrashModules; the
    probe pipe and ReadSafely in CrashWrite.cpp). Internal: everything here is safe in a crash
    handler (no allocation, no lock, no library formatting).

    GPL-3.0, like melonDS.
*/
#ifndef CRASHWRITE_H
#define CRASHWRITE_H

#include <cstddef>
#include <cstdint>

namespace CrashWrite
{
// A line being built in a fixed buffer (255 characters; past that it is cut, never overrun).
struct Line
{
    char text[256];
    std::size_t n = 0;
    void add(const char* s)
    {
        while (*s && n < sizeof text - 1) text[n++] = *s++;
    }
    void hex(std::uint64_t v)
    {
        char b[19] = "0x";
        int k = 0;
        char digits[16];
        do { digits[k++] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v && k < 16);
        int at = 2;
        while (k) b[at++] = digits[--k];
        b[at] = 0;
        add(b);
    }
    void hex8(std::uint32_t v)   // eight digits, no 0x (IronDebug's regs.<n>.txt)
    {
        char b[9];
        for (int k = 7; k >= 0; k--) { b[k] = "0123456789abcdef"[v & 15]; v >>= 4; }
        b[8] = 0;
        add(b);
    }
    void dec(std::int64_t v)
    {
        char digits[24];
        int k = 0;
        const bool neg = v < 0;
        std::uint64_t u = neg ? std::uint64_t(-v) : std::uint64_t(v);
        do { digits[k++] = char('0' + u % 10); u /= 10; } while (u && k < 23);
        if (neg) add("-");
        char b[24];
        int at = 0;
        while (k) b[at++] = digits[--k];
        b[at] = 0;
        add(b);
    }
};

// The probe pipe ReadSafely needs (POSIX; nothing on Windows). CrashSignals::Install calls it, once,
// outside any crash.
void Prepare();

// `size` bytes at `at` copied into `out` when they can be read, false (and nothing read) when they
// can't: never a fault. POSIX: written through the probe pipe first (write() fails with EFAULT on
// memory that isn't mapped; false before Prepare). Windows: ReadProcessMemory on this process. Not
// for two threads at once on POSIX (one pipe): the handler's walks only.
bool ReadSafely(std::uintptr_t at, void* out, std::size_t size);
}  // namespace CrashWrite

#endif
