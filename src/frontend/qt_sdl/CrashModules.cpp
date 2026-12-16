/*
    Duotone crash reports: the loaded modules' list (see CrashModules.h).

    ForEach() runs inside the crash handler: no allocation, no lock, no loader call, every read of
    memory that another thread may be changing goes through ReadSafely (or is a system call that
    fails rather than faults).

    GPL-3.0, like melonDS.
*/
#include "CrashModules.h"

#include <atomic>
#include <cerrno>
#include <cstddef>
#include <memory>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach-o/dyld_images.h>
#include <mach-o/loader.h>
#else
#include <link.h>
#endif
#endif

namespace CrashModules
{
namespace
{
#ifndef __APPLE__
// One more value into a module set's stamp (FNV-1a's step, a 64-bit word at a time)
std::uint64_t mix(std::uint64_t h, std::uint64_t v)
{
    return (h ^ v) * 0x100000001b3ull;
}
constexpr std::uint64_t StampStart = 0xcbf29ce484222325ull;
#endif

// List()'s sink: each module's line appended to a string
void appendLine(void* ctx, std::uintptr_t start, std::uintptr_t end, const char* path)
{
    CrashWrite::Line l;
    PutLine(l, start, end, path);
    auto& out = *static_cast<std::string*>(ctx);
    out.append(l.text, l.n);
    out += '\n';
}

#if defined(_WIN32)
// ------------------------------------------------------------------------------------------------
// Windows: the address space's images
// ------------------------------------------------------------------------------------------------
// ntdll's NtQueryVirtualMemory (found at Prepare: ntdll is always loaded). Asked for
// MemoryMappedFilenameInformation it writes the mapping's file name (a UNICODE_STRING and its
// text) into the caller's buffer: a system call, no heap (K32GetMappedFileNameW's own buffer was
// not known to avoid it).
using NtQueryVirtualMemoryFn = LONG(NTAPI*)(HANDLE, PVOID, int, PVOID, SIZE_T, PSIZE_T);
NtQueryVirtualMemoryFn g_ntQueryVirtualMemory = nullptr;
constexpr int MemoryMappedFilenameInformation = 2;

struct CountedText   // (winternl.h's UNICODE_STRING, without pulling that header in)
{
    USHORT length;   // in bytes
    USHORT maximumLength;
    PWSTR buffer;
};
static_assert(sizeof(CountedText) <= 16, "Scratch::nameInfo keeps 16 bytes for the header");

// An image's SizeOfImage from its own PE header, 0 = not a PE image that can be read
std::uintptr_t imageSize(std::uintptr_t base)
{
    IMAGE_DOS_HEADER dos{};
    if (!CrashWrite::ReadSafely(base, &dos, sizeof dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0
        || dos.e_lfanew > 4096)
        return 0;
    IMAGE_NT_HEADERS nt{};
    if (!CrashWrite::ReadSafely(base + std::uintptr_t(dos.e_lfanew), &nt, sizeof nt) || nt.Signature != IMAGE_NT_SIGNATURE)
        return 0;
    return nt.OptionalHeader.SizeOfImage;
}

// The mapping's file at `base` into scratch.path ("" when the kernel won't say)
const char* mappedFile(void* base, Scratch& s)
{
    s.path[0] = 0;
    if (!g_ntQueryVirtualMemory) return s.path;
    SIZE_T got = 0;
    if (g_ntQueryVirtualMemory(GetCurrentProcess(), base, MemoryMappedFilenameInformation, s.nameInfo, sizeof s.nameInfo, &got) < 0)
        return s.path;
    // the kernel's answer trusted no further than the buffer: its text inside nameInfo, its length
    // at most what follows the header (a name too long for the buffer fails above: STATUS_BUFFER_OVERFLOW,
    // and the line reads "?")
    const auto* text = reinterpret_cast<const CountedText*>(s.nameInfo);
    const auto from = reinterpret_cast<std::uintptr_t>(text->buffer);
    const auto lo = reinterpret_cast<std::uintptr_t>(s.nameInfo) + sizeof(CountedText);
    const auto hi = reinterpret_cast<std::uintptr_t>(s.nameInfo) + sizeof s.nameInfo;
    if (from < lo || from >= hi || from % alignof(std::uint16_t)) return s.path;
    std::size_t units = text->length / 2;
    if (units > (hi - from) / 2) units = (hi - from) / 2;
    static_assert(sizeof(wchar_t) == sizeof(std::uint16_t), "Windows' wchar_t is UTF-16");
    Utf8From16(reinterpret_cast<const std::uint16_t*>(text->buffer), units, s.path, sizeof s.path);
    return s.path;
}

// Each image: `names` false skips the file names (Stamp needs only where and how big)
int forEachImage(Sink sink, void* ctx, Scratch& s, bool names)
{
    int found = 0;
    MEMORY_BASIC_INFORMATION m{};
    for (std::uintptr_t at = 0; VirtualQuery(reinterpret_cast<LPCVOID>(at), &m, sizeof m) == sizeof m;)
    {
        const auto base = reinterpret_cast<std::uintptr_t>(m.BaseAddress);
        if (m.Type == MEM_IMAGE && m.BaseAddress == m.AllocationBase)
            if (const std::uintptr_t size = imageSize(base))
            {
                sink(ctx, base, base + size, names ? mappedFile(m.BaseAddress, s) : "");
                found++;
            }
        const std::uintptr_t next = base + m.RegionSize;
        if (next <= at) break;   // (the top of the address space)
        at = next;
    }
    return found;
}

void stampImage(void* ctx, std::uintptr_t start, std::uintptr_t end, const char*)
{
    auto& h = *static_cast<std::uint64_t*>(ctx);
    h = mix(mix(h, start), end);
}
#elif defined(__APPLE__)
// ------------------------------------------------------------------------------------------------
// The Mac: dyld's images
// ------------------------------------------------------------------------------------------------
const dyld_all_image_infos* g_images = nullptr;   // dyld's own list (Prepare: task_info)
// dyld's own __TEXT (Prepare: the list's dyldImageLoadAddress, its header read and checked there,
// outside any crash): in neither of dyld's lists, never moved or unloaded. 0: not known.
std::uintptr_t g_dyld = 0, g_dyldEnd = 0;
constexpr const char* DyldPath = "/usr/lib/dyld";

using Reader = bool (*)(std::uintptr_t at, void* out, std::size_t size);

bool readPlainly(std::uintptr_t at, void* out, std::size_t size)
{
    const auto* from = reinterpret_cast<const unsigned char*>(at);
    auto* to = static_cast<unsigned char*>(out);
    for (std::size_t i = 0; i < size; i++) to[i] = from[i];
    return true;
}

// Two names the same (a segment's name fills 16 bytes with no end when it is 16 long)
bool sameName(const char* a, const char* b, std::size_t max)
{
    for (; max && *a && *a == *b; max--) { a++; b++; }
    return !max || *a == *b;
}

// An image's code: its __TEXT segment, where the header is (the addresses a stack holds). Not to its
// last segment: in the shared cache an image's other segments lie far off, past other images, and
// a range that wide named the wrong library. Each load command read with `read`; a command whose
// size is 0 or runs past the header's sizeofcmds ends the search (a header written over), and so do
// MaxLoadCommands. 0: no __TEXT found (the image isn't listed: its range would be empty).
constexpr std::uint32_t MaxLoadCommands = 512;   // (a real image has a few dozen; a header written over, no more)

std::uintptr_t TextSize(std::uintptr_t image, const mach_header_64& h, Reader read)
{
    std::uintptr_t at = image + sizeof h;
    const std::uintptr_t end = at + h.sizeofcmds;
    const std::uint32_t commands = h.ncmds < MaxLoadCommands ? h.ncmds : MaxLoadCommands;
    for (std::uint32_t c = 0; c < commands; c++)
    {
        load_command cmd{};
        if (at + sizeof cmd > end || !read(at, &cmd, sizeof cmd)) return 0;
        if (cmd.cmdsize < sizeof cmd || cmd.cmdsize > end - at) return 0;
        if (cmd.cmd == LC_SEGMENT_64 && cmd.cmdsize >= sizeof(segment_command_64))
        {
            segment_command_64 seg{};
            if (!read(at, &seg, sizeof seg)) return 0;
            if (sameName(seg.segname, "__TEXT", sizeof seg.segname)) return std::uintptr_t(seg.vmsize);
        }
        at += cmd.cmdsize;
    }
    return 0;
}

// The text at `at` into `out` (cut at `cap` - 1), read a piece at a time that never crosses a page:
// the end of a string may be the end of its page
bool copyText(std::uintptr_t at, char* out, std::size_t cap)
{
    constexpr std::uintptr_t Page = 4096;
    std::size_t n = 0;
    while (n < cap - 1)
    {
        const std::size_t room = std::size_t(Page - (at % Page));
        std::size_t piece = room < 64 ? room : 64;
        if (piece > cap - 1 - n) piece = cap - 1 - n;
        if (!CrashWrite::ReadSafely(at, out + n, piece)) return false;
        for (std::size_t i = 0; i < piece; i++)
            if (!out[n + i]) return true;
        n += piece;
        at += piece;
    }
    out[n] = 0;
    return true;
}

// dyld's load and unload callbacks' count (the add one runs for every image already loaded when it
// is registered, then for each new one)
std::atomic<std::uint64_t> g_dyldEvents{0};

void onImageEvent(const mach_header*, intptr_t)
{
    g_dyldEvents.fetch_add(1, std::memory_order_relaxed);
}
#endif

// A number in hex at `p` (as /proc/self/maps writes it), `p` moved past it (MapsParser's: every
// platform compiles it, for the tests)
std::uintptr_t readHex(const char*& p)
{
    std::uintptr_t v = 0;
    for (;; p++)
    {
        const char c = *p;
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) return v;
        v = v << 4 | std::uintptr_t(d);
    }
}
}  // namespace

void PutLine(CrashWrite::Line& l, std::uintptr_t start, std::uintptr_t end, const char* path)
{
    const char* name = path;
    for (const char* p = path; *p; p++)
        if (*p == '/' || *p == '\\') name = p + 1;
    l.hex(start);
    l.add(" ");
    l.hex(end);
    l.add(" ");
    l.add(*name ? name : "?");
}

std::size_t Utf8From16(const std::uint16_t* w, std::size_t count, char* out, std::size_t cap)
{
    if (!cap) return 0;
    std::size_t n = 0;
    for (std::size_t i = 0; i < count; i++)
    {
        std::uint32_t c = w[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < count && w[i + 1] >= 0xDC00 && w[i + 1] < 0xE000)
            c = 0x10000 + ((c - 0xD800) << 10) + (w[++i] - 0xDC00u);
        else if (c >= 0xD800 && c < 0xE000)
            c = '?';
        const std::size_t bytes = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        if (n + bytes > cap - 1) break;   // (a character that doesn't fit whole isn't begun)
        if (bytes == 1) out[n++] = char(c);
        else if (bytes == 2)
        {
            out[n++] = char(0xC0 | c >> 6);
            out[n++] = char(0x80 | (c & 0x3F));
        }
        else if (bytes == 3)
        {
            out[n++] = char(0xE0 | c >> 12);
            out[n++] = char(0x80 | ((c >> 6) & 0x3F));
            out[n++] = char(0x80 | (c & 0x3F));
        }
        else
        {
            out[n++] = char(0xF0 | c >> 18);
            out[n++] = char(0x80 | ((c >> 12) & 0x3F));
            out[n++] = char(0x80 | ((c >> 6) & 0x3F));
            out[n++] = char(0x80 | (c & 0x3F));
        }
    }
    out[n] = 0;
    return n;
}

// --- MapsParser ---------------------------------------------------------------------------------

void MapsParser::Reset(Sink sink, void* ctx)
{
    sink_ = sink;
    ctx_ = ctx;
    found_ = 0;
    n_ = 0;
    tooLong_ = false;
    path_[0] = 0;
    lo_ = hi_ = 0;
    code_ = false;
}

void MapsParser::Feed(const char* data, std::size_t size)
{
    for (std::size_t i = 0; i < size; i++)
    {
        if (data[i] != '\n')
        {
            if (n_ < sizeof text_ - 1) text_[n_++] = data[i];
            else tooLong_ = true;
            continue;
        }
        if (!tooLong_) line();
        n_ = 0;
        tooLong_ = false;
    }
}

int MapsParser::Finish()
{
    if (n_ && !tooLong_) line();
    n_ = 0;
    tooLong_ = false;
    flush();
    return found_;
}

void MapsParser::flush()
{
    if (path_[0] && code_)
    {
        sink_(ctx_, lo_, hi_, path_);
        found_++;
    }
    path_[0] = 0;
}

// One line in text_: "<start>-<end> <perms> <offset> <dev> <inode>   <path>"
void MapsParser::line()
{
    text_[n_] = 0;
    const char* p = text_;
    const std::uintptr_t start = readHex(p);
    if (*p++ != '-') return;
    const std::uintptr_t end = readHex(p);
    while (*p == ' ') p++;
    const bool code = p[0] && p[1] && p[2] == 'x';   // (perms: "r-xp": the third letter)
    for (int field = 0; field < 4; field++)   // perms, offset, dev, inode
    {
        while (*p == ' ') p++;
        while (*p && *p != ' ') p++;
    }
    while (*p == ' ') p++;
    if (*p != '/') return;   // (none, [heap], [stack], [anon:...]: not a module; the file goes on)
    // the path, without the kernel's " (deleted)"
    std::size_t len = 0;
    while (p[len]) len++;
    static constexpr char Deleted[] = " (deleted)";
    constexpr std::size_t DeletedLen = sizeof Deleted - 1;
    if (len > DeletedLen)
    {
        bool tail = true;
        for (std::size_t i = 0; i < DeletedLen && tail; i++) tail = p[len - DeletedLen + i] == Deleted[i];
        if (tail) len -= DeletedLen;
    }
    bool same = path_[0] != 0;
    for (std::size_t i = 0; same && i <= len; i++) same = i == len ? path_[i] == 0 : path_[i] == p[i];
    if (same)
    {
        hi_ = end;
        code_ = code_ || code;
        return;
    }
    flush();
    for (std::size_t i = 0; i < len; i++) path_[i] = p[i];
    path_[len] = 0;
    lo_ = start;
    hi_ = end;
    code_ = code;
}

// --- The platforms' lists -------------------------------------------------------------------------

void Prepare()
{
#if defined(_WIN32)
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll"))
        g_ntQueryVirtualMemory = reinterpret_cast<NtQueryVirtualMemoryFn>(
            reinterpret_cast<void*>(GetProcAddress(ntdll, "NtQueryVirtualMemory")));
#elif defined(__APPLE__)
    task_dyld_info_data_t dyld{};
    mach_msg_type_number_t size = TASK_DYLD_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_DYLD_INFO, reinterpret_cast<task_info_t>(&dyld), &size) == KERN_SUCCESS
        && dyld.all_image_info_format == TASK_DYLD_ALL_IMAGE_INFO_64)
    {
        g_images = reinterpret_cast<const dyld_all_image_infos*>(dyld.all_image_info_addr);
        const auto* h = reinterpret_cast<const mach_header_64*>(g_images->dyldImageLoadAddress);
        const auto start = reinterpret_cast<std::uintptr_t>(h);
        if (h && h->magic == MH_MAGIC_64)
            if (const std::uintptr_t size = TextSize(start, *h, readPlainly))
            {
                g_dyld = start;
                g_dyldEnd = start + size;
            }
    }
