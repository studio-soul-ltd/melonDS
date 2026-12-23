/*
    Duotone: the settings file on disk (SettingsFile.h).

    GPL-3.0, like melonDS.
*/
#include <chrono>
#include <optional>
#include <thread>

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include "toml/toml.hpp"

#include "Platform.h"
#include "SettingsFile.h"

using namespace melonDS;

#ifdef _WIN32
static constexpr int Tries = 5;
#else
static constexpr int Tries = 1;
#endif

// nullopt = it can't be read (not the same as empty)
static std::optional<QByteArray> ReadText(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
    QByteArray text = f.readAll();
    if (f.error() != QFileDevice::NoError) return std::nullopt;
    return text;
}

// A new file swapped in for the old one once it's complete: whatever stops the app or fills the
// disk, `path` holds all of the old text or all of the new.
static bool SwapIn(const QString& path, const QByteArray& text)
{
    QSaveFile f(path);
    f.setDirectWriteFallback(true);   // (a folder that takes no new files: written in place)
    return f.open(QIODevice::WriteOnly) && f.write(text) == text.size() && f.commit();
}

static bool MoveOver(const QString& from, const QString& to)
{
    QFile::remove(to);
    return QFile::rename(from, to);
}

SettingsFile::SettingsFile(const std::string& path)
    : Path(QString::fromStdString(path)), LastGood(Path + ".bak"), Damaged(Path + ".damaged")
{
    const QFileInfo info(Path);
    if (info.isSymLink()) Path = info.symLinkTarget();   // (the file is moved and swapped, never the link)
}

bool SettingsFile::Retry(const std::function<bool()>& once)
{
    for (int i = 1; ; i++)
    {
        if (once()) return true;
        if (i == Tries) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10 + 10 * i));
    }
}

bool SettingsFile::Parse(const QByteArray& text, toml::value& out)
{
    if (text.trimmed().isEmpty()) return false;
    try
    {
        out = toml::parse_str(text.toStdString());
        return out.is_table() && !out.as_table().empty();
    }
    catch (const std::exception& err)
    {
        Platform::Log(Platform::LogLevel::Error, "settings: can't be understood: %s\n", err.what());
        return false;
    }
}

SettingsFile::From SettingsFile::Read(toml::value& out, bool mayWrite)
{
    Unkept = false;
    if (!QFile::exists(Path)) return From::Nothing;

    std::optional<QByteArray> text;
    Retry([&] { text = ReadText(Path); return text.has_value(); });
    if (text && Parse(*text, out))
    {
        if (mayWrite && ReadText(LastGood) != text)
            Retry([&] { return SwapIn(LastGood, *text); });
        return From::File;
    }

    Unkept = !text || !text->trimmed().isEmpty();
    const auto lastGood = ReadText(LastGood);
    const bool found = lastGood && Parse(*lastGood, out);
    Platform::Log(Platform::LogLevel::Warn, "settings: the file %s: %s\n",
                  !text ? "can't be read" : Unkept ? "is damaged" : "is empty",
                  found ? "the last good settings are back" : "no last good settings, a fresh start");
    return found ? From::LastGood : From::Nothing;
}

bool SettingsFile::Write(const QByteArray& text)
{
    // (moved before the new file is made: Qt makes none beside a file it may not write. No Path: an
    // earlier try moved it and could neither swap nor move it back, so .damaged is the one to keep)
    if (Unkept && QFile::exists(Path) && !MoveOver(Path, Damaged)) return false;
    if (!SwapIn(Path, text))
    {
        if (Unkept) QFile::rename(Damaged, Path);
        return false;
    }
    Unkept = false;
    return true;
}
