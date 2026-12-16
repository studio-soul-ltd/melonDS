/*
    Duotone crash reports (Duotone docs/CRASH_REPORTS.md): the small file helpers every part shares
    (CrashGuard, DeadRuns, DuoReport, DeviceInfo, IronDebug), so there is one of each.

    Every text file the crash reports write is "key: value" lines (mark.txt, pending.txt,
    crash.txt, freeze.txt, device.txt, version.txt, Android's exit-info.txt): Field reads one.

    Plain C++ (no Qt): DeadRuns' unit tests link it alone.

    GPL-3.0, like melonDS.
*/
#ifndef REPORTFILES_H
#define REPORTFILES_H

#include <filesystem>
#include <string>

namespace ReportFiles
{
// A file's bytes ("" when it can't be read).
std::string Read(const std::filesystem::path& p);
// `text` written whole: a temporary file renamed over `p` (a reader never sees half of it).
void WriteWhole(const std::filesystem::path& p, const std::string& text);
// The value of a "key: value" line in `text` ("" when there is none; spaces around it trimmed).
std::string Field(const std::string& text, const std::string& key);

// "mac" / "windows" / "android" / "linux" (report.json, device.txt).
const char* PlatformName();
// The time now, UTC, as `fmt` (strftime).
std::string StampUtc(const char* fmt = "%Y-%m-%dT%H:%M:%SZ");

// The one reports folder: <ROM dir>/debug, where IronDebug writes its reports and CrashGuard puts
// a dead run's (a player's ROM is <data folder>/build/Duotone.nds, so <data>/build/debug: the
// folder Android's share sheet may hand out, res/xml/duotone_reports.xml).
std::string ReportsDir(const std::string& romDir);
// A dead run that died before it knew its ROM's folder: the player's layout, <data>/build/debug.
std::string DefaultReportsDir(const std::string& dataDir);
}

#endif
