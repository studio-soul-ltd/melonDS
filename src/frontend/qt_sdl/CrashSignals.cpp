/*
    Duotone crash reports: the native crash handler (see CrashSignals.h).

    Everything the handlers use is set up before a crash: the run folder's path in a fixed buffer
    (wide paths on Windows), the players' RAM slots (a sequence lock: atomics only), the scene, a
    pipe to test memory before reading it (POSIX). In the handler only async-signal-safe calls
    (POSIX) or plain kernel32 calls (Windows): numbers are formatted by hand, nothing is allocated,
    no lock is taken, the loader is never asked (the module list is read from the loader's records
    or the kernel: writeModules; ModuleList, through the loader, is CrashGuard's, written earlier).

    GPL-3.0, like melonDS.
*/
#include "CrashSignals.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <csignal>
#include <cstdlib>
#else
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach-o/dyld_images.h>
#include <mach-o/loader.h>
#include <sys/ucontext.h>
#else
#include <link.h>
#include <ucontext.h>
#endif
#include <unistd.h>
#endif

namespace CrashSignals
{
namespace
{
constexpr int MaxPlayers = 4;
constexpr int MaxFrames = 64;
constexpr int OtherThreadWaitMs = 5000;   // a second crashing thread waits this long for the first

// One player's memory for the handler. A sequence lock: SetRam makes `seq` odd, stores, makes it
// even again; a reader that sees it odd, or changed by the end, skips the slot (never half of it).
struct RamSlot
{
    std::atomic<unsigned> seq{0};
    std::atomic<const void*> ram{nullptr};
    std::atomic<std::size_t> ramSize{0};
    std::atomic<const void*> dtcm{nullptr};
    std::atomic<std::size_t> dtcmSize{0};
    std::atomic<const unsigned*> regs{nullptr};   // r0-r15
    std::atomic<const unsigned*> cpsr{nullptr};
};

struct RamView
{
    const void* ram;
    std::size_t ramSize;
    const void* dtcm;
    std::size_t dtcmSize;
    const unsigned* regs;
    const unsigned* cpsr;
};

char g_runDir[1024];
char g_scene[64] = "start";
RamSlot g_ram[MaxPlayers];
std::atomic<std::uintptr_t> g_guiThread{0}, g_emuThread{0};
// the thread writing a crash (0 = none) and whether it has finished
std::atomic<std::uintptr_t> g_owner{0};
std::atomic<bool> g_written{false};

static_assert(std::atomic<const void*>::is_always_lock_free && std::atomic<std::size_t>::is_always_lock_free
                  && std::atomic<unsigned>::is_always_lock_free && std::atomic<std::uintptr_t>::is_always_lock_free,
              "the handler reads these: they must be lock-free");

bool readSlot(int i, RamView& v)
{
    const RamSlot& s = g_ram[i];
    const unsigned before = s.seq.load(std::memory_order_acquire);
    if (before & 1) return false;
    v.ram = s.ram.load(std::memory_order_relaxed);
    v.ramSize = s.ramSize.load(std::memory_order_relaxed);
    v.dtcm = s.dtcm.load(std::memory_order_relaxed);
    v.dtcmSize = s.dtcmSize.load(std::memory_order_relaxed);
    v.regs = s.regs.load(std::memory_order_relaxed);
    v.cpsr = s.cpsr.load(std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_acquire);
    return s.seq.load(std::memory_order_relaxed) == before && v.ram;
}

// --- writing without the C library's formatting -------------------------------------------------

// A line being built in a fixed buffer.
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

// Who may write the crash: the first thread in. The same thread again (a crash inside the handler)
// or another one (two crashing at once) doesn't write.
enum class Claim { Mine, Again, Other };

std::uintptr_t selfId();
void sleepMs(int ms);

Claim claim()
{
    const std::uintptr_t me = selfId();
    std::uintptr_t expected = 0;
    if (g_owner.compare_exchange_strong(expected, me)) return Claim::Mine;
    return expected == me ? Claim::Again : Claim::Other;
}

// Another thread is writing the crash: wait for it (the process ends when it hands the crash on)
void waitForOwner()
{
    for (int waited = 0; waited < OtherThreadWaitMs && !g_written.load(); waited += 10) sleepMs(10);
}

const char* threadName()
{
    const std::uintptr_t t = selfId();
    if (t == g_guiThread.load()) return "gui";
    if (t == g_emuThread.load()) return "emulator";
    return "other";
}

// Two strings the same, up to `max` characters (the handler's own: no library call; a segment's
// name fills 16 bytes with no end when it is 16 long)
bool SameText(const char* a, const char* b, std::size_t max = ~std::size_t(0))
{
    for (; max && *a && *a == *b; max--) { a++; b++; }
    return !max || *a == *b;
}

#ifdef __APPLE__
// An image's code: its __TEXT segment, where the header is (the addresses a stack holds). Not to
// its last segment: in the shared cache an image's other segments lie far off, past other
// images, and a range that wide named the wrong library. Plain reads of the image's load
// commands: the handler uses it too.
std::uintptr_t TextSize(const mach_header_64* h)
{
    const auto* cmd = reinterpret_cast<const load_command*>(h + 1);
    for (std::uint32_t c = 0; c < h->ncmds; c++)
    {
        if (cmd->cmd == LC_SEGMENT_64)
        {
            const auto* seg = reinterpret_cast<const segment_command_64*>(cmd);
            if (SameText(seg->segname, "__TEXT", sizeof seg->segname)) return std::uintptr_t(seg->vmsize);
        }
        cmd = reinterpret_cast<const load_command*>(reinterpret_cast<const char*>(cmd) + cmd->cmdsize);
    }
    return 0;
}
#endif

#ifdef _WIN32
// ------------------------------------------------------------------------------------------------
// Windows
// ------------------------------------------------------------------------------------------------
wchar_t g_wRunDir[1024];
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = nullptr;
CONTEXT g_walk;   // the stack walk's copy of the context (static: a stack overflow has no room for it)
constexpr ULONG StackGuarantee = 64 * 1024;

std::uintptr_t selfId()
{
    return std::uintptr_t(GetCurrentThreadId());
}

void sleepMs(int ms)
{
    Sleep(DWORD(ms));
}

// `name` in the run's folder, into `path` (1100 wide characters)
void pathIn(const wchar_t* name, wchar_t* path)
{
    std::size_t n = 0;
    for (const wchar_t* p = g_wRunDir; *p && n < 1000; p++) path[n++] = *p;
    path[n++] = L'\\';
    for (const wchar_t* p = name; *p && n < 1090; p++) path[n++] = *p;
    path[n] = 0;
}

HANDLE openIn(const wchar_t* name)
{
    wchar_t path[1100];
    pathIn(name, path);
    return CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void put(HANDLE f, const void* data, std::size_t size)
{
    const char* p = static_cast<const char*>(data);
    while (size)
    {
        DWORD chunk = DWORD(size > (1u << 24) ? (1u << 24) : size), done = 0;
        if (!WriteFile(f, p, chunk, &done, nullptr) || !done) return;
        p += done;
        size -= done;
    }
}

void putLine(HANDLE f, Line& l)
{
    l.add("\n");
    put(f, l.text, l.n);
    l.n = 0;
}

void writeRam()
{
    for (int i = 0; i < MaxPlayers; i++)
    {
        RamView s;
        if (!readSlot(i, s)) continue;
        wchar_t name[16] = L"ram.0.bin";
        name[4] = wchar_t(L'0' + i);
        HANDLE f = openIn(name);
        if (f != INVALID_HANDLE_VALUE) { put(f, s.ram, s.ramSize); CloseHandle(f); }
        if (!s.dtcm) continue;
        wchar_t dname[16] = L"dtcm.0.bin";
        dname[5] = wchar_t(L'0' + i);
        f = openIn(dname);
        if (f != INVALID_HANDLE_VALUE) { put(f, s.dtcm, s.dtcmSize); CloseHandle(f); }
        if (!s.regs || !s.cpsr) continue;
        wchar_t rname[16] = L"regs.0.txt";
        rname[5] = wchar_t(L'0' + i);
        f = openIn(rname);
        if (f == INVALID_HANDLE_VALUE) continue;
        Line l;
        for (int k = 0; k < 16; k++) { l.add("r"); l.dec(k); l.add(" "); l.hex8(s.regs[k]); putLine(f, l); }
        l.add("cpsr "); l.hex8(*s.cpsr); putLine(f, l);
        CloseHandle(f);
    }
}

// --- The module list at crash time (Windows) -------------------------------------------------
// As on POSIX (below), the handler writes modules.txt again without the loader: the address space
// walked with VirtualQuery, each image's start (a MEM_IMAGE region that begins its allocation), its
// size from its own PE header (SizeOfImage, read with ReadProcessMemory: a bad header fails, it
// doesn't fault) and its file from K32GetMappedFileNameW (the kernel's name for the mapping). All
// three are plain system calls (NtQueryVirtualMemory, NtReadVirtualMemory): no loader lock, unlike
// the toolhelp snapshot CrashGuard's list comes from. The buffers are static (a stack overflow's
// 64 KB is all there is; one writer at a time: the claim).
wchar_t g_modPath[1100];
char g_modName[MAX_PATH * 3];

// An image's SizeOfImage, 0 = not a PE image we can read
std::uintptr_t imageSize(std::uintptr_t base)
{
    IMAGE_DOS_HEADER dos{};
    SIZE_T got = 0;
    HANDLE self = GetCurrentProcess();
    if (!ReadProcessMemory(self, reinterpret_cast<LPCVOID>(base), &dos, sizeof dos, &got) || got != sizeof dos
        || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 || dos.e_lfanew > 4096)
        return 0;
    IMAGE_NT_HEADERS nt{};
    if (!ReadProcessMemory(self, reinterpret_cast<LPCVOID>(base + std::uintptr_t(dos.e_lfanew)), &nt, sizeof nt, &got)
        || got != sizeof nt || nt.Signature != IMAGE_NT_SIGNATURE)
        return 0;
    return nt.OptionalHeader.SizeOfImage;
}

void putModule(HANDLE f, std::uintptr_t start, std::uintptr_t end, const wchar_t* path)
{
    const wchar_t* name = path;
    for (const wchar_t* p = path; *p; p++)
        if (*p == L'\\' || *p == L'/') name = p + 1;
    const int u = WideCharToMultiByte(CP_UTF8, 0, name, -1, g_modName, int(sizeof g_modName), nullptr, nullptr);
    Line l;
    l.hex(start);
    l.add(" ");
    l.hex(end);
    l.add(" ");
    l.add(u > 1 ? g_modName : "?");
    putLine(f, l);
}

int putModules(HANDLE f)
{
    int written = 0;
    MEMORY_BASIC_INFORMATION m{};
    for (std::uintptr_t at = 0; VirtualQuery(reinterpret_cast<LPCVOID>(at), &m, sizeof m) == sizeof m;)
    {
        const auto base = reinterpret_cast<std::uintptr_t>(m.BaseAddress);
        if (m.Type == MEM_IMAGE && m.BaseAddress == m.AllocationBase)
            if (const std::uintptr_t size = imageSize(base))
            {
                const DWORD n = K32GetMappedFileNameW(GetCurrentProcess(), m.BaseAddress, g_modPath, 1099);
                g_modPath[n < 1099 ? n : 1099] = 0;
                putModule(f, base, base + size, n ? g_modPath : L"?");
                written++;
            }
        const std::uintptr_t next = base + m.RegionSize;
        if (next <= at) break;   // (the top of the address space)
        at = next;
    }
    return written;
}

// modules.txt from the walk now: written beside it, then moved over it, so a list that fails
// half-way leaves the one CrashGuard wrote
void writeModules()
{
    wchar_t tmp[1100];
    pathIn(L"modules.crash.tmp", tmp);
    HANDLE f = CreateFileW(tmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    const int written = putModules(f);
    CloseHandle(f);
    pathIn(L"modules.txt", g_modPath);
    if (!written || !MoveFileExW(tmp, g_modPath, MOVEFILE_REPLACE_EXISTING)) DeleteFileW(tmp);
}

void putFrame(HANDLE f, int n, DWORD64 pc)
{
    Line l;
    l.add("  #");
    l.dec(n);
    l.add(" ");
    l.hex(pc);
    putLine(f, l);
}

// The stack from `ctx` as raw addresses (x64: the unwind tables every function has; a leaf has
// none and returns through the word at rsp, read with ReadProcessMemory: a broken stack fails, it
// doesn't fault)
void putStack(HANDLE f, const CONTEXT* ctx)
{
#if defined(_M_X64) || defined(__x86_64__)
    g_walk = *ctx;
    for (int i = 0; i < MaxFrames && g_walk.Rip; i++)
    {
        putFrame(f, i, g_walk.Rip);
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(g_walk.Rip, &imageBase, nullptr);
        if (!fn)
        {
            DWORD64 ret = 0;
            SIZE_T got = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(g_walk.Rsp), &ret, sizeof ret, &got) || got != sizeof ret)
                break;
            g_walk.Rip = ret;
            g_walk.Rsp += 8;
        }
        else
        {
            PVOID handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, g_walk.Rip, fn, &g_walk, &handlerData, &establisher, nullptr);
        }
    }
#else
    (void)f;
    (void)ctx;   // (32-bit Windows: no walk)
#endif
}

void writeCrash(const char* what, DWORD64 code, DWORD64 address, const CONTEXT* ctx)
{
    HANDLE f = openIn(L"crash.txt");
    if (f == INVALID_HANDLE_VALUE) { writeRam(); return; }
    Line l;
    l.add("what: "); l.add(what); putLine(f, l);
    l.add("code: "); l.hex(code); putLine(f, l);
    l.add("address: "); l.hex(address); putLine(f, l);
    l.add("thread: "); l.add(threadName()); putLine(f, l);
    l.add("scene: "); l.add(g_scene); putLine(f, l);
    writeModules();   // (the list as loaded now: a library that crashed as it loaded is in it)
    writeRam();   // (before the walk: a broken stack can't cost the memory)
    l.add("stack:"); putLine(f, l);
    if (ctx) putStack(f, ctx);
    CloseHandle(f);
}

const char* exceptionName(DWORD code)
{
    switch (code)
    {
    case EXCEPTION_ACCESS_VIOLATION: return "access violation";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
    case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "divide by zero";
    case EXCEPTION_IN_PAGE_ERROR: return "in-page error";
    default: return "exception";
    }
}

LONG WINAPI onException(EXCEPTION_POINTERS* ep)
{
    const Claim c = claim();
    if (c == Claim::Mine)
    {
        const EXCEPTION_RECORD* r = ep->ExceptionRecord;
        const DWORD64 addr = r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2
                                 ? DWORD64(r->ExceptionInformation[1])
                                 : DWORD64(reinterpret_cast<std::uintptr_t>(r->ExceptionAddress));
        writeCrash(exceptionName(r->ExceptionCode), r->ExceptionCode, addr, ep->ContextRecord);
        g_written = true;
    }
    else if (c == Claim::Other) waitForOwner();
    return g_previousFilter ? g_previousFilter(ep) : EXCEPTION_CONTINUE_SEARCH;
}

void onAbort(int)
{
    const Claim c = claim();
    if (c == Claim::Mine)
    {
        RtlCaptureContext(&g_walk);
        writeCrash("abort", 0, 0, &g_walk);
        g_written = true;
    }
    else if (c == Claim::Other) waitForOwner();
    signal(SIGABRT, SIG_DFL);
    raise(SIGABRT);
}

// The C runtime found a bad argument (its default ends the process with __fastfail, which no
// filter sees): written up, then the process ends the same way
void onInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t)
{
    const Claim c = claim();
    if (c == Claim::Mine)
    {
        RtlCaptureContext(&g_walk);
        writeCrash("invalid parameter (C runtime)", 0, 0, &g_walk);
        g_written = true;
    }
    else if (c == Claim::Other) waitForOwner();   // (Again: this thread is the writer; never wait for itself)
    TerminateProcess(GetCurrentProcess(), 0xC0000417);   // (STATUS_INVALID_CRUNTIME_PARAMETER)
}

