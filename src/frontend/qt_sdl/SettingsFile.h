/*
    Duotone: the settings file on disk (Config.cpp keeps the settings themselves; Duotone
    docs/EMULATOR_PLATFORM.md "The settings file"). Three files, side by side:
      melonDS.toml           the settings
      melonDS.toml.bak       the last ones that loaded
      melonDS.toml.damaged   a file that couldn't be read or understood, moved here by the first save

    GPL-3.0, like melonDS.
*/
#ifndef SETTINGSFILE_H
#define SETTINGSFILE_H

#include <functional>
#include <string>

#include <QByteArray>
#include <QString>

#include "toml/toml11/types.hpp"

// Not for several threads at once: Config.cpp holds SaveLock around every call.
class SettingsFile
{
public:
    enum class From { File, LastGood, Nothing };

    SettingsFile() = default;
    explicit SettingsFile(const std::string& path);

    // The settings in the file. A file that's empty, damaged or can't be read: the last good ones.
    // No file (a first start, or the player deleted it to start afresh): Nothing, whatever .bak
    // holds. mayWrite: a good file is copied to .bak.
    From Read(toml::value& out, bool mayWrite);

    // One try to write `text`, whole or not at all: a new file swapped in for the old one. What
    // Read couldn't use is moved to .damaged first; as long as it can't be, nothing is written.
    bool Write(const QByteArray& text);

    // The settings in a text: false when there are none in it (empty, or not TOML).
    static bool Parse(const QByteArray& text, toml::value& out);

    // Runs `once` until it's true, at most 5 times in about 0.15 s. Windows refuses to open or swap a
    // file while another program (a virus scanner, a backup) holds it; elsewhere it's one try.
    static bool Retry(const std::function<bool()>& once);

private:
    QString Path, LastGood, Damaged;
    bool Unkept = false;   // Path holds something Read couldn't use and that isn't in .damaged yet
};

#endif // SETTINGSFILE_H
