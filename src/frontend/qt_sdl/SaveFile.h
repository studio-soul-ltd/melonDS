/*
    Duotone: the player's save file written so that a whole save is always on the disk (GPL-3.0, same as
    melonDS). Duotone docs/SAVE_BLOCK.md "The file itself".

    write() has two ways, and never empties the only good copy:

      safe      a new file beside the old one, flushed to the disk, then renamed over it
      in place  for a folder that takes no new file, or a file that can't be replaced (another program
                holds it open; some shared and cloud folders). First a rescue: the old and the new save,
                whole and checked, in Duotone's own folder. Only then are the new bytes written over the
                old ones, read back, and the rescue goes. No room for a rescue: the file isn't touched

    A disk without room: the old file isn't touched, and the new save waits in a rescue if Duotone's folder has
    room for it (it may be on another disk).

    A write that didn't end leaves its rescue. finish() ends it: before the save is read, and at the start for
    all of them (FinishAll). It only ever completes a file that holds the old bytes, or some old and some new ones.

    A rescue may be the only whole copy of a save. So it goes only when its save is in the file, or was read in
    full and is damaged. One that belongs to neither the file nor this run's own writes is put aside: renamed
    in Duotone's folder ("<save>.kept-1"), a game's newer save beside it as a file to import ("<save>.kept-1.sav").

    Two Duotones: whoever has a rescue holds its lock (RunLock.h) as long as it is there. Another Duotone leaves
    that rescue, and the file it is for, alone.

    Nothing here knows of the game, windows or threads. One SaveFile for a path in a Duotone, used by one thread
    at a time.
*/
#ifndef SAVEFILE_H
#define SAVEFILE_H

#include <atomic>
#include <optional>

#include <QByteArray>
#include <QString>

#include "RunLock.h"

class SaveFile
{
public:
    enum class Result
    {
        Safe,
        InPlace,       // (`why`: what was wrong with the safe way)
        NoRoom,        // the disk is full. The old save wasn't touched
        CantWrite,     // anything else. The old save is whole, or the new one is in its rescue
    };
    static bool Written(Result r) { return r == Result::Safe || r == Result::InPlace; }

    // What finish() found of a write that didn't end
    enum class Left
    {
        Nothing,
        Completed,     // the file holds the newer save now
        Waiting,       // it still can't be written: `newer` is the save, and it is in its rescue
        Aside,         // the file holds something else: the rescue was put aside
        NotNow,        // the rescue can't be read just now, or another Duotone has it: it stays as it is
    };
    struct Finished
    {
        Left left = Left::Nothing;
        QByteArray newer;
    };

    // Other: the firmware's settings, a GBA cartridge's save. Kept as safe, but nothing the player could import
    enum class Kind { Game, Other };

    SaveFile(const QString& path, const QString& rescueFolder, Kind kind = Kind::Game);

    // `why` = the system's words, for the log
    Result write(const QByteArray& data, QString& why);
    Finished finish();

    // The newer save in the rescue, where finish() would go on from it. Only looks: for the start screen
    std::optional<QByteArray> waiting() const;

    // The game's save put aside since the last call (no name: none), so that the player is told
    struct Aside
    {
        QString name;
        QByteArray save, file;   // the save put aside (empty: unreadable), and the one the save file holds
    };
    static Aside TakeAside();

    // finish() of every path with a rescue; how many files were completed
    static int FinishAll(const QString& rescueFolder);

    const QString& rescue() const { return rescueFile; }

    // For tests: the bytes a write in place gets through before it is cut off, -1 = all
    static std::atomic<qint64> CutInPlaceAt;
    // ... the bytes a new file gets before the disk is full, -1 = the real disk's room
    static std::atomic<qint64> FullAt;
    // ... the error the disk gives when a file is flushed to it, 0 = the real one
    static std::atomic<int> FlushError;
    // ... these two for the save's own disk only: Duotone's folder is on another
    static std::atomic<bool> RescuesFine;

private:
    explicit SaveFile(const QString& rescueFile);   // (FinishAll: the rescue knows its path)
    enum class Locked { Yes, Other, CantTell };
    Locked lockRescue();
    void dropRescue();                     // its save is in the file

    QString path, rescueFile;
    Kind kind = Kind::Other;
    RunLock lock;
    bool own = false;                      // this SaveFile wrote the rescue that is there
};

#endif
