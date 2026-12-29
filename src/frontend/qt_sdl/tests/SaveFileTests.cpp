/*
    Duotone: the player's save file on the disk, the unit tests (SaveFile.h, SaveManager.h, SaveNews.h,
    SaveQuestion.h; Duotone docs/SAVE_BLOCK.md "The file itself").

        duotone-savefile-tests                  in a temporary folder
        duotone-savefile-tests --full DIR       DIR is on a small disk this may fill up (nothing else on it)
        (Duotone: make emulator-savefile-test, tools/debug/save_file_disks.py)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cerrno>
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
#include "SaveQuestion.h"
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
// A save whose player has played this long
QByteArray played(int hours, int minutes)
{
    QByteArray save(Size, 0);
    save[0x19404] = 'A';
    save[0x19424] = char(hours);
    save[0x19426] = char(minutes);
    return save;
}
int rescues() { return int(QDir(SaveManager::RescueFolder()).entryList({"*.rescue"}, QDir::Files).size()); }
QStringList keptAside() { return QDir(SaveManager::RescueFolder()).entryList({"*.kept-*"}, QDir::Files); }
void clearRescues()
{
    QDir(SaveManager::RescueFolder()).removeRecursively();
    QDir().mkpath(SaveManager::RescueFolder());
}

using Result = SaveFile::Result;
using Left = SaveFile::Left;
// One write, or one end of a write, by a Duotone that then goes
Result writeOnce(const QString& sav, const QByteArray& data, QString& why) { return SaveFile(sav, SaveManager::RescueFolder()).write(data, why); }
SaveFile::Finished finishOnce(const QString& sav) { return SaveFile(sav, SaveManager::RescueFolder()).finish(); }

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
    check(writeOnce(sav, QByteArray(Size, 'a'), why) == Result::Safe, "a new file");
    check(writeOnce(sav, QByteArray(Size, 'b'), why) == Result::Safe && why.isEmpty(), "over an old one");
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
        check(writeOnce(sav, after, why) == Result::InPlace, "written in place");
        check(bytesOf(sav) == after && rescues() == 0, "in place: the new save, and the rescue went");
        put(sav, before);

        // cut off at the start, in the middle, before the end: the rescue has all of it
        for (const qint64 at : {qint64(0), qint64(1), qint64(Size / 2), qint64(Size - 1)})
        {
            SaveFile::CutInPlaceAt = at;
            check(writeOnce(sav, after, why) == Result::CantWrite, "cut off: not written");
            SaveFile::CutInPlaceAt = -1;
            check(bytesOf(sav).size() == Size, "cut off: never shorter");
            check(rescues() == 1, "cut off: the rescue is there");
            check(SaveFile::FinishAll(SaveManager::RescueFolder()) == 1, "cut off: completed at the next start");
            check(bytesOf(sav) == after && rescues() == 0, "cut off: the new save after all");
            put(sav, before);
        }

        // cut off, then cut off again with a newer save
        {
            SaveFile run(sav, SaveManager::RescueFolder());
            SaveFile::CutInPlaceAt = Size / 2;
            run.write(after, why);
            SaveFile::CutInPlaceAt = Size / 4;
            run.write(later, why);
            SaveFile::CutInPlaceAt = -1;
        }
        check(keptAside().isEmpty(), "cut off twice in one run: its own rescue is replaced, not kept");
        check(finishOnce(sav).left == Left::Completed && bytesOf(sav) == later, "cut off twice: the newest save");

        // something else wrote the file since: it stays
        put(sav, before);
        SaveFile::CutInPlaceAt = Size / 2;
        writeOnce(sav, after, why);
        SaveFile::CutInPlaceAt = -1;
        put(sav, QByteArray(Size, 'x'));
        check(finishOnce(sav).left != Left::Completed && bytesOf(sav) == QByteArray(Size, 'x') && rescues() == 0, "another's save isn't touched");
        check(keptAside().size() == 2 && bytesOf(SaveManager::RescueFolder() + "/place.sav.kept-1.sav") == after, "... and the rescue's is kept, to import");
        check(SaveFile::TakeAside().name == "place.sav.kept-1.sav" && SaveFile::TakeAside().name.isEmpty(), "... and said, once");
        clearRescues();

        // no room for a rescue: the file isn't touched
        put(sav, before);
        put(g_app + "/blocked", "a file where the folder would be");
        check(SaveFile(sav, g_app + "/blocked").write(after, why) == Result::CantWrite && bytesOf(sav) == before, "no rescue, no write");
    }
    // a rescue that isn't whole says nothing
    put(SaveFile(sav, SaveManager::RescueFolder()).rescue(), "half a rescue");
    check(finishOnce(sav).left != Left::Completed && bytesOf(sav) == before && rescues() == 0, "a broken rescue is dropped");
    // a rescue, then a safe write of a newer save: the older one never comes back
    {
        const NotReplaceable no(sav);
        SaveFile::CutInPlaceAt = 9;
        writeOnce(sav, after, why);
        SaveFile::CutInPlaceAt = -1;
    }
    check(writeOnce(sav, later, why) == Result::Safe && rescues() == 0, "a newer save ends the rescue");
}

void news()
{
    SaveNews n;
    check(!n.frame(1, Trouble::Fine, 0), "nothing to say");
    const auto first = n.frame(1, Trouble::NoRoom, 1);
    check(first && first->line.contains("disk is full"), "said at once, with why");
    check(!n.frame(1, Trouble::NoRoom, 60), "not every frame");
    check(n.frame(1, Trouble::NoRoom, 1 + SaveNews::AgainAfter).has_value(), "said again while it lasts");
    const auto cant = n.frame(1, Trouble::CantWrite, 130);
    check(cant && cant->title == "NOT SAVED YET" && cant->line.contains("read-only"), "another reason is news");
    const auto good = n.frame(1, Trouble::Fine, 140);
    check(good && good->title == "GAME SAVED", "and when it is written");
    check(!n.frame(1, Trouble::Fine, 1000), "once");
    n.frame(1, Trouble::NoRoom, 1001);
    check(!n.frame(2, Trouble::Fine, 1002), "another save: nothing about the one before");
    check(n.frame(3, Trouble::NoRoom, 1003).has_value() && n.frame(4, Trouble::NoRoom, 1004).has_value(), "another save that waits is said at once");

    n.aside({});
    check(!n.asideNote(true, 2000), "nothing put aside");
    n.aside({"game.sav.kept-1.sav", played(12, 31), played(12, 31)});
    check(!n.asideNote(false, 2000), "a save put aside: not said where nobody sees it");
    n.frame(4, Trouble::NoRoom, 2001);
    check(!n.asideNote(true, 2002), "... nor over another note");
    const auto kept = n.asideNote(true, 2001 + SaveNews::Apart);
    check(kept && kept->line.contains("game.sav.kept-1.sav") && kept->line.contains("import") && !kept->line.contains("is older"), "... then with its name");
    check(!n.asideNote(true, 3000), "... once");
    n.aside({"game.sav.kept-2.sav", played(12, 31), played(13, 5)});
    const auto old = n.asideNote(true, 3000);
    check(old && old->line.contains("It is older than your save file: 12:31 played, not 13:05. "), "an older save put aside: said to be older");
    n.aside({"game.sav.kept-3.sav", played(13, 5), played(12, 31)});
    const auto newer = n.asideNote(true, 4000);
    check(newer && !newer->line.contains("is older"), "... a newer one isn't");
    n.aside({"game.sav.kept-4", {}, played(13, 5)});
    const auto unread = n.asideNote(true, 5000);
    check(unread && !unread->line.contains("is older") && !unread->line.contains("import"), "... nor one nobody can read");

    check(SaveNews::OnSaveScreen({}, Trouble::Fine).line.isEmpty(), "the Save screen: nothing");
    check(SaveNews::OnSaveScreen({}, Trouble::CantWrite).detail.contains("read-only"), "the Save screen: the file, with why");
    const SaveNews::Words both = SaveNews::OnSaveScreen({"Waiting", "a box"}, Trouble::NoRoom);
    check(both.line == "Waiting" && !both.file, "the Save screen: the Pocket Dimension first");
    check(SaveNews::OnSaveScreen({}, Trouble::NoRoom).file, "... and it knows the file's words from the Pocket's");
}

// A disk that says it is full part of the way (any system: SaveFile::FullAt)
void saidFull(const QString& sav)
{
    const QByteArray before(Size, 'o'), after(Size, 'n');
    put(sav, before);
    QString why;
    for (const qint64 at : {qint64(0), qint64(4096), qint64(Size - 1)})
    {
        SaveFile::FullAt = at;
        check(writeOnce(sav, after, why) == Result::NoRoom && bytesOf(sav) == before && rescues() == 0, "full: the old save isn't touched");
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
    check(writeOnce(there, QByteArray(), why) == Result::CantWrite && bytesOf(there).size() == Size, "no empty save is ever written");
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

void questions()
{
    using SaveQuestion::Doing;
    using SaveQuestion::MayGo;
    int tries = 0;
    check(MayGo(nullptr, Doing::CloseDuotone, [&] { tries++; return Trouble::Fine; }) && tries == 1, "written: no question");
    press("Close anyway");
    check(MayGo(nullptr, Doing::CloseDuotone, [] { return Trouble::NoRoom; }), "close anyway");
    press("Close anyway");
    check(MayGo(nullptr, Doing::CloseWindow, [] { return Trouble::CantWrite; }), "one window: close anyway");
    press("Open anyway");
    check(MayGo(nullptr, Doing::OpenGame, [] { return Trouble::NoRoom; }), "open anyway");
    press("Take it out anyway");
    check(MayGo(nullptr, Doing::TakeCartOut, [] { return Trouble::NoRoom; }), "take it out anyway");
    press("Keep playing");
    check(!MayGo(nullptr, Doing::CloseDuotone, [] { return Trouble::NoRoom; }), "keep playing");
    tries = 0;
    press("Try again");
    check(MayGo(nullptr, Doing::CloseDuotone, [&] { return ++tries < 2 ? Trouble::NoRoom : Trouble::Fine; }) && tries == 2, "try again, and it is written");
    // closed again while the question is up (a signal, the system ending the session)
    bool second = true;
    QTimer::singleShot(20, [&] { second = MayGo(nullptr, Doing::CloseDuotone, [] { return Trouble::Fine; }); });
    press("Keep playing");
    check(!MayGo(nullptr, Doing::CloseDuotone, [] { return Trouble::NoRoom; }) && !second, "one question at a time");
}

// The newer save is whole in its rescue and the save's disk stays full: nothing of it is lost, whatever comes
void waitsOn(const QString& sav)
{
    const QByteArray a(Size, 'a'), b(Size, 'b'), c(Size, 'c');
    QString why;
    const auto start = [&]
    {
        clearRescues();
        put(sav, a);
        SaveFile::RescuesFine = true;
        SaveFile::FullAt = 100;
        check(writeOnce(sav, b, why) == Result::NoRoom && rescues() == 1, "full: the new save is in its rescue");
    };

    start();
    check(SaveFile::FinishAll(SaveManager::RescueFolder()) == 0 && rescues() == 1, "the next start, still full: the rescue stays");
    const SaveFile::Finished f = finishOnce(sav);
    check(f.left == Left::Waiting && f.newer == b && rescues() == 1, "the load gets the newer save");
    {
        SaveManager m(sav.toStdString());
        m.Resume(f.newer);
        check(m.trouble() == Trouble::NoRoom && m.Pending(), "gone on from it: it waits, and that is said");
        SaveFile::FullAt = -1;
        check(m.FlushLast(), "room again");
    }
    check(bytesOf(sav) == b && rescues() == 0 && keptAside().isEmpty(), "... it is in the file, nothing is left over");

    // a run that goes on from the file instead (it never read the rescue) keeps it aside, written or not
    start();
    check(writeOnce(sav, c, why) == Result::NoRoom, "another save, still full");
    check(rescues() == 1 && bytesOf(SaveManager::RescueFolder() + "/" + QFileInfo(sav).fileName() + ".kept-1.sav") == b, "... the rescue before is kept aside");
    start();
    SaveFile::FullAt = -1;
    check(writeOnce(sav, c, why) == Result::Safe && bytesOf(sav) == c, "another save, written");
    check(rescues() == 0 && bytesOf(SaveManager::RescueFolder() + "/" + QFileInfo(sav).fileName() + ".kept-1.sav") == b, "... the rescue before is kept aside too");
    SaveFile::RescuesFine = false;
    const SaveFile::Aside told = SaveFile::TakeAside();
    check(told.name.endsWith(".kept-1.sav") && told.save == b && told.file == c, "... and the player hears of both saves");

    // the start screen shows the save the game would go on from
    start();
    check(SaveFile(sav, SaveManager::RescueFolder()).waiting() == b && rescues() == 1 && bytesOf(sav) == a, "the start screen: the newer save, nothing touched");
    put(sav, a.left(1000));
    check(!SaveFile(sav, SaveManager::RescueFolder()).waiting(), "... not where the file has another save");
    SaveFile::RescuesFine = false;

    // the firmware's settings: kept too, but the player isn't told to import them over a game
    start();
    check(rescues() == 1, "a rescue");
    {
        QDir(SaveManager::RescueFolder()).removeRecursively();
        put(sav, a);
        SaveFile::FullAt = 100;
        SaveFile::RescuesFine = true;
        check(SaveFile(sav, SaveManager::RescueFolder(), SaveFile::Kind::Other).write(b, why) == Result::NoRoom, "settings on a full disk");
        check(SaveFile(sav, SaveManager::RescueFolder(), SaveFile::Kind::Other).write(c, why) == Result::NoRoom, "... and others after a reset");
        check(keptAside() == QStringList {QFileInfo(sav).fileName() + ".kept-1"} && SaveFile::TakeAside().name.isEmpty(), "... the first are kept, with nothing to import and nothing said");
    }

    // the save was cut short by something else: neither save, and the rescue has the only whole ones
    start();
    SaveFile::FullAt = -1;
    put(sav, a.left(1000));
    check(finishOnce(sav).left == Left::Aside && bytesOf(sav).size() == 1000 && keptAside().size() == 2, "a cut save: left alone, the rescue kept aside");
    start();
    SaveFile::FullAt = -1;
    put(sav, QByteArray());
    check(finishOnce(sav).left == Left::Completed && bytesOf(sav) == b, "an emptied save: the newer one");
    SaveFile::RescuesFine = false;
    SaveFile::TakeAside();
    clearRescues();
}

// Can't be opened while this lives
class Unreadable
{
public:
    explicit Unreadable(const QString& file) : path(file)
    {
#ifdef _WIN32
        held = CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(file).utf16()), GENERIC_READ, FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
#else
        QFile::setPermissions(path, QFile::Permissions());
#endif
    }
    ~Unreadable()
    {
#ifdef _WIN32
        CloseHandle(held);
#else
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
#endif
    }
private:
    QString path;
#ifdef _WIN32
    HANDLE held;
#endif
};

void cantRead(const QString& sav)
{
    const QByteArray a(Size, 'a'), b(Size, 'b');
    QString why;
    clearRescues();
    put(sav, a);
    SaveFile::RescuesFine = true;
    SaveFile::FullAt = 100;
    writeOnce(sav, b, why);
    {
        const Unreadable no(SaveFile(sav, SaveManager::RescueFolder()).rescue());
        check(finishOnce(sav).left == Left::NotNow && rescues() == 1, "a rescue that can't be read just now stays");
    }
    check(finishOnce(sav).newer == b, "... and is read another time");
    clearRescues();
    {
        const Unreadable no(sav);
        check(!SaveFile::Written(writeOnce(sav, b, why)) && rescues() == 1, "the old save can't be read: the new one still gets a rescue");
    }
    SaveFile::FullAt = -1;
    check(finishOnce(sav).left == Left::Aside && bytesOf(sav) == a, "... which is never put over it");
    SaveFile::RescuesFine = false;
    SaveFile::TakeAside();
    clearRescues();
}

// The disk takes the bytes and says at the flush that it doesn't have them
void flushFails(const QString& sav)
{
    const QByteArray a(Size, 'a'), b(Size, 'b');
    QString why;
    put(sav, a);
    SaveFile::FlushError = EIO;
    check(writeOnce(sav, b, why) == Result::CantWrite && bytesOf(sav) == a, "a disk that fails at the flush: not written, the old save whole");
    SaveFile::FlushError = ENOSPC;
    check(writeOnce(sav, b, why) == Result::NoRoom && bytesOf(sav) == a, "... full, it says only then");
    check(QFileInfo(sav).dir().entryList({QFileInfo(sav).fileName() + ".*"}, QDir::Files).isEmpty(), "... no unfinished file");
    SaveFile::FlushError = 0;
    check(writeOnce(sav, b, why) == Result::Safe && bytesOf(sav) == b, "... and a disk that is well again");
}

// Another Duotone has the rescue (its lock): this one leaves it and the save alone
void twoDuotones(const QString& sav)
{
    const QByteArray a(Size, 'a'), b(Size, 'b'), c(Size, 'c');
    QString why;
    clearRescues();
    put(sav, a);
    SaveFile::RescuesFine = true;
    SaveFile::FullAt = 100;
    {
        SaveFile first(sav, SaveManager::RescueFolder());
        first.write(b, why);
        SaveFile::FullAt = -1;
        check(SaveFile::FinishAll(SaveManager::RescueFolder()) == 0 && bytesOf(sav) == a, "another starts: the first's save is the first's");
        check(finishOnce(sav).left == Left::NotNow && rescues() == 1, "... at a load too");
        check(first.write(c, why) == Result::Safe && bytesOf(sav) == c && rescues() == 0, "the first writes its newer save");
        check(SaveFile::FinishAll(SaveManager::RescueFolder()) == 0 && bytesOf(sav) == c, "... and it stays");
        SaveFile::FullAt = 100;
        first.write(b, why);
    }
    SaveFile::FullAt = -1;
    check(SaveFile::FinishAll(SaveManager::RescueFolder()) == 1 && bytesOf(sav) == b, "the first is gone: completed");
    SaveFile::RescuesFine = false;
}

// A save that is a link: its own disk and folder count, and it stays a link
void throughALink(const QString& dir)
{
    const QString sav = dir + "/real.sav", link = dir + "/link.sav";
    put(sav, QByteArray(Size, 'a'));
    if (!QFile::link(sav, link) || !QFileInfo(link).isSymLink()) return;   // (Windows: a shortcut, no link)
    QString why;
    check(writeOnce(link, QByteArray(Size, 'b'), why) == Result::Safe && bytesOf(sav) == QByteArray(Size, 'b') && QFileInfo(link).isSymLink(), "through a link");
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
#ifndef _WIN32   // (the static Qt there has the Windows platform only)
    qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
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
        questions();
        waitsOn(own.path() + "/saves/waits.sav");
        cantRead(own.path() + "/saves/read.sav");
        flushFails(own.path() + "/saves/flush.sav");
        twoDuotones(own.path() + "/saves/two.sav");
        throughALink(own.path() + "/saves");
    }
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