// An uncaught C++ exception: written up, then abort (onAbort sees this thread again and passes on)
[[noreturn]] void onTerminate()
{
    if (claim() == Claim::Mine)
    {
        RtlCaptureContext(&g_walk);
        writeCrash("uncaught C++ exception (std::terminate)", 0, 0, &g_walk);
        g_written = true;
    }
    std::abort();
}

BOOL WINAPI onConsole(DWORD type)
{
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT || type == CTRL_SHUTDOWN_EVENT
        || type == CTRL_LOGOFF_EVENT)
    {
        HANDLE f = openIn(L"terminated");
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    }
    return FALSE;   // (the next handler: the default one ends the process)
}

#else
// ------------------------------------------------------------------------------------------------
// POSIX: the Mac, Linux, Android
// ------------------------------------------------------------------------------------------------
const int CrashSignalList[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};
constexpr int CrashSignalCount = int(sizeof CrashSignalList / sizeof CrashSignalList[0]);
struct sigaction g_old[CrashSignalCount];
struct sigaction g_oldTerm, g_oldInt;
char g_altStack[64 * 1024];
int g_probe[2] = {-1, -1};   // a pipe: memory written into it first is memory that can be read

std::uintptr_t selfId()
{
    // (pthread_t is a pointer on the Mac, a number on Linux / Android: its bytes either way)
    const pthread_t t = pthread_self();
    std::uintptr_t id = 0;
    const unsigned char* from = reinterpret_cast<const unsigned char*>(&t);
    unsigned char* to = reinterpret_cast<unsigned char*>(&id);
    for (std::size_t i = 0; i < sizeof(pthread_t) && i < sizeof id; i++) to[i] = from[i];
    return id;
}

