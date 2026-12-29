/*
    Duotone: what the player hears when the save file can't be written (GPL-3.0, same as melonDS).
    Duotone docs/SAVE_BLOCK.md "The file itself".

    SaveManager tries again every 2 s and says why it can't (trouble()). This turns that into words, and
    decides when they come: a note on the map at once, again every two minutes while it lasts, and one when
    the file is written after all; one for a save that was put aside (SaveFile::TakeAside); a line on the Save
    screen meanwhile; a question when the save would be lost (SaveQuestion). The Pocket Dimension's own warnings
    are PocketWarnings'.

    Threads: the emulator's; the words from any.
*/
#ifndef SAVENEWS_H
#define SAVENEWS_H

#include <optional>

#include <QString>

#include "SaveManager.h"

class SaveNews
{
public:
    using Trouble = SaveManager::Trouble;
    struct Note { QString title, line; };

    // Each frame, `now` in seconds: the note due, if any. `save` = SaveManager::Id: another save's news start over
    std::optional<Note> frame(quint32 save, Trouble t, double now);
    // A save was put aside (no name: none was): the player hears it on the map, when nothing else is being said,
    // and whether it is older than the one in the save file (by the time played: a copied file has a new date)
    void aside(const SaveFile::Aside& save);
    // ... `free`: the player walks about, so a note is seen
    std::optional<Note> asideNote(bool free, double now);

    static constexpr double AgainAfter = 120;
    static constexpr double Apart = 10;      // between two notes

    // The Save screen's words about a save that waits
    struct Words { QString line, detail; bool file = false; };   // file: about the save file, not the Pocket
    // ... the Pocket Dimension's (`pocket`, line "" = none) before the file's
    static Words OnSaveScreen(const Words& pocket, Trouble t);
    static QString Why(Trouble t);

private:
    quint32 about = 0;              // the save it spoke of last
    Trouble told = Trouble::Fine;   // what the player heard last
    double toldAt = -Apart;
    QString kept;                   // the note about the save put aside, not said yet
};

#endif
