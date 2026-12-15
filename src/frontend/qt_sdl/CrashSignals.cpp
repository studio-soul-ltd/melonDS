/*
    Duotone crash reports: the native crash handler (see CrashSignals.h).

    Everything the handlers use is set up before a crash: the run folder's path in a fixed buffer
    (wide paths on Windows), the players' RAM slots (a sequence lock: atomics only), the scene, a
    pipe to test memory before reading it (POSIX). In the handler only async-signal-safe calls
    (POSIX) or plain kernel32 calls (Windows): numbers are formatted by hand, nothing is allocated,
    no lock is taken, the loader is never asked (the module list: CrashModules::ForEach, written
    last).

    GPL-3.0, like melonDS.
*/
#include "CrashSignals.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>

#include "CrashModules.h"
#include "CrashWrite.h"

#ifdef _WIN32
#include <windows.h>
#include <csignal>
#include <cstdlib>
#else
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#ifdef __APPLE__
#include <sys/ucontext.h>
#else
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

using CrashWrite::Line;

// The handler's module list: CrashModules::ForEach in buffers of its own (the watchdog's List()
// has others)
CrashModules::Scratch g_moduleScratch;

int handlerModules(CrashModules::Sink sink, void* ctx)
{
    return CrashModules::ForEach(sink, ctx, g_moduleScratch);
}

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

// --- The module list at crash time (Windows) ---------------------------------------------------
// CrashModules::ForEach (the address space's images, no loader) written to modules.crash.tmp and
// moved over modules.txt, so a list that fails half-way keeps the one CrashGuard wrote. Static
// paths: one writer at a time (the claim), and a stack overflow's 64 KB stays for the rest.
wchar_t g_modTmp[1100], g_modDest[1100];

void moduleToFile(void* ctx, std::uintptr_t start, std::uintptr_t end, const char* path)
{
    Line l;
    CrashModules::PutLine(l, start, end, path);
    putLine(*static_cast<HANDLE*>(ctx), l);
}

void writeModules(ModuleSource source)
{
    pathIn(L"modules.crash.tmp", g_modTmp);
    pathIn(L"modules.txt", g_modDest);
    HANDLE f = CreateFileW(g_modTmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    const int written = source(moduleToFile, &f);
    CloseHandle(f);
    if (written <= 0 || !MoveFileExW(g_modTmp, g_modDest, MOVEFILE_REPLACE_EXISTING)) DeleteFileW(g_modTmp);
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
    if (f == INVALID_HANDLE_VALUE)
    {
        writeRam();
        writeModules(handlerModules);
        return;
    }
    Line l;
    l.add("what: "); l.add(what); putLine(f, l);
    l.add("code: "); l.hex(code); putLine(f, l);
    l.add("address: "); l.hex(address); putLine(f, l);
    l.add("thread: "); l.add(threadName()); putLine(f, l);
    l.add("scene: "); l.add(g_scene); putLine(f, l);
    writeRam();   // (before the walk: a broken stack can't cost the memory)
    l.add("stack:"); putLine(f, l);
    if (ctx) putStack(f, ctx);
    CloseHandle(f);
    // last: the list as loaded now (a library that crashed as it loaded is in it); a fault in it
    // can't cost what is written already
    writeModules(handlerModules);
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

// --- The module list at crash time ---------------------------------------------------------------
// CrashModules::ForEach (dyld's list read in place / /proc/self/maps; no loader) written to
// modules.crash.tmp and moved over modules.txt (rename), so a list that fails half-way keeps the
// one CrashGuard wrote.
void moduleToFile(void* ctx, std::uintptr_t start, std::uintptr_t end, const char* path)
{
    Line l;
    CrashModules::PutLine(l, start, end, path);
    putLine(*static_cast<int*>(ctx), l);
}

void writeModules(ModuleSource source)
{
    char tmp[1100], dest[1100];
    pathIn("modules.crash.tmp", tmp);
    pathIn("modules.txt", dest);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    const int written = source(moduleToFile, &fd);
    close(fd);
    if (written <= 0 || rename(tmp, dest) != 0) unlink(tmp);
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
        if (!CrashWrite::ReadSafely(fp, record, sizeof record) || !record[1]) break;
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
    writeRam();   // (before the walk: a broken stack can't cost the memory)
    if (fd >= 0)
    {
        putStack(fd, regs);
        close(fd);
    }
    // last: the list as loaded now (a library that crashed as it loaded is in it); a fault in it
    // can't cost what is written already
    writeModules(handlerModules);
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

}  // namespace

void Install(const char* runDir)
{
    CrashModules::Prepare();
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

void WriteModulesNow(ModuleSource source)
{
    writeModules(source ? source : handlerModules);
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

}  // namespace CrashSignals

namespace CrashWrite
{
bool ReadSafely(std::uintptr_t at, void* out, std::size_t size)
{
#ifdef _WIN32
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(at), out, size, &got) && got == size;
#else
    // write() into the probe pipe fails with EFAULT on memory that isn't mapped, where reading it
    // would fault; what went in is read back out
    const int* probe = CrashSignals::g_probe;
    if (probe[1] < 0) return false;
    if (write(probe[1], reinterpret_cast<const void*>(at), size) != ssize_t(size)) return false;
    return read(probe[0], out, size) == ssize_t(size);
#endif
}
}  // namespace CrashWrite
