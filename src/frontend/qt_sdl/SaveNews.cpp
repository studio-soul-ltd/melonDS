/*
    Duotone: what the player hears when the save file can't be written (SaveNews.h).
*/
#include "SaveNews.h"

#include <utility>

std::optional<SaveNews::Note> SaveNews::frame(quint32 save, Trouble t, double now)
{
    if (save != about) told = Trouble::Fine;
    about = save;
    if (t == told && (t == Trouble::Fine || now - toldAt < AgainAfter)) return std::nullopt;
    told = t;
    toldAt = now;
    if (t == Trouble::Fine) return Note {"GAME SAVED", "Your save file is written now. All good."};
    return Note {"NOT SAVED YET", Why(t) + " Duotone keeps trying, so leave it open."};
}

std::optional<SaveNews::Note> SaveNews::asideNote(bool free, double now)
{
    if (kept.isEmpty() || !free || now - toldAt < Apart) return std::nullopt;
    toldAt = now;
    const QString name = std::exchange(kept, QString());
    return Note {"SAVE KEPT ASIDE", "An unfinished save doesn't belong to your save file any more. It is kept in the save_rescue folder: " + name
                                        + (name.endsWith(".sav") ? ". You can import it." : ".")};
}

SaveNews::Words SaveNews::OnSaveScreen(const Words& pocket, Trouble t)
{
    if (!pocket.line.isEmpty() || t == Trouble::Fine) return pocket;
    return {"Your last save isn't in the file yet.", Why(t)};
}

QString SaveNews::Why(Trouble t)
{
    if (t == Trouble::NoRoom) return "Your disk is full. Make some room and your game gets saved.";
    if (t == Trouble::CantWrite) return "Your save file can't be written. Is its folder read-only, or is another program using it?";
    return QString();
}
