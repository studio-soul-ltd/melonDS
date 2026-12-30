/*
    Duotone crash reports (Duotone docs/CRASH_REPORTS.md "At the next start"): what happened to a
    run, as a report folder's kind. One table (ReportKind.cpp) holds each kind's word and the line
    a player reads. A kind in it is a crash folder's (kept to the newest few: DeadRuns::Prune); a
    manual or screen report is not in it, and is never pruned. Everything else (the screen,
    pruning, reading a folder's name, report.json) asks it.

    Plain C++ (no Qt): DeadRuns' unit tests link it alone.

    GPL-3.0, like melonDS.
*/
#ifndef REPORTKIND_H
#define REPORTKIND_H

#include <string>

namespace ReportKind
{
constexpr const char* AppCrash = "app-crash";            // the native handler ran
constexpr const char* AppFreeze = "app-freeze";          // stopped responding, then closed
constexpr const char* AppGone = "app-gone";              // ended with no trace (killed, power, a missed crash)
constexpr const char* AndroidCrash = "android-crash";    // Android says: a crash (native or Java)
constexpr const char* AndroidAnr = "android-anr";        // Android says: not responding
constexpr const char* AndroidMemory = "android-memory";  // Android closed it for memory, in the foreground
constexpr const char* GameCrash = "crash";               // the game's CPU crashed (IronDebug::Watch), app alive
constexpr const char* GameFreeze = "freeze";             // the game stopped waiting for frames, app alive
// A report the player asked to send (the X menu's Debug corner: Send a bug report, docs/MENUS.md
// "The Debug corner"): kept to the newest few of its own (Folders::Bug), and its page asks what
// went wrong rather than saying something did
constexpr const char* Bug = "bug";
constexpr const char* Manual = "manual";                 // F11 / Save debug report: kept on the device

// Which folders are kept to the newest few together (DeadRuns::Prune): the crash folders, the bug
// reports; None = never pruned (manual, screen and other reports)
enum class Folders { None, Crash, Bug };

// One line a player reads ("Duotone crashed last time."); a kind not in the table: "Something
// went wrong."
std::string Describe(const std::string& kind);
// The report page's words for `kind`: its title ("Send a bug report"; a crash: "Something went
// wrong"), the question over its text box and the box's example
std::string Title(const std::string& kind);
std::string Question(const std::string& kind);
std::string Example(const std::string& kind);
// What the page says when Send is pressed with nothing written, for a kind that isn't sent without a
// note (a bug report: nobody can look into one that doesn't say what went wrong); "": the note is optional
std::string NoteNeeded(const std::string& kind);
// A report the player asked for (manual, bug): written every time, never skipped as a repeat
bool AskedFor(const std::string& kind);
// The folders `kind`'s are pruned with
Folders FoldersOf(const std::string& kind);
// The kind in a report folder's name, <yyyymmdd>-<hhmmss>-<kind>[-<n>] ("" when it isn't one).
std::string FromFolderName(const std::string& name);
// A report folder's name for `kind` made at `stamp` (<yyyymmdd>-<hhmmss>), the n-th of that second.
std::string FolderName(const std::string& stamp, const std::string& kind, int n = 1);
}

#endif
