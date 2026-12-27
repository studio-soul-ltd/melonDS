/*
    Duotone: the player's save file on the disk, the unit tests (SaveFile.h, SaveManager.h, SaveNews.h,
    SaveCloseBox.h; Duotone docs/SAVE_BLOCK.md "The file itself").

        duotone-savefile-tests                  in a temporary folder
        duotone-savefile-tests --full DIR       DIR is on a small disk this may fill up (nothing else on it)
        (Duotone: make emulator-savefile-test, tools/debug/save_file_disks.py)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cstdio>
#include <vector>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#ifdef _WIN32
#include <windows.h>
#endif

#include "Platform.h"
#include "SaveCloseBox.h"
#include "SaveFile.h"
#include "SaveManager.h"
#include "SaveNews.h"

static QString g_app;   // Duotone's own folder, the test's

namespace melonDS::Platform
{
void Log(LogLevel, const char*, ...) {}
FileHandle* OpenFile(const std::string&, FileMode) { return nullptr; }
u64 FileLength(FileHandle*) { return 0; }
u64 FileRead(void*, u64, u64, FileHandle*) { return 0; }
bool CloseFile(FileHandle*) { return true; }
std::string GetLocalFilePath(const std::string& name) { return (g_app + "/" + QString::fromStdString(name)).toStdString(); }
}

namespace
{
int checks = 0, failed = 0;
void check(bool ok, const char* what)
{
    checks++;
    if (!ok) { failed++; printf("  FAIL %s\n", what); }
}

const int Size = 512 * 1024;
using Trouble = SaveManager::Trouble;

QByteArray bytesOf(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
void put(const QString& path, const QByteArray& b)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(b) != b.size()) printf("  the test couldn't write %s\n", qPrintable(path));
}
int rescues() { return int(QDir(SaveManager::RescueFolder()).entryList(QDir::Files).size()); }

// A file that can be written but not replaced: a folder that takes no new file (Unix), a file another
// program holds open (Windows)
class NotReplaceable
{
public:
    NotReplaceable(const QString& file) : path(file), folder(QFileInfo(file).absolutePath())
    {
#ifdef _WIN32
        held = CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(file).utf16()), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
#else
        QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner);
#endif
    }
    ~NotReplaceable()
    {
#ifdef _WIN32
        CloseHandle(held);
#else
        QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
#endif
    }
private:
    QString path, folder;
#ifdef _WIN32
    HANDLE held;
#endif
};

void safeWay(const QString& sav)
{
    QString why;
    check(SaveFile::Write(sav, QByteArray(Size, 'a'), SaveManager::RescueFolder(), why) == SaveFile::Result::Safe, "a new file");
    check(SaveFile::Write(sav, QByteArray(Size, 'b'), SaveManager::RescueFolder(), why) == SaveFile::Result::Safe && why.isEmpty(), "over an old one");
    check(bytesOf(sav) == QByteArray(Size, 'b'), "holds the new save");
    check(rescues() == 0, "the safe way needs no rescue");
}

void inPlace(const QString& sav)
{
    const QByteArray before(Size, 'o'), after(Size, 'n'), later(Size, 'l');
    put(sav, before);
    QString why;
    {
        const NotReplaceable no(sav);
        check(SaveFile::Write(sav, after, SaveManager::RescueFolder(), why) == SaveFile::Result::InPlace, "written in place");
        check(bytesOf(sav) == after && rescues() == 0, "in place: the new save, and the rescue went");
        put(sav, before);

        // cut off at the start, in the middle, before the end: the rescue has all of it
        for (const qint64 at : {qint64(0), qint64(1), qint64(Size / 2), qint64(Size - 1)})
        {
            SaveFile::CutInPlaceAt = at;
            check(SaveFile::Write(sav, after, SaveManager::RescueFolder(), why) == SaveFile::Result::CantWrite, "cut off: not written");
            SaveFile::CutInPlaceAt = -1;
            check(bytesOf(sav).size() == Size, "cut off: never shorter");
            check(rescues() == 1, "cut off: the rescue is there");
            check(SaveFile::FinishAll(SaveManager::RescueFolder()) == 1, "cut off: completed at the next start");
            check(bytesOf(sav) == after && rescues() == 0, "cut off: the new save after all");
            put(sav, before);
        }

        // cut off, then cut off again with a newer save
        SaveFile::CutInPlaceAt = Size / 2;
        SaveFile::Write(sav, after, SaveManager::RescueFolder(), why);
        SaveFile::CutInPlaceAt = Size / 4;
        SaveFile::Write(sav, later, SaveManager::RescueFolder(), why);
        SaveFile::CutInPlaceAt = -1;
        check(SaveFile::Finish(sav, SaveManager::RescueFolder()) && bytesOf(sav) == later, "cut off twice: the newest save");

        // something else wrote the file since: it stays
        put(sav, before);
        SaveFile::CutInPlaceAt = Size / 2;
        SaveFile::Write(sav, after, SaveManager::RescueFolder(), why);
        SaveFile::CutInPlaceAt = -1;
        put(sav, QByteArray(Size, 'x'));
        check(!SaveFile::Finish(sav, SaveManager::RescueFolder()) && bytesOf(sav) == QByteArray(Size, 'x') && rescues() == 0, "another's save isn't touched");

        // no room for a rescue: the file isn't touched
        put(sav, before);
        put(g_app + "/blocked", "a file where the folder would be");
        check(SaveFile::Write(sav, after, g_app + "/blocked", why) == SaveFile::Result::CantWrite && bytesOf(sav) == before, "no rescue, no write");
    }
    // a rescue that isn't whole says nothing
    put(SaveFile::RescueOf(sav, SaveManager::RescueFolder()), "half a rescue");
    check(!SaveFile::Finish(sav, SaveManager::RescueFolder()) && bytesOf(sav) == before && rescues() == 0, "a broken rescue is dropped");
    // a rescue, then a safe write of a newer save: the older one never comes back
    {
        const NotReplaceable no(sav);
        SaveFile::CutInPlaceAt = 9;
        SaveFile::Write(sav, after, SaveManager::RescueFolder(), why);
        SaveFile::CutInPlaceAt = -1;
    }
    check(SaveFile::Write(sav, later, SaveManager::RescueFolder(), why) == SaveFile::Result::Safe && rescues() == 0, "a newer save ends the rescue");
}

void news()
{
    SaveNews n;
    check(!n.frame(Trouble::Fine, 0), "nothing to say");
    const auto first = n.frame(Trouble::NoRoom, 1);
    check(first && first->line.contains("disk is full"), "said at once, with why");
    check(!n.frame(Trouble::NoRoom, 60), "not every frame");
    check(n.frame(Trouble::NoRoom, 1 + SaveNews::AgainAfter).has_value(), "said again while it lasts");
    check(n.frame(Trouble::CantWrite, 130).has_value(), "another reason is news");
    const auto good = n.frame(Trouble::Fine, 140);
    check(good && good->title == "GAME SAVED", "and when it is written");
    check(!n.frame(Trouble::Fine, 1000), "once");
    n.frame(Trouble::NoRoom, 1001);
    n.forget();
    check(!n.frame(Trouble::Fine, 1002), "another save: nothing about the one before");
}

// A disk that says it is full part of the way (any system: SaveFile::FullAt)
void saidFull(const QString& sav)
{
    const QByteArray before(Size, 'o'), after(Size, 'n');
    put(sav, before);
    const QString there = SaveManager::RescueFolder();
    QString why;
    for (const qint64 at : {qint64(0), qint64(4096), qint64(Size - 1)})
    {
        SaveFile::FullAt = at;
        check(SaveFile::Write(sav, after, there, why) == SaveFile::Result::NoRoom && bytesOf(sav) == before && rescues() == 0, "full: the old save isn't touched");
    }
    SaveManager m(sav.toStdString());
    std::vector<melonDS::u8> now(after.begin(), after.end());
    check(!m.FlushNow(now.data(), Size) && m.trouble() == Trouble::NoRoom && m.Pending(), "full: said so, still to write");
    SaveFile::FullAt = -1;
    for (int i = 0; i < 60 && m.trouble() != Trouble::Fine; i++) QThread::msleep(100);
    check(m.trouble() == Trouble::Fine && bytesOf(sav) == after, "room again: written by itself");
}

// The saves' folder changes to one that has a save, before the game wrote anything
void nothingToWrite(const QString& dir)
{
    const QString here = dir + "/here.sav", there = dir + "/there.sav";
    put(here, QByteArray(Size, 'h'));
    put(there, QByteArray(Size, 't'));
    {
        SaveManager m(here.toStdString());
        m.SetPath(there.toStdString(), false);
        m.CheckFlush();
        check(m.FlushLast() && m.trouble() == Trouble::Fine, "nothing written yet: all is well");
    }
    check(bytesOf(here) == QByteArray(Size, 'h') && bytesOf(there) == QByteArray(Size, 't'), "nothing written yet: both saves as they were");
    QString why;
    check(SaveFile::Write(there, QByteArray(), SaveManager::RescueFolder(), why) == SaveFile::Result::CantWrite && bytesOf(there).size() == Size, "no empty save is ever written");
}

// Presses `button` of the box that is up
void press(const QString& button)
{
    QTimer::singleShot(50, [button] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        check(box != nullptr, "the box is up");
        if (!box) return;
        for (QAbstractButton* b : box->buttons())
            if (b->text() == button) { b->click(); return; }
        check(false, "the box has the button");
        box->close();
    });
}

void closing()
{
    int tries = 0;
    check(SaveCloseBox::MayClose(nullptr, [&] { tries++; return Trouble::Fine; }) && tries == 1, "written: no question");
    press("Close anyway");
    check(SaveCloseBox::MayClose(nullptr, [] { return Trouble::NoRoom; }), "close anyway");
    press("Keep playing");
    check(!SaveCloseBox::MayClose(nullptr, [] { return Trouble::NoRoom; }), "keep playing");
    tries = 0;
    press("Try again");
    check(SaveCloseBox::MayClose(nullptr, [&] { return ++tries < 2 ? Trouble::NoRoom : Trouble::Fine; }) && tries == 2, "try again, and it is written");
}

// On a real small disk: filled up while the game plays, then room again
void fullDisk(const QString& dir)
{
    const QByteArray before(Size, 'o'), after(Size, 'n');
    const QString fill = dir + "/fill";
    for (const qint64 left : {qint64(0), qint64(4096), qint64(Size / 2)})
        for (const bool rescueThere : {false, true})   // Duotone's folder on the full disk too, or on another
        {
            const QString sav = dir + "/game.sav";
            QTemporaryDir other;
            g_app = rescueThere ? other.path() : dir + "/app";
            QDir().mkpath(g_app);
            put(sav, before);
            {
                QFile f(fill);
                if (!f.open(QIODevice::WriteOnly | QIODevice::Unbuffered)) check(false, "the test's filler");
                for (const int step : {65536, 4096, 512})
                    while (f.write(QByteArray(step, 'x')) == step) {}
                f.resize(std::max<qint64>(0, f.size() - left));
            }
            printf("  %lld bytes free, the rescue %s\n", (long long)QStorageInfo(dir).bytesAvailable(), rescueThere ? "elsewhere" : "on the same disk");
            {
                SaveManager m(sav.toStdString());
                std::vector<melonDS::u8> now(after.begin(), after.end());
                check(!m.FlushNow(now.data(), Size), "full: not written");
                check(m.trouble() == Trouble::NoRoom, "full: said to be full");
                check(bytesOf(sav) == before, "full: the old save is whole");
                check(m.Pending(), "full: still to write");
                check(!m.FlushLast(), "full: not at the end either");
                check(bytesOf(sav) == before, "full: whole after the end's try too");
                check(QDir(dir).entryList({"game.sav*"}, QDir::Files).size() == 1, "full: the unfinished new files are gone");
                check(rescues() == (rescueThere ? 1 : 0), "full: a whole rescue or none, no unfinished one");
                QFile::remove(fill);
                // (the file system may take a moment to give the room back: tried until then, as the game does)
                for (int i = 0; i < 100 && m.trouble() != Trouble::Fine; i++) QThread::msleep(100);
                check(m.trouble() == Trouble::Fine && !m.Pending(), "room again: written by itself");
                check(bytesOf(sav) == after, "room again: the new save");
            }
            check(rescues() == 0, "room again: no rescue left");
            QFile::remove(sav);
        }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const QStringList args = app.arguments();
    QTemporaryDir own;
    g_app = own.path() + "/app";
    QDir().mkpath(g_app);
    if (args.size() == 3 && args[1] == "--full") fullDisk(args[2]);
    else
    {
        QDir().mkpath(own.path() + "/saves");
        safeWay(own.path() + "/saves/safe.sav");
        inPlace(own.path() + "/saves/place.sav");
        saidFull(own.path() + "/saves/full.sav");
        nothingToWrite(own.path() + "/saves");
        news();
        closing();
    }
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