void sleepMs(int ms)
{
    timespec ts{0, long(ms) * 1000000L};
    nanosleep(&ts, nullptr);
}

// The run folder's file `name` into `path` (1100 bytes)
void pathIn(const char* name, char* path)
{
    std::size_t n = 0;
    for (const char* p = g_runDir; *p && n < 1000; p++) path[n++] = *p;
    path[n++] = '/';
    for (const char* p = name; *p && n < 1090; p++) path[n++] = *p;
    path[n] = 0;
}

int openIn(const char* name)
{
    char path[1100];
    pathIn(name, path);
    return open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
}

void put(int fd, const void* data, std::size_t size)
{
    const char* p = static_cast<const char*>(data);
    while (size)
    {
        const ssize_t done = write(fd, p, size);
        if (done <= 0) return;
        p += done;
        size -= std::size_t(done);
    }
}

void putLine(int fd, Line& l)
{
    l.add("\n");
    put(fd, l.text, l.n);
    l.n = 0;
}

// `size` bytes at `at` copied into `out` when they can be read: write() into the probe pipe fails
// with EFAULT on memory that isn't mapped, where reading it would fault
bool readSafely(std::uintptr_t at, void* out, std::size_t size)
{
    if (g_probe[1] < 0) return false;
    if (write(g_probe[1], reinterpret_cast<const void*>(at), size) != ssize_t(size)) return false;
    return read(g_probe[0], out, size) == ssize_t(size);
}

