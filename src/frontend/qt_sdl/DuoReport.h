/*
    Duotone crash reports: one .duoreport file (Duotone docs/CRASH_REPORTS.md "What a .duoreport
    holds").

    A report folder (IronDebug's, or one CrashGuard made from a dead run) + the player's note +
    device.txt + version.txt + report.json become one zip, <folder>/<folder name>.duoreport,
    deflated (libarchive, linked on every platform). Text files (.txt, .log, .json) are scrubbed
    as they go in (Scrub): the home folder in a path becomes "~", network addresses "<address>".
    Duotone's tools/debug/duoreport.py reads it (analyze.py, make replay, fetch_reports.py).

    GPL-3.0, like melonDS.
*/
#ifndef DUOREPORT_H
#define DUOREPORT_H

#include <string>

namespace DuoReport
{
constexpr int Format = 1;           // report.json's "format" (duoreport.py checks it)
constexpr size_t NoteMax = 2000;    // the note's characters (pick 9)
constexpr size_t SummaryNoteMax = 300;

// What the report is about.
struct About
{
    std::string folder;   // the report folder
    std::string kind;     // CrashGuard::Kind
    std::string note;     // the player's words ("" = none)
    std::string dataDir;  // the data folder (device.txt's free storage)
};

// Writes the .duoreport (note.txt, device.txt and version.txt are also left in the folder).
// Returns its path, or "" with `error` set.
std::string Make(const About& about, std::string& error);

// The upload's X-Duotone-Summary: report.json's short fields + the device in one line + the
// note's start, as JSON (docs "What the app sends").
std::string SummaryJson(const About& about);

// `text` with personal bits taken out: `home` (and any /Users/<x>, /home/<x>, C:\Users\<x>) -> "~",
// IPv4 / IPv6 addresses -> "<address>".
std::string Scrub(const std::string& text, const std::string& home);
}

#endif
