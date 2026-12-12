/*
    Duotone: what the player hears about the Pocket Dimension's store (PocketWarnings.h).
*/
#include "PocketWarnings.h"

#include <algorithm>
#include <utility>

#include <QFileInfo>
#include <QJsonArray>

using melonDS::u32;

namespace
{
// duo_pocket_frame's bits (engine/capi/src/pocket_link.rs `happened`, append-only)
const u32 BitFound = 1, BitSaved = 4, BitSaveFailed = 8, BitStoreFull = 16, BitReopened = 32, BitNewGame = 64,
          BitGaveUp = 256, BitStoreRefused = 512, BitQueueFull = 1024, BitRetrying = 2048, BitGaveBack = 4096,
          BitWaitsForBox = 8192;
// "Waiting for room in a box" stays this many frames after the last frame that said so (the bit is
// raised on each frame of the hold; a gap of a frame or two must not make the line flicker)
const int ForBoxLinger = 30;
}

PocketWarnings::Goes PocketWarnings::GoesFrom(int whereNow)
{
    return whereNow >= 0 && whereNow <= int(Goes::BoxQueueFull) ? Goes(whereNow) : Goes::NoStore;
}

bool PocketWarnings::MayChangeNotices(u32 bits)
{
    // a new session or a reopen (the keeper opened the store again), a new game (its slot's files
    // are kept aside at the next write), a write (that keeping-aside happens there)
    return bits & (BitFound | BitReopened | BitNewGame | BitSaved | BitSaveFailed);
}

bool PocketWarnings::Retrying(u32 bits)
{
    return bits & BitRetrying;
}

bool PocketWarnings::NewGame(u32 bits)
{
    return bits & BitNewGame;
}

void PocketWarnings::opened(const QJsonObject& info, bool fresh)
{
    if (fresh) clear();
    addNotices(info);
}

void PocketWarnings::addNotices(const QJsonObject& info)
{
    bool added = false;
    for (const auto& v : info["notices"].toArray())
    {
        const QString key = v.toString();
        if (key.isEmpty() || told.contains(key)) continue;
        told << key;
        card.notices << key;
        added = true;
    }
    if (!added) return;
    // the copies kept aside: their file names only (they are beside the save)
    for (const auto& k : info["kept"].toArray())
    {
        const QString name = QFileInfo(k.toObject()["copy"].toString()).fileName();
        if (!name.isEmpty() && !card.kept.contains(name)) card.kept << name;
    }
    card.fromNew = info["from"].toString() == "new";
    card.seq++;
}

void PocketWarnings::framed(u32 bits, const QString& problemNow)
{
    QString problem = problemNow;
    // to the game's box: the latest reason wins (one Pokemon a frame in practice)
    if (bits & (BitStoreFull | BitStoreRefused | BitQueueFull | BitGaveBack))
    {
        toBox = bits & BitGaveBack ? Goes::BoxGaveBack : bits & BitStoreRefused ? Goes::BoxRefused
              : bits & BitQueueFull ? Goes::BoxQueueFull : Goes::BoxStoreFull;
        boxesTold++;
    }
    // a save that waits: for the store's file (2048, from its failed answer on; over once a
    // write works: the reason goes, or the game saved, gave up or started again), or for a box
    // (8192, each frame of it; a held-for-box save doesn't ask the store, so the two don't meet:
    // a box wins if they do)
    if (bits & BitRetrying) save = SaveNote{SaveWait::Retrying, std::move(problem)};
    else if (save.wait == SaveWait::Retrying)
    {
        if (problem.isEmpty() || (bits & (BitSaved | BitGaveUp | BitFound | BitReopened))) save = SaveNote();
        else save.reason = std::move(problem);
    }
    if (bits & BitWaitsForBox)
    {
        save = SaveNote{SaveWait::ForBox, QString()};
        forBoxFrames = 0;
    }
    else if (save.wait == SaveWait::ForBox && ++forBoxFrames > ForBoxLinger)
        save = SaveNote();
}

void PocketWarnings::clear()
{
    told.clear();
    card.notices.clear();
    card.kept.clear();
    card.generation++;
    save = SaveNote();
    forBoxFrames = 0;
    toBox = Goes::NoStore;
    boxesTold = 0;
}

void PocketWarnings::dismissLoadCard(u32 generation, int notices, int kept)
{
    if (generation != card.generation) return;   // (the notices it was for are gone already)
    card.notices.erase(card.notices.begin(), card.notices.begin() + std::clamp(notices, 0, int(card.notices.size())));
    card.kept.erase(card.kept.begin(), card.kept.begin() + std::clamp(kept, 0, int(card.kept.size())));
    if (card.notices.isEmpty()) card.kept.clear();   // (a copy only goes with a card)
}

void PocketWarnings::tellToBox(const std::function<bool(Goes)>& catchClaims,
                               const std::function<void(const QString&, const QString&)>& mapNote)
{
    const Goes why = toBox;
    if (!ToBox(why)) return;
    toBox = Goes::NoStore;
    if (!catchClaims(why)) mapNote(BoxNoteTitle(), BoxNoteLine(why));
}

void PocketWarnings::injectNotices(const QStringList& notices)
{
    if (notices.isEmpty()) return;
    QJsonArray a;
    for (const QString& n : notices) a.append(n);
    // (tests: told again even if told before, so a card can be shown on demand)
    for (const QString& n : notices) told.removeAll(n);
    addNotices(QJsonObject{{"notices", a}, {"kept", QJsonArray{QJsonObject{{"copy", "Duotone.pocket.kept-test"}}}}});
}

