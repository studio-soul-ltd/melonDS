/*
    Duotone crash reports: the process's guard (see CrashGuard.h, Duotone docs/CRASH_REPORTS.md).
    GPL-3.0, like melonDS.
*/
#include "CrashGuard.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#include <QCoreApplication>
#include <QMetaObject>
#include <QTimer>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <unistd.h>
#endif

#include "CrashSignals.h"
#include "DeviceInfo.h"
#include "IronDebug.h"
#include "NDS.h"

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace CrashGuard
{
namespace
{
const int FreezeSeconds = 10;       // a thread silent this long has stopped (pick 5)
const int FlushEverySeconds = 3;    // the events' flush (pick 3)
const std::uintmax_t EventsCap = 1024 * 1024;   // past this the flushed log keeps its last lines
const size_t EventsKeptLines = 5000;
const size_t KeptCrashFolders = 10;  // (pick 6)

std::mutex g_mutex;   // the fields below that aren't atomics
fs::path g_crashDir, g_runDir, g_configDir;
std::string g_appVersion, g_reportDir, g_scene = "start", g_started;
bool g_markDirty = false;
std::pair<std::string, std::string> g_gpuNoted;   // DeviceInfo::Gpu() as the mark has it
std::function<void(const std::string&, const std::string&)> g_offer;

std::atomic<bool> g_begun{false}, g_foreground{true}, g_emuRunning{false};
std::atomic<long long> g_beat[2];          // steady-clock ms of each thread's last beat
std::atomic<int> g_emuAction{0};           // a crash_now for the emulator thread (EmuAction)

std::thread g_thread;
std::mutex g_wakeMutex;
std::condition_variable g_wake;
bool g_stop = false;

enum EmuAction { None = 0, Segv, EmuFreeze, GameFreezeNow, GameCrashNow };

long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

std::string stampNow(const char* fmt)
{
    std::time_t t = std::time(nullptr);
    char b[40];
    std::strftime(b, sizeof b, fmt, std::gmtime(&t));
    return b;
}

std::string readFile(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// "key: value" / "key=value" lines -> the value of `key` ("" when missing)
std::string field(const std::string& text, const std::string& key)
{
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
    {
        if (line.compare(0, key.size(), key) != 0 || line.size() <= key.size()) continue;
        const char sep = line[key.size()];
        if (sep != ':' && sep != '=') continue;
        std::string v = line.substr(key.size() + 1);
        while (!v.empty() && (v.front() == ' ')) v.erase(v.begin());
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        return v;
    }
    return "";
}

// Writes `text` to `p` whole (a temporary file renamed over it: a reader never sees half).
void writeWhole(const fs::path& p, const std::string& text)
{
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
    }
    std::error_code ec;
    fs::rename(tmp, p, ec);
}

bool pidAlive(long pid)
{
    if (pid <= 0) return false;
#ifdef _WIN32
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
    if (!h) return false;
    DWORD code = 0;
    const bool alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
    CloseHandle(h);
    return alive;
#else
    return kill(pid_t(pid), 0) == 0 || errno == EPERM;
#endif
}

long thisPid()
{
#ifdef _WIN32
    return long(GetCurrentProcessId());
#else
    return long(getpid());
#endif
}

// mark.txt: what a later start needs to know about this run (g_mutex held)
std::string markText()
{
    std::ostringstream m;
    m << "pid=" << thisPid() << "\n"
      << "started=" << g_started << "\n"
      << "app=" << g_appVersion << "\n"
      << "fork=" << DUOTONE_FORK_REV << "\n"
      << "gpu=" << g_gpuNoted.first << "\n"
      << "gpu_driver=" << g_gpuNoted.second << "\n"
      << "reports=" << g_reportDir << "\n"
      << "scene=" << g_scene << "\n";
    return m.str();
}

// The flushed events: what the recorder added since last time, appended; past EventsCap the
// file keeps its last EventsKeptLines lines.
void flushEvents()
{
    std::string fresh;
    if (!IronDebug::TakeNewLines(fresh) || fresh.empty()) return;
    const fs::path p = g_runDir / "events.log";
    {
        std::ofstream out(p, std::ios::binary | std::ios::app);
        out << fresh;
    }
    std::error_code ec;
    if (fs::file_size(p, ec) <= EventsCap || ec) return;
    std::vector<std::string> lines;
    {
        std::ifstream in(p, std::ios::binary);
        std::string l;
        while (std::getline(in, l)) lines.push_back(l);
    }
    std::string kept;
    for (size_t i = lines.size() > EventsKeptLines ? lines.size() - EventsKeptLines : 0; i < lines.size(); i++)
        kept += lines[i] + "\n";
    writeWhole(p, kept);
}

// The watchdog's look: which thread (if any) has been silent too long.
const char* silentThread(long long now, long long& silentMs)
{
    if (!g_foreground) return nullptr;   // (Android pauses us in the background)
    silentMs = now - g_beat[int(Thread::Gui)];
    if (silentMs > FreezeSeconds * 1000) return "gui";
    silentMs = now - g_beat[int(Thread::Emu)];
    if (g_emuRunning && silentMs > FreezeSeconds * 1000) return "emulator";
    return nullptr;
}

void watchdogTick()
{
    long long silentMs = 0;
    const char* who = silentThread(nowMs(), silentMs);
    const fs::path freeze = g_runDir / "freeze.txt";
    std::error_code ec;
    const bool marked = fs::exists(freeze, ec);
    if (who && !marked)
    {
        std::string scene;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            scene = g_scene;
        }
        std::ostringstream f;
        f << "thread: " << who << "\nsilent_s: " << silentMs / 1000 << "\nscene: " << scene << "\nwhen: "
          << stampNow("%Y-%m-%dT%H:%M:%SZ") << "\n";
        writeWhole(freeze, f.str());
        flushEvents();
        CrashSignals::WriteRamNow();   // (where the game was when it stopped)
        fprintf(stderr, "Duotone crash guard: the %s thread has been silent for %lld s\n", who, silentMs / 1000);
    }
    else if (!who && marked)
    {
        fs::remove(freeze, ec);   // it came back: not a freeze after all (nor its memory)
        for (const auto& e : fs::directory_iterator(g_runDir, ec))
        {
            const std::string n = e.path().filename().string();
            if (n.rfind("ram.", 0) == 0 || n.rfind("dtcm.", 0) == 0 || n.rfind("regs.", 0) == 0) fs::remove(e.path(), ec);
        }
        fprintf(stderr, "Duotone crash guard: it answers again\n");
    }
}

void threadMain()
{
    int tick = 0;
    std::unique_lock<std::mutex> lock(g_wakeMutex);
    while (!g_stop)
    {
        g_wake.wait_for(lock, std::chrono::seconds(1));
        if (g_stop) break;
        lock.unlock();
        watchdogTick();
        if (++tick % FlushEverySeconds == 0) flushEvents();
        {
            std::string mark;
            {
                const auto gpu = DeviceInfo::Gpu();   // (noted once the renderer's context exists)
                std::lock_guard<std::mutex> g(g_mutex);
                if (gpu != g_gpuNoted) { g_gpuNoted = gpu; g_markDirty = true; }
                if (g_markDirty) { mark = markText(); g_markDirty = false; }
            }
            if (!mark.empty()) writeWhole(g_runDir / "mark.txt", mark);
        }
        lock.lock();
    }
}

// A dead run that needs the screen becomes a report folder: <reports>/<date>-<time>-<kind>/ with
// the run's files, a summary.txt in IronDebug's shape and version.txt. Returns the folder.
std::string makeReportFolder(const fs::path& run, const std::string& kind)
{
    const std::string mark = readFile(run / "mark.txt");
    std::string reports = field(mark, "reports");
    if (reports.empty()) reports = (g_configDir / "debug").string();
    std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&t));
    fs::path dir = fs::path(reports) / (std::string(stamp) + "-" + kind);
    std::error_code ec;
    for (int n = 2; fs::exists(dir, ec); n++) dir = fs::path(reports) / (std::string(stamp) + "-" + kind + "-" + std::to_string(n));
    fs::create_directories(dir, ec);
    if (ec) return "";
    for (const auto& e : fs::directory_iterator(run, ec))
    {
        const std::string name = e.path().filename().string();
        if (name == "mark.txt") continue;
        std::error_code mv;
        fs::rename(e.path(), dir / name, mv);
        if (mv) fs::copy_file(e.path(), dir / name, fs::copy_options::overwrite_existing, mv);
    }
    std::ostringstream sum;
    sum << "Duotone debug report\n"
        << "reason: " << kind << "\n"
        << "detail: " << Describe(kind) << "\n"
        << "raised by: the next start (the run ended)\n"
        << "run started: " << field(mark, "started") << " (UTC), found " << stampNow("%Y-%m-%dT%H:%M:%SZ") << "\n"
        << "scene: " << field(mark, "scene") << "\n";
    const std::string crash = readFile(dir / "crash.txt"), freeze = readFile(dir / "freeze.txt"),
                      exitInfo = readFile(dir / "exit-info.txt");
    if (!crash.empty()) sum << "\ncrash.txt:\n" << crash;
    if (!freeze.empty()) sum << "\nfreeze.txt:\n" << freeze;
    if (!exitInfo.empty()) sum << "\nexit-info.txt:\n" << exitInfo;
    writeWhole(dir / "summary.txt", sum.str());
    // the dead run's versions and GPU (this start's device is the same one; its GPU isn't known yet)
    writeWhole(dir / "version.txt", "app: " + field(mark, "app") + "\nfork: " + field(mark, "fork") + "\n");
    writeWhole(dir / "device.txt", DeviceInfo::Text(DeviceInfo::Collect(g_configDir.string(), field(mark, "gpu"),
                                                                        field(mark, "gpu_driver"))));
    fs::remove_all(run, ec);
    return dir.string();
}

