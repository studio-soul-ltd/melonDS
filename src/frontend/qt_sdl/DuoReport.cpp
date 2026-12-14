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
#include <fstream>
#include <sstream>
#include <vector>

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include "CrashGuard.h"
#include "DeviceInfo.h"

namespace fs = std::filesystem;

namespace DuoReport
{
namespace
{
std::string readFile(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void writeFile(const fs::path& p, const std::string& text)
{
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
}

// "key: value" -> value ("" when missing)
std::string field(const std::string& text, const std::string& key)
{
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
        if (line.compare(0, key.size() + 1, key + ":") == 0)
        {
            std::string v = line.substr(key.size() + 1);
            while (!v.empty() && v.front() == ' ') v.erase(v.begin());
            while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
            return v;
        }
    return "";
}

bool isText(const std::string& name)
{
    for (const char* ext : {".txt", ".log", ".json"})
    {
        const size_t n = std::strlen(ext);
        if (name.size() >= n && name.compare(name.size() - n, n, ext) == 0) return true;
    }
    return name == "terminated" || name == "background";
}

// `s` cut to `max` bytes without splitting a UTF-8 character
std::string cut(const std::string& s, size_t max)
{
    if (s.size() <= max) return s;
    size_t n = max;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) n--;
    return s.substr(0, n);
}

const char* platformName()
{
#if defined(__ANDROID__)
    return "android";
#elif defined(__APPLE__)
    return "mac";
#elif defined(_WIN32)
    return "windows";
#else
    return "linux";
#endif
}

// What happened, in more words than the kind: the report's own detail line, else the crash's.
std::string detailOf(const fs::path& folder)
{
    const std::string sum = readFile(folder / "summary.txt");
    std::string d = field(sum, "detail");
    const std::string crashWhat = field(readFile(folder / "crash.txt"), "what");
    if (!crashWhat.empty()) d += " (" + crashWhat + ")";
    const std::string exitReason = field(readFile(folder / "exit-info.txt"), "reason");
    if (!exitReason.empty()) d += " (Android: " + exitReason + ")";
    return d;
}

std::string sceneOf(const fs::path& folder)
{
    std::string s = field(readFile(folder / "summary.txt"), "scene");
    if (s.empty()) s = field(readFile(folder / "crash.txt"), "scene");
    if (s.empty()) s = field(readFile(folder / "freeze.txt"), "scene");
    return s;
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

std::string Scrub(const std::string& text, const std::string& home)
{
    QString s = QString::fromUtf8(text.data(), int(text.size()));
    if (home.size() > 3)
    {
        const QString h = QString::fromStdString(home);
        s.replace(h, "~");
        s.replace(QDir::toNativeSeparators(h), "~");
    }
    static const QRegularExpression homes(R"((/Users/|/home/)[^/\s"']+|[A-Za-z]:\\Users\\[^\\\s"']+)");
    s.replace(homes, "~");
    static const QRegularExpression v4(R"((?<![\d.])(?:25[0-5]|2[0-4]\d|1?\d?\d)(?:\.(?:25[0-5]|2[0-4]\d|1?\d?\d)){3}(?![\d.]))");
    s.replace(v4, "<address>");
    // IPv6 (and MAC addresses): hex groups and colons; a time (22:33:48) is left alone
    static const QRegularExpression v6(R"((?<![\w:.])[0-9A-Fa-f]{1,4}:(?:[0-9A-Fa-f]{0,4}:){1,6}[0-9A-Fa-f]{0,4}(?![\w:]))");
    static const QRegularExpression hexLetter("[A-Fa-f]");
    QString out;
    qsizetype at = 0;
    for (auto it = v6.globalMatch(s); it.hasNext();)
    {
        const QRegularExpressionMatch m = it.next();
        const QString t = m.captured();
        const qsizetype colons = t.count(':');
        if (!(t.contains("::") || colons >= 5 || t.contains(hexLetter))) continue;
        out += s.mid(at, m.capturedStart() - at) + "<address>";
        at = m.capturedEnd();
    }
    out += s.mid(at);
    const QByteArray u = out.toUtf8();
    return std::string(u.constData(), size_t(u.size()));
}

std::string SummaryJson(const About& about)
{
    const fs::path folder(about.folder);
    const std::string device = readFile(folder / "device.txt");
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
    o["what"] = QString::fromStdString(CrashGuard::Describe(about.kind));
    o["scene"] = QString::fromStdString(sceneOf(folder));
    o["app"] = DUOTONE_APP_VERSION;
    o["game"] = QString::fromStdString(field(device, "game"));
    o["platform"] = platformName();
    o["device"] = QString::fromStdString(DeviceInfo::OneLine(f));
    o["note"] = QString::fromStdString(Scrub(cut(about.note, SummaryNoteMax), QDir::homePath().toStdString()));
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
    if (!note.empty()) writeFile(folder / "note.txt", note);
    else fs::remove(folder / "note.txt", ec);
    if (!fs::exists(folder / "device.txt", ec)) writeFile(folder / "device.txt", DeviceInfo::Text(DeviceInfo::Collect(about.dataDir)));
    std::string version = readFile(folder / "version.txt");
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
        writeFile(folder / "version.txt", version);
    }

    std::vector<std::string> names;
    for (const auto& e : fs::directory_iterator(folder, ec))
    {
        const std::string name = e.path().filename().string();
        if (!e.is_regular_file() || name.size() > 10 && name.compare(name.size() - 10, 10, ".duoreport") == 0) continue;
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".tmp") == 0) continue;
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());

    QJsonObject rj;
    rj["format"] = Format;
    rj["kind"] = QString::fromStdString(about.kind);
    rj["what"] = QString::fromStdString(CrashGuard::Describe(about.kind));
    rj["detail"] = QString::fromStdString(Scrub(detailOf(folder), home));
    char when[32];
    std::time_t t = std::time(nullptr);
    std::strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&t));
    rj["when"] = when;
    rj["scene"] = QString::fromStdString(sceneOf(folder));
    rj["app"] = DUOTONE_APP_VERSION;
    rj["fork"] = DUOTONE_FORK_REV;
    rj["game"] = QString::fromStdString(field(readFile(folder / "device.txt"), "game"));
    rj["platform"] = platformName();
    QJsonArray files;
    for (const std::string& n : names) files.append(QString::fromStdString(n));
    rj["files"] = files;

    const fs::path out = folder / (folder.filename().string() + ".duoreport");
    const fs::path tmp = folder / (folder.filename().string() + ".duoreport.tmp");
    archive* a = archive_write_new();
    archive_write_set_format_zip(a);
    archive_write_zip_set_compression_deflate(a);
    bool ok = archive_write_open_filename(a, tmp.string().c_str()) == ARCHIVE_OK;
    if (ok) ok = addEntry(a, "report.json", QJsonDocument(rj).toJson(QJsonDocument::Indented).toStdString());
    for (const std::string& n : names)
    {
        if (!ok) break;
        std::string data = readFile(folder / n);
        if (isText(n)) data = Scrub(data, home);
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
    return out.string();
}
}  // namespace DuoReport
