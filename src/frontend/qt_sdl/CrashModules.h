/*
    Duotone crash reports: the loaded modules' list, modules.txt (Duotone docs/CRASH_REPORTS.md "The
    native crash handler"). analyze.py turns crash.txt's raw addresses into module+offset with it.

    One line per module, "0x<start> 0x<end> <file name>" (hex; the file's name only, never its
    folder: PutLine is the one formatter). Two writers use it:
      - CrashGuard (the watchdog's thread): List(), whenever Stamp() changes;
      - the crash handler (CrashSignals): ForEach(), at the crash itself, so a library that crashed
        the moment it loaded (a GPU driver making its context) is named too.

    The sources, none of which takes the dynamic loader's lock (dladdr, dl_iterate_phdr, the
    toolhelp snapshot all do, and a crash while another thread holds it would hang the handler):
      - Windows: the address space walked with VirtualQuery; an image is a MEM_IMAGE region that
        begins its allocation, its size its PE header's SizeOfImage (ReadSafely), its file the
        kernel's name for the mapping (NtQueryVirtualMemory, MemoryMappedFilenameInformation).
        Both writers.
      - Linux / Android: /proc/self/maps (open / read), parsed by MapsParser. Both writers.
      - Mac: the handler reads dyld's own list in place (dyld_all_image_infos, every read through
        ReadSafely, as KSCrash and PLCrashReporter do); List() asks dyld's API instead, because
        reading that list from a live thread races dyld freeing an old copy of it. A Mac image's
        range is its __TEXT segment (TextSize), in both; dyld itself, in neither of its lists, is
        added to both (its range worked out once, at Prepare, from the list's dyldImageLoadAddress).
    Either writer keeps the modules.txt it had when its list finds nothing or stops half-way.

    GPL-3.0, like melonDS.
*/
#ifndef CRASHMODULES_H
#define CRASHMODULES_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "CrashWrite.h"

namespace CrashModules
{
// Each module found: its address range and its file's path (as the source gives it).
using Sink = void (*)(void* ctx, std::uintptr_t start, std::uintptr_t end, const char* path);

// One module's line, without the newline: "0x<start> 0x<end> <file name>". The name is what follows
// the path's last '/' or '\'; an empty one is "?".
void PutLine(CrashWrite::Line& l, std::uintptr_t start, std::uintptr_t end, const char* path);

// /proc/self/maps, text in, modules out: one module per file, from its first mapping's start to its
// last one's end while its mappings follow each other (anonymous mappings between them, its .bss,
// are passed over; another file's mapping in between makes a new line, so ranges never overlap).
// Only code: a file none of whose mappings is executable ("r-xp") is no module (fonts, .oat data,
// a GPU's device node, ashmem): the list stays the loaded libraries, as the loader's would be. A
// library still starts at its first mapping (its "r--p" header), so offsets are the loader's.
// Lines whose path isn't a file ([stack], [anon:...], [vdso], none) aren't modules. A file deleted
// since it was mapped keeps its name: the " (deleted)" the kernel adds is taken off (the name is
// what the build's symbols are looked up by). A line longer than the buffer is skipped whole.
// Pure: no system call (the tests feed it lines written by hand, on every platform).
class MapsParser
{
public:
    void Reset(Sink sink, void* ctx);
    void Feed(const char* data, std::size_t size);
    // The last line (no newline after it) and the last module; returns how many were found.
    int Finish();

private:
    void line();
    void flush();

    Sink sink_ = nullptr;
    void* ctx_ = nullptr;
    int found_ = 0;
    char text_[4200] = {};   // (a path is at most PATH_MAX, 4096, plus the line's fields)
    std::size_t n_ = 0;
    bool tooLong_ = false;
    char path_[4200] = {};
    std::uintptr_t lo_ = 0, hi_ = 0;
    bool code_ = false;   // one of the file's mappings so far is executable
};

// UTF-16 (`count` units) into UTF-8 in `out`, always NUL-ended (`cap` bytes with the NUL); a lone
// surrogate becomes '?', a character that doesn't fit whole is left out with everything after it.
// Returns the bytes written. Pure, no library call (the handler's Windows names; tested everywhere).
std::size_t Utf8From16(const std::uint16_t* w, std::size_t count, char* out, std::size_t cap);

// The buffers one ForEach() call works in (fixed: the handler allocates nothing). One per caller at
// a time: the handler has its own, List() and Stamp() theirs.
struct Scratch
{
#if defined(_WIN32)
    alignas(16) unsigned char nameInfo[16 + 2 * 1100];   // the kernel's answer: a UNICODE_STRING + its text
    char path[3 * 1100];                                  // its text in UTF-8
#elif defined(__APPLE__)
    char path[1100];
#else
    char chunk[4096];
    MapsParser maps;
#endif
};

// What must be found outside a crash: the Mac's dyld_all_image_infos (kept only when it is the
// 64-bit layout), Windows' NtQueryVirtualMemory. CrashSignals::Install calls it, before any list.
void Prepare();

// ForEach's answer when the list stopped half-way (dyld's array freed while it was read, a read of
// /proc/self/maps that failed): what went into the sink is not the whole list.
constexpr int Incomplete = -1;
static_assert(Incomplete < 0, "the writers keep the old modules.txt on written <= 0: Incomplete must be below 0");

// Every loaded module into `sink`, without the loader (safe in the crash handler); returns how many,
// or Incomplete.
int ForEach(Sink sink, void* ctx, Scratch& scratch);

// Every loaded module's line, newline-ended: CrashGuard's modules.txt ("" when the list stopped
// half-way). Not for the handler.
std::string List();

// A number that changes when a module loads or unloads (cheap: CrashGuard asks it every second and
// writes modules.txt again when it changed). Not for the handler.
std::uint64_t Stamp();
}  // namespace CrashModules

#endif
