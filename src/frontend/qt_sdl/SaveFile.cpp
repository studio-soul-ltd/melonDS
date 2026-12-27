/*
    Duotone: the player's save file on the disk (SaveFile.h).
*/
#include "SaveFile.h"

#include <algorithm>
#include <cerrno>
#include <optional>

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStorageInfo>
#include <QThread>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

std::atomic<qint64> SaveFile::CutInPlaceAt {-1};
std::atomic<qint64> SaveFile::FullAt {-1};

namespace
{
using SaveFile::Result;

const quint32 RescueMagic = 0x44554F52;   // "DUOR"
const char* const RescueEnding = ".rescue";

struct Rescue
{
    QString path;
    QByteArray before, after;
};

// A write to this file's folder just failed for want of room: the disk is full, or the player's share of it is
bool noRoomFor(const QString& path, qint64 bytes)
{
#ifndef _WIN32
    if (errno == ENOSPC || errno == EDQUOT) return true;
#endif
    const QStorageInfo disk(QFileInfo(path).absolutePath());
    return disk.isValid() && disk.isReady() && disk.bytesAvailable() < bytes;
}

bool toTheDisk(QFile& f)
{
    if (!f.flush()) return false;
#ifdef _WIN32
    return _commit(f.handle()) == 0;
#else
    return fsync(f.handle()) == 0;
#endif
}

std::optional<QByteArray> bytesOf(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
    QByteArray b = f.readAll();
    if (f.error() != QFileDevice::NoError) return std::nullopt;
    return b;
}

// A new file beside `path`, whole and on the disk, then renamed over it. `replaceRefused`: it was
// written, only the last step wasn't allowed; `noNewFile`: the folder takes none
struct Safe
{
    bool done = false, noRoom = false, noNewFile = false, replaceRefused = false;
    QString why;
};
Safe writeSafe(const QString& path, const QByteArray& data)
{
    Safe s;
    QSaveFile f(path);
    errno = 0;
    if (!f.open(QIODevice::WriteOnly))
    {
        s.noRoom = noRoomFor(path, data.size());
        s.noNewFile = !s.noRoom;
    }
    else
    {
        const qint64 full = SaveFile::FullAt;
        const bool whole = f.write(full < 0 ? data : data.left(full)) == data.size() && f.flush();
        if (!whole) s.noRoom = full >= 0 || noRoomFor(path, data.size());
        s.done = whole && f.commit();
        s.replaceRefused = whole && !s.done && f.error() == QFileDevice::RenameError;
    }
    if (!s.done) s.why = f.errorString();
    return s;
}

bool writeRescue(const Rescue& r, const QString& file, QString& why)
{
    QByteArray body, whole;
    QDataStream inside(&body, QIODevice::WriteOnly);
    inside << r.path << r.before << r.after;
    QDataStream out(&whole, QIODevice::WriteOnly);
    out << RescueMagic << QCryptographicHash::hash(body, QCryptographicHash::Sha256) << body;
    if (!QDir().mkpath(QFileInfo(file).absolutePath()))
    {
        why = "no folder for a rescue";
        return false;
    }
    const Safe s = writeSafe(file, whole);
    why = s.why;
    if (!s.done) return false;
    if (bytesOf(file) == whole) return true;
    why = "the rescue doesn't read back";
    return false;
}

std::optional<Rescue> readRescue(const QString& file)
{
    const std::optional<QByteArray> whole = bytesOf(file);
    if (!whole) return std::nullopt;
    QDataStream in(*whole);
    quint32 magic = 0;
    QByteArray hash, body;
    in >> magic >> hash >> body;
    if (in.status() != QDataStream::Ok || magic != RescueMagic
        || hash != QCryptographicHash::hash(body, QCryptographicHash::Sha256))
        return std::nullopt;
    Rescue r;
    QDataStream inside(body);
    inside >> r.path >> r.before >> r.after;
    return r;
}

// The new bytes over the old ones: the file is never emptied first, and only cut or grown to its length
// once they are there
bool writeOver(const QString& path, const QByteArray& data, QString& why)
{
    {
        QFile f(path);
        const qint64 cut = SaveFile::CutInPlaceAt;
        const bool all = f.open(QIODevice::ReadWrite) && f.write(cut < 0 ? data : data.left(cut)) == (cut < 0 ? data.size() : cut)
                         && toTheDisk(f) && cut < 0 && (f.size() == data.size() || f.resize(data.size())) && toTheDisk(f);
        if (!all)
        {
            why = f.errorString();
            return false;
        }
    }
    if (bytesOf(path) == data) return true;
    why = "it doesn't read back";
    return false;
}

// Every byte is the old save's or the new one's: a write from one to the other, begun or not
bool isBetween(const QByteArray& now, const Rescue& r)
{
    if (now.size() < std::min(r.before.size(), r.after.size()) || now.size() > std::max(r.before.size(), r.after.size())) return false;
    for (qsizetype i = 0; i < now.size(); i++)
        if (!(i < r.before.size() && now[i] == r.before[i]) && !(i < r.after.size() && now[i] == r.after[i])) return false;
    return true;
}

bool finish(const QString& file)
{
    const std::optional<Rescue> r = readRescue(file);
    if (!r)
    {
        QFile::remove(file);   // (never whole, so nothing was written over)
        return false;
    }
    const std::optional<QByteArray> now = bytesOf(r->path);
    if (!now) return false;   // (a disk that isn't there today: another time)
    QString why;
    const bool ours = *now != r->after && isBetween(*now, *r);
    if (ours)
    {
        const Safe s = writeSafe(r->path, r->after);
        if (!s.done && (!(s.noNewFile || s.replaceRefused) || !writeOver(r->path, r->after, why))) return false;   // (another time)
    }
    QFile::remove(file);
    return ours;
}
}

