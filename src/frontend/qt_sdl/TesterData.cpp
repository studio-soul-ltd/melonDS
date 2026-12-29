/*
    Duotone: a tester's build's saves (GPL-3.0, same as melonDS). See TesterData.h.
*/
#include "TesterData.h"

#include <cstdio>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

namespace TesterData
{
namespace
{
// `from` as `to`, whole or not at all (a part of it only ever under another name)
bool CopyWhole(const QString& from, const QString& to)
{
    const QString part = to + ".copying";
    QFile::remove(part);
    if (QFile::copy(from, part) && QFileInfo(part).size() == QFileInfo(from).size()
        && (!QFile::exists(to) || QFile::remove(to)) && QFile::rename(part, to))
        return true;
    QFile::remove(part);
    return false;
}

// One slot's files; the save comes last: a slot with a save is a slot that came whole
bool CopySlot(const QDir& from, const QDir& to, const QString& save)
{
    const QString store = QFileInfo(save).completeBaseName() + ".pocket";
    for (const QString& name : {store, store + ".bak"})
        if (from.exists(name) && !CopyWhole(from.filePath(name), to.filePath(name))) return false;
    return CopyWhole(from.filePath(save), to.filePath(save));
}
}

int BringSaves(const QString& from, const QString& to)
{
    const QString note = to + "/saves-copied.txt";
    const QDir old(from + "/build"), now(to + "/build");
    if (QFile::exists(note)) return 0;
    const QStringList saves = old.entryList({"Duotone.sav", "Duotone.slot?.sav"}, QDir::Files, QDir::Name);
    if (saves.isEmpty() || !QDir().mkpath(now.path())) return 0;

    int came = 0;
    bool all = true;
    for (const QString& save : saves)
    {
        if (now.exists(save)) continue;
        if (CopySlot(old, now, save)) { came++; continue; }
        all = false;
        fprintf(stderr, "Duotone: %s wasn't copied from %s\n", save.toUtf8().constData(), old.path().toUtf8().constData());
    }
    QFile done(note);
    if (all && done.open(QIODevice::WriteOnly))
        done.write(("Copied from " + QDir::toNativeSeparators(old.path()) + ": " + QString::number(came) + " save(s).\n").toUtf8());
    return came;
}
}
