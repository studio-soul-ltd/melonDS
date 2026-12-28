/*
    Duotone: what the player types to delete a save (GPL-3.0, same as melonDS): the save's name, or the word DELETE
    where that can't be read, or typed with what the player types with now. SaveSelectDelete.cpp asks;
    SaveSelectLook.cpp shows it. Duotone docs/UI_LOOK_BUILD.md, "The save screen".

    A name's letters are the game's codes (NameSigns.h). Capitals or small letters both count, and spaces at the ends
    of a name, which nobody sees, aren't asked for.
*/
#ifndef SAVEDELETEWORD_H
#define SAVEDELETEWORD_H

#include <QString>

struct DeleteWord
{
    QString word;          // what is to be typed; empty: nothing was asked yet
    bool isName = false;   // it is the save's name
    QString typed;

    // What the player types with: our keys that slide up (every sign of the game's), or a computer's own
    enum class Keys { Ours, Computer };
    static DeleteWord For(const QString& name, Keys keys);   // name: as GameData::Name gives it; empty: none can be read
    void type(QChar sign);                             // from any keyboard; one too many, or one no name has: nothing
    void erase() { typed.chop(1); }
    bool written() const { return !word.isEmpty() && typed.toLower() == word.toLower(); }
    bool wrong() const { return !written() && typed.size() >= word.size(); }   // all of it is typed, and it is another
};

#endif
