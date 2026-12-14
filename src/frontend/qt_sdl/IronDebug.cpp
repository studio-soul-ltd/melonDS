/*
    Duotone debugging: the flight recorder and problem reports (see IronDebug.h).
    GPL-3.0, like melonDS.
*/
#include "IronDebug.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <cstring>

#include "NDS.h"
#include "GPU.h"
#include "CrashGuard.h"
#include "IronEngine.h"
#include "IronFx.h"

using namespace melonDS;

namespace IronDebug
{
namespace
{
struct Instance
{
    NDS* nds = nullptr;
    std::string name;
    u32 frame = 0;
    bool crashReported = false;
    int screenFrames = 0;        // frames the master brightness has been at full white / black
    bool screenReported = false;
    u32 lastHalts = 0;           // the ARM9's HaltCount at the last frame
    int haltlessFrames = 0;      // frames in a row it didn't halt (the game froze: GameFreezeFrames)
    bool freezeReported = false;
};

// 10 s of game time with no halt to wait for a frame (a DS game halts every frame)
const int GameFreezeFrames = 600;

std::mutex g_mutex;
std::deque<std::string> g_events;          // the recorder, oldest first
const size_t MaxEvents = 20000;
unsigned long long g_eventsTotal = 0;      // lines ever recorded (the flusher's position: TakeNewLines)
unsigned long long g_eventsFlushed = 0;
std::map<int, Instance> g_instances;
std::map<std::string, std::chrono::steady_clock::time_point> g_lastReport;   // per reason
std::string g_dir;

double secondsSinceStart()
{
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

std::string nameOf(int instance)
{
    auto it = g_instances.find(instance);
    return it != g_instances.end() && !it->second.name.empty() ? it->second.name : "P" + std::to_string(instance + 1);
}

void writeFile(const std::filesystem::path& p, const void* data, size_t size)
{
    std::ofstream out(p, std::ios::binary);
    out.write(static_cast<const char*>(data), std::streamsize(size));
}

const char* modeName(u32 cpsr)
{
    switch (cpsr & 0x1F)
    {
    case 0x10: return "user";
    case 0x11: return "FIQ";
    case 0x12: return "IRQ";
    case 0x13: return "supervisor";
    case 0x17: return "ABORT (crashed)";
    case 0x1B: return "UNDEFINED INSTRUCTION (crashed)";
    case 0x1F: return "system";
    default: return "?";
    }
}
}  // namespace

void RegisterInstance(int instance, NDS* nds, const std::string& name)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!nds)
    {
        g_instances.erase(instance);
        CrashGuard::RegisterRam(instance, nullptr, 0, nullptr, 0);
        return;
    }
    Instance& in = g_instances[instance];
    in.nds = nds;
    in.name = name;
    // the crash handler writes these raw if the app itself crashes (CrashSignals.h)
    CrashGuard::RegisterRam(instance, nds->MainRAM, std::min<u32>(nds->MainRAMMask + 1, 0x400000), nds->ARM9.DTCM,
                            nds->ARM9.DTCM ? 0x4000 : 0);
}

void SetFrame(int instance, u32 frame)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_instances[instance].frame = frame;
}

void SetReportDir(const std::string& dir)
{
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_dir = dir;
    }
    CrashGuard::SetReportDir(dir);
}

bool TakeNewLines(std::string& out)
{
    std::unique_lock<std::mutex> lock(g_mutex, std::try_to_lock);
    if (!lock.owns_lock()) return false;
    const unsigned long long fresh = std::min<unsigned long long>(g_eventsTotal - g_eventsFlushed, g_events.size());
    for (size_t i = g_events.size() - size_t(fresh); i < g_events.size(); i++)
    {
        out += g_events[i];
        out += '\n';
    }
    g_eventsFlushed = g_eventsTotal;
    return true;
}

