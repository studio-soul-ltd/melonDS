/*
    Duotone crash reports: the native crash handler (see CrashSignals.h).

    Everything the handlers use is set up before a crash: the run folder's path in a fixed buffer
    (wide paths on Windows), the players' RAM pointers and the scene in plain globals. In the
    handler only async-signal-safe calls (POSIX) or plain kernel32 calls (Windows): numbers are
    formatted by hand, nothing is allocated, no lock is taken.

    GPL-3.0, like melonDS.
*/
#include "CrashSignals.h"

#include <atomic>
#include <cstdint>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#include <csignal>
#else
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#ifdef __APPLE__
#include <sys/ucontext.h>
#else
#include <ucontext.h>
#endif
#include <unistd.h>
#include <unwind.h>
#endif

namespace CrashSignals
{
namespace
{
constexpr int MaxPlayers = 4;
constexpr int MaxFrames = 48;

struct RamSlot
{
    const void* ram = nullptr;
    std::size_t ramSize = 0;
    const void* dtcm = nullptr;
    std::size_t dtcmSize = 0;
    const unsigned* regs = nullptr;   // r0-r15
    const unsigned* cpsr = nullptr;
};

char g_runDir[1024];
char g_scene[64] = "start";
RamSlot g_ram[MaxPlayers];
std::atomic<bool> g_entered{false};   // (a crash inside the handler doesn't loop)

// --- writing without the C library's formatting -------------------------------------------------

// A line being built in a fixed buffer.
struct Line
{
    char text[512];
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

const char* baseName(const char* path)
{
    const char* b = path;
    for (const char* p = path; *p; p++)
        if (*p == '/' || *p == '\\') b = p + 1;
    return b;
}

#ifdef _WIN32
// ------------------------------------------------------------------------------------------------
// Windows
// ------------------------------------------------------------------------------------------------
wchar_t g_wRunDir[1024];
DWORD g_guiThread = 0, g_emuThread = 0;
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = nullptr;

HANDLE openIn(const wchar_t* name)
{
    wchar_t path[1100];
    std::size_t n = 0;
    for (const wchar_t* p = g_wRunDir; *p && n < 1000; p++) path[n++] = *p;
    path[n++] = L'\\';
    for (const wchar_t* p = name; *p && n < 1090; p++) path[n++] = *p;
    path[n] = 0;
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
        const RamSlot s = g_ram[i];
        if (!s.ram) continue;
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

// One stack frame: "  #n module+0xoffset"
void putFrame(HANDLE f, int n, DWORD64 pc)
{
    Line l;
    l.add("  #");
    l.dec(n);
    l.add(" ");
    HMODULE mod = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(pc), &mod) && mod)
    {
        wchar_t wpath[MAX_PATH];
        char path[MAX_PATH * 3];
        DWORD len = GetModuleFileNameW(mod, wpath, MAX_PATH);
        int u = len ? WideCharToMultiByte(CP_UTF8, 0, wpath, int(len), path, int(sizeof path) - 1, nullptr, nullptr) : 0;
        path[u > 0 ? u : 0] = 0;
        l.add(u > 0 ? baseName(path) : "?");
        l.add("+");
        l.hex(pc - DWORD64(mod));
    }
    else
    {
        l.add("? ");
        l.hex(pc);
    }
    putLine(f, l);
}

// The stack from `ctx` (x64: the unwind tables every function has; a leaf has none and returns
// through the word at rsp)
void putStack(HANDLE f, CONTEXT ctx)
{
#if defined(_M_X64) || defined(__x86_64__)
    for (int i = 0; i < MaxFrames && ctx.Rip; i++)
    {
        putFrame(f, i, ctx.Rip);
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(ctx.Rip, &imageBase, nullptr);
        if (!fn)
        {
            ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
            ctx.Rsp += 8;
        }
        else
        {
            PVOID handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, ctx.Rip, fn, &ctx, &handlerData, &establisher, nullptr);
        }
    }
#else
    putFrame(f, 0, DWORD64(0));
#endif
}

const char* threadName()
{
    const DWORD t = GetCurrentThreadId();
    return t == g_guiThread ? "gui" : t == g_emuThread ? "emulator" : "other";
}

void writeCrash(const char* what, DWORD64 code, DWORD64 address, const CONTEXT* ctx)
{
    HANDLE f = openIn(L"crash.txt");
    if (f == INVALID_HANDLE_VALUE) return;
    Line l;
    l.add("what: "); l.add(what); putLine(f, l);
    l.add("code: "); l.hex(code); putLine(f, l);
    l.add("address: "); l.hex(address); putLine(f, l);
    l.add("thread: "); l.add(threadName()); putLine(f, l);
    l.add("scene: "); l.add(g_scene); putLine(f, l);
    l.add("stack:"); putLine(f, l);
    if (ctx) putStack(f, *ctx);
    CloseHandle(f);
    writeRam();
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
    if (!g_entered.exchange(true))
    {
        const EXCEPTION_RECORD* r = ep->ExceptionRecord;
        const DWORD64 addr = r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2
                                 ? DWORD64(r->ExceptionInformation[1])
                                 : DWORD64(reinterpret_cast<std::uintptr_t>(r->ExceptionAddress));
        writeCrash(exceptionName(r->ExceptionCode), r->ExceptionCode, addr, ep->ContextRecord);
    }
    return g_previousFilter ? g_previousFilter(ep) : EXCEPTION_CONTINUE_SEARCH;
}

void onAbort(int)
{
    if (!g_entered.exchange(true))
    {
        CONTEXT ctx;
        RtlCaptureContext(&ctx);
        writeCrash("abort", 0, 0, &ctx);
    }
    signal(SIGABRT, SIG_DFL);
    raise(SIGABRT);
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
pthread_t g_guiThread{}, g_emuThread{};
bool g_guiSet = false, g_emuSet = false;
const int CrashSignalList[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};
constexpr int CrashSignalCount = int(sizeof CrashSignalList / sizeof CrashSignalList[0]);
struct sigaction g_old[CrashSignalCount];
struct sigaction g_oldTerm, g_oldInt;
char g_altStack[64 * 1024];

int openIn(const char* name)
{
    char path[1100];
    std::size_t n = 0;
    for (const char* p = g_runDir; *p && n < 1000; p++) path[n++] = *p;
    path[n++] = '/';
    for (const char* p = name; *p && n < 1090; p++) path[n++] = *p;
    path[n] = 0;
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
        const RamSlot s = g_ram[i];
        if (!s.ram) continue;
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

std::uintptr_t contextPc(void* uctx)
{
    if (!uctx) return 0;
    auto* u = static_cast<ucontext_t*>(uctx);
#if defined(__APPLE__) && defined(__aarch64__)
    return std::uintptr_t(u->uc_mcontext->__ss.__pc);
#elif defined(__APPLE__) && defined(__x86_64__)
    return std::uintptr_t(u->uc_mcontext->__ss.__rip);
#elif defined(__aarch64__)
    return std::uintptr_t(u->uc_mcontext.pc);
#elif defined(__arm__)
    return std::uintptr_t(u->uc_mcontext.arm_pc);
#elif defined(__x86_64__)
    return std::uintptr_t(u->uc_mcontext.gregs[REG_RIP]);
#else
    (void)u;
    return 0;
#endif
}

// One frame: "  #n module+0xoffset symbol" (the module's file name only: never its folder)
void putFrame(int fd, int n, std::uintptr_t pc)
{
    Line l;
    l.add("  #");
    l.dec(n);
    l.add(" ");
    Dl_info info;
    if (dladdr(reinterpret_cast<void*>(pc), &info) && info.dli_fname)
    {
        l.add(baseName(info.dli_fname));
        l.add("+");
        l.hex(pc - std::uintptr_t(info.dli_fbase));
        if (info.dli_sname)
        {
            l.add(" ");
            l.add(info.dli_sname);
        }
    }
    else
    {
        l.add("? ");
        l.hex(pc);
    }
    putLine(fd, l);
}

struct Walk
{
    int fd;
    int n;
};

_Unwind_Reason_Code walkFrame(struct _Unwind_Context* ctx, void* arg)
{
    auto* w = static_cast<Walk*>(arg);
    const std::uintptr_t pc = _Unwind_GetIP(ctx);
    if (!pc) return _URC_END_OF_STACK;
    putFrame(w->fd, w->n++, pc);
    return w->n >= MaxFrames ? _URC_END_OF_STACK : _URC_NO_REASON;
}

const char* threadName()
{
    const pthread_t t = pthread_self();
    if (g_guiSet && pthread_equal(t, g_guiThread)) return "gui";
    if (g_emuSet && pthread_equal(t, g_emuThread)) return "emulator";
    return "other";
}

void onCrash(int sig, siginfo_t* info, void* uctx)
{
    if (!g_entered.exchange(true))
    {
        const int fd = openIn("crash.txt");
        if (fd >= 0)
        {
            Line l;
            l.add("what: "); l.add(signalName(sig)); putLine(fd, l);
            l.add("code: "); l.dec(info ? info->si_code : 0); putLine(fd, l);
            l.add("address: "); l.hex(info ? std::uintptr_t(info->si_addr) : 0); putLine(fd, l);
            l.add("thread: "); l.add(threadName()); putLine(fd, l);
            l.add("scene: "); l.add(g_scene); putLine(fd, l);
            l.add("pc:"); putLine(fd, l);
            putFrame(fd, 0, contextPc(uctx));
            l.add("stack:"); putLine(fd, l);
            Walk w{fd, 0};
            _Unwind_Backtrace(walkFrame, &w);
            close(fd);
        }
        writeRam();
    }
    // hand it on to whoever handled it before us (the system's crash report / tombstone)
    for (int i = 0; i < CrashSignalCount; i++)
        if (CrashSignalList[i] == sig) sigaction(sig, &g_old[i], nullptr);
    // a fault comes back when the instruction runs again; a sent signal is sent again (it is
    // blocked until this handler returns)
    if (sig == SIGABRT || sig == SIGTRAP || (info && info->si_code <= 0)) raise(sig);
}

void onTerm(int sig)
{
    const int fd = openIn("terminated");
    if (fd >= 0) close(fd);
    sigaction(sig, sig == SIGTERM ? &g_oldTerm : &g_oldInt, nullptr);
    raise(sig);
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
    SetConsoleCtrlHandler(onConsole, TRUE);
#else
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

void SetScene(const char* scene)
{
    std::size_t n = std::strlen(scene);
    if (n >= sizeof g_scene) n = sizeof g_scene - 1;
    g_scene[n] = 0;   // (end first: a crash meanwhile reads a shorter word, never past the buffer)
    std::memcpy(g_scene, scene, n);
}

void NameThisThread(int which)
{
#ifdef _WIN32
    (which == 0 ? g_guiThread : g_emuThread) = GetCurrentThreadId();
#else
    if (which == 0) { g_guiThread = pthread_self(); g_guiSet = true; }
    else { g_emuThread = pthread_self(); g_emuSet = true; }
#endif
#ifndef _WIN32
    // each thread needs its own alternate stack for a stack overflow to be written up
    // (sigaltstack is per thread; the GUI thread's is Install's). Kept for the process's life:
    // an emulator thread that ends leaves 64 KB behind, once per window opened.
    if (which == 1)
    {
        stack_t ss{};
        ss.ss_size = 64 * 1024;
        ss.ss_sp = new char[ss.ss_size];
        sigaltstack(&ss, nullptr);
    }
#endif
}

void SetRam(int instance, const void* ram, std::size_t ramSize, const void* dtcm, std::size_t dtcmSize,
            const unsigned* regs, const unsigned* cpsr)
{
    if (instance < 0 || instance >= MaxPlayers) return;
    g_ram[instance].ram = nullptr;   // (a crash meanwhile skips it rather than reading half)
    g_ram[instance].ramSize = ramSize;
    g_ram[instance].dtcm = dtcm;
    g_ram[instance].dtcmSize = dtcmSize;
    g_ram[instance].regs = regs;
    g_ram[instance].cpsr = cpsr;
    g_ram[instance].ram = ram;
}
}  // namespace CrashSignals
