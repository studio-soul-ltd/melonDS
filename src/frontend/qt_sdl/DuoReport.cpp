/*
    Duotone crash reports: one .duoreport file (see DuoReport.h). GPL-3.0, like melonDS.
*/
#include "DuoReport.h"

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <map>
#include <sstream>
#include <vector>

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "DeviceInfo.h"
#include "ReportFiles.h"
#include "ReportKind.h"
#include "ReportPrivacy.h"

namespace fs = std::filesystem;
using ReportFiles::Field;
using ReportFiles::Read;

namespace DuoReport
{
namespace
{
bool endsWith(const std::string& s, const char* end)
{
    const size_t n = std::strlen(end);
    return s.size() >= n && s.compare(s.size() - n, n, end) == 0;
}

bool isText(const std::string& name)
{
    return endsWith(name, ".txt") || endsWith(name, ".log") || endsWith(name, ".json") || name == "terminated"
           || name == "background";
}

// A raw memory dump: ram.<n>.bin (main RAM) or dtcm.<n>.bin
bool isMemory(const std::string& name)
{
    return (name.rfind("ram.", 0) == 0 || name.rfind("dtcm.", 0) == 0) && endsWith(name, ".bin");
}

// `s` cut to `max` bytes without splitting a UTF-8 character
std::string cut(const std::string& s, size_t max)
{
    if (s.size() <= max) return s;
    size_t n = max;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) n--;
    return s.substr(0, n);
}

// What happened, in more words than the kind: the report's own detail line, else the crash's.
std::string detailOf(const fs::path& folder)
{
    std::string d = Field(Read(folder / "summary.txt"), "detail");
    const std::string crashWhat = Field(Read(folder / "crash.txt"), "what");
    if (!crashWhat.empty()) d += " (" + crashWhat + ")";
    const std::string exitReason = Field(Read(folder / "exit-info.txt"), "reason");
    if (!exitReason.empty()) d += " (Android: " + exitReason + ")";
    return d;
}

std::string sceneOf(const fs::path& folder)
{
    std::string s = Field(Read(folder / "summary.txt"), "scene");
    if (s.empty()) s = Field(Read(folder / "crash.txt"), "scene");
    return s;
}

// The memory dumps an earlier .duoreport of this folder holds (its raw files went once it was
// made), but for `have`: name -> bytes
std::map<std::string, std::string> earlierMemory(const fs::path& zip, const std::vector<std::string>& have)
{
    std::map<std::string, std::string> out;
    std::error_code ec;
    if (!fs::exists(zip, ec)) return out;
    archive* a = archive_read_new();
    archive_read_support_format_zip(a);
    if (archive_read_open_filename(a, zip.string().c_str(), 1 << 16) == ARCHIVE_OK)
    {
        archive_entry* e = nullptr;
        while (archive_read_next_header(a, &e) == ARCHIVE_OK)
        {
            const std::string name = archive_entry_pathname(e);
            if (!isMemory(name) || std::find(have.begin(), have.end(), name) != have.end()) continue;
            std::string data;
            std::vector<char> buf(1 << 16);
            la_ssize_t n = 0;
            while ((n = archive_read_data(a, buf.data(), buf.size())) > 0) data.append(buf.data(), size_t(n));
            if (n == 0) out[name] = std::move(data);
        }
    }
    archive_read_free(a);
    return out;
}

bool addEntry(archive* a, const std::string& name, const std::string& data)
{
    archive_entry* e = archive_entry_new();
    archive_entry_set_pathname(e, name.c_str());
    archive_entry_set_size(e, la_int64_t(data.size()));
    archive_entry_set_filetype(e, AE_IFREG);
    archive_entry_set_perm(e, 0644);
    archive_entry_set_mtime(e, std::time(nullptr), 0);
    bool ok = archive_write_header(a, e) == ARCHIVE_OK;
    if (ok && !data.empty()) ok = archive_write_data(a, data.data(), data.size()) == la_ssize_t(data.size());
    archive_entry_free(e);
    return ok;
}
}  // namespace

