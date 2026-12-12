/*
    Duotone: what the player hears about the Pocket Dimension's store (GPL-3.0, same as melonDS).
    docs/POCKET_DIMENSION.md "Built: the Store's warnings" (piece 4a-2, decision 7: each warning
    where it happens).

    The store (PocketKeeper.h, the engine library's duo_pocket_*) reports what happened as values:
    the notices of an open (duo_pocket_info's `notices`, with the copies it kept aside) and the
    bits of each frame (duo_pocket_frame, pocket_link's `happened`). This file turns them into the
    three kinds of warning and owns their words, so every screen that shows one says the same:

      at load    LoadCard: one card after the save loads, before the player can move (PocketCard.h:
                 an App screen): what happened, what was kept and where, OK
      at a save  SaveNote: "Trying again…" (bit 2048, with duo_pocket_save_problem's reason) or
                 "Waiting for room in a box" (bit 8192), under our Save screen's progress
                 (MenuSave.cpp, through MenuHost::pocketSave)
      to a box   BoxWhy: a Pokemon went to the game's PC box instead of the store (bits 16 full,
                 512 refused, 1024 queue full, 4096 given back): the caught screen says so
                 (CaughtScreen.h, which also asks where a catch will go before it happens:
                 PocketKeeper::whereNow); outside a catch, a short note on the map (FieldPopups.h).
                 Who says it is decided here (tellToBox): the shell only hands over the two.

    Collected as they happen (review N8 of 2b-1: a new session replaces the keeper's notices, so
    nothing waits to read them later): PocketKeeper feeds opened() after each open and after a
    frame whose bits say the store was opened again, written or followed a new game (a commit can
    keep the slot's old files aside), and framed() with every frame's bits. A notice already told
    since the last open (PocketKeeper::open / openCopy / importFrom: fresh = true) isn't told again:
    a boot reads the save twice, and each read opens the store again with the same notices. A new
    game in the same slot (bit 64, newGame()) forgets what was told too: its notices are its own.

    The notice keys and the bits are append-only on the Rust side (pocket-keep's Notice::key,
    pocket_link::happened, pocket_link::Goes): a key this app doesn't know gets a general line,
    never nothing.

    Player words: plain, short, no file jargon; the store is "the Pocket Dimension".

    Threads: the emulator thread only (PocketKeeper's). The screens copy what they show in their
    own frame() under the shell's lock.
*/
#ifndef POCKETWARNINGS_H
#define POCKETWARNINGS_H

#include <functional>

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "types.h"

class PocketWarnings
{
public:
    // Why a Pokemon went to (or goes to) the game's PC box while there is a store. The first five
    // are duo_pocket_where_now's numbers (pocket_link::Goes, append-only: 5 is reserved there for
    // this one); GaveBack has no prediction (the store took it, then gave it back: bit 4096).
    enum class Goes
    {
        NoStore = 0,        // the box as with no app: no warning (another emulator, the store off)
        Store = 1,          // the Pocket Dimension
        BoxStoreFull = 2,   // the box: the Pocket Dimension is full (it moves in once there is room)
        BoxRefused = 3,     // the box: the Pocket Dimension takes nothing now (see the load card)
        BoxQueueFull = 4,   // the box: more than two at once
        BoxGaveBack = 5,    // the box: past the Pocket Dimension's absolute limit
    };
    static Goes GoesFrom(int whereNow);   // duo_pocket_where_now's number (unknown: NoStore)
    static bool ToBox(Goes g) { return g != Goes::NoStore && g != Goes::Store; }

    // The load card: the notices not yet told, in the order found, and the copies kept aside.
    struct LoadCard
    {
        QStringList notices;   // pocket-keep's keys ("loaded_backup", "set_aside", ...)
        QStringList kept;      // the kept copies' file names (beside the save)
        bool fromNew = false;  // the store loaded is a new, empty one (info `from` "new")
        melonDS::u32 seq = 0;  // changes with each new card (0: none yet)
        // changes at each clear() (a fresh open, the store closed): an OK given before it is for
        // notices that are gone, never for the new ones (dismissLoadCard)
        melonDS::u32 generation = 0;
        bool empty() const { return notices.isEmpty(); }
    };

