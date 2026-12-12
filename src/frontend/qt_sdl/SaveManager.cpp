/*
    Copyright 2016-2025 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#include <stdio.h>
#include <string.h>
#include <utility>

#include <QFile>
#include <QSaveFile>

#include "SaveManager.h"
#include "Platform.h"

using namespace melonDS;
using namespace melonDS::Platform;

SaveManager::SaveManager(const std::string& path)
    : QThread(), Path(path), Running(false), Buffer(nullptr), Length(0), FlushRequested(false),
      SecondaryBufferLock(new QMutex()), SecondaryBuffer(nullptr), SecondaryBufferLength(0),
      TimeAtLastFlushRequest(0), PreviousFlushVersion(0), FlushVersion(0), FileHoldsSecondary(false)
{
    if (!path.empty())
    {
        Running = true;
        start();
    }
}

SaveManager::~SaveManager()
{
    if (Running)
    {
        Running = false;
        wait();
        FlushSecondaryBuffer();
    }

    SecondaryBuffer = nullptr;

    delete SecondaryBufferLock;

    Buffer = nullptr;
}

const std::string& SaveManager::GetPath() const
{
    return Path;
}

void SaveManager::SetPath(const std::string& path, bool reload)
{
    // Duotone: under the lock (the flush thread writes to Path), and the file at the new path
    // holds nothing we wrote (FlushNow writes again)
    SecondaryBufferLock->lock();
    Path = path;
    FileHoldsSecondary = false;
    SecondaryBufferLock->unlock();

    if (reload)
    { // If we should load whatever file is at the new path...

        if (FileHandle* f = Platform::OpenFile(Path, FileMode::Read))
        {
            if (u32 length = Platform::FileLength(f); length != Length)
            { // If the new file is a different size, we need to re-allocate the buffer.
                Length = length;
                Buffer = std::make_unique<u8[]>(Length);
            }

            FileRead(Buffer.get(), 1, Length, f);
            CloseFile(f);
        }
    }
    else
        FlushRequested = true;
}

void SaveManager::RequestFlush(const u8* savedata, u32 savelen, u32 writeoffset, u32 writelen)
{
    if (Length != savelen)
    {
        Length = savelen;
        Buffer = std::make_unique<u8[]>(Length);

        memcpy(Buffer.get(), savedata, Length);
    }
    else
    {
        if ((writeoffset+writelen) > savelen)
        {
            u32 len = savelen - writeoffset;
            memcpy(&Buffer[writeoffset], &savedata[writeoffset], len);
            len = writelen - len;
            if (len > savelen) len = savelen;
            memcpy(&Buffer[0], &savedata[0], len);
        }
        else
        {
            memcpy(&Buffer[writeoffset], &savedata[writeoffset], writelen);
        }
    }

    FlushRequested = true;
}

void SaveManager::CheckFlush()
{
    if (!FlushRequested) return;

    SecondaryBufferLock->lock();

    Log(LogLevel::Info, "SaveManager: Flush requested\n");

    CopyToSecondary(Buffer.get(), Length);

    SecondaryBufferLock->unlock();
}

void SaveManager::run()
{
    for (;;)
    {
        QThread::msleep(100);

        if (!Running) return;

        // We debounce for two seconds after last flush request to ensure that writing has finished.
        if (TimeAtLastFlushRequest == 0 || difftime(time(nullptr), TimeAtLastFlushRequest) < 2)
        {
            continue;
        }

        FlushSecondaryBuffer();
    }
}

void SaveManager::FlushSecondaryBuffer(u8* dst, u32 dstLength)
{
    if (!SecondaryBuffer) return;

    // When flushing to a file, there's no point in re-writing the exact same data.
    if (!dst && !NeedsFlush()) return;
    // When flushing to memory, we don't know if dst already has any data so we only check that we CAN flush.
    if (dst && dstLength < SecondaryBufferLength) return;

    SecondaryBufferLock->lock();
    if (dst)
    {
        memcpy(dst, SecondaryBuffer.get(), SecondaryBufferLength);
        PreviousFlushVersion = FlushVersion;
        TimeAtLastFlushRequest = 0;
    }
    else
        WriteSecondary();
    SecondaryBufferLock->unlock();
}

void SaveManager::CopyToSecondary(const u8* data, u32 len)
{
    if (SecondaryBufferLength != len)
    {
        SecondaryBufferLength = len;
        SecondaryBuffer = std::make_unique<u8[]>(SecondaryBufferLength);
    }

    memcpy(SecondaryBuffer.get(), data, len);

    FlushRequested = false;
    FlushVersion++;
    TimeAtLastFlushRequest = time(nullptr);
    FileHoldsSecondary = false;
}

bool SaveManager::WriteSecondary()
{
    QString problem;
    FileHoldsSecondary = WriteFile(SecondaryBuffer.get(), SecondaryBufferLength, problem);
    // a problem is logged when it starts or changes, and when it ends (a file that can never be
    // written is tried every 2 s for the whole session)
    if (problem != WriteProblem)
    {
        if (problem.isEmpty())
            Log(LogLevel::Info, "SaveManager: %s written again\n", Path.c_str());
        else
            Log(FileHoldsSecondary ? LogLevel::Warn : LogLevel::Error, "SaveManager: %s %s\n", Path.c_str(),
                problem.toUtf8().constData());
        WriteProblem = std::move(problem);
    }
    if (FileHoldsSecondary)
    {
        Log(LogLevel::Info, "SaveManager: Wrote %u bytes to %s\n", SecondaryBufferLength, Path.c_str());
        PreviousFlushVersion = FlushVersion;
        TimeAtLastFlushRequest = 0;
    }
    else
        TimeAtLastFlushRequest = time(nullptr);   // the flush thread tries again 2 s later, until it works
    return FileHoldsSecondary;
}

bool SaveManager::WriteFile(const u8* data, u32 len, QString& problem)
{
    // QSaveFile writes to a temporary file in the same folder; commit() flushes it to the disk
    // (fsync) and renames it over Path. On an error nothing is renamed and Path keeps its old
    // bytes. Path's permissions are kept and a link is followed, but the file is a new one: a hard
    // link to it breaks, and its owner, ACLs and extended attributes (macOS tags) are a new
    // file's. The folder isn't flushed here: after a power cut the old whole save may come back,
    // never a cut one (FlushNow's write is followed by the Pocket Dimension's store write, which
    // flushes the same folder). DirectWriteFallback: in a folder that takes no new file, the file
    // is written in place as before.
    const QString path = QString::fromStdString(Path);
    QString why;
    for (int i = 0; i < 3; i++)
    {
        // on Windows the rename is refused while another program has the file open (a scanner,
        // a sync tool, a test tool reading it): it is usually gone in a moment
        if (i) QThread::msleep(20);
        QSaveFile f(path);
        f.setDirectWriteFallback(true);
        if (f.open(QIODevice::WriteOnly)
            && f.write(reinterpret_cast<const char*>(data), len) == qint64(len)
            && f.commit())
        {
            problem.clear();
            return true;
        }
        why = f.errorString();
    }
    // the old way (truncate and write in place), not crash-safe but what melonDS always did
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(reinterpret_cast<const char*>(data), len) == qint64(len)
        && f.flush())
    {
        problem = "written in place (the crash-safe write failed: " + why + ")";
        return true;
    }
    problem = "couldn't be written: " + f.errorString();
    return false;
}

bool SaveManager::FlushNow(const u8* mem, u32 len)
{
    if (Path.empty() || !mem || !len) return false;

    // (The flush thread checks NeedsFlush and the timer without the lock: one that passed its
    // checks just before this may write the same bytes again once it gets the lock. Harmless.)
    SecondaryBufferLock->lock();
    // the file already holds exactly these bytes (a held save asks again about twice a second)
    bool written = FileHoldsSecondary && SecondaryBufferLength == len
                   && memcmp(SecondaryBuffer.get(), mem, len) == 0;
    if (!written)
    {
        // the save memory itself, not Buffer: the two differ after a state load with
        // "Savestate.RelocSRAM" (SetPath reloads Buffer from the file, the cart keeps the
        // state's memory), and the store reads the save memory. Buffer follows it from now on.
        if (Length != len)
        {
            Length = len;
            Buffer = std::make_unique<u8[]>(Length);
        }
        memcpy(Buffer.get(), mem, len);
        CopyToSecondary(mem, len);
        written = WriteSecondary();
    }
    SecondaryBufferLock->unlock();
    return written;
}

bool SaveManager::NeedsFlush()
{
    return FlushVersion != PreviousFlushVersion;
}

bool SaveManager::Pending()
{
    SecondaryBufferLock->lock();
    const bool pending = FlushRequested || NeedsFlush();
    SecondaryBufferLock->unlock();
    return pending;
}