#endif
}

int ForEach(Sink sink, void* ctx, Scratch& s)
{
#if defined(_WIN32)
    return forEachImage(sink, ctx, s, true);
#elif defined(__APPLE__)
    // dyld's list read in place: its count and array first (dyld empties infoArray while it changes
    // the list: then none, and the list CrashGuard wrote stays), then each image, each header and
    // each name through ReadSafely
    const auto images = reinterpret_cast<std::uintptr_t>(g_images);
    if (!images) return 0;
    std::uint32_t count = 0;
    std::uintptr_t listAt = 0;   // (the array's address, read as a number)
    if (!CrashWrite::ReadSafely(images + offsetof(dyld_all_image_infos, infoArrayCount), &count, sizeof count)
        || !CrashWrite::ReadSafely(images + offsetof(dyld_all_image_infos, infoArray), &listAt, sizeof listAt) || !listAt)
        return 0;
    const auto* list = reinterpret_cast<const dyld_image_info*>(listAt);
    if (count > 8192) count = 8192;   // (a list written over: never walk far)
    int found = 0;
    for (std::uint32_t i = 0; i < count; i++)
    {
        dyld_image_info info{};
        // an entry that can't be read: dyld freed the array while changing it, the list stops half-way
        if (!CrashWrite::ReadSafely(reinterpret_cast<std::uintptr_t>(list + i), &info, sizeof info)) return Incomplete;
        const auto start = reinterpret_cast<std::uintptr_t>(info.imageLoadAddress);
        mach_header_64 h{};
        if (!start || !CrashWrite::ReadSafely(start, &h, sizeof h) || h.magic != MH_MAGIC_64) continue;
        const std::uintptr_t size = TextSize(start, h, CrashWrite::ReadSafely);
        if (!size) continue;
        // a path that can't be read: the image is still there, and its line reads "?"
        if (!info.imageFilePath || !copyText(reinterpret_cast<std::uintptr_t>(info.imageFilePath), s.path, sizeof s.path))
            s.path[0] = 0;
        sink(ctx, start, start + size, s.path);
        found++;
    }
    if (g_dyldEnd)
    {
        sink(ctx, g_dyld, g_dyldEnd, DyldPath);
        found++;
    }
    return found;
#else
    const int fd = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    s.maps.Reset(sink, ctx);
    ssize_t got;
    while ((got = read(fd, s.chunk, sizeof s.chunk)) > 0 || (got < 0 && errno == EINTR))
        if (got > 0) s.maps.Feed(s.chunk, std::size_t(got));
    close(fd);
    const int found = s.maps.Finish();
    return got < 0 ? Incomplete : found;   // (a read that failed: the list stopped half-way)
#endif
}

