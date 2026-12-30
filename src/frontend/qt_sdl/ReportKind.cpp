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
    Folders folders;        // pruned with (DeadRuns::Prune)
    bool asked = false;     // the player asked for it (never skipped as a repeat)
    // the report page's words (null: a crash's, below)
    const char* title = nullptr;
    const char* question = nullptr;
    const char* example = nullptr;
    const char* noteNeeded = nullptr;   // said when Send is pressed without a note (null: the note is optional)
};
const char* const CrashTitle = "Something went wrong";
const char* const CrashQuestion = "What were you doing? (you can leave this empty)";
const char* const CrashExample = "For example: I was in a battle and pressed Fight.";

// Every kind of report the app makes and says something about. A kind not here (screen,
// mailbox-version, ...) is a report for us alone: "Something went wrong.", never pruned. A new
// kind: one line here.
const Info Kinds[] = {
    {AppCrash, "Duotone crashed last time.", Folders::Crash},
    {AppFreeze, "Duotone stopped responding last time, and was closed.", Folders::Crash},
    {AppGone, "Duotone closed unexpectedly last time.", Folders::Crash},
    {AndroidCrash, "Duotone crashed last time.", Folders::Crash},
    {AndroidAnr, "Duotone stopped responding last time, and Android closed it.", Folders::Crash},
    {AndroidMemory, "Android closed Duotone to free memory.", Folders::Crash},
    {GameCrash, "The game crashed.", Folders::Crash},
    {GameFreeze, "The game stopped (it froze).", Folders::Crash},
    {Bug, "Tell us what went wrong, and we'll look into it.", Folders::Bug, true, "Send a bug report",
     "What went wrong? What were you doing?", "For example: in a battle, my Pokémon's HP bar didn't show.",
     "Please write a few words first: what went wrong?"},
    {Manual, "A debug report you saved.", Folders::None, true},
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
    const Info* i = find(kind);
    return i ? i->sentence : "Something went wrong.";
}

std::string Title(const std::string& kind)
{
    const Info* i = find(kind);
    return i && i->title ? i->title : CrashTitle;
}

std::string Question(const std::string& kind)
{
    const Info* i = find(kind);
    return i && i->question ? i->question : CrashQuestion;
}

std::string Example(const std::string& kind)
{
    const Info* i = find(kind);
    return i && i->example ? i->example : CrashExample;
}

std::string NoteNeeded(const std::string& kind)
{
    const Info* i = find(kind);
    return i && i->noteNeeded ? i->noteNeeded : "";
}

bool AskedFor(const std::string& kind)
{
    const Info* i = find(kind);
    return i && i->asked;
}

Folders FoldersOf(const std::string& kind)
{
    const Info* i = find(kind);
    return i ? i->folders : Folders::None;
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