    // What a save waits for (bits 2048 / 8192), shown under the Save screen's progress.
    enum class SaveWait { None, Retrying, ForBox };
    struct SaveNote
    {
        SaveWait wait = SaveWait::None;
        QString reason;        // Retrying: duo_pocket_save_problem's words ("" none)
        bool operator==(const SaveNote& o) const { return wait == o.wait && reason == o.reason; }
        bool operator!=(const SaveNote& o) const { return !(*this == o); }
    };

    // --- fed by PocketKeeper (emulator thread) ---
    // duo_pocket_info's JSON after an open (fresh: a new open of a slot, which forgets what was
    // told) or after a frame that may have changed the notices
    void opened(const QJsonObject& info, bool fresh);
    // one frame's duo_pocket_frame bits; problem = duo_pocket_save_problem (read only while a
    // retry is told: "" none)
    void framed(melonDS::u32 bits, const QString& problem);
    // the bits whose frame may have changed the notices (PocketKeeper reads info() again then)
    static bool MayChangeNotices(melonDS::u32 bits);
    // a frame's bit 2048 (PocketKeeper reads duo_pocket_save_problem then)
    static bool Retrying(melonDS::u32 bits);
    // a frame's bit 64: a new game started in this slot (PocketKeeper calls newGame())
    static bool NewGame(melonDS::u32 bits);
    // a new game: what was told is forgotten (its notices, a set_aside of the old game's files,
    // are its own), before the notices are read again
    void newGame() { told.clear(); }
    // the store closed (the cart ejected), or a fresh open: nothing is waiting any more
    void clear();

    // --- what the screens ask (emulator thread) ---
    const LoadCard& loadCard() const { return card; }
    // the player said OK to a card of `generation` that showed its first `notices` notices and
    // `kept` copies: those go; any that came after it (a commit's set_aside between the OK and
    // this) stay for a next card. An OK from before a clear() changes nothing
    void dismissLoadCard(melonDS::u32 generation, int notices, int kept);
    const SaveNote& saveNote() const { return save; }
    // the latest Pokemon sent to the game's box, told once, by one of two: the caught screen if it
    // was the catch (catchClaims: true = the screen says it), else the map's note (mapNote with
    // the words). Called each frame by the shell
    void tellToBox(const std::function<bool(Goes)>& catchClaims,
                   const std::function<void(const QString& title, const QString& line)>& mapNote);
    // tests (the control port): the notices as if an open had said so (told again even if told
    // before). The bits are put in by PocketKeeper::warnTest, before this sees a frame
    void injectNotices(const QStringList& notices);

    // --- the words (one place; every screen takes them from here) ---
    static QString CardTitle();                                   // the load card's title
    static QStringList CardLines(const LoadCard& c);              // its paragraphs, one per notice
    static QString CardKept(const LoadCard& c);                   // "Kept beside your save: …" ("" none)
    static QString SaveLine(const SaveNote& n);                   // under the Save screen's progress
    static QString SaveDetail(const SaveNote& n);                 // its second, smaller line ("" none)
    // the caught screen's early line ("Goes to …: your party is full.") and its last one
    // ("<name> went to …"), for where the catch goes
    static QString CatchGoes(Goes g);
    static QString CatchWent(Goes g, const QString& name);
    // the map's note for a Pokemon sent to the box outside a catch: its title and line
    static QString BoxNoteTitle();
    static QString BoxNoteLine(Goes g);
    static const char* Key(Goes g);                               // tests: "store", "full", ...

    QJsonObject state() const;                                    // control port: state.pocket_warnings

private:
    void addNotices(const QJsonObject& info);
    LoadCard card;
    QStringList told;          // notices told since the last fresh open
    SaveNote save;
    int forBoxFrames = 0;      // frames since the last bit 8192 (the note stays a moment)
    Goes toBox = Goes::NoStore;
    int boxesTold = 0;         // tests: how many Pokemon went to the box since the last open
};

#endif