std::string List()
{
    std::string out;
#if defined(__APPLE__)
    // (dyld's API: safe from a live thread, unlike its list read in place)
    for (std::uint32_t i = 0, count = _dyld_image_count(); i < count; i++)
    {
        const auto* h = reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(i));
        const char* path = _dyld_get_image_name(i);
        if (!h || !path || h->magic != MH_MAGIC_64) continue;
        const auto start = reinterpret_cast<std::uintptr_t>(h);
        if (const std::uintptr_t size = TextSize(start, *h, readPlainly)) appendLine(&out, start, start + size, path);
    }
    if (g_dyldEnd) appendLine(&out, g_dyld, g_dyldEnd, DyldPath);
#else
    const auto scratch = std::make_unique<Scratch>();   // (the handler's own stays its own)
    if (ForEach(appendLine, &out, *scratch) == Incomplete) out.clear();
#endif
    return out;
}

std::uint64_t Stamp()
{
#if defined(_WIN32)
    // each image's start and end (no count of loads to ask for; the walk is cheap once a second)
    std::uint64_t h = StampStart;
    const auto scratch = std::make_unique<Scratch>();
    forEachImage(stampImage, &h, *scratch, false);
    return h;
#elif defined(__APPLE__)
    static const bool registered = [] {
        _dyld_register_func_for_add_image(onImageEvent);
        _dyld_register_func_for_remove_image(onImageEvent);
        return true;
    }();
    (void)registered;
    return g_dyldEvents.load(std::memory_order_relaxed);
#else
    // the loader's own count of loads and unloads (glibc; Android 11+); before Android 11 the struct
    // ends at dlpi_phnum, and the stamp is each object's address instead. (The loader's lock is
    // fine here: the watchdog's thread, never the handler.)
    std::uint64_t h = StampStart;
    dl_iterate_phdr(
        [](dl_phdr_info* info, size_t size, void* data) {
            auto& h = *static_cast<std::uint64_t*>(data);
            if (size >= offsetof(dl_phdr_info, dlpi_subs) + sizeof info->dlpi_subs)
            {
                h = mix(mix(h, info->dlpi_adds), info->dlpi_subs);
                return 1;   // (the counts are the same for every object: one is enough)
            }
            h = mix(mix(h, info->dlpi_addr), info->dlpi_phnum);
            return 0;
        },
        &h);
    return h;
#endif
}
}  // namespace CrashModules
