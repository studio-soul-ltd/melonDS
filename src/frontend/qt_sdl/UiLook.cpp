#include "UiLook.h"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QStringList>

namespace UiLook
{
namespace
{
// The screens players see in the new look ("bag"; "bag:phone" on a phone). None yet
const QStringList Released;

struct Looks
{
    std::mutex mutex;
    QStringList on;
    QString romFile;
    std::map<QString, std::unique_ptr<const RomArt>> read;   // by ROM file: never freed, a screen may hold one
};

std::atomic<bool> AnyOn{false};   // (For is asked in every paint: with nothing on it stops here)

Looks& All()
{
    static Looks looks;
    static const bool started = [] {
        looks.on = Released;
#ifndef IRON_RELEASE
        looks.on += qEnvironmentVariable("IRON_UI_LOOK").split(',', Qt::SkipEmptyParts);
#endif
        AnyOn = !looks.on.isEmpty();
        return true;
    }();
    (void)started;
    return looks;
}

// Our own parts: beside the game in the repository, in the app's bundle for a player
QString OwnPictures(const QString& romFile)
{
    const QDir home(QFileInfo(romFile).absolutePath() + "/..");
    return home.filePath(home.exists("art/ui") ? "art/ui" : "assets/ui");
}
}

void SetGame(const QString& romFile)
{
    Looks& l = All();
    std::lock_guard<std::mutex> lock(l.mutex);
    l.romFile = romFile;
}

const RomArt* For(const char* screen, bool phone)
{
    if (!AnyOn) return nullptr;
    Looks& l = All();
    std::lock_guard<std::mutex> lock(l.mutex);
    if (l.romFile.isEmpty() || !l.on.contains(QString(screen) + (phone ? ":phone" : ""))) return nullptr;
    auto& art = l.read[l.romFile];
    if (!art) art = std::make_unique<const RomArt>(l.romFile, OwnPictures(l.romFile));
    return art->whole() ? art.get() : nullptr;
}

void Switch(const QStringList& screens)
{
    Looks& l = All();
    std::lock_guard<std::mutex> lock(l.mutex);
    l.on = screens;
    AnyOn = !screens.isEmpty();
}

QJsonObject State()
{
    Looks& l = All();
    std::lock_guard<std::mutex> lock(l.mutex);
    const auto art = l.read.find(l.romFile);
    QJsonObject o = art == l.read.end() ? QJsonObject() : art->second->report();
    o["on"] = QJsonArray::fromStringList(l.on);
    o["rom"] = l.romFile;
    o["read"] = int(l.read.size());   // (0 while nothing was ever on)
    return o;
}
}
