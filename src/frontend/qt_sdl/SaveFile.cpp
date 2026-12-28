/*
    Duotone: the player's save file on the disk (SaveFile.h).
*/
#include "SaveFile.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <optional>
#include <utility>

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QSaveFile>
#include <QStorageInfo>
#include <QThread>

#ifdef _WIN32
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

std::atomic<qint64> SaveFile::CutInPlaceAt {-1};
std::atomic<qint64> SaveFile::FullAt {-1};
std::atomic<int> SaveFile::FlushError {0};
std::atomic<bool> SaveFile::RescuesFine {false};

namespace
{
const quint32 RescueMagic = 0x44554F52;   // "DUOR"
const char* const RescueEnding = ".rescue";
const char* const KeptMark = ".kept-";

struct Rescue
{
    QString path;
    QByteArray before, after;   // (before: empty when the old save couldn't be read)
    SaveFile::Kind kind = SaveFile::Kind::Other;
};

QMutex g_asideLock;
SaveFile::Aside g_aside;

// The file itself where `path` is a link: its folder and disk are the ones written to
QString realPath(const QString& path)
{
    const QFileInfo f(path);
    return f.isSymLink() ? f.symLinkTarget() : path;
}

bool saysNoRoom(int error)
{
#ifdef _WIN32
    return error == ENOSPC;
#else
    return error == ENOSPC || error == EDQUOT;
#endif
}

// A write to this file's folder just failed for want of room: the disk is full, or the player's share of it is
bool noRoomFor(const QString& path, qint64 bytes)
{
    if (saysNoRoom(errno)) return true;
    const QStorageInfo disk(QFileInfo(realPath(path)).absolutePath());
    return disk.isValid() && disk.isReady() && disk.bytesAvailable() < bytes;
}

// 0: `handle`'s bytes are on the disk, as far as the system can say; else its error. Some network drives and
// file systems can't flush at all: they say so, and that is no error
int flushed(int handle)
{
    errno = 0;
#ifdef _WIN32
    const bool ok = _commit(handle) == 0;
#elif defined(__APPLE__)
    // (fsync alone leaves the bytes in the drive's own memory)
    const bool ok = fcntl(handle, F_FULLFSYNC) == 0 || fsync(handle) == 0;
#else
    const bool ok = fsync(handle) == 0;
#endif
    const int error = ok ? 0 : errno;
    return error == EINVAL || error == ENOTSUP || error == ENOSYS ? 0 : error;
}

// The rename in `path`'s folder is on the disk too
bool renameOnDisk(const QString& path)
{
#ifdef _WIN32
    // (Windows flushes no folder; flushing the file also writes the file system's log up to its rename)
    QFile f(path);
    return f.open(QIODevice::ReadWrite) && flushed(f.handle()) == 0;
#else
    const int folder = open(QFile::encodeName(QFileInfo(realPath(path)).absolutePath()).constData(), O_RDONLY | O_CLOEXEC);
    if (folder < 0) return true;   // (a folder that can't be opened can't be flushed: the system's own time)
    const int error = flushed(folder);
    close(folder);
    return error == 0;
#endif
}

// nullopt: it couldn't be read just now (`missing`: it isn't there at all)
std::optional<QByteArray> bytesOf(const QString& path, bool* missing = nullptr)
{
    if (missing) *missing = false;
    for (int i = 0; i < 3; i++)
    {
        if (i) QThread::msleep(20);   // (another program has it for a moment)
        QFile f(path);
        if (f.open(QIODevice::ReadOnly))
        {
            QByteArray b = f.readAll();
            if (f.error() == QFileDevice::NoError) return b;
        }
        else if (!QFileInfo::exists(path))
        {
            if (missing) *missing = true;
            break;
        }
    }
    return std::nullopt;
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
    const bool real = SaveFile::RescuesFine && (path.endsWith(RescueEnding) || path.contains(KeptMark));   // (tests)
    const qint64 full = real ? -1 : SaveFile::FullAt.load();
    Safe s;
    QSaveFile f(path);
    errno = 0;
    if (!f.open(QIODevice::WriteOnly))
    {
        s.noRoom = noRoomFor(path, data.size());
        s.noNewFile = !s.noRoom;
        s.why = f.errorString();
        return s;
    }
    if (f.write(full < 0 ? data : data.left(full)) != data.size() || !f.flush())
    {
        s.noRoom = full >= 0 || noRoomFor(path, data.size());
        s.why = f.errorString();
        return s;
    }
    // before the rename, not left to commit(), which goes on when the disk says no
    int error = flushed(f.handle());
    if (const int pretend = SaveFile::FlushError; pretend && !real) error = pretend;
    if (error)
    {
        s.noRoom = saysNoRoom(error);
        s.why = QString("the disk didn't take it: ") + strerror(error);
        return s;
    }
    s.done = f.commit();
    s.replaceRefused = !s.done && f.error() == QFileDevice::RenameError;
    if (!s.done) s.why = f.errorString();
    return s;
}

bool writeRescue(const Rescue& r, const QString& file, QString& why)
{
    QByteArray body, whole;
    QDataStream inside(&body, QIODevice::WriteOnly);
    inside << r.path << r.before << r.after << r.kind;
    QDataStream out(&whole, QIODevice::WriteOnly);
    out << RescueMagic << QCryptographicHash::hash(body, QCryptographicHash::Sha256) << body;
    const Safe s = writeSafe(file, whole);
    why = s.why;
    if (!s.done) return false;
    if (bytesOf(file) != whole) why = "the rescue doesn't read back";
    else if (!renameOnDisk(file)) why = "the disk didn't take the rescue";
    else return true;
    return false;
}

// `damaged`: read in full, and not a whole rescue
struct Read
{
    std::optional<Rescue> rescue;
    bool damaged = false;
};
Read readRescue(const QString& file)
{
    const std::optional<QByteArray> whole = bytesOf(file);
    if (!whole) return {};
    QDataStream in(*whole);
    quint32 magic = 0;
    QByteArray hash, body;
    in >> magic >> hash >> body;
    if (in.status() != QDataStream::Ok || magic != RescueMagic
        || hash != QCryptographicHash::hash(body, QCryptographicHash::Sha256))
        return {std::nullopt, true};
    Rescue r;
    QDataStream inside(body);
    inside >> r.path >> r.before >> r.after >> r.kind;
    return {r, false};
}

// The new bytes over the old ones: the file is never emptied first, and only cut or grown to its length
// once they are there
bool writeOver(const QString& path, const QByteArray& data, QString& why)
{
    {
        QFile f(path);
        const qint64 cut = SaveFile::CutInPlaceAt;
        const auto onDisk = [&f] { return f.flush() && flushed(f.handle()) == 0; };
        const bool all = f.open(QIODevice::ReadWrite) && f.write(cut < 0 ? data : data.left(cut)) == (cut < 0 ? data.size() : cut)
                         && onDisk() && cut < 0 && (f.size() == data.size() || f.resize(data.size())) && onDisk();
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

// Every byte is the old save's or the new one's: a write from one to the other, begun or not. (An empty file
// holds no save of anybody's)
bool isBetween(const QByteArray& now, const Rescue& r)
{
    if (now.isEmpty()) return true;
    if (now.size() < std::min(r.before.size(), r.after.size()) || now.size() > std::max(r.before.size(), r.after.size())) return false;
    for (qsizetype i = 0; i < now.size(); i++)
        if (!(i < r.before.size() && now[i] == r.before[i]) && !(i < r.after.size() && now[i] == r.after[i])) return false;
    return true;
}

// The rescue `file` under a name nothing here writes to; a game's newer save as a file the player can import too,
// and the player hears of it (`holds`: the save the file has instead). False: it is still where it was
bool putAside(const QString& file, const std::optional<Rescue>& r, SaveFile::Kind kind, const QByteArray& holds)
{
    const QFileInfo at(file);
    const QString name = r ? QFileInfo(r->path).fileName() : at.completeBaseName();
    QString kept;
    for (int n = 1; kept.isEmpty() || QFileInfo::exists(kept) || QFileInfo::exists(kept + ".sav"); n++)
        kept = at.dir().filePath(name + KeptMark + QString::number(n));
    if (!QFile::rename(file, kept)) return false;
    if (kind != SaveFile::Kind::Game) return true;
    if (r && writeSafe(kept + ".sav", r->after).done) kept += ".sav";
    const QMutexLocker hold(&g_asideLock);
    g_aside = {QFileInfo(kept).fileName(), r ? r->after : QByteArray(), QByteArray(holds.constData(), holds.size())};
    return true;
}
}

SaveFile::SaveFile(const QString& path, const QString& rescueFolder, Kind kind) : path(QFileInfo(path).absoluteFilePath()), kind(kind)
{
    rescueFile = QDir(rescueFolder).filePath(QCryptographicHash::hash(this->path.toUtf8(), QCryptographicHash::Sha1).toHex() + RescueEnding);
}

SaveFile::SaveFile(const QString& rescueFile) : rescueFile(rescueFile) {}

SaveFile::Aside SaveFile::TakeAside()
{
    const QMutexLocker hold(&g_asideLock);
    return std::exchange(g_aside, {});
}

// (the lock's own file stays: taken away, two Duotones could each hold a lock of that name)
SaveFile::Locked SaveFile::lockRescue()
{
    if (lock.held()) return Locked::Yes;
    const std::filesystem::path file = QFileInfo(rescueFile + ".lock").filesystemAbsoluteFilePath();
    const RunLock::Result r = lock.tryLock(file);
    return r == RunLock::Result::Taken ? Locked::Yes : r == RunLock::Result::Held ? Locked::Other : Locked::CantTell;
}

void SaveFile::dropRescue()
{
    // (the file with its save is safely there first: they may be on two disks)
    if (!renameOnDisk(path) || !QFile::remove(rescueFile)) return;   // (next time)
    own = false;
    lock.release();
}

SaveFile::Result SaveFile::write(const QByteArray& data, QString& why)
{
    if (data.isEmpty())
    {
        why = "there is no save to write";
        return Result::CantWrite;
    }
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

    const bool rescueThere = QFileInfo::exists(rescueFile);
    if (s.done && !rescueThere) return Result::Safe;
    const Result failed = s.noRoom ? Result::NoRoom : Result::CantWrite;
    QDir().mkpath(QFileInfo(rescueFile).absolutePath());
    if (lockRescue() == Locked::Other)
    {
        why += "; no rescue: another Duotone has this save's";
        return s.done ? Result::Safe : failed;
    }
    const Read earlier = rescueThere ? readRescue(rescueFile) : Read();
    // a rescue this run neither wrote nor went on from: another save's only copy, perhaps
    const bool foreign = rescueThere && !own && !earlier.damaged && !(earlier.rescue && earlier.rescue->after == data);
    if (foreign && !putAside(rescueFile, earlier.rescue, kind, data))
    {
        why += "; no rescue: an older one can't be put aside";
        return s.done ? Result::Safe : failed;
    }
    if (s.done)
    {
        dropRescue();   // (this save is newer)
        return Result::Safe;
    }

    bool missing = false;
    const std::optional<QByteArray> before = bytesOf(path, &missing);
    if (missing) return failed;   // (no old save to lose, and nothing a rescue could complete)

    // The new save goes into a rescue whatever is wrong: Duotone's folder may be on another disk
    const Rescue r {path, before.value_or(QByteArray()), data, kind};
    QString problem;
    own = !foreign && earlier.rescue && earlier.rescue->before == r.before && earlier.rescue->after == r.after;
    if (!own) own = writeRescue(r, rescueFile, problem);
    if (!own)
    {
        why += "; no rescue: " + problem;
        own = !foreign && rescueThere;   // (the one of the save before is still there)
        return failed;
    }
    if (!before) why += "; the old save can't be read";
    if (!before || (!s.noNewFile && !s.replaceRefused)) return failed;
    if (!writeOver(path, data, problem))
    {
        why += "; in place: " + problem;
        return failed;
    }
    dropRescue();
    return Result::InPlace;
}

SaveFile::Finished SaveFile::finish()
{
    if (!QFileInfo::exists(rescueFile)) return {};
    Locked locked = lockRescue();
    // (another Duotone that starts now has them all for a moment)
    for (int i = 0; i < 20 && locked == Locked::Other && !path.isEmpty(); i++)
    {
        QThread::msleep(50);
        locked = lockRescue();
    }
    // (at the start, where the folder has no locks: left for the load of that save)
    if (locked == Locked::Other || (locked == Locked::CantTell && path.isEmpty())) return {Left::NotNow, {}};

    const auto end = [this](Left left, const QByteArray& newer = {})
    {
        lock.release();
        return Finished {left, newer};
    };
    const Read read = readRescue(rescueFile);
    if (read.damaged) QFile::remove(rescueFile);   // (never whole, so nothing was written over)
    if (!read.rescue) return end(read.damaged || !QFileInfo::exists(rescueFile) ? Left::Nothing : Left::NotNow);
    const Rescue& r = *read.rescue;
    path = r.path;
    const std::optional<QByteArray> now = bytesOf(path);
    if (!now) return end(Left::NotNow);   // (a disk that isn't there today: another time)
    if (*now == r.after)
    {
        dropRescue();
        return {};
    }
    if (!isBetween(*now, r)) return end(putAside(rescueFile, r, r.kind, *now) ? Left::Aside : Left::NotNow);
    QString why;
    const Safe s = writeSafe(path, r.after);
    if (!s.done && (!(s.noNewFile || s.replaceRefused) || !writeOver(path, r.after, why))) return end(Left::Waiting, r.after);
    dropRescue();
    return {Left::Completed, {}};
}

std::optional<QByteArray> SaveFile::waiting() const
{
    if (!QFileInfo::exists(rescueFile)) return std::nullopt;
    const Read read = readRescue(rescueFile);
    const std::optional<QByteArray> now = bytesOf(path);
    if (!read.rescue || !now || !isBetween(*now, *read.rescue)) return std::nullopt;
    return read.rescue->after;
}

int SaveFile::FinishAll(const QString& rescueFolder)
{
    int done = 0;
    const QDir folder(rescueFolder);
    for (const QString& name : folder.entryList({QString("*") + RescueEnding}, QDir::Files))
        done += SaveFile(folder.filePath(name)).finish().left == Left::Completed;
    return done;
}
