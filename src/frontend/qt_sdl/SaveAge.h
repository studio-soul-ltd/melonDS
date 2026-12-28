/*
    Duotone: when the game was last saved, for the screens that say so (GPL-3.0, same as melonDS): the X
    menu's Save row, the Save screen. A save's date is its file's (melonDS writes it when the game saves).
*/
#ifndef SAVEAGE_H
#define SAVEAGE_H

#include <string>

#include <QByteArray>
#include <QDateTime>
#include <QIODevice>
#include <QString>

class SaveAge
{
public:
    struct Saved
    {
        bool game = false;   // it holds a game: a new one's file is there before its first save, with none in it
        bool known = true;   // false: it is there, was never read and can't be now (another program holds it): say nothing
        int minutes = -1;    // since it was written; -1: its date lies ahead of the clock, so nobody can say
    };
    // The save at `path` now. The file is only opened when its date has changed
    Saved of(const std::string& path);

    // Whether a whole save holds a game: the player has a name, in either of its two copies. (A blank save is
    // all 0xFF; one the game has only set up, at its first boot, has a name of zeros.)
    static bool HoldsGame(QIODevice& save);
    // How long its player has played, in minutes (from the first of its copies with a game); -1: no game in it
    static int Played(const QByteArray& save);
    static QString Words(int minutes);   // "just now", "20 min ago", "1 hour ago", "3 days ago"; empty for -1

private:
    std::string path;
    QDateTime date;
    bool game = false;
};

#endif