void writeRam()
{
    for (int i = 0; i < MaxPlayers; i++)
    {
        RamView s;
        if (!readSlot(i, s)) continue;
        char name[16] = "ram.0.bin";
        name[4] = char('0' + i);
        int fd = openIn(name);
        if (fd >= 0) { put(fd, s.ram, s.ramSize); close(fd); }
        if (!s.dtcm) continue;
        char dname[16] = "dtcm.0.bin";
        dname[5] = char('0' + i);
        fd = openIn(dname);
        if (fd >= 0) { put(fd, s.dtcm, s.dtcmSize); close(fd); }
        if (!s.regs || !s.cpsr) continue;
        char rname[16] = "regs.0.txt";
        rname[5] = char('0' + i);
        fd = openIn(rname);
        if (fd < 0) continue;
        Line l;
        for (int k = 0; k < 16; k++) { l.add("r"); l.dec(k); l.add(" "); l.hex8(s.regs[k]); putLine(fd, l); }
        l.add("cpsr "); l.hex8(*s.cpsr); putLine(fd, l);
        close(fd);
    }
}

// --- The module list at crash time ------------------------------------------------------------
// modules.txt is written by CrashGuard whenever a library loads (ModuleList, through the loader),
// but a check once a second can't catch a library that crashes the moment it loads (a GPU driver
// making its context: card dy0faa6c). So the handler writes the list again from the loader's own
// records, without its lock: the Mac's dyld_all_image_infos (read in place, as KSCrash and
// PLCrashReporter do), Linux / Android's /proc/self/maps (open / read, as Breakpad and Crashpad
// do); Windows: the address space's images (above). Each line as ModuleList writes it:
// "0x<start> 0x<end> <file name>" (never the folder).

