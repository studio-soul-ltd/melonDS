/*
    Duotone: the player's save file written so that a whole save is always on the disk (GPL-3.0, same as
    melonDS). Duotone docs/SAVE_BLOCK.md "The file itself".

    Write() has two ways, and never empties the only good copy:

      safe      a new file beside the old one, flushed to the disk, then renamed over it
      in place  for a folder that takes no new file, or a file that can't be replaced (another program
                holds it open; some shared and cloud folders). First a rescue: the old and the new save,
                whole and checked, in Duotone's own folder. Only then are the new bytes written over the
                old ones, read back, and the rescue goes. No room for a rescue: the file isn't touched

    A disk without room: the old file isn't touched, and the new save waits in a rescue if Duotone's folder has
    room for it (it may be on another disk).

    A write that didn't end leaves its rescue. Finish() ends it: before the save is read, and at the start for
    all of them. It only ever completes a file that holds the old bytes, or some old and some
    new ones: a file something else wrote since is left as it is.

    Nothing here knows of the game, windows or threads. One writer for a path at a time.
*/
#ifndef SAVEFILE_H
#define SAVEFILE_H

#include <atomic>

#include <QByteArray>
#include <QString>

namespace SaveFile
{
enum class Result
{
    Safe,
    InPlace,       // (`why`: what was wrong with the safe way)
    NoRoom,        // the disk is full. The old save wasn't touched
    CantWrite,     // anything else. The old save is whole, or the new one is in its rescue
};
inline bool Written(Result r) { return r == Result::Safe || r == Result::InPlace; }

// `why` = the system's words, for the log
Result Write(const QString& path, const QByteArray& data, const QString& rescueFolder, QString& why);

// Ends the write of `path` that didn't end, if there is one. True: the file was completed
bool Finish(const QString& path, const QString& rescueFolder);
// ... of every path with a rescue; how many files were completed
int FinishAll(const QString& rescueFolder);

QString RescueOf(const QString& path, const QString& rescueFolder);

// For tests: the bytes a write in place gets through before it is cut off, -1 = all
extern std::atomic<qint64> CutInPlaceAt;
// ... the bytes a new file gets before the disk is full, -1 = the real disk's room
extern std::atomic<qint64> FullAt;
}

#endif
