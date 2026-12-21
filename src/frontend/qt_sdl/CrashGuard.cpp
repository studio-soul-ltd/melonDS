/*
    Duotone crash reports: the process's guard (see CrashGuard.h, Duotone docs/CRASH_REPORTS.md).
    GPL-3.0, like melonDS.
*/
#include "CrashGuard.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

#include <QCoreApplication>

#ifdef _WIN32
#include <QAbstractNativeEventFilter>
#include <windows.h>
#else
#include <unistd.h>
#endif
#ifdef __ANDROID__
#include <QJniObject>
#endif

#include "CrashModules.h"
#include "CrashSignals.h"
#include "DeadRuns.h"
#include "DeviceInfo.h"
#include "NDS.h"
#include "ReportFiles.h"
#include "RunLock.h"
#include "Watchdog.h"

namespace fs = std::filesystem;

namespace CrashGuard
{
namespace
{
const std::size_t KeptCrashFolders = 5;   // (pick 6)
// A run whose lock can't be tried (no file locks in the config folder) has ended: only on Android,
// one process per app, so no other copy can be holding it. Begin and ReportDeadRuns both read it
// (DeadRuns::Collectable): elsewhere such a run is never collected, so Begin doesn't guard it.
#ifdef __ANDROID__
const bool UnavailableLockMeansEnded = true;
#else
const bool UnavailableLockMeansEnded = false;
#endif

std::mutex g_mutex;   // the fields below (set by Begin before any other thread reads them)
fs::path g_crashDir, g_runDir, g_configDir;
std::string g_runName, g_appVersion, g_reportDir, g_scene = "start", g_started;
bool g_markDirty = false;
std::pair<std::string, std::string> g_gpuNoted;   // DeviceInfo::Gpu() as the mark has it
std::function<void(const std::string&, const std::string&)> g_offer;

std::atomic<bool> g_begun{false};
RunLock g_lock;
// the watchdog thread's own (only it touches them after Begin)
bool g_markedBackground = false;
std::uint64_t g_modulesStamp = 0;   // CrashModules::Stamp() when modules.txt was written

long thisPid()
{
#ifdef _WIN32
    return long(GetCurrentProcessId());
#else
    return long(getpid());
#endif
}

long long epochMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// mark.txt: what a later start needs to know about this run (g_mutex held)
std::string markText()
{
    std::ostringstream m;
    m << "pid: " << thisPid() << "\n"
      << "started: " << g_started << "\n"
      << "app: " << g_appVersion << "\n"
      << "fork: " << DUOTONE_FORK_REV << "\n"
      << "gpu: " << g_gpuNoted.first << "\n"
      << "gpu_driver: " << g_gpuNoted.second << "\n"
      << "reports: " << g_reportDir << "\n"
      << "scene: " << g_scene << "\n";
    return m.str();
}

void setMarker(const char* name, bool on)
{
    std::error_code ec;
    if (on) std::ofstream(g_runDir / name).put('\n');
    else fs::remove(g_runDir / name, ec);
}

// modules.txt, as loaded now (the stamp first: a library loading meanwhile changes it again). A
// list that finds nothing or stopped half-way ("") keeps the file and the stamp as they were (the
// handler's rule too): the next second tries again.
void writeModules()
{
    const std::uint64_t stamp = CrashModules::Stamp();
    const std::string list = CrashModules::List();
    if (list.empty()) return;
    g_modulesStamp = stamp;
    ReportFiles::WriteWhole(g_runDir / "modules.txt", list);
}

// The watchdog's once-a-second work for the guard: the mark when it changed, the background
// marker when the app went or came back, the module list when a library loaded or unloaded (the
// GPU's driver comes with the renderer's context: a crash making it is the common native crash)
void everySecond()
{
    std::string mark;
    {
        const auto gpu = DeviceInfo::Gpu();   // (noted once the renderer's context exists)
        std::lock_guard<std::mutex> lock(g_mutex);
        if (gpu != g_gpuNoted) { g_gpuNoted = gpu; g_markDirty = true; }
        if (g_markDirty) { mark = markText(); g_markDirty = false; }
    }
    if (CrashModules::Stamp() != g_modulesStamp) writeModules();
    if (!mark.empty()) ReportFiles::WriteWhole(g_runDir / "mark.txt", mark);
    const bool background = !Watchdog::Foreground();
    if (background != g_markedBackground)
    {
        setMarker("background", background);
        g_markedBackground = background;
    }
}

void setPending(const std::string& folder, const std::string& kind)
{
    ReportFiles::WriteWhole(g_crashDir / "pending.txt", "folder: " + folder + "\nkind: " + kind + "\n");
}

#ifdef __ANDROID__
// Whether the activity is in the background now (DuotoneReports.java remembers it: an onPause before
// this library was loaded can't reach SetForeground)
bool androidBackground()
{
    return QJniObject::callStaticMethod<jboolean>("com/duotone/melonds/DuotoneReports", "isBackground", "()Z");
}
#endif

#ifdef _WIN32
// Windows ending the session (log off, shut down, restart) with the game open: a quit, not a crash
// (the console handler never runs for a window app). WM_QUERYENDSESSION may still be cancelled by
// another app: WM_ENDSESSION then says no, and the marker goes again.
class SessionEnd : public QAbstractNativeEventFilter
{
public:
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override
    {
        if (type != "windows_generic_MSG") return false;
        const MSG* m = static_cast<const MSG*>(message);
        if (m->message == WM_QUERYENDSESSION) setMarker("terminated", true);
        else if (m->message == WM_ENDSESSION) setMarker("terminated", m->wParam != FALSE);
        return false;
    }
};
#endif

void atExit()
{
    End();
}
}  // namespace

Session::~Session()
{
    if (active) End();
}

Session Begin(const std::string& configDir, const std::string& appVersion)
{
    if (g_begun.exchange(true)) return Session(false);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_configDir = fs::path(configDir);
        g_crashDir = g_configDir / "crash";
        g_runName = DeadRuns::RunName(thisPid(), epochMs());
        g_runDir = g_crashDir / g_runName;
        g_appVersion = appVersion;
        g_started = ReportFiles::StampUtc();
    }
    std::error_code ec;
    fs::create_directories(g_crashDir, ec);
    // the lock before the folder: a start that sees the folder always finds it held
    const RunLock::Result locked = g_lock.tryLock(DeadRuns::LockFile(g_crashDir, g_runName));
    std::string off;   // why the guard is off ("": on)
    if (locked == RunLock::Result::Held) off = "its lock is held";
    else if (!DeadRuns::Collectable(locked, UnavailableLockMeansEnded)) off = "no file locks there: no later start could collect it";
    else if (!fs::create_directories(g_runDir, ec)) off = ec.message();
    if (!off.empty())
    {
        fprintf(stderr, "Duotone crash guard: no run folder %s (%s): off\n", g_runDir.string().c_str(), off.c_str());
        g_lock.release(true);
        g_begun = false;
        return Session(false);
    }
    if (locked == RunLock::Result::Unavailable)
        fprintf(stderr, "Duotone crash guard: no lock on %s's file system: running without one\n", g_crashDir.string().c_str());
#ifdef __ANDROID__
    Watchdog::SetForeground(!androidBackground());
#endif
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        ReportFiles::WriteWhole(g_runDir / "mark.txt", markText());
    }
    g_markedBackground = !Watchdog::Foreground();
    if (g_markedBackground) setMarker("background", true);
    CrashSignals::Install(g_runDir.string().c_str());
    writeModules();
    NameThisThread(Thread::Gui);
    Watchdog::Start(g_runDir, everySecond);
