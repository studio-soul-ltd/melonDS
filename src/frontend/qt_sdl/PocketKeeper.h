/*
    Duotone: the Pocket Dimension's store file beside each save (GPL-3.0, same as melonDS).

    Each save has a store file beside it (Duotone.slot2.sav -> Duotone.slot2.pocket, its backup
    Duotone.slot2.pocket.bak; docs/POCKET_DIMENSION.md "Built: the store's own file"). Everything
    about those files (their names, which one loads, the crash-safe write, the tie to the save's
    record 3) is the engine library's (engine/pocket-keep through duo_pocket_*, duo_engine.h):
    this file only holds the handle and calls it at the right moments.

    PocketKeeper: one per EmuInstance, beside its SaveManager:
      open      when the ROM's save is read (EmuInstance::loadROM) and when the save memory is
                read again from another file (a save state with melonDS's "move the save with the
                state" option: EmuInstance::setSavePath, with the emulator's save memory)
      openCopy  when a second window with no save of its own starts from the first window's
                (EmuInstance::loadROM): that save's store comes under this window's names
      retarget  when the emulator starts writing the save to another file without reading it
      importFrom  after "Import savefile" put another file's bytes in the save memory
                (EmuInstance::importSave)
      commit    by hand: the control port's `pocket` command (IronControl,
                tools/debug/pocket_store.py); in play the game's save asks through `frame`.
                Each commit (both ways) has the save memory written to the .sav first
                (SaveManager::FlushNow, handed to the engine as write_sav), so the disk's save
                names the store file the commit keeps as its backup (docs/POCKET_DIMENSION.md
                "Built: save safety", the save-safety review's L2)
      close     when the cart is ejected
      frame     once an emulated frame (EmuThread, after IronEngine::Frame): the island's clock
                once a second (runClock: duo_pocket_clock, the device's clock and a timer that
                keeps counting in sleep; the first tick of an open store and one after a long gap
                are wakes; docs/POCKET_DIMENSION.md "Plan: piece 4c-1"), and the game's IRONPOCK
                mailbox (duo_pocket_frame, engine/capi/src/pocket_link.rs): the Pokemon the game
                hands over instead of a PC box go into the store, and each save asks for the
                store's write first (the tie goes into record 3; a failed write = the game's
                "couldn't save"). Only ROMs built with the build switch pocket_store have the
                mailbox; without it this does nothing.
      forgetGame  after a save state is loaded (EmuInstance::loadState): the game in memory is
                another moment's, so the next frame takes it as a new session (the store opens
                again from the save memory)
      pcHead / pcView / pcChange  the PC page's Store mode (MenuPC.cpp "Store mode", through
                MenuHost's storeHead / storeView / storeChange): whether to show the store and
                whether it changed, what it holds, and one change the page makes
                (duo_pocket_pc_head / duo_pocket_view / duo_pocket_pc, engine/capi/src/pocket_pc.rs)
      linkTest  tests only (the control port's `pocket` `link`, dev apps): the link not answering
                at all, and a cap on the store's room; kept for every store this keeper opens
                (a reset opens the store again)
      serving   whether the store serves the running game (the load card waits for it)
      whereNow  where a Pokemon the game puts away now goes, and why the PC box when there is a
                store (duo_pocket_where_now: the caught screen's words)
      warnings  what the player hears (PocketWarnings.h): fed here after each open and with each
                frame's bits; the App shell hands it to the screens that show it

    SaveFiles: for every place in the app that renames a save (the save screen's delete; an
    import goes through PocketKeeper): the save and its store files move together, and nothing
    here spells the store's names. (The app's one save copy, a second window starting from the
    first window's save, is PocketKeeper::openCopy; another would be one more call over
    pocket-keep's rules.)

    Threads: the emulator thread only (loadROM, reset, state loads, IronControl::Frame, the
    import message all run there); the save screen calls only SaveFiles (no handle).
*/
#ifndef POCKETKEEPER_H
#define POCKETKEEPER_H

#include <string>
#include <vector>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "PocketWarnings.h"
#include "types.h"

namespace melonDS { class NDS; }

class SaveManager;
struct DuoPocket;

namespace SaveFiles
{
// A save and its store files renamed to another save's names (a delete keeps it as
// <save>.deleted-<date>). False on failure; `error` then says why.
bool Rename(const std::string& from, const std::string& to, QString* error = nullptr);
}

