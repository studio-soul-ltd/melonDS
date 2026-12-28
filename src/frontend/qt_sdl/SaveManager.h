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

#ifndef SAVEMANAGER_H
#define SAVEMANAGER_H

#include <string>
#ifndef _MSC_VER
#include <unistd.h>
#endif
#include <time.h>
#include <atomic>
#include <memory>
#include <QThread>
#include <QMutex>
#include <QString>
#include <QString>

#include "SaveFile.h"
#include "types.h"

class SaveManager : public QThread
{
    Q_OBJECT
    void run() override;

public:
    // Duotone: `kind`: SaveFile.h
    SaveManager(const std::string& path, SaveFile::Kind kind = SaveFile::Kind::Game);
    ~SaveManager();

    const std::string& GetPath() const;
    void SetPath(const std::string& path, bool reload);

    void RequestFlush(const melonDS::u8* savedata, melonDS::u32 savelen, melonDS::u32 writeoffset, melonDS::u32 writelen);
    void CheckFlush();

    bool NeedsFlush();
    // Duotone: card writes the file doesn't hold yet (not yet copied, or copied and not written)
    bool Pending();
    void FlushSecondaryBuffer(melonDS::u8* dst = nullptr, melonDS::u32 dstLength = 0);

    // Duotone: the save memory `mem` (`len` bytes, the cart's as the store reads it) written to
    // the file now, not 2 s after the game's last card write, and the write waiting for those 2 s
    // dropped (it could only put the same or an older copy on the disk later). Nothing is written
    // when the file already holds exactly these bytes. On the emulator thread (where RequestFlush
    // and CheckFlush run). False = the file couldn't be written (the flush thread then tries
    // again every 2 s). The Pocket Dimension's store calls it just before each store commit, so
    // the .sav on the disk names the store file the commit keeps as its backup (PocketKeeper.h;
    // docs/POCKET_DIMENSION.md "Built: save safety", the save-safety review's L2).
    bool FlushNow(const melonDS::u8* mem, melonDS::u32 len);

    // Duotone: why the last write didn't reach the file (Fine: it did, or there was none), for SaveNews.
    // It is tried again every 2 s. Any thread
    enum class Trouble { Fine, NoRoom, CantWrite };
    Trouble trouble() const { return NotWritten; }
    // Duotone: where SaveFile keeps its rescues
    static QString RescueFolder();
    // Duotone: another number for every SaveManager
    const melonDS::u32 Id;
    // Duotone: `newer` is the save the game was started with, and the file doesn't hold it (SaveFile::Left::Waiting):
    // it is the write that waits. Before the game runs
    void Resume(const QByteArray& newer);
    // Duotone: what the file doesn't hold yet written now (this is about to go). Not on the emulator thread
    // while it runs. True: the file has everything
    bool FlushLast();
    // Duotone: ... and what it still doesn't hold then: the newer save, for another manager's Resume (empty: nothing)
    QByteArray Waiting();

private:
    // Duotone: with SecondaryBufferLock held. `data` becomes the write waiting for its 2 s.
    void CopyToSecondary(const melonDS::u8* data, melonDS::u32 len);
    // Duotone: with SecondaryBufferLock held. The waiting write written now; false = it wasn't
    // (it stays waiting: tried again 2 s later).
    bool WriteSecondary();

    std::string Path;
    SaveFile::Kind FileKind;
    SaveFile File;   // Duotone: ... on the disk (SecondaryBufferLock)

    std::atomic_bool Running;

    std::unique_ptr<melonDS::u8[]> Buffer;
    melonDS::u32 Length;
    bool FlushRequested;

    QMutex* SecondaryBufferLock;
    std::unique_ptr<melonDS::u8[]> SecondaryBuffer;
    melonDS::u32 SecondaryBufferLength;

    time_t TimeAtLastFlushRequest;

    // We keep versions in case the user closes the application before
    // a flush cycle is finished.
    melonDS::u32 PreviousFlushVersion;
    melonDS::u32 FlushVersion;
    // Duotone: the file holds SecondaryBuffer (its last write worked, nothing came since, and the
    // path is the same)
    bool FileHoldsSecondary;
    // Duotone: the last write's problem as logged ("" = none)
    QString WriteProblem;
    std::atomic<Trouble> NotWritten {Trouble::Fine};
};

#endif // SAVEMANAGER_H
