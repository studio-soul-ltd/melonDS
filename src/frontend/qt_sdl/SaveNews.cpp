/*
    Duotone: what the player hears when the save file can't be written (SaveNews.h).
*/
#include "SaveNews.h"

std::optional<SaveNews::Note> SaveNews::frame(Trouble t, double now)
{
    if (t == told && (t == Trouble::Fine || now - toldAt < AgainAfter)) return std::nullopt;
    told = t;
    toldAt = now;
    if (t == Trouble::Fine) return Note {"GAME SAVED", "Your save file is written now. All good."};
    return Note {"NOT SAVED YET", Why(t) + " Duotone keeps trying, so leave it open."};
}

QString SaveNews::SaveLine(Trouble t)
{
    return t == Trouble::Fine ? QString() : "Your last save isn't in the file yet.";
}

QString SaveNews::Why(Trouble t)
{
    if (t == Trouble::NoRoom) return "Your disk is full. Make some room and your game gets saved.";
    if (t == Trouble::CantWrite) return "Your save file can't be written. Is its folder read-only, or is another program using it?";
    return QString();
}