void setPending(const std::string& folder, const std::string& kind)
{
    writeWhole(g_crashDir / "pending.txt", folder + "\n" + kind + "\n");
}

// Only the newest KeptCrashFolders crash folders stay (a manual F11 folder is never touched).
void pruneReports(const fs::path& reports)
{
    std::error_code ec;
    if (!fs::is_directory(reports, ec)) return;
    static const char* kinds[] = {Kind::AppCrash, Kind::AppFreeze, Kind::AppGone, Kind::AndroidCrash, Kind::AndroidAnr,
                                  Kind::AndroidMemory, Kind::GameCrash, Kind::GameFreeze};
    std::vector<fs::path> found;
    for (const auto& e : fs::directory_iterator(reports, ec))
    {
        if (!e.is_directory()) continue;
        const std::string name = e.path().filename().string();   // <date>-<time>-<kind>[-n]
        if (name.size() < 17) continue;
        std::string kind = name.substr(16);
        const size_t dash = kind.find_last_of('-');
        if (dash != std::string::npos && dash + 1 < kind.size() && std::all_of(kind.begin() + long(dash) + 1, kind.end(), ::isdigit))
            kind = kind.substr(0, dash);
        for (const char* k : kinds)
            if (kind == k) { found.push_back(e.path()); break; }
    }
    if (found.size() <= KeptCrashFolders) return;
    std::sort(found.begin(), found.end());   // (the names start with the date: oldest first)
    for (size_t i = 0; i + KeptCrashFolders < found.size(); i++) fs::remove_all(found[i], ec);
}