void putModule(int fd, std::uintptr_t start, std::uintptr_t end, const char* path)
{
    const char* name = path;
    for (const char* p = path; *p; p++)
        if (*p == '/') name = p + 1;
    Line l;
    l.hex(start);
    l.add(" ");
    l.hex(end);
    l.add(" ");
    l.add(*name ? name : "(main)");
    putLine(fd, l);
}

#ifdef __APPLE__
const dyld_all_image_infos* g_images = nullptr;   // dyld's own list of images (Install: task_info)

// The images dyld lists now. dyld empties infoArray while it changes the list: then none (false)
// and the list CrashGuard wrote stays.
int putModules(int fd)
{
    const dyld_all_image_infos* infos = g_images;
    if (!infos) return 0;
    const dyld_image_info* list = infos->infoArray;
    const std::uint32_t count = infos->infoArrayCount;
    if (!list) return 0;
    int written = 0;
    for (std::uint32_t i = 0; i < count; i++)
    {
        const auto* h = reinterpret_cast<const mach_header_64*>(list[i].imageLoadAddress);
        const char* path = list[i].imageFilePath;
        if (!h || !path || h->magic != MH_MAGIC_64) continue;
        const auto start = reinterpret_cast<std::uintptr_t>(h);
        putModule(fd, start, start + TextSize(h), path);
        written++;
    }
    return written;
}
#else
// A number in hex at `p` (as /proc/self/maps writes it), `p` moved past it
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

// /proc/self/maps, one module per file: the mappings of one file follow each other (its segments;
// the anonymous ones between them, its .bss, are passed over), from its first one's start to its
// last one's end, as ModuleList's PT_LOAD ranges give.
struct MapsModules
{
    int fd;
    int written = 0;
    char path[1024] = {};
    std::uintptr_t lo = 0, hi = 0;

    void flush()
    {
        if (path[0]) { putModule(fd, lo, hi, path); written++; }
        path[0] = 0;
    }
    // one line: "<start>-<end> <perms> <offset> <dev> <inode>   <path>"
    void line(const char* p)
    {
        const std::uintptr_t start = readHex(p);
        if (*p++ != '-') return;
        const std::uintptr_t end = readHex(p);
        for (int field = 0; field < 4; field++)   // perms, offset, dev, inode
        {
            while (*p == ' ') p++;
            while (*p && *p != ' ') p++;
        }
        while (*p == ' ') p++;
        if (*p != '/') return;   // (anonymous, [heap], [stack], ...: not a module)
        if (path[0] && SameText(path, p)) { hi = end; return; }
        flush();
        std::size_t n = 0;
        while (p[n] && n < sizeof path - 1) { path[n] = p[n]; n++; }
        path[n] = 0;
        lo = start;
        hi = end;
    }
};

