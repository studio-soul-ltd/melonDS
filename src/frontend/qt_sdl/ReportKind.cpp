/*
    Duotone crash reports: the kinds of report (see ReportKind.h). GPL-3.0, like melonDS.
*/
#include "ReportKind.h"

#include <algorithm>
#include <cctype>

namespace ReportKind
{
namespace
{
struct Info
{
    const char* kind;
    const char* sentence;   // what the player reads
};

// Every kind the crash reports make, and so every crash folder's kind (pruned to the newest few:
// DeadRuns::Prune). The reports a player or a tool asks for (manual, screen) are not crash
// reports: they aren't here, and never pruned. A new kind: one line here.
const Info Kinds[] = {
    {AppCrash, "Duotone crashed last time."},
    {AppFreeze, "Duotone stopped responding last time, and was closed."},
    {AppGone, "Duotone closed unexpectedly last time."},
    {AndroidCrash, "Duotone crashed last time."},
    {AndroidAnr, "Duotone stopped responding last time, and Android closed it."},
    {AndroidMemory, "Android closed Duotone to free memory."},
    {GameCrash, "The game crashed."},
    {GameFreeze, "The game stopped (it froze)."},
};

const Info* find(const std::string& kind)
{
    for (const Info& i : Kinds)
        if (kind == i.kind) return &i;
    return nullptr;
}

// <yyyymmdd>-<hhmmss>-: the stamp a report folder's name starts with
constexpr size_t StampLength = 16;

bool isStamp(const std::string& name)
{
    if (name.size() <= StampLength || name[8] != '-' || name[15] != '-') return false;
    for (size_t i = 0; i < 15; i++)
        if (i != 8 && !std::isdigit(static_cast<unsigned char>(name[i]))) return false;
    return true;
}
}  // namespace

std::string Describe(const std::string& kind)
{
    if (kind == Bug) return "Tell us what went wrong, and we'll look into it.";
    const Info* i = find(kind);
    return i ? i->sentence : "Something went wrong.";
}

std::string Title(const std::string& kind)
{
    return kind == Bug ? "Send a bug report" : "Something went wrong";
}

std::string Question(const std::string& kind)
{
    return kind == Bug ? "What went wrong? What were you doing?" : "What were you doing? (you can leave this empty)";
}

bool IsCrashFolder(const std::string& kind)
{
    return find(kind) != nullptr;
}

std::string FromFolderName(const std::string& name)
{
    if (!isStamp(name)) return "";
    std::string kind = name.substr(StampLength);
    // a second folder made in the same second ends in -<n>
    const size_t dash = kind.find_last_of('-');
    if (dash != std::string::npos && dash + 1 < kind.size()
        && std::all_of(kind.begin() + long(dash) + 1, kind.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); }))
    {
        const std::string shorter = kind.substr(0, dash);
        if (find(shorter) || !find(kind)) kind = shorter;
    }
    return kind;
}

std::string FolderName(const std::string& stamp, const std::string& kind, int n)
{
    return stamp + "-" + kind + (n > 1 ? "-" + std::to_string(n) : "");
}
}  // namespace ReportKind