void processDeadRuns()
{
    std::error_code ec;
    std::vector<fs::path> dead;
    for (const auto& e : fs::directory_iterator(g_crashDir, ec))
    {
        const std::string name = e.path().filename().string();
        if (!e.is_directory() || name.rfind("run-", 0) != 0 || e.path() == g_runDir) continue;
        if (pidAlive(std::strtol(name.c_str() + 4, nullptr, 10))) continue;   // (another app on this config, still running)
        dead.push_back(e.path());
    }
    std::sort(dead.begin(), dead.end(), [](const fs::path& a, const fs::path& b) {
        std::error_code e1, e2;
        return fs::last_write_time(a / "mark.txt", e1) < fs::last_write_time(b / "mark.txt", e2);
    });
    for (const fs::path& run : dead)
    {
        const std::string kind = Classify(run.string());
        if (kind.empty())
        {
            fs::remove_all(run, ec);
            continue;
        }
        const std::string folder = makeReportFolder(run, kind);
        if (folder.empty()) continue;
        fprintf(stderr, "Duotone crash guard: the last run ended (%s): %s\n", kind.c_str(), folder.c_str());
        setPending(folder, kind);
        pruneReports(fs::path(folder).parent_path());
    }
}
}  // namespace

std::string Describe(const std::string& kind)
{
    if (kind == Kind::AppCrash) return "Duotone crashed last time.";
    if (kind == Kind::AppFreeze) return "Duotone stopped responding last time, and was closed.";
    if (kind == Kind::AppGone) return "Duotone closed unexpectedly last time.";
    if (kind == Kind::AndroidCrash) return "Duotone crashed last time.";
    if (kind == Kind::AndroidAnr) return "Duotone stopped responding last time, and Android closed it.";
    if (kind == Kind::AndroidMemory) return "Android closed Duotone to free memory.";
    if (kind == Kind::GameCrash) return "The game crashed.";
    if (kind == Kind::GameFreeze) return "The game stopped (it froze).";
    return "Something went wrong.";
}

