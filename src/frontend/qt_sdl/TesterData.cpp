/*
    Duotone: a tester's build's saves (GPL-3.0, same as melonDS). See TesterData.h.
*/
#include "TesterData.h"
#include "DuoStrings.h"
#include "SaveFile.h"
#include "duo_engine.h"

#include <cstdio>
#include <optional>
#include <vector>

#include <QDir>
#include <QFile>

namespace TesterData
{
namespace
{
struct Copy
{
    QString name;
    QByteArray bytes;
    bool operator==(const Copy& o) const { return name == o.name && bytes == o.bytes; }
};
using Slot = std::vector<Copy>;

QString Rescues(const QString& folder) { return folder + "/save_rescue"; }

// A slot's files as they are now, the save last. nullopt: one of them can't be read
std::optional<Slot> Read(const QString& from, const QString& save)
{
    const QDir build(from + "/build");
    QStringList names = QString::fromUtf8(DuoTake(duo_pocket_store_names(save.toUtf8().constData()))).split('\n', Qt::SkipEmptyParts);
    names.append(save);

    Slot slot;
    for (const QString& name : names)
    {
        QFile file(build.filePath(name));
        if (name != save && !file.exists()) continue;
        if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
        const QByteArray bytes = file.readAll();
        if (file.error() != QFileDevice::NoError) return std::nullopt;
        if (name != save && bytes.isEmpty()) continue;   // (a store with nothing in it is no store)
        slot.push_back({name, bytes});
    }
    if (const auto newer = SaveFile(build.filePath(save), Rescues(from)).waiting()) slot.back().bytes = *newer;
    return slot;
}

// The save comes last, once the installed Duotone is seen not to have saved in the middle: a slot with a
// save is a slot that came whole
bool CopySlot(const Slot& slot, const QString& from, const QString& to)
{
    const QDir build(to + "/build");
    const QString& save = slot.back().name;
    QStringList put;
    bool whole = true;
    for (const Copy& copy : slot)
    {
        QString why;
        // (SaveFile: a new file, on the disk before it has its name)
        whole = (copy.name != save || Read(from, save) == slot)
            && SaveFile::Written(SaveFile(build.filePath(copy.name), Rescues(to)).write(copy.bytes, why));
        if (!whole) break;
        put.append(copy.name);
    }
    if (whole) return true;
    for (const QString& name : put) QFile::remove(build.filePath(name));
    return false;
}
}

Brought BringSaves(const QString& from, const QString& to)
{
    const QString note = to + "/saves-copied.txt";
    const QDir old(from + "/build"), now(to + "/build");
    if (QFile::exists(note)) return {};
    const QStringList saves = old.entryList({"Duotone.sav", "Duotone.slot?.sav"}, QDir::Files, QDir::Name);
    if (saves.isEmpty()) return {};
    if (!QDir().mkpath(now.path())) return {0, saves};

    Brought brought;
    for (const QString& save : saves)
    {
        if (now.exists(save)) continue;
        const std::optional<Slot> slot = Read(from, save);
        if (slot && slot->back().bytes.isEmpty()) continue;   // (an empty file: there is no game to bring)
        if (slot && CopySlot(*slot, from, to)) brought.came++;
        else brought.failed.append(save);
    }
    QFile done(note);
    if (brought.failed.isEmpty() && done.open(QIODevice::WriteOnly))
        done.write(("Copied from " + QDir::toNativeSeparators(old.path()) + ": " + QString::number(brought.came) + " save(s).\n").toUtf8());
    return brought;
}
}
