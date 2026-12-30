/*
    Duotone crash reports' unit tests (Duotone docs/CRASH_REPORTS.md "How it's tested"): the pure
    parts on folders this test makes in the system's temporary folder.
      - DeadRuns::Classify: every way a run ends (Android's reasons x the background marker x
        Android's own "importance" x a quit asked for);
      - DeadRuns::ProcessAll: a dead run becomes one report folder, a live one (its lock held) is
        left alone, a quit leaves nothing, a stale lock goes; DeadRuns::Prune keeps the newest crash
        folders and never a manual one;
      - RunLock: one holder at a time, Held vs Unavailable; a run whose lock can't be tried
        (left alone unless the settings say it has ended); DeadRuns::Collectable, the rule Begin
        and ProcessAll share; ReportKind's folder names;
      - ReportPause: which pages pause the game, and when it runs again;
      - ReportPrivacy::Scrub on cases written by hand (never its own patterns): home folders, a
        Windows user name with a space, addresses, MAC addresses, and what must stay;
        BlankFirmwareUser's exact bytes;
      - the module list (CrashModules, CrashSignals::WriteModulesNow): MapsParser on /proc/self/maps
        lines written by hand (every platform), PutLine's names; the handler's list on this
        system holds this program's own code in a line naming it and agrees with CrashGuard's;
        a list that finds nothing or stops half-way keeps the one written before, and leaves no
        temporary file; Utf8From16 (2-, 3- and 4-byte characters, lone surrogates, a cut at the end).

        cmake --build <build> --target duotone-report-tests && <build>/duotone-report-tests
        (Duotone: make emulator-report-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "CrashModules.h"
#include "CrashSignals.h"
#include "CrashWrite.h"
#include "DeadRuns.h"
#include "ReportFiles.h"
#include "ReportKind.h"
#include "ReportPause.h"
#include "ReportPrivacy.h"
#include "RunLock.h"

namespace fs = std::filesystem;

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what.c_str());
}

void same(const std::string& got, const std::string& want, const std::string& what)
{
    check(got == want, what + ": got '" + got + "', want '" + want + "'");
}

void absent(const std::string& text, const std::string& part, const std::string& what)
{
    check(text.find(part) == std::string::npos, what + ": '" + part + "' is still in '" + text + "'");
}

void touch(const fs::path& p, const std::string& text = "\n")
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

// A run folder with a mark and `files` (name -> text)
fs::path makeRun(const fs::path& crash, const std::string& name, const std::vector<std::pair<std::string, std::string>>& files,
                 const std::string& reports = "")
{
    const fs::path run = crash / name;
    touch(run / "mark.txt", "pid: 1\nstarted: 2026-12-14T23:00:00Z\napp: 0.1.9\nfork: abc\nreports: " + reports + "\nscene: field\n");
    for (const auto& [f, text] : files) touch(run / f, text);
    return run;
}

std::string exitInfo(const std::string& reason, const std::string& importance)
{
    return "reason: " + reason + "\nstatus: 0\nimportance: " + importance + "\n";
}

void testClassify(const fs::path& root)
{
    const fs::path crash = root / "classify";
    int n = 0;
    auto kindOf = [&](const std::vector<std::pair<std::string, std::string>>& files) {
        return DeadRuns::Classify(makeRun(crash, "run-" + std::to_string(++n), files));
    };
    same(kindOf({}), ReportKind::AppGone, "no trace");
    same(kindOf({{"crash.txt", "what: SIGSEGV\n"}}), ReportKind::AppCrash, "the handler ran");
    same(kindOf({{"crash.txt", "what: SIGSEGV\n"}, {"background", ""}}), ReportKind::AppCrash, "a crash in the background");
    same(kindOf({{"freeze.txt", "thread: gui\n"}}), ReportKind::AppFreeze, "stopped responding");
    same(kindOf({{"terminated", ""}}), "", "a quit asked for");
    same(kindOf({{"terminated", ""}, {"freeze.txt", "thread: gui\n"}}), "", "a quit asked for while frozen");
    same(kindOf({{"background", ""}}), "", "killed in the background");
    same(kindOf({{"exit-info.txt", exitInfo("crash", "foreground")}}), ReportKind::AndroidCrash, "Android: a Java crash");
    same(kindOf({{"exit-info.txt", exitInfo("crash-native", "background (400)")}}), ReportKind::AndroidCrash,
         "Android: a native crash, even in the background");
    same(kindOf({{"exit-info.txt", exitInfo("anr", "foreground")}}), ReportKind::AndroidAnr, "Android: not responding");
    same(kindOf({{"exit-info.txt", exitInfo("low-memory", "foreground")}}), ReportKind::AndroidMemory, "Android: memory, in front");
    same(kindOf({{"exit-info.txt", exitInfo("low-memory", "background (400)")}}), "", "Android: memory, put away");
    // Android's importance wins over our marker (written a second late)
    same(kindOf({{"exit-info.txt", exitInfo("low-memory", "foreground")}, {"background", ""}}), ReportKind::AndroidMemory,
         "Android says in front, the marker says put away");
    same(kindOf({{"exit-info.txt", exitInfo("signaled", "background (400)")}}), "", "Android: killed, put away (no marker)");
    same(kindOf({{"exit-info.txt", exitInfo("signaled", "foreground")}}), ReportKind::AppGone, "Android: killed in front");
    for (const char* r : {"user-requested", "user-stopped", "exit-self", "package-updated", "permission-change"})
        same(kindOf({{"exit-info.txt", exitInfo(r, "foreground")}}), "", std::string("Android: ") + r);
    // a marker with no reason from Android (Android 9-10)
    same(kindOf({{"background", ""}, {"freeze.txt", "thread: gui\n"}}), ReportKind::AppFreeze, "a freeze, then put away");
}

void testKinds()
{
    same(ReportKind::FromFolderName("20261214-231502-app-crash"), "app-crash", "a folder's kind");
    same(ReportKind::FromFolderName("20261214-231502-app-crash-2"), "app-crash", "a second folder that second");
    same(ReportKind::FromFolderName("20261214-231502-freeze"), "freeze", "the game's freeze");
    same(ReportKind::FromFolderName("20261214-231502-manual"), "manual", "a manual report");
    same(ReportKind::FromFolderName("2026121-231502-app-crash"), "", "not a stamp");
    same(ReportKind::FromFolderName("notes"), "", "not a report");
    check(ReportKind::FoldersOf("android-memory") == ReportKind::Folders::Crash
              && ReportKind::FoldersOf("manual") != ReportKind::Folders::Crash
              && ReportKind::FoldersOf("screen") != ReportKind::Folders::Crash,
          "which folders are crash folders");
    same(ReportKind::FolderName("20261214-231502", "crash", 3), "20261214-231502-crash-3", "a folder's name");
    same(ReportKind::Describe("app-gone"), "Duotone closed unexpectedly last time.", "a kind's sentence");
    same(ReportKind::Describe("nonsense"), "Something went wrong.", "an unknown kind's sentence");
    // the player's own report (the Debug corner): its folder's kind, never pruned, its own page words
    same(ReportKind::FromFolderName("20261221-140000-bug"), "bug", "a bug report's folder");
    check(ReportKind::FoldersOf(ReportKind::Bug) != ReportKind::Folders::Crash, "a bug report isn't a crash folder");
    same(ReportKind::Title(ReportKind::Bug), "Send a bug report", "a bug report's title");
    same(ReportKind::Title(ReportKind::AppCrash), "Something went wrong", "a crash's title");
    check(ReportKind::Question(ReportKind::Bug) != ReportKind::Question(ReportKind::AppCrash), "a bug report asks its own question");
    check(ReportKind::Example(ReportKind::Bug) != ReportKind::Example(ReportKind::AppCrash), "a bug report has its own example");
    check(!ReportKind::NoteNeeded(ReportKind::Bug).empty(), "a bug report isn't sent without a note");
    for (const char* kind : {ReportKind::AppCrash, ReportKind::AppFreeze, ReportKind::AppGone, ReportKind::AndroidCrash, ReportKind::AndroidAnr,
                             ReportKind::AndroidMemory, ReportKind::GameCrash, ReportKind::GameFreeze})
        same(ReportKind::NoteNeeded(kind), "", std::string("the note is optional: ") + kind);
    check(ReportKind::AskedFor(ReportKind::Bug) && ReportKind::AskedFor(ReportKind::Manual) && !ReportKind::AskedFor(ReportKind::GameCrash)
              && !ReportKind::AskedFor("screen"),
          "which reports the player asked for");
    check(ReportKind::FoldersOf(ReportKind::Bug) == ReportKind::Folders::Bug && ReportKind::FoldersOf(ReportKind::Manual) == ReportKind::Folders::None
              && ReportKind::FoldersOf("screen") == ReportKind::Folders::None,
          "which folders are pruned together");
    same(ReportKind::FromFolderName("20261221-140000-manual-2"), "manual", "a second manual report that second");
}

void testPrune(const fs::path& root)
{
    const fs::path reports = root / "prune";
    const std::vector<std::string> crashes = {"20261201-100000-app-crash",   "20261202-100000-app-gone",
                                              "20261203-100000-freeze",      "20261204-100000-android-anr",
                                              "20261205-100000-app-freeze",  "20261206-100000-crash",
                                              "20261206-100000-crash-2",     "20261207-100000-android-memory"};
    for (const auto& c : crashes) touch(reports / c / "summary.txt");
    for (const char* other : {"20261101-100000-manual", "20261102-100000-screen", "notes"}) touch(reports / other / "x.txt");
    DeadRuns::Prune(reports, 5);
    for (size_t i = 0; i < crashes.size(); i++)
        check(fs::exists(reports / crashes[i]) == (i >= 3), "prune: " + crashes[i] + (i >= 3 ? " kept" : " removed"));
    for (const char* other : {"20261101-100000-manual", "20261102-100000-screen", "notes"})
        check(fs::exists(reports / other), std::string("prune leaves ") + other);
    // the bug reports: kept to their own newest few, the crash folders untouched by it
    const std::vector<std::string> bugs = {"20261210-100000-bug", "20261211-100000-bug", "20261212-100000-bug"};
    for (const auto& b : bugs) touch(reports / b / "summary.txt");
    DeadRuns::Prune(reports, 2, ReportKind::Folders::Bug);
    check(!fs::exists(reports / bugs[0]) && fs::exists(reports / bugs[1]) && fs::exists(reports / bugs[2]),
          "prune (bug reports): the oldest goes, the newest two stay");
    check(fs::exists(reports / crashes.back()) && fs::exists(reports / "20261101-100000-manual"), "prune (bug reports) leaves the rest");
}

void testRunLock(const fs::path& root)
{
    using R = RunLock::Result;
    const fs::path file = root / "lock" / "run-1-2.lock";
    fs::create_directories(file.parent_path());
    RunLock a, b;
    check(a.tryLock(file) == R::Taken, "a free lock is taken");
    check(b.tryLock(file) == R::Held, "a held lock is Held");
    b.release(true);
    check(fs::exists(file), "release(remove) after Held leaves the other's lock file");
    a.release();
    check(b.tryLock(file) == R::Taken, "a released lock is taken again");
    b.release(true);
    check(!fs::exists(file), "release(remove) removes the file");
    // a lock that can't be tried (here: a folder where the file should be, which no open takes)
    const fs::path folder = root / "lock" / "run-3-4.lock";
    fs::create_directories(folder);
    check(a.tryLock(folder) == R::Unavailable, "a lock that can't be tried is Unavailable");
    check(!a.held(), "Unavailable holds nothing");
}

void testProcessAll(const fs::path& root)
{
    const fs::path crash = root / "runs" / "crash";
    const fs::path reports = root / "runs" / "reports";
    DeadRuns::Settings s;
    s.crashDir = crash;
    s.ownRun = "run-30-3000";
    s.fallbackReports = (root / "runs" / "fallback").string();
    s.keep = 5;
    s.deviceText = [](const std::string& gpu, const std::string&) { return "platform: test\ngpu: " + gpu + "\n"; };

    makeRun(crash, "run-10-1000", {{"crash.txt", "what: SIGSEGV\n"}, {"ram.0.bin", "RAM"}}, reports.string());
    makeRun(crash, "run-11-1100", {{"terminated", ""}}, reports.string());
    makeRun(crash, "run-12-1200", {{"freeze.txt", "thread: gui\n"}});   // (no reports folder named: the fallback)
    const fs::path live = makeRun(crash, "run-20-2000", {}, reports.string());
    const fs::path own = makeRun(crash, s.ownRun, {}, reports.string());
    fs::create_directories(crash / "run-13-1300");   // (no mark: died while starting)
    touch(crash / "run-14-1400.lock", "");           // (a lock with no folder)
    RunLock liveLock;
    check(liveLock.tryLock(DeadRuns::LockFile(crash, "run-20-2000")) == RunLock::Result::Taken, "the live run's lock");

    const std::vector<DeadRuns::Made> made = DeadRuns::ProcessAll(s);
    check(made.size() == 2, "two reports made (got " + std::to_string(made.size()) + ")");
    int crashes = 0, freezes = 0;
    for (const auto& m : made)
    {
        const fs::path f(m.folder);
        if (m.kind == ReportKind::AppCrash)
        {
            crashes++;
            check(f.parent_path() == reports, "the crash's report is in the run's reports folder");
            check(fs::exists(f / "crash.txt") && fs::exists(f / "ram.0.bin"), "the run's files moved in");
            same(ReportFiles::Field(ReportFiles::Read(f / "version.txt"), "app"), "0.1.9", "version.txt from the mark");
            same(ReportFiles::Field(ReportFiles::Read(f / "summary.txt"), "scene"), "field", "summary.txt's scene");
            check(fs::exists(f / "device.txt"), "device.txt written");
            check(!fs::exists(f / "mark.txt"), "the mark stays out");
        }
        if (m.kind == ReportKind::AppFreeze)
        {
            freezes++;
            check(f.parent_path() == fs::path(s.fallbackReports), "a run that named no reports folder: the fallback");
        }
    }
    check(crashes == 1 && freezes == 1, "one crash and one freeze");
    for (const char* gone : {"run-10-1000", "run-11-1100", "run-12-1200", "run-13-1300", "run-10-1000.lock", "run-11-1100.lock",
                             "run-14-1400.lock"})
        check(!fs::exists(crash / gone), std::string("finished: ") + gone);
    check(fs::exists(live / "mark.txt"), "a live run is left alone");
    check(fs::exists(own / "mark.txt"), "this run is left alone");
    // a second start while the first still holds nothing: the live run is still live
    check(DeadRuns::ProcessAll(s).empty(), "nothing more to report");
    liveLock.release();
    const std::vector<DeadRuns::Made> later = DeadRuns::ProcessAll(s);
    check(later.size() == 1 && later[0].kind == ReportKind::AppGone, "the live run, once its lock is free: app-gone");
}

// A run whose lock can't be tried (no locks on the config's file system): left alone, as if it
// were still going, unless the settings say it has ended (Android: one process per app)
void testUnavailableLock(const fs::path& root)
{
    const fs::path crash = root / "nolock" / "crash";
    DeadRuns::Settings s;
    s.crashDir = crash;
    s.ownRun = "run-2-200";
    s.fallbackReports = (root / "nolock" / "reports").string();
    const fs::path run = makeRun(crash, "run-1-100", {});
    fs::create_directories(DeadRuns::LockFile(crash, "run-1-100"));   // (a folder: no open takes it)

    check(DeadRuns::ProcessAll(s).empty(), "a run whose lock can't be tried: no report");
    check(fs::exists(run / "mark.txt"), "and it is left alone (it may still be going)");
    s.unavailableLockMeansEnded = true;
    const std::vector<DeadRuns::Made> made = DeadRuns::ProcessAll(s);
    check(made.size() == 1 && made[0].kind == ReportKind::AppGone, "unavailableLockMeansEnded: it has ended (app-gone)");
    check(!fs::exists(run), "and its folder is finished");
}

// Collectable, the one rule Begin (guard this run?) and ProcessAll (has it ended?) share: a run is
// guarded only when a later start, with the same setting, would collect it
void testPause()
{
    using Do = ReportPause::Do;
    constexpr bool Crash = false, OwnInShared = true;   // next's runsOn
    {
        ReportPause p;
        check(p.next(Crash, true) == Do::Pause, "pause: a crash's page pauses the game");
        check(p.next(Crash, false) == Do::Nothing, "pause: once for two pages");
        check(p.done() == Do::Unpause, "pause: it runs again after the last");
        check(p.done() == Do::Nothing, "pause: once");
    }
    {
        ReportPause p;
        check(p.next(OwnInShared, true) == Do::Nothing && p.done() == Do::Nothing, "pause: the player's own report never pauses a shared battle");
    }
    {
        ReportPause p;
        p.next(Crash, true);
        check(p.next(OwnInShared, false) == Do::Unpause, "pause: their own report behind a crash's page lets a shared battle run again");
        check(p.next(Crash, true) == Do::Pause, "pause: a crash's page after it pauses again");
        check(p.done() == Do::Unpause, "pause: and it runs again after that");
    }
    {
        ReportPause p;
        check(p.next(Crash, false) == Do::Nothing && p.next(OwnInShared, false) == Do::Nothing && p.done() == Do::Nothing, "pause: a game paused before the pages stays paused");
    }
}

void testCollectable()
{
    using R = RunLock::Result;
    for (const bool means : {false, true})
    {
        const std::string with = means ? " (unavailableLockMeansEnded)" : "";
        check(DeadRuns::Collectable(R::Taken, means), "a lock taken: collectable" + with);
        check(!DeadRuns::Collectable(R::Held, means), "a lock held: not collectable" + with);
    }
    check(!DeadRuns::Collectable(R::Unavailable, false), "a lock that can't be tried, off Android: not collectable (no guard)");
    check(DeadRuns::Collectable(R::Unavailable, true), "a lock that can't be tried, on Android: collectable");
}

void testScrub()
{
    const std::string home = "/Volumes/Data/people/carol";
    // (made-up people; the home folders are put together here so that the fork's push scan, which
    // refuses any written-out home path, stays strict)
    const std::string users = "Users", house = "home";
    const std::string s = ReportPrivacy::Scrub(
        "save: C:\\" + users + "\\John Smith\\AppData\\Roaming\\Duotone\\x.sav\n"
        "also C:/" + users + "/Bob/Documents/rom.nds and /" + users + "/dana/Library/Duotone and /" + house
            + "/alice/.config/x\n"
        "config /Volumes/Data/people/carol/melonDS.toml\n"
        "relay 192.168.1.20:7000 partner 10.0.0.7 ipv6 fe80::1ff:fe23:4567:890a\n"
        "wifi AA-BB-CC-DD-EE-FF and aa:bb:cc:dd:ee:ff\n"
        "kept: at 22:33:48, version 0.1.9, folder 20261214-231502-app-crash, pc 0x1234abcd, room K3F9\n",
        home);
    for (const char* gone : {"John", "Smith", "Bob", "dana", "alice", "carol", "192.168", "10.0.0.7", "fe80", "AA-BB",
                             "aa:bb"})
        absent(s, gone, "scrub");
    for (const char* kept : {"\\AppData\\Roaming\\Duotone\\x.sav", "~/Library/Duotone", "~/melonDS.toml", "22:33:48",
                             "0.1.9", "20261214-231502-app-crash", "0x1234abcd", "K3F9"})
        check(s.find(kept) != std::string::npos, std::string("scrub keeps ") + kept + " in: " + s);
}

void testBlankFirmwareUser()
{
    std::string ram(0x400000, '\xAB');
    ReportPrivacy::BlankFirmwareUser(ram);
    bool blank = true, rest = true;
    for (size_t i = 0; i < ram.size(); i++)
    {
        const bool inBlock = i >= 0x3FFC80 && i < 0x3FFCF0;
        if (inBlock && ram[i] != '\0') blank = false;
        if (!inBlock && ram[i] != '\xAB') rest = false;
    }
    check(blank, "the firmware user settings (0x3FFC80-0x3FFCEF of a 4 MB dump) are zeroed");
    check(rest, "nothing else in the dump changes");
    std::string odd(1000, 'x');
    ReportPrivacy::BlankFirmwareUser(odd);
    check(odd == std::string(1000, 'x'), "a buffer that isn't a RAM dump is left alone");
}
// --- The module list ---------------------------------------------------------------------------

struct Module
{
    std::uintptr_t start, end;
    std::string path;
    bool operator==(const Module& o) const { return start == o.start && end == o.end && path == o.path; }
};

void collect(void* ctx, std::uintptr_t start, std::uintptr_t end, const char* path)
{
    static_cast<std::vector<Module>*>(ctx)->push_back({start, end, path});
}

// `text` through a MapsParser, `chunk` bytes at a time (0: all at once)
std::vector<Module> parseMaps(const std::string& text, std::size_t chunk = 0)
{
    std::vector<Module> got;
    auto parser = std::make_unique<CrashModules::MapsParser>();
    parser->Reset(collect, &got);
    if (!chunk) parser->Feed(text.data(), text.size());
    for (std::size_t at = 0; chunk && at < text.size(); at += chunk)
        parser->Feed(text.data() + at, std::min(chunk, text.size() - at));
    const int found = parser->Finish();
    check(found == int(got.size()), "MapsParser::Finish counts what it found");
    return got;
}

std::string describe(const std::vector<Module>& ms)
{
    std::string out;
    for (const Module& m : ms)
    {
        char b[64];
        snprintf(b, sizeof b, "%llx-%llx ", (unsigned long long)m.start, (unsigned long long)m.end);
        out += b + m.path + "; ";
    }
    return out;
}

// /proc/self/maps as Linux and Android write it, by hand
void testMapsParser()
{
    const std::string lib = "/data/app/~~x/com.duotone.melonds/lib/arm64/libmelonDS.so";
    const std::string text =
        "5f00000000-5f00100000 r--p 00000000 fd:05 1234   " + lib + "\n"
        "5f00100000-5f00400000 r-xp 00100000 fd:05 1234   " + lib + "\n"
        "5f00400000-5f00410000 rw-p 00400000 fd:05 1234   " + lib + "\n"
        "5f00410000-5f00500000 rw-p 00000000 00:00 0 \n"                          // its .bss
        "7000000000-7000001000 rw-p 00000000 00:00 0      [anon:scudo:primary]\n"
        "7000100000-7000200000 r-xp 00000000 fd:05 99     /vendor/lib64/egl/libGLESv2_adreno.so (deleted)\n"
        "7ffff0000-7ffff2000 rw-p 00000000 00:00 0        [stack]\n"
        "7ffff3000-7ffff4000 r-xp 00000000 00:00 0        [vdso]\n"
        "7100000000-7100800000 r--p 00000000 fd:05 51     /system/fonts/Roboto-Regular.ttf\n"   // data: no code
        "7200000000-7200001000 rw-s 00000000 00:0e 12     /dev/kgsl-3d0\n"                    // a GPU's device node
        "8000000000-8000001000 r-xp 00000000 fd:05 7      /system/lib64/libc.so";   // (no newline at the end)
    const std::vector<Module> want = {
        {0x5f00000000, 0x5f00410000, lib},
        {0x7000100000, 0x7000200000, "/vendor/lib64/egl/libGLESv2_adreno.so"},
        {0x8000000000, 0x8000001000, "/system/lib64/libc.so"},
    };
    const auto got = parseMaps(text);
    check(got == want, "maps: one module per file (its .bss passed over, from its first start to its last end), "
                       "[anon:]/[stack]/[vdso] skipped, a font and a device node (no executable mapping) skipped, "
                       "' (deleted)' taken off, a last line with no newline: "
                           + describe(got));
    check(parseMaps(text, 7) == want, "maps: the same fed 7 bytes at a time (a line cut anywhere)");

    // two files whose mappings interleave: three lines, no range over another's
    const auto mixed = parseMaps("1000-2000 r-xp 0 0:0 1 /a.so\n2000-3000 r-xp 0 0:0 2 /b.so\n3000-4000 r-xp 1000 0:0 1 /a.so\n");
    const std::vector<Module> wantMixed = {{0x1000, 0x2000, "/a.so"}, {0x2000, 0x3000, "/b.so"}, {0x3000, 0x4000, "/a.so"}};
    check(mixed == wantMixed, "maps: interleaved files make a line each time, never overlapping: " + describe(mixed));

    // a line past the buffer is skipped whole; a long path (past the 1023 of old) is kept whole
    const std::string longPath = "/" + std::string(1500, 'd') + "/libfar.so";
    const auto edge = parseMaps("1000-2000 r-xp 0 0:0 1 /" + std::string(5000, 'x') + "/huge.so\n"
                                "3000-4000 r-xp 0 0:0 2 " + longPath + "\n");
    const std::vector<Module> wantEdge = {{0x3000, 0x4000, longPath}};
    check(edge == wantEdge, "maps: a line longer than the buffer is skipped, the next one read; a 1500-character "
                            "folder keeps its file's name: " + std::to_string(edge.size()) + " module(s)");
    check(parseMaps("").empty() && parseMaps("garbage\n\n-\n").empty(), "maps: nothing or nonsense finds no module");
}

// UTF-16 to UTF-8 by hand (the handler's Windows names)
void testUtf8From16()
{
    auto conv = [](std::vector<std::uint16_t> w, std::size_t cap = 64) {
        std::string out(cap, '\xFF');
        const std::size_t n = CrashModules::Utf8From16(w.data(), w.size(), out.data(), cap);
        const bool ended = out[n] == '\0';
        return ended ? out.substr(0, n) : std::string("(no NUL)");
    };
    same(conv({'k', 'e', 'r', 'n', '.', 'd', 'l', 'l'}), "kern.dll", "UTF-16: ASCII");
    same(conv({0x00E9}), "\xC3\xA9", "UTF-16: e acute, 2 bytes");
    same(conv({0x4E2D}), "\xE4\xB8\xAD", "UTF-16: a CJK character, 3 bytes");
    same(conv({0xD83D, 0xDE00}), "\xF0\x9F\x98\x80", "UTF-16: U+1F600 from its pair, 4 bytes");
    same(conv({'a', 0xD83D}), "a?", "UTF-16: a lone high surrogate at the end is '?'");
    same(conv({0xDE00, 'b'}), "?b", "UTF-16: a lone low surrogate is '?'");
    same(conv({0xD83D, 'x'}), "?x", "UTF-16: a lone high surrogate before an ordinary unit is '?', the unit kept");
    same(conv({0x07FF}), "\xDF\xBF", "UTF-16: U+07FF, the last 2-byte character");
    same(conv({0x0800}), "\xE0\xA0\x80", "UTF-16: U+0800, the first 3-byte one");
    same(conv({0xFFFF}), "\xEF\xBF\xBF", "UTF-16: U+FFFF, the last 3-byte one");
    same(conv({'a', 'b', 0x4E2D, 'c'}, 5), "ab", "UTF-16: a 3-byte character that doesn't fit whole is left out (cap 5)");
    same(conv({'a', 'b', 0x4E2D}, 6), "ab\xE4\xB8\xAD", "UTF-16: one that just fits is kept (cap 6)");
    same(conv({'a'}, 1), "", "UTF-16: a cap of 1 holds only the NUL");
}

// One formatter: the file's name after the last '/' or '\'; none: "?"
void testModuleLine()
{
    auto line = [](const char* path) {
        CrashWrite::Line l;
        CrashModules::PutLine(l, 0x1000, 0x2fff, path);
        return std::string(l.text, l.n);
    };
    same(line("/usr/lib/libz.so"), "0x1000 0x2fff libz.so", "PutLine: a POSIX path's file name");
    same(line("\\Device\\HarddiskVolume3\\Windows\\System32\\kernel32.dll"), "0x1000 0x2fff kernel32.dll",
         "PutLine: a Windows path's file name");
    same(line(""), "0x1000 0x2fff ?", "PutLine: no name is '?'");
}

// The handler's module list on this system (CrashSignals::Install was called by main: its crash
// handlers stay installed in this test program, writing into the test's run folder)
void testModulesNow(const fs::path& run)
{
    touch(run / "modules.txt", "0x1 0x2 old\n");
    CrashSignals::WriteModulesNow();
    std::ifstream f(run / "modules.txt");
    const auto here = reinterpret_cast<std::uintptr_t>(&testModulesNow);
    std::vector<Module> list;
    int bad = 0;
    std::string ours, line;
    while (std::getline(f, line))
    {
        unsigned long long lo = 0, hi = 0;
        std::string name;
        std::istringstream in(line);
        in >> std::hex >> lo >> hi >> std::ws;
        std::getline(in, name);
        if (in.fail() || name.empty() || hi <= lo || name.find_first_of("/\\") != std::string::npos)
        {
            bad++;
            continue;
        }
        list.push_back({std::uintptr_t(lo), std::uintptr_t(hi), name});
        if (lo <= here && here < hi) ours = name;
    }
    check(list.size() > 1, "the handler's module list has the loaded modules (" + std::to_string(list.size()) + " lines)");
    check(bad == 0, "each line: start < end and a file name with no folder (" + std::to_string(bad) + " bad)");
#ifdef _WIN32
    const char* self = "duotone-report-tests.exe";
#else
    const char* self = "duotone-report-tests";
#endif
    same(ours, self, "this program's own code is in its line");
    check(!fs::exists(run / "modules.crash.tmp"), "no temporary file left");

    // CrashGuard's list (CrashModules::List) agrees: each of its modules starts inside the handler
    // list's line of the same name (the Mac's two sources; elsewhere one source, the same)
    std::istringstream guard(CrashModules::List());
    int missing = 0, guardLines = 0;
    std::string first;
    while (std::getline(guard, line))
    {
        unsigned long long lo = 0, hi = 0;
        std::string name;
        std::istringstream in(line);
        in >> std::hex >> lo >> hi >> std::ws;
        std::getline(in, name);
        guardLines++;
        const bool found = std::any_of(list.begin(), list.end(), [&](const Module& m) {
            return m.start <= lo && lo < m.end && m.path == name;
        });
        if (!found && missing++ == 0) first = line;
    }
    check(guardLines > 1 && missing == 0, "CrashGuard's list and the handler's agree (" + std::to_string(missing) + " of "
                                              + std::to_string(guardLines) + " missing" + (first.empty() ? "" : ", first: " + first) + ")");
}

// A list that finds nothing, or stops half-way, keeps the one written before and leaves no temporary
// file; a whole one replaces it
void testModulesKeepOld(const fs::path& run)
{
    touch(run / "modules.txt", "0x1 0x2 old\n");
    CrashSignals::WriteModulesNow([](CrashModules::Sink, void*) { return 0; });
    same(ReportFiles::Read(run / "modules.txt"), "0x1 0x2 old\n", "a list that finds nothing keeps the old one");
    check(!fs::exists(run / "modules.crash.tmp"), "and leaves no temporary file");
    CrashSignals::WriteModulesNow([](CrashModules::Sink sink, void* ctx) {
        sink(ctx, 0x10, 0x20, "/x/one.so");
        return CrashModules::Incomplete;   // (stopped half-way: dyld's array freed, a read that failed)
    });
    same(ReportFiles::Read(run / "modules.txt"), "0x1 0x2 old\n", "a list that stops half-way keeps the old one");
    check(!fs::exists(run / "modules.crash.tmp"), "and leaves no temporary file either");
    CrashSignals::WriteModulesNow([](CrashModules::Sink sink, void* ctx) {
        sink(ctx, 0x10, 0x20, "/x/one.so");
        return 1;
    });
    same(ReportFiles::Read(run / "modules.txt"), "0x10 0x20 one.so\n", "a list that finds modules replaces it");
}
}  // namespace

int main()
{
    // (a test that throws -- a full disk, a missing temp folder -- is a failed run, said so)
    try
    {
        const fs::path root = fs::temp_directory_path()
                              / ("duotone-report-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(root);
        testClassify(root);
        testKinds();
        testPrune(root);
        testRunLock(root);
        testProcessAll(root);
        testUnavailableLock(root);
        testCollectable();
        testPause();
        testScrub();
        testBlankFirmwareUser();
        testMapsParser();
        testModuleLine();
        testUtf8From16();
        const fs::path run = root / "modules-run";
        fs::create_directories(run);
        CrashSignals::Install(run.string().c_str());   // (the handlers stay installed for the rest of the run)
        testModulesNow(run);
        testModulesKeepOld(run);
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    catch (const std::exception& e)
    {
        printf("the tests broke: %s\n", e.what());
        return 2;
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