std::string Classify(const std::string& runFolder)
{
    const fs::path run(runFolder);
    std::error_code ec;
    const bool background = fs::exists(run / "background", ec);
    if (fs::exists(run / "crash.txt", ec)) return Kind::AppCrash;
    // Android's own word (DuotoneReports.java writes `reason: <name>`)
    const std::string reason = field(readFile(run / "exit-info.txt"), "reason");
    if (!reason.empty())
    {
        if (reason == "crash" || reason == "crash-native") return Kind::AndroidCrash;
        if (reason == "anr") return Kind::AndroidAnr;
        if (reason == "user-requested" || reason == "user-stopped" || reason == "exit-self" || reason == "package-updated"
            || reason == "package-state-change" || reason == "permission-change" || reason == "dependency-died")
            return "";
        if (reason == "low-memory") return background ? "" : Kind::AndroidMemory;
        if (background) return "";
    }
    if (fs::exists(run / "terminated", ec)) return "";
    if (fs::exists(run / "freeze.txt", ec)) return Kind::AppFreeze;
    if (background) return "";
    return Kind::AppGone;
}

void Begin(const std::string& configDir, const std::string& appVersion)
{
    if (g_begun.exchange(true)) return;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_configDir = fs::path(configDir);
        g_crashDir = g_configDir / "crash";
        g_runDir = g_crashDir / ("run-" + std::to_string(thisPid()));
        g_appVersion = appVersion;
        g_started = stampNow("%Y-%m-%dT%H:%M:%SZ");
    }
    std::error_code ec;
    fs::remove_all(g_runDir, ec);   // (a folder left by an earlier process with our pid)
    fs::create_directories(g_runDir, ec);
    if (ec)
    {
        fprintf(stderr, "Duotone crash guard: can't make %s (%s): off\n", g_runDir.string().c_str(), ec.message().c_str());
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        writeWhole(g_runDir / "mark.txt", markText());
    }
    CrashSignals::Install(g_runDir.string().c_str());
    NameThisThread(Thread::Gui);
    g_beat[0] = g_beat[1] = nowMs();
    g_thread = std::thread(threadMain);
}

void ReportDeadRuns()
{
    if (g_begun && !g_crashDir.empty()) processDeadRuns();
}

void End()
{
    if (!g_begun) return;
    {
        std::lock_guard<std::mutex> lock(g_wakeMutex);
        g_stop = true;
    }
    g_wake.notify_all();
    if (g_thread.joinable()) g_thread.join();
    std::error_code ec;
    fs::remove_all(g_runDir, ec);
}

void SetReportDir(const std::string& dir)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_reportDir == dir) return;
    g_reportDir = dir;
    g_markDirty = true;
}

void SetScene(const char* scene)
{
    CrashSignals::SetScene(scene);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_scene == scene) return;
    g_scene = scene;
    g_markDirty = true;
}

std::string Scene()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_scene;
}

void SetForeground(bool foreground)
{
    g_foreground = foreground;
    if (foreground) g_beat[0] = g_beat[1] = nowMs();   // (the time away isn't silence)
    if (g_runDir.empty()) return;
    std::error_code ec;
    if (foreground) fs::remove(g_runDir / "background", ec);
    else std::ofstream(g_runDir / "background").put('\n');
}

void NameThisThread(Thread t)
{
    CrashSignals::NameThisThread(int(t));
}

void Beat(Thread t, bool running)
{
    g_beat[int(t)] = nowMs();
    if (t == Thread::Emu) g_emuRunning = running;
}

