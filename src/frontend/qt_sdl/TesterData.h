/*
    Duotone: a tester's build keeps its own data folder and starts with copies of the player's saves
    (GPL-3.0, same as melonDS).

    A tester's build (cmake -DDUOTONE_TESTER=ON, a player build given to a few people before a
    release) must not touch the installed Duotone's saves: a newer game's save can't always go back
    to an older one. So its data folder has another name (FolderName), and at its first start
    BringSaves copies the installed Duotone's save slots into it. The originals are only read.

    Computers only: an Android app can't read another app's folder (docs/RELEASE.md "Testers' builds").
*/
#ifndef TESTERDATA_H
#define TESTERDATA_H

#include <QString>
#include <QStringList>

namespace TesterData
{
#ifdef DUOTONE_TESTER
inline constexpr bool Tester = true;
#else
inline constexpr bool Tester = false;
#endif

inline constexpr const char* PlayerFolder = "Duotone";

// The player build's data folder's name, beside the system's other settings.
inline QString FolderName() { return QString::fromLatin1(Tester ? "Duotone Beta" : PlayerFolder); }

struct Brought
{
    int came = 0;
    QStringList failed;   // the saves that couldn't be copied
};

// Every save slot in `from`/build that `to`/build has no save for, with its Pocket Dimension store
// files, copied once: a note left in `to` (saves-copied.txt) ends it. Nothing in `from` is changed
// and no save in `to` is written over. A save whose write was cut off comes from its rescue
// (SaveFile.h). A slot that can't be copied whole, or that changed meanwhile (the installed Duotone
// is open), isn't left half there, and the next start tries it again.
Brought BringSaves(const QString& from, const QString& to);
}

#endif