int putModules(int fd)
{
    const int maps = open("/proc/self/maps", O_RDONLY);
    if (maps < 0) return 0;
    MapsModules m{fd};
    char buf[4096], line[1200];
    std::size_t n = 0;
    for (ssize_t got; (got = read(maps, buf, sizeof buf)) > 0;)
        for (ssize_t i = 0; i < got; i++)
        {
            if (buf[i] != '\n') { if (n < sizeof line - 1) line[n++] = buf[i]; continue; }
            line[n] = 0;
            m.line(line);
            n = 0;
        }
    close(maps);
    m.flush();
    return m.written;
}
#endif

// modules.txt from the loader's records now: written beside it, then moved over it (rename), so a
// list that fails half-way leaves the one CrashGuard wrote
void writeModules()
{
    char tmp[1100], dest[1100];
    pathIn("modules.crash.tmp", tmp);
    pathIn("modules.txt", dest);
    const int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    const int written = putModules(fd);
    close(fd);
    if (written > 0) rename(tmp, dest);
    else unlink(tmp);
}

const char* signalName(int sig)
{
    switch (sig)
    {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS: return "SIGBUS";
    case SIGILL: return "SIGILL";
    case SIGFPE: return "SIGFPE";
    case SIGABRT: return "SIGABRT";
    case SIGTRAP: return "SIGTRAP";
    default: return "signal";
    }
}

// The registers a stack walk starts from
struct Regs
{
    std::uintptr_t pc = 0, lr = 0, sp = 0, fp = 0;
};

Regs contextRegs(void* uctx)
{
    Regs r;
    if (!uctx) return r;
    auto* u = static_cast<ucontext_t*>(uctx);
#if defined(__APPLE__) && defined(__aarch64__)
    r.pc = u->uc_mcontext->__ss.__pc;
    r.lr = u->uc_mcontext->__ss.__lr;
    r.sp = u->uc_mcontext->__ss.__sp;
    r.fp = u->uc_mcontext->__ss.__fp;
#elif defined(__APPLE__) && defined(__x86_64__)
    r.pc = u->uc_mcontext->__ss.__rip;
    r.sp = u->uc_mcontext->__ss.__rsp;
    r.fp = u->uc_mcontext->__ss.__rbp;
#elif defined(__aarch64__)
    r.pc = u->uc_mcontext.pc;
    r.lr = u->uc_mcontext.regs[30];
    r.sp = u->uc_mcontext.sp;
    r.fp = u->uc_mcontext.regs[29];
#elif defined(__x86_64__)
    r.pc = std::uintptr_t(u->uc_mcontext.gregs[REG_RIP]);
    r.sp = std::uintptr_t(u->uc_mcontext.gregs[REG_RSP]);
    r.fp = std::uintptr_t(u->uc_mcontext.gregs[REG_RBP]);
#elif defined(__arm__)
    r.pc = u->uc_mcontext.arm_pc;
    r.lr = u->uc_mcontext.arm_lr;
    r.sp = u->uc_mcontext.arm_sp;   // (no frame walk on 32-bit ARM: its frame layout varies)
#else
    (void)u;
#endif
    return r;
}

// A code address without a pointer's tag / signature bits (arm64's top byte, pointer
// authentication): what the modules' ranges hold
std::uintptr_t untag(std::uintptr_t a)
{
#if defined(__aarch64__)
    return a & ((std::uintptr_t(1) << 48) - 1);
#else
    return a;
#endif
}

void putAddress(int fd, Line& l, const char* label, std::uintptr_t a)
{
    l.add(label);
    l.hex(untag(a));
    putLine(fd, l);
}

// The frame records from `r`: each holds the caller's frame pointer and the return address (arm64,
// x86-64 with frame pointers: the Mac and Android keep them). Every record is tested before it is
// read (readSafely), so a broken chain ends the walk, never the handler.
void putStack(int fd, const Regs& r)
{
    Line l;
    l.add("stack:");
    putLine(fd, l);
#if defined(__aarch64__) || defined(__x86_64__)
    std::uintptr_t fp = r.fp, below = r.sp;
    for (int n = 0; n < MaxFrames; n++)
    {
        if (!fp || (fp & (sizeof(void*) - 1)) || fp < below) break;
        std::uintptr_t record[2];
        if (!readSafely(fp, record, sizeof record) || !record[1]) break;
        l.add("  #");
        l.dec(n);
        l.add(" ");
        putAddress(fd, l, "", record[1]);
        below = fp + sizeof record;
        fp = record[0];
    }
#else
    (void)r;
#endif
}

// Hands the signal on to whoever handled it before us (the system's crash report / tombstone)
void handOn(int sig, siginfo_t* info)
{
    for (int i = 0; i < CrashSignalCount; i++)
        if (CrashSignalList[i] == sig) sigaction(sig, &g_old[i], nullptr);
    // a fault comes back when the instruction runs again; a sent signal is sent again (it is
    // blocked until this handler returns)
    if (sig == SIGABRT || sig == SIGTRAP || (info && info->si_code <= 0)) raise(sig);
}