void Event(int instance, const char* category, const char* fmt, ...)
{
    char text[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof text, fmt, args);
    va_end(args);
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_instances.find(instance);
    char line[640];
    snprintf(line, sizeof line, "%9.3f f%-7u %-3s %-6s %s", secondsSinceStart(), it != g_instances.end() ? it->second.frame : 0,
             nameOf(instance).c_str(), category, text);
    g_events.emplace_back(line);
    g_eventsTotal++;
    if (g_events.size() > MaxEvents) g_events.pop_front();
}

void MailboxRefused(const char* magic, u32 version, u32 known)
{
    static std::mutex onceMutex;
    static std::set<std::string> seen;   // (the magics already logged)
    const std::string name(magic, strnlen(magic, 8));
    {
        std::lock_guard<std::mutex> lock(onceMutex);
        if (!seen.insert(name).second) return;
    }
    char text[160];
    snprintf(text, sizeof text, "%s version %u, this app reads %u: refused (the game's own screens show)", name.c_str(),
             version, known);
    fprintf(stderr, "Duotone: mailbox %s\n", text);
    Event(0, "mailbox", "%s", text);
    Report(0, "mailbox-version", std::string("Mailbox ") + text);
}

std::string NewFolder(const std::string& name)
{
    std::string base;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        base = g_dir;
    }
    if (base.empty()) return "";
    std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&t));
    std::filesystem::path dir = std::filesystem::path(base) / (std::string(stamp) + "-" + name);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return ec ? "" : dir.string();
}

std::string Report(int instance, const std::string& reason, const std::string& detail)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto now = std::chrono::steady_clock::now();
    auto last = g_lastReport.find(reason);
    if (reason != "manual" && last != g_lastReport.end() && now - last->second < std::chrono::seconds(60)) return "";
    g_lastReport[reason] = now;
    if (g_dir.empty()) return "";

    std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&t));
    std::filesystem::path dir = std::filesystem::path(g_dir) / (std::string(stamp) + "-" + reason);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return "";

    // the recorder, plus a last line saying why
    {
        std::ofstream ev(dir / "events.log");
        for (const std::string& l : g_events) ev << l << "\n";
        ev << "--- report: " << reason << " (" << nameOf(instance) << "): " << detail << "\n";
    }
    std::ofstream sum(dir / "summary.txt");
    sum << "Duotone debug report\n"
        << "reason: " << reason << "\n"
        << "detail: " << detail << "\n"
        << "raised by: " << nameOf(instance) << "\n"
        << "time: " << stamp << ", " << secondsSinceStart() << " s after the emulator started\n"
        << "analyse with: .venv/bin/python tools/debug/analyze.py " << dir.string() << "\n\n";
    for (auto& [id, in] : g_instances)
    {
        if (!in.nds) continue;
        NDS* nds = in.nds;
        const std::string n = std::to_string(id);
        writeFile(dir / ("ram." + n + ".bin"), nds->MainRAM, std::min<u32>(nds->MainRAMMask + 1, 0x400000));
        if (nds->ARM9.DTCM) writeFile(dir / ("dtcm." + n + ".bin"), nds->ARM9.DTCM, 0x4000);
        auto& a = nds->ARM9;
        {
            std::ofstream r(dir / ("regs." + n + ".txt"));
            for (int k = 0; k < 16; k++) { char b[32]; snprintf(b, sizeof b, "r%d %08x\n", k, a.R[k]); r << b; }
            char b[256];
            snprintf(b, sizeof b, "cpsr %08x (%s)\n", a.CPSR, modeName(a.CPSR)); r << b;
            // the other modes' banked registers (r13 sp, r14 lr, spsr); after a crash the mode
            // that was running is swapped into the bank of the handler's mode
            snprintf(b, sizeof b, "svc r13 %08x r14 %08x spsr %08x\nabt r13 %08x r14 %08x spsr %08x\nirq r13 %08x r14 %08x spsr %08x\nund r13 %08x r14 %08x spsr %08x\n",
                     a.R_SVC[0], a.R_SVC[1], a.R_SVC[2], a.R_ABT[0], a.R_ABT[1], a.R_ABT[2], a.R_IRQ[0], a.R_IRQ[1], a.R_IRQ[2],
                     a.R_UND[0], a.R_UND[1], a.R_UND[2]);
            r << b;
        }
        char b[512];
        snprintf(b, sizeof b, "[%s] instance %d, frame %u\n  pc %08x lr %08x sp %08x cpsr %08x (%s)\n"
                              "  master brightness top %04x bottom %04x, power %04x\n\n",
                 in.name.c_str(), id, in.frame, a.R[15], a.R[14], a.R[13], a.CPSR, modeName(a.CPSR),
                 nds->GPU.GPU2D_A.MasterBrightness, nds->GPU.GPU2D_B.MasterBrightness, nds->PowerControl9);
        sum << b;
    }
    sum << "events: " << g_events.size() << " lines in events.log\n";
    // Engine 11: the last few engine battles (setup + seed, every choice, the log): battle-N.json,
    // shown by analyze.py, played again by `make replay R=<this folder>`
    int battles = IronEngine::SaveBattleLogs(dir.string());
    sum << "engine battles: " << (battles > 0 ? battles : 0) << " (battle-N.json; make replay R=" << dir.string() << ")\n";
    fprintf(stderr, "Duotone debug: report written to %s\n", dir.string().c_str());
    return dir.string();
}

