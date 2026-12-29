/*
    Duotone: a tester's build's saves (TesterData.cpp), on folders the test makes (GPL-3.0, same as melonDS).
*/
#include "../TesterData.h"

#include <cstdio>
#include <QDir>
#include <QFile>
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
    int bring() const { return TesterData::BringSaves(from, to); }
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
    TriesAgain();
    printf("%d failed\n", failed);
    return failed ? 1 : 0;
}