void onCrash(int sig, siginfo_t* info, void* uctx)
{
    const Claim c = claim();
    if (c == Claim::Other) waitForOwner();
    if (c != Claim::Mine)
    {
        handOn(sig, info);
        return;
    }
    const Regs regs = contextRegs(uctx);
    const int fd = openIn("crash.txt");
    if (fd >= 0)
    {
        Line l;
        l.add("what: "); l.add(signalName(sig)); putLine(fd, l);
        l.add("code: "); l.dec(info ? info->si_code : 0); putLine(fd, l);
        l.add("address: "); l.hex(info ? std::uintptr_t(info->si_addr) : 0); putLine(fd, l);
        l.add("thread: "); l.add(threadName()); putLine(fd, l);
        l.add("scene: "); l.add(g_scene); putLine(fd, l);
        putAddress(fd, l, "pc: ", regs.pc);
        if (regs.lr) putAddress(fd, l, "lr: ", regs.lr);
    }
    writeModules();   // (the list as loaded now: a library that crashed as it loaded is in it)
    writeRam();   // (before the walk: a broken stack can't cost the memory)
    if (fd >= 0)
    {
        putStack(fd, regs);
        close(fd);
    }
    g_written = true;
    handOn(sig, info);
}

void onTerm(int sig)
{
    const int fd = openIn("terminated");
    if (fd >= 0) close(fd);
    sigaction(sig, sig == SIGTERM ? &g_oldTerm : &g_oldInt, nullptr);
    raise(sig);
}

void giveSignalStack()
{
    stack_t ss{};
    ss.ss_size = 64 * 1024;
    ss.ss_sp = new char[ss.ss_size];
    sigaltstack(&ss, nullptr);
}
#endif

// "0x<start> 0x<end> <name>" (the module list's line)
void addModule(std::string& out, std::uintptr_t start, std::uintptr_t end, const char* path)
{
    const char* name = path;
    for (const char* p = path; *p; p++)
        if (*p == '/' || *p == '\\') name = p + 1;
    Line l;
    l.hex(start);
    l.add(" ");
    l.hex(end);
    l.add(" ");
    l.add(*name ? name : "(main)");
    out.append(l.text, l.n);
    out += '\n';
}

// One more value into a module set's stamp (FNV-1a's step, a 64-bit word at a time)
std::uint64_t mix(std::uint64_t h, std::uint64_t v)
{
    return (h ^ v) * 0x100000001b3ull;
}

#ifdef __APPLE__
// dyld's own count of loads and unloads (its callbacks: the add one runs for every image already
// loaded when it is registered, then for each new one)
std::atomic<std::uint64_t> g_dyldEvents{0};

void onImageEvent(const mach_header*, intptr_t)
{
    g_dyldEvents.fetch_add(1, std::memory_order_relaxed);
}
#endif
}  // namespace

void Install(const char* runDir)
{
    std::size_t n = std::strlen(runDir);
    if (n >= 1000) n = 999;
    std::memcpy(g_runDir, runDir, n);
    g_runDir[n] = 0;
#ifdef _WIN32
    const int w = MultiByteToWideChar(CP_UTF8, 0, g_runDir, -1, g_wRunDir, 1000);
    if (w <= 0) g_wRunDir[0] = 0;
    for (wchar_t* p = g_wRunDir; *p; p++)
        if (*p == L'/') *p = L'\\';
    g_previousFilter = SetUnhandledExceptionFilter(onException);
    signal(SIGABRT, onAbort);
    _set_invalid_parameter_handler(onInvalidParameter);
    std::set_terminate(onTerminate);
    SetConsoleCtrlHandler(onConsole, TRUE);
#else
    if (pipe(g_probe) == 0)
        for (int fd : g_probe)
        {
            fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
            fcntl(fd, F_SETFD, FD_CLOEXEC);
        }
#ifdef __APPLE__
    task_dyld_info_data_t dyld{};
    mach_msg_type_number_t size = TASK_DYLD_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_DYLD_INFO, reinterpret_cast<task_info_t>(&dyld), &size) == KERN_SUCCESS)
        g_images = reinterpret_cast<const dyld_all_image_infos*>(dyld.all_image_info_addr);
#endif
    stack_t ss{};
    ss.ss_sp = g_altStack;
    ss.ss_size = sizeof g_altStack;
    sigaltstack(&ss, nullptr);
    for (int i = 0; i < CrashSignalCount; i++)
    {
        struct sigaction sa{};
        sa.sa_sigaction = onCrash;
        sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
        sigemptyset(&sa.sa_mask);
        sigaction(CrashSignalList[i], &sa, &g_old[i]);
    }
    struct sigaction st{};
    st.sa_handler = onTerm;
    sigemptyset(&st.sa_mask);
    sigaction(SIGTERM, &st, &g_oldTerm);
    sigaction(SIGINT, &st, &g_oldInt);