QString SaveFile::RescueOf(const QString& path, const QString& rescueFolder)
{
    const QByteArray name = QFileInfo(path).absoluteFilePath().toUtf8();
    return QDir(rescueFolder).filePath(QCryptographicHash::hash(name, QCryptographicHash::Sha1).toHex() + RescueEnding);
}

Result SaveFile::Write(const QString& path, const QByteArray& data, const QString& rescueFolder, QString& why)
{
    const QString rescue = RescueOf(path, rescueFolder);
    Safe s;
    for (int i = 0; i < 3; i++)
    {
        // on Windows the rename is refused while another program has the file open (a scanner, a sync tool,
        // a test tool reading it): it is usually gone in a moment
        if (i) QThread::msleep(20);
        s = writeSafe(path, data);
        if (!s.replaceRefused) break;
    }
    why = s.why;
    if (s.done)
    {
        QFile::remove(rescue);   // (an older write in place's: this save is newer)
        return Result::Safe;
    }
    const Result failed = s.noRoom ? Result::NoRoom : Result::CantWrite;
    const std::optional<QByteArray> before = bytesOf(path);
    if (!before) return failed;   // (no old save to lose, and nothing a rescue could complete)

    // The new save goes into a rescue whatever is wrong: Duotone's folder may be on another disk
    const Rescue r {QFileInfo(path).absoluteFilePath(), *before, data};
    QString problem;
    const std::optional<Rescue> earlier = readRescue(rescue);
    if (!(earlier && earlier->before == r.before && earlier->after == r.after) && !writeRescue(r, rescue, problem))
    {
        why += "; no rescue: " + problem;
        return failed;
    }
    if (!s.noNewFile && !s.replaceRefused) return failed;
    if (!writeOver(path, data, problem))
    {
        why += "; in place: " + problem;
        return failed;
    }
    QFile::remove(rescue);
    return Result::InPlace;
}

bool SaveFile::Finish(const QString& path, const QString& rescueFolder)
{
    const QString file = RescueOf(path, rescueFolder);
    return QFile::exists(file) && finish(file);
}

int SaveFile::FinishAll(const QString& rescueFolder)
{
    int done = 0;
    const QDir folder(rescueFolder);
    for (const QString& name : folder.entryList({QString("*") + RescueEnding}, QDir::Files)) done += finish(folder.filePath(name));
    return done;
}