void RegisterDs(int instance, melonDS::NDS* nds)
{
    if (!nds)
    {
        CrashSignals::SetRam(instance, nullptr, 0, nullptr, 0, nullptr, nullptr);
        return;
    }
    static_assert(sizeof(nds->ARM9.R[0]) == sizeof(unsigned), "the handler reads the registers as unsigned");
    CrashSignals::SetRam(instance, nds->MainRAM, std::min<melonDS::u32>(nds->MainRAMMask + 1, 0x400000), nds->ARM9.DTCM,
                         nds->ARM9.DTCM ? 0x4000 : 0, nds->ARM9.R, &nds->ARM9.CPSR);
}

Pending PendingReport()
{
    Pending p;
    if (g_crashDir.empty()) return p;
    std::istringstream in(readFile(g_crashDir / "pending.txt"));
    std::getline(in, p.folder);
    std::getline(in, p.kind);
    std::error_code ec;
    if (!p.folder.empty() && !fs::is_directory(p.folder, ec)) p = Pending();   // (removed meanwhile)
    return p;
}

void ClearPending()
{
    std::error_code ec;
    if (!g_crashDir.empty()) fs::remove(g_crashDir / "pending.txt", ec);
}

void SetOfferHandler(std::function<void(const std::string&, const std::string&)> handler)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_offer = std::move(handler);
}

void Offer(const std::string& folder, const std::string& kind)
{
    if (!g_crashDir.empty()) setPending(folder, kind);   // (the app dying with the screen up: the next start offers it)
    std::function<void(const std::string&, const std::string&)> h;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        h = g_offer;
    }
    if (h) h(folder, kind);
}

void EmuFrame(melonDS::NDS* nds)
{
    const int action = g_emuAction.exchange(None);
    if (action == None) return;
    // a word of main RAM the game ran once at boot and never again (the ARM9 binary's entry)
    const melonDS::u32 scratch = 0x02000000;
    switch (action)
    {
    case Segv:
    {
        volatile int* volatile nowhere = nullptr;
        *nowhere = 1;   // NOLINT(clang-analyzer-core.NullDereference): the crash asked for
        break;
    }
    case EmuFreeze:
        for (;;) std::this_thread::sleep_for(std::chrono::hours(1));
    case GameFreezeNow:
    case GameCrashNow:
        // GameFreezeNow: `b .` with interrupts off (the CPU never halts again: Watch's freeze);
        // GameCrashNow: an undefined instruction (the game's undefined handler: Watch's crash)
        nds->ARM9Write32(scratch, action == GameFreezeNow ? 0xEAFFFFFE : 0xE7F000F0);
        nds->ARM9.ICacheInvalidateAll();
        nds->ARM9.CPSR = (nds->ARM9.CPSR & ~0x20u) | (action == GameFreezeNow ? 0xC0u : 0u);
        nds->ARM9.JumpTo(scratch);
        break;
    default:
        break;
    }
}

std::string CrashNowCheck(const std::string& kind)
{
    static const char* kinds[] = {"segv", "abort", "emu-freeze", "gui-freeze", "game-freeze", "game-crash", "exit"};
    for (const char* k : kinds)
        if (kind == k) return "";
    return "unknown kind '" + kind + "' (segv, abort, emu-freeze, gui-freeze, game-freeze, game-crash, exit)";
}

void CrashNow(const std::string& kind)
{
    // the GUI thread's ones wait 200 ms: the control port's answer goes out first
    const auto onGui = [](const std::function<void()>& f) {
        QMetaObject::invokeMethod(qApp, [f] { QTimer::singleShot(200, f); }, Qt::QueuedConnection);
    };
    if (kind == "segv") g_emuAction = Segv;
    else if (kind == "emu-freeze") g_emuAction = EmuFreeze;
    else if (kind == "game-freeze") g_emuAction = GameFreezeNow;
    else if (kind == "game-crash") g_emuAction = GameCrashNow;
    else if (kind == "abort") onGui([] { abort(); });
    else if (kind == "gui-freeze") onGui([] { for (;;) std::this_thread::sleep_for(std::chrono::hours(1)); });
    else if (kind == "exit") onGui([] { _exit(1); });
}
}  // namespace CrashGuard

#ifdef __ANDROID__
// The activity's onPause / onResume (android/package/src/com/duotone/melonds/DuotoneReports.java),
// found by its name: called on Android's UI thread
#include <jni.h>

extern "C" JNIEXPORT void JNICALL Java_com_duotone_melonds_DuotoneReports_nativeForeground(JNIEnv*, jclass, jboolean foreground)
{
    CrashGuard::SetForeground(foreground == JNI_TRUE);
}
#endif