#endif
}

void WriteRamNow()
{
    writeRam();
}

void WriteModulesNow()
{
    writeModules();
}

void SetScene(const char* scene)
{
    std::size_t n = std::strlen(scene);
    if (n >= sizeof g_scene) n = sizeof g_scene - 1;
    g_scene[n] = 0;   // (end first: a crash meanwhile reads a shorter word, never past the buffer)
    std::memcpy(g_scene, scene, n);
}

void NameThisThread(int which)
{
    (which == 0 ? g_guiThread : g_emuThread) = selfId();
#ifdef _WIN32
    // a stack overflow's filter runs on what is left of the stack: keep enough for it
    ULONG guarantee = StackGuarantee;
    SetThreadStackGuarantee(&guarantee);
#else
    // each thread needs its own alternate stack for a stack overflow to be written up
    // (sigaltstack is per thread; the GUI thread's is Install's). Kept for the process's life:
    // an emulator thread that ends leaves 64 KB behind, once per window opened.
    if (which == 1) giveSignalStack();
#endif
}

void SetRam(int instance, const void* ram, std::size_t ramSize, const void* dtcm, std::size_t dtcmSize,
            const unsigned* regs, const unsigned* cpsr)
{
    if (instance < 0 || instance >= MaxPlayers) return;
    RamSlot& s = g_ram[instance];
    s.seq.fetch_add(1, std::memory_order_acq_rel);   // (odd: the handler skips the slot meanwhile)
    std::atomic_thread_fence(std::memory_order_release);
    s.ram.store(ram, std::memory_order_relaxed);
    s.ramSize.store(ramSize, std::memory_order_relaxed);
    s.dtcm.store(dtcm, std::memory_order_relaxed);
    s.dtcmSize.store(dtcmSize, std::memory_order_relaxed);
    s.regs.store(regs, std::memory_order_relaxed);
    s.cpsr.store(cpsr, std::memory_order_relaxed);
    s.seq.fetch_add(1, std::memory_order_release);
}

std::uint64_t ModulesStamp()
{
#if defined(_WIN32)
    // (toolhelp's snapshot is cheap enough once a second; no count of loads to ask for)
    std::uint64_t h = 0xcbf29ce484222325ull;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W m{};
    m.dwSize = sizeof m;
    for (BOOL ok = Module32FirstW(snap, &m); ok; ok = Module32NextW(snap, &m))
        h = mix(mix(h, reinterpret_cast<std::uintptr_t>(m.modBaseAddr)), m.modBaseSize);
    CloseHandle(snap);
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
    // the loader's own count of loads and unloads (glibc; Android 11+); before Android 11 the
    // struct ends at dlpi_phnum, and the stamp is each object's address instead
    std::uint64_t h = 0xcbf29ce484222325ull;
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

std::string ModuleList()
{
    std::string out;
#if defined(_WIN32)
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return out;
    MODULEENTRY32W m{};
    m.dwSize = sizeof m;
    for (BOOL ok = Module32FirstW(snap, &m); ok; ok = Module32NextW(snap, &m))
    {
        char name[MAX_PATH * 3];
        const int u = WideCharToMultiByte(CP_UTF8, 0, m.szModule, -1, name, int(sizeof name), nullptr, nullptr);
        const auto start = reinterpret_cast<std::uintptr_t>(m.modBaseAddr);
        addModule(out, start, start + m.modBaseSize, u > 0 ? name : "?");
    }
    CloseHandle(snap);
#elif defined(__APPLE__)
    for (uint32_t i = 0, count = _dyld_image_count(); i < count; i++)
    {
        const auto* h = reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(i));
        const char* path = _dyld_get_image_name(i);
        if (!h || !path || h->magic != MH_MAGIC_64) continue;
        const auto start = reinterpret_cast<std::uintptr_t>(h);
        addModule(out, start, start + TextSize(h), path);
    }
#else
    dl_iterate_phdr(
        [](dl_phdr_info* info, size_t, void* data) {
            std::uintptr_t lo = ~std::uintptr_t(0), hi = 0;
            for (int i = 0; i < info->dlpi_phnum; i++)
            {
                const auto& ph = info->dlpi_phdr[i];
                if (ph.p_type != PT_LOAD) continue;
                lo = std::min<std::uintptr_t>(lo, ph.p_vaddr);
                hi = std::max<std::uintptr_t>(hi, ph.p_vaddr + ph.p_memsz);
            }
            if (hi > lo) addModule(*static_cast<std::string*>(data), info->dlpi_addr + lo, info->dlpi_addr + hi,
                                   info->dlpi_name ? info->dlpi_name : "");
            return 0;
        },
        &out);
#endif
    return out;
}
}  // namespace CrashSignals