void Watch(int instance, NDS* nds)
{
    bool crash = false, screen = false, freeze = false;
    std::string freezeDetail;
    std::string detail;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        Instance& in = g_instances[instance];
        u32 mode = nds->ARM9.CPSR & 0x1F;
        if ((mode == 0x17 || mode == 0x1B) && !in.crashReported)
        {
            in.crashReported = true;
            crash = true;
            char b[160];
            snprintf(b, sizeof b, "the game crashed: CPU in its %s handler (pc %08x, lr %08x)", mode == 0x17 ? "abort" : "undefined-instruction",
                     nds->ARM9.R[15], nds->ARM9.R[14]);
            detail = b;
        }
        // both screens all white or all black (the game's fade: IronFx::Fade)
        const IronFx::Fade top = IronFx::TopFade(nds);
        if (top.full() && IronFx::BottomFade(nds).full()) in.screenFrames++;
        else { in.screenFrames = 0; in.screenReported = false; }
        if (in.screenFrames == 15 * 60 && !in.screenReported)
        {
            in.screenReported = true;
            screen = true;
            detail = top.white >= 16 ? "the screen has been white for 15 s" : "the screen has been black for 15 s";
        }
        // the game froze: its CPU hasn't halted to wait for a frame for GameFreezeFrames (a crashed
        // CPU doesn't halt either: that is the crash report's, not this one's)
        if (nds->ARM9.HaltCount != in.lastHalts)
        {
            in.lastHalts = nds->ARM9.HaltCount;
            in.haltlessFrames = 0;
            in.freezeReported = false;
        }
        else if (++in.haltlessFrames == GameFreezeFrames && !in.freezeReported && !in.crashReported)
        {
            in.freezeReported = true;
            freeze = true;
            char b[160];
            snprintf(b, sizeof b, "the game froze: its CPU hasn't waited for a frame for %d frames (pc %08x, lr %08x)",
                     GameFreezeFrames, nds->ARM9.R[15], nds->ARM9.R[14]);
            freezeDetail = b;
        }
    }
    if (crash)
    {
        Event(instance, "debug", "%s", detail.c_str());
        const std::string dir = Report(instance, CrashGuard::Kind::GameCrash, detail);
        if (!dir.empty()) CrashGuard::Offer(dir, CrashGuard::Kind::GameCrash);
    }
    if (screen) { Event(instance, "debug", "%s", detail.c_str()); Report(instance, "screen", detail); }
    if (freeze)
    {
        Event(instance, "debug", "%s", freezeDetail.c_str());
        const std::string dir = Report(instance, CrashGuard::Kind::GameFreeze, freezeDetail);
        if (!dir.empty()) CrashGuard::Offer(dir, CrashGuard::Kind::GameFreeze);
    }
}
}  // namespace IronDebug