std::string SummaryJson(const About& about)
{
    const fs::path folder(about.folder);
    const std::string device = Read(folder / "device.txt");
    DeviceInfo::Fields f;
    std::istringstream in(device);
    std::string line;
    while (std::getline(in, line))
    {
        const size_t colon = line.find(": ");
        if (colon != std::string::npos) f.emplace_back(line.substr(0, colon), line.substr(colon + 2));
    }
    QJsonObject o;
    o["format"] = Format;
    o["kind"] = QString::fromStdString(about.kind);
    o["what"] = QString::fromStdString(ReportKind::Describe(about.kind));
    o["scene"] = QString::fromStdString(sceneOf(folder));
    o["app"] = DUOTONE_APP_VERSION;
    o["game"] = QString::fromStdString(Field(device, "game"));
    o["platform"] = ReportFiles::PlatformName();
    o["device"] = QString::fromStdString(DeviceInfo::OneLine(f));
    o["note"] = QString::fromStdString(ReportPrivacy::Scrub(cut(about.note, SummaryNoteMax), QDir::homePath().toStdString()));
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

std::string Make(const About& about, std::string& error)
{
    const fs::path folder(about.folder);
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) { error = "the report folder is gone"; return ""; }
    const std::string home = QDir::homePath().toStdString();

    // the parts the player and this start add
    const std::string note = cut(about.note, NoteMax);
    if (!note.empty()) ReportFiles::WriteWhole(folder / "note.txt", note);
    else fs::remove(folder / "note.txt", ec);
    if (!fs::exists(folder / "device.txt", ec))
        ReportFiles::WriteWhole(folder / "device.txt", DeviceInfo::Text(DeviceInfo::Collect(about.dataDir)));
    std::string version = Read(folder / "version.txt");
    if (version.find("fork:") == std::string::npos)
    {
        // a live report (or a dead run's, which knew only its app version): this build's
        if (version.empty()) version = std::string("app: ") + DUOTONE_APP_VERSION + "\n";
        version += std::string("fork: ") + DUOTONE_FORK_REV + "\n";
#ifdef IRON_RELEASE
        version += "build: player\n";
#else
        version += "build: developer\n";
#endif
        ReportFiles::WriteWhole(folder / "version.txt", version);
    }

    std::vector<std::string> names;
    for (const auto& e : fs::directory_iterator(folder, ec))
    {
        const std::string name = e.path().filename().string();
        if (!e.is_regular_file() || endsWith(name, ".duoreport") || endsWith(name, ".tmp")) continue;
        names.push_back(name);
    }
    const fs::path out = folder / (folder.filename().string() + ".duoreport");
    std::map<std::string, std::string> carried = earlierMemory(out, names);
    for (const auto& c : carried) names.push_back(c.first);
    std::sort(names.begin(), names.end());

    QJsonObject rj;
    rj["format"] = Format;
    rj["kind"] = QString::fromStdString(about.kind);
    rj["what"] = QString::fromStdString(ReportKind::Describe(about.kind));
    rj["detail"] = QString::fromStdString(ReportPrivacy::Scrub(detailOf(folder), home));
    rj["when"] = QString::fromStdString(ReportFiles::StampUtc());
    rj["scene"] = QString::fromStdString(sceneOf(folder));
    rj["app"] = DUOTONE_APP_VERSION;
    rj["fork"] = DUOTONE_FORK_REV;
    rj["game"] = QString::fromStdString(Field(Read(folder / "device.txt"), "game"));
    rj["platform"] = ReportFiles::PlatformName();
    QJsonArray files;
    for (const std::string& n : names) files.append(QString::fromStdString(n));
    rj["files"] = files;

    const fs::path tmp = folder / (folder.filename().string() + ".duoreport.tmp");
    archive* a = archive_write_new();
    archive_write_set_format_zip(a);
    archive_write_zip_set_compression_deflate(a);
    bool ok = archive_write_open_filename(a, tmp.string().c_str()) == ARCHIVE_OK;
    if (ok) ok = addEntry(a, "report.json", QJsonDocument(rj).toJson(QJsonDocument::Indented).toStdString());
    for (const std::string& n : names)
    {
        if (!ok) break;
        const auto c = carried.find(n);
        std::string data = c != carried.end() ? c->second : Read(folder / n);
        if (isText(n)) data = ReportPrivacy::Scrub(data, home);
        if (n.rfind("ram.", 0) == 0) ReportPrivacy::BlankFirmwareUser(data);
        ok = addEntry(a, n, data);
    }
    if (!ok) error = archive_error_string(a) ? archive_error_string(a) : "couldn't write the zip";
    if (archive_write_close(a) != ARCHIVE_OK && ok)
    {
        ok = false;
        error = archive_error_string(a) ? archive_error_string(a) : "couldn't finish the zip";
    }
    archive_write_free(a);
    if (!ok)
    {
        fs::remove(tmp, ec);
        return "";
    }
    fs::rename(tmp, out, ec);
    if (ec) { error = ec.message(); return ""; }
    // the zip holds the memory now: the raw dumps go (4-8 MB a folder; pick 6)
    for (const std::string& n : names)
        if (isMemory(n)) fs::remove(folder / n, ec);
    return out.string();
}
}  // namespace DuoReport