#ifdef _WIN32
    static SessionEnd sessionEnd;
    if (QCoreApplication::instance()) QCoreApplication::instance()->installNativeEventFilter(&sessionEnd);
#endif
    std::atexit(atExit);
    return Session(true);
}

void ReportDeadRuns()
{
    if (!g_begun) return;
    DeadRuns::Settings s;
    s.crashDir = g_crashDir;
    s.ownRun = g_runName;
    s.fallbackReports = ReportFiles::DefaultReportsDir(g_configDir.string());
    s.keep = KeptCrashFolders;
    s.unavailableLockMeansEnded = UnavailableLockMeansEnded;
    s.deviceText = [](const std::string& gpu, const std::string& driver) {
        return DeviceInfo::Text(DeviceInfo::Collect(g_configDir.string(), gpu, driver));
    };
    for (const DeadRuns::Made& m : DeadRuns::ProcessAll(s))   // (oldest first: the newest is pending)
    {
        fprintf(stderr, "Duotone crash guard: the last run ended (%s): %s\n", m.kind.c_str(), m.folder.c_str());
        setPending(m.folder, m.kind);
    }
}

void End()
{
    if (!g_begun.exchange(false)) return;
    Watchdog::Stop();
    std::error_code ec;
    fs::remove_all(g_runDir, ec);
    g_lock.release(true);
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
    Watchdog::SetForeground(foreground);   // (the watchdog's thread writes the marker: everySecond)
}

void NameThisThread(Thread t)
{
    CrashSignals::NameThisThread(int(t));
}

void Beat(Thread t, bool running)
{
    Watchdog::Beat(int(t), running);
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
    const std::string text = ReportFiles::Read(g_crashDir / "pending.txt");
    p.folder = ReportFiles::Field(text, "folder");
    p.kind = ReportFiles::Field(text, "kind");
    std::error_code ec;
    if (!p.folder.empty() && !fs::is_directory(p.folder, ec)) p = Pending();   // (removed meanwhile)
    return p;
}

void ClearPending(const std::string& folder)
{
    std::error_code ec;
    if (!g_crashDir.empty() && PendingReport().folder == folder) fs::remove(g_crashDir / "pending.txt", ec);
}

void SetOfferHandler(std::function<void(const std::string&, const std::string&)> handler)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_offer = std::move(handler);
}

void Offer(const std::string& folder, const std::string& kind)
{
    if (!g_crashDir.empty()) setPending(folder, kind);   // (the app dying with the screen up: the next start offers it)
    Show(folder, kind);
}

void Show(const std::string& folder, const std::string& kind)
{
    std::function<void(const std::string&, const std::string&)> h;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        h = g_offer;
    }
    if (h) h(folder, kind);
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
