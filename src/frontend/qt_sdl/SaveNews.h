/*
    Duotone: what the player hears when the save file can't be written (GPL-3.0, same as melonDS).
    Duotone docs/SAVE_BLOCK.md "The file itself".

    SaveManager tries again every 2 s and says why it can't (trouble()). This turns that into words, and
    decides when they come: a note on the map at once, again every two minutes while it lasts, and one when
    the file is written after all; a line on the Save screen meanwhile; a question when the window closes
    (SaveCloseBox). The Pocket Dimension's own warnings are PocketWarnings'.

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

    // Each frame, `now` in seconds: the note due, if any
    std::optional<Note> frame(Trouble t, double now);
    // Another game or save: nothing is said about the one before
    void forget() { told = Trouble::Fine; }

    static constexpr double AgainAfter = 120;

    static QString SaveLine(Trouble t);      // on the Save screen ("" none)
    static QString Why(Trouble t);

private:
    Trouble told = Trouble::Fine;   // what the player heard last
    double toldAt = 0;
};

#endif
