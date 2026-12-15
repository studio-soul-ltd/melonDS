/*
    Duotone crash reports: the guard's thread (see Watchdog.h). GPL-3.0, like melonDS.
*/
#include "Watchdog.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "CrashSignals.h"
#include "IronDebug.h"
#include "ReportFiles.h"

#ifdef __APPLE__
#include "AppNap.h"
#endif

namespace fs = std::filesystem;

namespace Watchdog
{
namespace
{
const std::uintmax_t EventsCap = 1024 * 1024;   // past this the flushed log keeps its last lines (pick 3)
const size_t EventsKeptLines = 5000;

std::atomic<long long> g_beat[2];   // steady-clock ms of each thread's last beat
std::atomic<bool> g_emuRunning{false}, g_foreground{true};

fs::path g_runDir;                  // (set before the thread starts, read only by it)
std::function<void()> g_everySecond;
std::thread g_thread;
std::mutex g_wakeMutex;
std::condition_variable g_wake;
bool g_stop = false;

long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void resetBeats()
{
    const long long now = nowMs();
    for (auto& b : g_beat) b = now;
}

// The recorder's lines added since the last flush, appended; past EventsCap the file keeps its
// last EventsKeptLines lines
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
    ReportFiles::WriteWhole(p, kept);
}

// Which thread (if any) has been silent too long
const char* silentThread(long long now, long long& silentMs)
{
    if (!g_foreground) return nullptr;   // (Android pauses us in the background)
    silentMs = now - g_beat[0];
    if (silentMs > FreezeSeconds * 1000) return "gui";
    silentMs = now - g_beat[1];
    if (g_emuRunning && silentMs > FreezeSeconds * 1000) return "emulator";
    return nullptr;
}

void look()
{
    long long silentMs = 0;
    const char* who = silentThread(nowMs(), silentMs);
    const fs::path freeze = g_runDir / "freeze.txt";
    std::error_code ec;
    const bool marked = fs::exists(freeze, ec);
    if (who && !marked)
    {
        // freeze.txt last: once it is there the freeze's record is whole (the player, or a test,
        // may close the app the moment it appears)
        flushEvents();
        CrashSignals::WriteRamNow();   // (where the game was when it stopped)
        std::ostringstream f;
        f << "thread: " << who << "\nsilent_s: " << silentMs / 1000 << "\nwhen: " << ReportFiles::StampUtc() << "\n";
        ReportFiles::WriteWhole(freeze, f.str());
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
        look();
        if (++tick % FlushEverySeconds == 0) flushEvents();
        if (g_everySecond) g_everySecond();
        lock.lock();
    }
}
}  // namespace

void Start(const fs::path& runDir, std::function<void()> everySecond)
{
    g_runDir = runDir;
    g_everySecond = std::move(everySecond);
    resetBeats();
#ifdef __APPLE__
    AppNap::Prevent();   // (a napping app's 1 s GUI timer can be held back for seconds: a false freeze)
#endif
    {
        std::lock_guard<std::mutex> lock(g_wakeMutex);
        g_stop = false;
    }
    g_thread = std::thread(threadMain);
}

void Stop()
{
    {
        std::lock_guard<std::mutex> lock(g_wakeMutex);
        g_stop = true;
    }
    g_wake.notify_all();
    if (g_thread.joinable()) g_thread.join();
}

void Beat(int which, bool running)
{
    g_beat[which == 0 ? 0 : 1] = nowMs();
    if (which != 0) g_emuRunning = running;
}

void SetForeground(bool foreground)
{
    if (foreground) resetBeats();   // (first: a look in between sees fresh beats, never the old ones)
    g_foreground = foreground;
}

bool Foreground()
{
    return g_foreground;
}
}  // namespace Watchdog