// --- the words ---------------------------------------------------------------------------------

QString PocketWarnings::CardTitle()
{
    return "Your Pocket Dimension";
}

QStringList PocketWarnings::CardLines(const LoadCard& c)
{
    QStringList out;
    for (const QString& key : c.notices)
    {
        if (key == "loaded_backup")
            out << "Its last save didn't finish, so it was loaded from the copy made by the save before. It matches your game.";
        else if (key == "set_aside")
            out << "Nothing was deleted: the other copy was kept beside your save, just in case.";
        else if (key == "store_missing")
            out << (c.fromNew ? "It wasn't found next to your save, so a new, empty one was started."
                              : "The one this save goes with wasn't found, so the latest one next to your save was loaded.");
        else if (key == "newer_file")
            out << "It was saved by a newer version of Duotone, so it's been left untouched. "
                   "Update Duotone to use it: until then, new Pokémon go to the PC.";
        else if (key == "not_writable")
            out << "Duotone couldn't make a safety copy next to your save, so it won't save the Pocket Dimension "
                   "this time: new Pokémon go to the PC. Check that Duotone can write to your save's folder.";
        else if (key == "store_not_brought")
            out << "The save you brought in came without its Pocket Dimension.";
        else
            out << "Something about it changed when your save loaded.";   // (a newer key: never nothing)
    }
    return out;
}

QString PocketWarnings::CardKept(const LoadCard& c)
{
    if (c.kept.isEmpty()) return QString();
    return QString("Kept beside your save: %1").arg(c.kept.join(", "));
}

QString PocketWarnings::SaveLine(const SaveNote& n)
{
    if (n.wait == SaveWait::Retrying) return QString::fromUtf8("Couldn't save the Pocket Dimension. Trying again…");
    if (n.wait == SaveWait::ForBox) return QString::fromUtf8("Waiting for room in a PC box…");
    return QString();
}

QString PocketWarnings::SaveDetail(const SaveNote& n)
{
    // (the reason's last part: the system's own words, "Is a directory (os error 21)", without
    // the file's path)
    if (n.wait == SaveWait::Retrying) return n.reason.section(": ", -1);
    if (n.wait == SaveWait::ForBox) return "Every box is full, so a Pokémon has nowhere to go.";
    return QString();
}

QString PocketWarnings::CatchGoes(Goes g)
{
    switch (g)
    {
    case Goes::Store: return "Goes to the Pocket Dimension: your party is full.";
    case Goes::BoxStoreFull: return "Goes to the PC: your party and the Pocket Dimension are full.";
    case Goes::BoxRefused: return "Goes to the PC: the Pocket Dimension can't take it now.";
    case Goes::BoxQueueFull: return "Goes to the PC: the Pocket Dimension is busy.";
    case Goes::BoxGaveBack: return "Goes to the PC: the Pocket Dimension can't hold any more.";
    case Goes::NoStore: break;
    }
    return "Goes to the PC: your party is full.";
}

QString PocketWarnings::CatchWent(Goes g, const QString& name)
{
    switch (g)
    {
    case Goes::Store: return QString("%1 was sent to the Pocket Dimension.").arg(name);
    case Goes::BoxStoreFull: return QString("%1 went to the PC: the Pocket Dimension is full.").arg(name);
    case Goes::BoxRefused: return QString("%1 went to the PC: the Pocket Dimension can't take it.").arg(name);
    case Goes::BoxQueueFull: return QString("%1 went to the PC: the Pocket Dimension was busy.").arg(name);
    case Goes::BoxGaveBack: return QString("%1 went to the PC: the Pocket Dimension can't hold more.").arg(name);
    case Goes::NoStore: break;
    }
    return QString("%1 was sent to the PC.").arg(name);
}

QString PocketWarnings::BoxNoteTitle()
{
    return "POCKET DIMENSION";
}

QString PocketWarnings::BoxNoteLine(Goes g)
{
    switch (g)
    {
    case Goes::BoxStoreFull: return QString::fromUtf8("It's full, so your new Pokémon went to the PC. It moves in when there's room.");
    case Goes::BoxRefused: return QString::fromUtf8("It can't take Pokémon now, so your new Pokémon went to the PC.");
    case Goes::BoxQueueFull: return QString::fromUtf8("Too many arrived at once, so one went to the PC. It moves in soon.");
    case Goes::BoxGaveBack: return QString::fromUtf8("It can't hold any more, so your new Pokémon went to the PC.");
    case Goes::Store: case Goes::NoStore: break;
    }
    return QString();
}

const char* PocketWarnings::Key(Goes g)
{
    switch (g)
    {
    case Goes::NoStore: return "no_store";
    case Goes::Store: return "store";
    case Goes::BoxStoreFull: return "full";
    case Goes::BoxRefused: return "refused";
    case Goes::BoxQueueFull: return "queue_full";
    case Goes::BoxGaveBack: return "gave_back";
    }
    return "?";
}

QJsonObject PocketWarnings::state() const
{
    static const char* waits[] = {"none", "retrying", "for_box"};
    return QJsonObject{{"card", QJsonArray::fromStringList(card.notices)}, {"kept", QJsonArray::fromStringList(card.kept)},
                       {"card_seq", int(card.seq)}, {"told", QJsonArray::fromStringList(told)},
                       {"save_wait", waits[int(save.wait)]}, {"save_reason", save.reason},
                       {"to_box", Key(toBox)}, {"boxes_told", boxesTold}};
}