class PocketKeeper
{
public:
    PocketKeeper() = default;
    ~PocketKeeper();
    PocketKeeper(const PocketKeeper&) = delete;
    PocketKeeper& operator=(const PocketKeeper&) = delete;

    // The store of the save at `sav` (bytes = the save as the emulator holds it; null: read it).
    void open(const std::string& sav, const melonDS::u8* bytes, size_t len);
    // The save at `sav` starts as a copy of the save at `origin` (bytes = that save as read).
    void openCopy(const std::string& sav, const std::string& origin, const melonDS::u8* bytes, size_t len);
    void retarget(const std::string& sav);
    // A save imported from `from` (its bytes as put in the save memory): its store comes along.
    // "" = it did; else why not (the store is then opened as the imported save says: never the
    // slot's old one).
    QString importFrom(const std::string& from, const melonDS::u8* bytes, size_t len);
    // The game is saving (the trainer + secret ID of the game in memory): `nds`'s save memory
    // written to `save`'s file first (either null: not written), then the store written as its
    // next generation; `tie` (24 bytes, record 3's layout) filled. "" = written, else why not.
    // A failed write-out doesn't stop the commit and isn't logged here: info()'s `written_out`
    // says how it went (a save ask's commit through frame() is logged by the link).
    QString commit(melonDS::u32 trainer, struct DuoPocketTie* tie, melonDS::NDS* nds, SaveManager* save);
    void close();
    bool isOpen() const { return handle != nullptr; }
    // Once an emulated frame: the game's IRONPOCK mailbox (see above). `save` = the save memory's
    // SaveManager (null: none), written out before each store commit.
    void frame(melonDS::NDS* nds, SaveManager* save);
    // A save state was loaded.
    void forgetGame();
    // Where the game would put a Pokemon away now (the caught screen's words; NoStore when closed).
    PocketWarnings::Goes whereNow(melonDS::NDS* nds) const;
    // The store serves the running game: a game without the Pocket Dimension, or one not reached
    // yet, has none (pcHead's `serving`). Emulator thread.
    bool serving(melonDS::NDS* nds) const { return pcHead(nds)["serving"].toBool(); }
    // What the player should hear (PocketWarnings.h); emulator thread
    PocketWarnings& warnings() { return said; }
    // The props of Pokemon that are gone, back in the wardrobe's collection (duo_dressing_give_back: `wardrobe`
    // = the record's `len` bytes, party = its address, on = the game has the Pocket). Nothing is changed while
    // the store can't say who is in it. Emulator thread.
    void giveBackProps(melonDS::NDS* nds, melonDS::u8* wardrobe, size_t len, melonDS::u32 party, bool on) const;
    // The PC page: duo_pocket_pc_head's JSON (serving, writable, revision: asked often) and
    // duo_pocket_view's for the game in `nds` (empty when closed), and one change
    // (duo_pocket_pc's request and answer; {ok: false, error} when closed or not JSON).
    QJsonObject pcHead(melonDS::NDS* nds) const;
    QJsonObject pcView(melonDS::NDS* nds) const;
    QJsonObject pcChange(const QJsonObject& change);
    // The Pocket Key's first use at a PC: the island opened for good (pcChange's open_island, on the
    // two clocks runClock reads; kept by the next save). "" or why not. Emulator thread.
    QString openIsland();
    // One stored Pokemon, by its member id (the Moves page's StoredHome: MovesHome.h): its record
    // as the store's view holds it (empty: closed, or no such member); its record written back
    // (the store's "set": refused for another PID; false = not written); its level-ups from work
    // seen (the store's "seen", sent only when it has some: the island's "!" goes). The change's JSON shapes are SetChange /
    // SeenChange, shared with the PC page's steps (PcStore::storeHalf, StoreGrid::seen).
    std::vector<melonDS::u8> memberRecord(melonDS::NDS* nds, melonDS::u32 member) const;
    bool setMemberRecord(melonDS::u32 member, const std::vector<melonDS::u8>& record);
    void memberSeen(melonDS::NDS* nds, melonDS::u32 member);
    static QJsonObject SetChange(melonDS::u32 member, const std::vector<melonDS::u8>& record);
    static QJsonObject SeenChange(melonDS::u32 member);
    // A record as the store's JSON carries it (hex), and back (empty: not hex).
    static QString RecordText(const std::vector<melonDS::u8>& record);
    static std::vector<melonDS::u8> RecordBytes(const QString& text);
    // What covers tile (x, z) of the island's land and who can clear it (duo_pocket_obstacle's
    // JSON; empty: nothing there, or closed). Emulator thread.
    QJsonObject obstacle(int x, int z) const;
    // What the island's factory shows (duo_pocket_factory's JSON: the Materials and the Crates,
    // what can be built, the machines, the routes, who could carry; empty: closed). Emulator thread.
    QJsonObject factory() const;
    // The player's Materials, for our Bag's Materials tab (duo_pocket_materials's JSON:
    // {materials, most}; they stand without the island; empty: closed). Emulator thread.
    QJsonObject materials() const;
    // The "While you were away" card (Pocket 4c-3b branch 3): what happened since the player last
    // looked at the island and whether the card is due (duo_pocket_away's JSON; empty: closed),
    // and the player looking at it now (duo_pocket_away_seen: the counts start again; not a PC
    // page change, the store is only written with the next save). Emulator thread.
    QJsonObject away() const;
    void awaySeen();
    // Who fits an island task (docs/POCKET_DIMENSION.md "Plan: the fit piece", D1c):
    // duo_pocket_recommend's JSON for `asked` ({"machine": N} or {"tile": [X, Z]}; empty: closed,
    // or nothing there); whether the "isn't a good fit" heads-up is due (duo_pocket_fit_tip; each
    // showing is the PC page's store change {"do":"fit_tip_seen"}). Emulator thread.
    QJsonObject recommend(const QJsonObject& asked) const;
    bool fitTip() const;
    // Where every route's carrier is now (duo_pocket_island_walks's JSON, for the island view;
    // empty: no store). Emulator thread.
    QByteArray walks() const;
    // How many times the island's clock has run (once a second, and for each play): the
    // island's page asks for the walks again when it moves on (review R8). Emulator thread.
    int clockStep() const { return clockSteps; }
    // The island's clock moved on for what the player did (0 a battle won, 1 a dungeon room, 2 a
    // Gym won: duo_pocket_play). False when refused (closed, an unknown `what`). Emulator thread.
    bool play(int what);
    // The island's layout of what the store holds (duo_pocket_island_layout's JSON; empty when
    // closed): the PC page's island view (MenuPCIsland.h). Emulator thread.
    QByteArray pcIsland() const;
    // Tests: serve = the link answers; roomCap >= 0 caps the store's room (< 0: no cap).
    void linkTest(bool serve, long long roomCap);
    // Tests (the control port's `pocket` `badges`): the island's rules count `badges` Gym badges
    // (0-8; -1 the game's own count again), so a test can unlock a building
    // (duo_pocket_test_badges); "" or why not. Emulator thread.
    QString badgesTest(int badges);
    // Tests (the control port's `pocket` `materials`): `count` of material `material` put in the
    // player's Materials as a dungeon's drops are (duo_pocket_test_materials); "" or why not. Writes
    // to the save: test windows only. Emulator thread.
    QString materialsTest(int material, int count);
    // Tests (the control port's `pocket` `warn`): the notices as if an open had said them, and
    // `bits` as if each of the next `frames` frames' duo_pocket_frame had said them too (with
    // `problem` as the save problem's reason while the store gives none): the cases a test window
    // can't make (a gift to the box, every box full). Emulator thread.
    void warnTest(melonDS::u32 bits, const QStringList& notices, const QString& problem, int frames);

    // duo_pocket_info's JSON (empty when closed).
    QJsonObject info() const;

private:
    int clockSteps = 0;           // see clockStep()
    // after an open: the log line, and the notices for the player (fresh: a new open of the slot)
    void opened(const char* how, bool fresh);
    void logOpened(const char* how) const;
    // the test switches put on a store just opened
    void applyTest();
    // the island's clock, once a second (duo_pocket_clock; see frame above)
    void runClock();
    DuoPocket* handle = nullptr;
    // the timer's second at the last clock call (NoClock: none since the store opened)
    static constexpr melonDS::u64 NoClock = ~melonDS::u64(0);
    melonDS::u64 clockAt = NoClock;
    bool testServe = true;
    long long testRoomCap = -1;
    // warnTest: bits added to the next frames, and the reason they bring
    melonDS::u32 testBits = 0;
    int testFrames = 0;
    QString testProblem;
    PocketWarnings said;
};

#endif
