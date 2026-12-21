/*
    Duotone crash reports: the runs that died (see DeadRuns.h). GPL-3.0, like melonDS.
*/
#include "DeadRuns.h"

#include <algorithm>
#include <ctime>
#include <sstream>

#include "ReportFiles.h"
#include "ReportKind.h"
#include "RunLock.h"

namespace fs = std::filesystem;

namespace DeadRuns
{
namespace
{
// Android's reasons (DuotoneReports.java's reasonName) that mean the app was closed on purpose:
// never a report
const char* const NotOurs[] = {"user-requested", "user-stopped", "exit-self", "package-updated",
                               "package-state-change", "permission-change", "dependency-died"};

bool startsWith(const std::string& s, const char* p)
{
    return s.rfind(p, 0) == 0;
}

// The local time as a report folder's stamp (IronDebug's reports are named the same way)
std::string localStamp()
{
    std::time_t t = std::time(nullptr);
    char b[32];
    std::strftime(b, sizeof b, "%Y%m%d-%H%M%S", std::localtime(&t));
    return b;
}

struct Dead
{
    fs::path run;
    RunLock lock;   // held, unless the lock couldn't be tried and the settings say that means ended
};

// Whether a run whose lock gave `r` has ended (Held: it is still going)
bool ended(RunLock::Result r, const Settings& settings)
{
    return Collectable(r, settings.unavailableLockMeansEnded);
}

// A finished run's folder and lock go (mark.txt first: a start that takes the lock in between
// finds no mark and nothing to report)
void finish(Dead& d)
{
    std::error_code ec;
    fs::remove(d.run / "mark.txt", ec);
    fs::remove_all(d.run, ec);
    d.lock.release(true);
}
}  // namespace

std::string RunName(long pid, long long startMs)
{
    return "run-" + std::to_string(pid) + "-" + std::to_string(startMs);
}

fs::path LockFile(const fs::path& crashDir, const std::string& runName)
{
    return crashDir / (runName + ".lock");
}

bool Collectable(RunLock::Result r, bool unavailableLockMeansEnded)
{
    return r == RunLock::Result::Taken || (r == RunLock::Result::Unavailable && unavailableLockMeansEnded);
}

std::string Classify(const fs::path& run)
{
    std::error_code ec;
    if (fs::exists(run / "crash.txt", ec)) return ReportKind::AppCrash;
    // Android's own word (DuotoneReports.java's exit-info.txt): its "importance" says whether the
    // app was in front better than our marker can (the marker is written a second late)
    const std::string exitInfo = ReportFiles::Read(run / "exit-info.txt");
    const std::string reason = ReportFiles::Field(exitInfo, "reason");
    const std::string importance = ReportFiles::Field(exitInfo, "importance");
    bool background = fs::exists(run / "background", ec);
    if (startsWith(importance, "foreground")) background = false;
    else if (startsWith(importance, "background")) background = true;
    if (!reason.empty())
    {
        if (reason == "crash" || reason == "crash-native") return ReportKind::AndroidCrash;
        if (reason == "anr") return ReportKind::AndroidAnr;
        for (const char* r : NotOurs)
            if (reason == r) return "";
        if (reason == "low-memory") return background ? "" : ReportKind::AndroidMemory;
        if (background) return "";
    }
    if (fs::exists(run / "terminated", ec)) return "";
    if (fs::exists(run / "freeze.txt", ec)) return ReportKind::AppFreeze;
    if (background) return "";
    return ReportKind::AppGone;
}

std::string MakeReportFolder(const fs::path& run, const std::string& kind, const Settings& settings)
{
    const std::string mark = ReportFiles::Read(run / "mark.txt");
    std::string reports = ReportFiles::Field(mark, "reports");
    if (reports.empty()) reports = settings.fallbackReports;
    const std::string stamp = localStamp();
    std::error_code ec;
    fs::path dir = fs::path(reports) / ReportKind::FolderName(stamp, kind);
    for (int n = 2; fs::exists(dir, ec); n++) dir = fs::path(reports) / ReportKind::FolderName(stamp, kind, n);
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
        << "detail: " << ReportKind::Describe(kind) << "\n"
        << "raised by: the next start (the run ended)\n"
        << "run started: " << ReportFiles::Field(mark, "started") << " (UTC), found " << ReportFiles::StampUtc() << "\n"
        << "scene: " << ReportFiles::Field(mark, "scene") << "\n";
    for (const char* f : {"crash.txt", "freeze.txt", "exit-info.txt"})
    {
        const std::string text = ReportFiles::Read(dir / f);
        if (!text.empty()) sum << "\n" << f << ":\n" << text;
    }
    ReportFiles::WriteWhole(dir / "summary.txt", sum.str());
    // the dead run's versions (this start's device is the same one)
    ReportFiles::WriteWhole(dir / "version.txt",
                            "app: " + ReportFiles::Field(mark, "app") + "\nfork: " + ReportFiles::Field(mark, "fork") + "\n");
    if (settings.deviceText)
        ReportFiles::WriteWhole(dir / "device.txt",
                                settings.deviceText(ReportFiles::Field(mark, "gpu"), ReportFiles::Field(mark, "gpu_driver")));
    return dir.string();
}

void Prune(const fs::path& reports, std::size_t keep, ReportKind::Folders which)
{
    std::error_code ec;
    if (!fs::is_directory(reports, ec)) return;
    std::vector<fs::path> found;
    for (const auto& e : fs::directory_iterator(reports, ec))
        if (e.is_directory() && ReportKind::FoldersOf(ReportKind::FromFolderName(e.path().filename().string())) == which)
            found.push_back(e.path());
    if (found.size() <= keep) return;
    std::sort(found.begin(), found.end());   // (the names start with the date: oldest first)
    for (size_t i = 0; i + keep < found.size(); i++) fs::remove_all(found[i], ec);
}

std::vector<Made> ProcessAll(const Settings& settings)
{
    std::error_code ec;
    std::vector<Dead> dead;
    std::vector<fs::path> locks;
    for (const auto& e : fs::directory_iterator(settings.crashDir, ec))
    {
        const std::string name = e.path().filename().string();
        if (!startsWith(name, "run-") || name == settings.ownRun) continue;
        if (!e.is_directory())
        {
            if (e.path().extension() == ".lock") locks.push_back(e.path());
            continue;
        }
        Dead d{e.path(), RunLock()};
        // (not ended: still running, another app on this config)
        if (!ended(d.lock.tryLock(LockFile(settings.crashDir, name)), settings)) continue;
        dead.push_back(std::move(d));
    }
    // a lock whose run folder is gone (a run that died while starting, before it made its folder)
    for (const fs::path& l : locks)
    {
        if (l.stem().string() == settings.ownRun || fs::exists(settings.crashDir / l.stem(), ec)) continue;
        RunLock stale;
        if (ended(stale.tryLock(l), settings)) stale.release(true);
    }
    std::sort(dead.begin(), dead.end(), [](const Dead& a, const Dead& b) {
        std::error_code e1, e2;
        return fs::last_write_time(a.run / "mark.txt", e1) < fs::last_write_time(b.run / "mark.txt", e2);
    });
    std::vector<Made> made;
    for (Dead& d : dead)
    {
        // no mark: another start finished it while this one waited for the lock, or it never began
        const std::string kind = fs::exists(d.run / "mark.txt", ec) ? Classify(d.run) : "";
        if (kind.empty())
        {
            finish(d);
            continue;
        }
        const std::string folder = MakeReportFolder(d.run, kind, settings);
        if (folder.empty()) continue;   // (couldn't make it: the run stays for the next start)
        finish(d);
        made.push_back({folder, kind});
        Prune(fs::path(folder).parent_path(), settings.keep);
    }
    return made;
}
}  // namespace DeadRuns
