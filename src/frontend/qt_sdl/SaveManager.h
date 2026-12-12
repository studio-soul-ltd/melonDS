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

#include "types.h"

class SaveManager : public QThread
{
    Q_OBJECT
    void run() override;

public:
    SaveManager(const std::string& path);
    ~SaveManager();

    std::string GetPath();
    void SetPath(const std::string& path, bool reload);

    void RequestFlush(const melonDS::u8* savedata, melonDS::u32 savelen, melonDS::u32 writeoffset, melonDS::u32 writelen);
    void CheckFlush();

    bool NeedsFlush();
    void FlushSecondaryBuffer(melonDS::u8* dst = nullptr, melonDS::u32 dstLength = 0);

    // Duotone: the save memory written to the file now, not 2 s after the game's last card write,
    // and the write that was waiting for those 2 s dropped (it would only put the same or an
    // older copy on the disk later). On the emulator thread (where RequestFlush and CheckFlush
    // run). False = the file couldn't be written (the waiting write then still runs). The Pocket
    // Dimension's store calls it just before each store commit, so the .sav on the disk names the
    // store file the commit keeps as its backup (PocketKeeper.h; docs/POCKET_DIMENSION.md "Built:
    // save safety", the save-safety review's L2).
    bool FlushNow();

private:
    // Duotone: Path written crash-safe (a temporary file beside it, flushed to the disk, renamed
    // over it): the file is always a whole save, the old one or the new one, never a cut one.
    bool WriteFile(const melonDS::u8* data, melonDS::u32 len);

    std::string Path;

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
};

#endif // SAVEMANAGER_H
