#include "UiLook.h"

#include <atomic>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QStringList>

namespace UiLook
{
namespace
{
// The screens players see in the new look ("bag"; "bag:phone" on a phone). None yet
const QStringList Released;

std::atomic<bool> AnyOn{false};   // (For is asked in every paint: with nothing on it stops here)

struct Looks
{
    std::mutex mutex;
    QStringList on = Released;
    QString romFile;
    std::map<QString, std::unique_ptr<const RomArt>> art;   // by ROM file. A whole one stays for good: a screen may hold it
    int reads = 0;                                          // how often a ROM's file was read

    Looks()
    {
#ifndef IRON_RELEASE
        on += qEnvironmentVariable("IRON_UI_LOOK").split(',', Qt::SkipEmptyParts);
#endif
        AnyOn = !on.isEmpty();
    }
};

Looks& All()
{
    static Looks looks;
    return looks;
}

// Our own parts: beside the game in the repository, in the app's bundle for a player
QString OwnPictures(const QString& romFile)
{
    const QDir home(QFileInfo(romFile).absolutePath() + "/..");
    return home.filePath(home.exists("art/ui") ? "art/ui" : "assets/ui");
}

// Reads the file, once, on the thread that asked, and says in one line how it went
std::unique_ptr<const RomArt> Read(const QString& romFile)
{
    QElapsedTimer clock;
    clock.start();
    auto art = std::make_unique<const RomArt>(romFile, OwnPictures(romFile));
    const QJsonObject report = art->report(), missing = report["missing"].toObject();
    if (missing.isEmpty()) printf("Duotone: the new look: %d parts read in %d ms\n", report["parts"].toInt(), int(clock.elapsed()));
    else printf("Duotone: the new look stays off, %d parts aren't in this ROM as they should be: %s: %s\n", int(missing.size()),
                qPrintable(missing.begin().key()), qPrintable(missing.begin().value().toString()));
    return art;
}
}

void SetGame(const QString& romFile)
{
    Looks& l = All();
    std::lock_guard<std::mutex> lock(l.mutex);
    l.romFile = romFile;
    // (a file that couldn't be used is tried again when a game is loaded, not before)
    if (const auto old = l.art.find(romFile); old != l.art.end() && !old->second->whole()) l.art.erase(old);
}

const RomArt* For(const char* screen, bool phone)
{
    if (!AnyOn) return nullptr;
    Looks& l = All();
    std::lock_guard<std::mutex> lock(l.mutex);
    if (l.romFile.isEmpty() || !l.on.contains(QString(screen) + (phone ? ":phone" : ""))) return nullptr;
    auto& art = l.art[l.romFile];
    if (!art) { art = Read(l.romFile); l.reads++; }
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
    const auto art = l.art.find(l.romFile);
    QJsonObject o = art == l.art.end() ? QJsonObject() : art->second->report();
    o["on"] = QJsonArray::fromStringList(l.on);
    o["rom"] = l.romFile;
    o["reads"] = l.reads;   // (0 while nothing was ever on)
    return o;
}
}
