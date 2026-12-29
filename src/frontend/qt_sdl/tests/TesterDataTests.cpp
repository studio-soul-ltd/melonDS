/*
    Duotone: a tester's build's saves (TesterData.cpp), on folders the test makes (GPL-3.0, same as melonDS).
*/
#include "../SaveFile.h"
#include "../TesterData.h"

#include <cstdio>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

namespace
{
int failed = 0;

void Check(const char* what, bool ok)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) failed++;
}

void Put(const QString& path, const QByteArray& bytes)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()) Check("the test's own file is written", false);
}

QByteArray Get(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

struct Folders
{
    QTemporaryDir dir;
    QString from = dir.path() + "/Duotone", to = dir.path() + "/Duotone Beta";
    Folders() { QDir().mkpath(from + "/build"); QDir().mkpath(to); }
    QString old(const char* name) const { return from + "/build/" + name; }
    QString now(const char* name) const { return to + "/build/" + name; }
    int bring() const { return TesterData::BringSaves(from, to).came; }
};

void Comes()
{
    Folders f;
    Put(f.old("Duotone.sav"), "one");
    Put(f.old("Duotone.pocket"), "store one");
    Put(f.old("Duotone.pocket.bak"), "backup one");
    Put(f.old("Duotone.slot3.sav"), "three");
    Put(f.old("Duotone.slot2.sav.deleted-2026"), "gone");
    Put(f.old("Duotone.nds"), "the game");
    Check("two slots come", f.bring() == 2);
    Check("the save, its store and the store's backup", Get(f.now("Duotone.sav")) == "one"
        && Get(f.now("Duotone.pocket")) == "store one" && Get(f.now("Duotone.pocket.bak")) == "backup one");
    Check("a slot without a store", Get(f.now("Duotone.slot3.sav")) == "three" && !QFile::exists(f.now("Duotone.slot3.pocket")));
    Check("only saves: no game, no deleted save", QDir(f.to + "/build").entryList(QDir::Files).size() == 4);
    Check("the originals are as they were", Get(f.old("Duotone.sav")) == "one" && QDir(f.from + "/build").entryList(QDir::Files).size() == 6);
}

void Once()
{
    Folders f;
    Put(f.old("Duotone.sav"), "one");
    f.bring();
    QFile::remove(f.now("Duotone.sav"));
    Put(f.old("Duotone.slot2.sav"), "two");
    Check("a second start copies nothing, a deleted save stays deleted", f.bring() == 0
        && !QFile::exists(f.now("Duotone.sav")) && !QFile::exists(f.now("Duotone.slot2.sav")));
}

void KeepsTheTesters()
{
    Folders f;
    QDir().mkpath(f.to + "/build");
    Put(f.now("Duotone.sav"), "played in the beta");
    Put(f.old("Duotone.sav"), "one");
    Put(f.old("Duotone.pocket"), "store one");
    Put(f.old("Duotone.slot2.sav"), "two");
    Check("a save already there is kept, the others come", f.bring() == 1 && Get(f.now("Duotone.sav")) == "played in the beta"
        && !QFile::exists(f.now("Duotone.pocket")) && Get(f.now("Duotone.slot2.sav")) == "two");
}

void NothingYet()
{
    Folders f;
    Check("no saves: nothing comes", f.bring() == 0);
    Put(f.old("Duotone.sav"), "one");
    Check("saves that are there later still come", f.bring() == 1);
}

// The installed Duotone's save was cut off in the middle: its rescue has the good one
void TakesTheRescue()
{
    Folders f;
    Put(f.old("Duotone.sav"), "old save");
    QFile::setPermissions(f.from + "/build", QFile::ReadOwner | QFile::ExeOwner);   // (no new file: written in place)
    SaveFile::CutInPlaceAt = 3;
    QString why;
    const QString rescues = f.from + "/save_rescue";
    const auto wrote = SaveFile(f.old("Duotone.sav"), rescues).write("new save", why);
    SaveFile::CutInPlaceAt = -1;
    QFile::setPermissions(f.from + "/build", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QByteArray torn = Get(f.old("Duotone.sav"));
    Check("(the save is torn, its rescue waits)", !SaveFile::Written(wrote) && QDir(rescues).entryList({"*.rescue"}).size() == 1);
    Check("a torn save comes from its rescue", f.bring() == 1 && Get(f.now("Duotone.sav")) == "new save");
    Check("the torn one and its rescue are as they were", Get(f.old("Duotone.sav")) == torn && QDir(rescues).entryList({"*.rescue"}).size() == 1);
}

void NoRoom()
{
    Folders f;
    Put(f.old("Duotone.sav"), "a longer save");
    Put(f.old("Duotone.pocket"), "store");
    SaveFile::FullAt = 6;   // (the store fits, the save doesn't)
    const TesterData::Brought b = TesterData::BringSaves(f.from, f.to);
    SaveFile::FullAt = -1;
    Check("a full disk: the save is named, its store isn't left alone", b.came == 0 && b.failed == QStringList{"Duotone.sav"}
        && QDir(f.to + "/build").entryList(QDir::Files).isEmpty());
    Check("with room again it comes", f.bring() == 1 && Get(f.now("Duotone.sav")) == "a longer save");
}

void EmptyFiles()
{
    Folders f;
    Put(f.old("Duotone.sav"), "one");
    Put(f.old("Duotone.pocket.bak"), "");
    Put(f.old("Duotone.slot2.sav"), "");
    const TesterData::Brought b = TesterData::BringSaves(f.from, f.to);
    Check("an empty store holds no save back, an empty save is no failure", b.came == 1 && b.failed.isEmpty()
        && Get(f.now("Duotone.sav")) == "one" && !QFile::exists(f.now("Duotone.pocket.bak")) && !QFile::exists(f.now("Duotone.slot2.sav")));
}

void ReadOnly()
{
    Folders f;
    Put(f.old("Duotone.sav"), "one");
    QFile::setPermissions(f.old("Duotone.sav"), QFile::ReadOwner);
    Check("a read-only save's copy can be saved to", f.bring() == 1 && QFileInfo(f.now("Duotone.sav")).isWritable());
}

void TriesAgain()
{
    Folders f;
    Put(f.old("Duotone.sav"), "one");
    Put(f.old("Duotone.pocket"), "store one");
    QDir().mkpath(f.now("Duotone.pocket/in the way"));   // (a folder: the store's file can't take its name)
    Check("a store that can't come: no save without it", f.bring() == 0 && !QFile::exists(f.now("Duotone.sav")));
    QDir(f.now("Duotone.pocket")).removeRecursively();
    Check("the next start brings it whole", f.bring() == 1 && Get(f.now("Duotone.pocket")) == "store one");
}
}

int main()
{
    Comes();
    Once();
    KeepsTheTesters();
    NothingYet();
    TakesTheRescue();
    NoRoom();
    EmptyFiles();
    ReadOnly();
    TriesAgain();
    printf("%d failed\n", failed);
    return failed ? 1 : 0;
}
