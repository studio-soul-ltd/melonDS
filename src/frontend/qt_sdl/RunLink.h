/*
    Duotone: a dungeon run from the app's side (GPL-3.0, same as melonDS). Duotone's
    docs/DUNGEON_REVAMP.md "Built: run-roll" (plan seams 7-9); the game's side is Duotone's
    src/code/dungeon/run.cpp, the words GLOSSARY.md Run, Roll, Roll point, Run loot.

    The game owns the run (record 4 of its save block); the engine owns the effects (the lists,
    the draw, every rule); the app only carries and shows. This is the carrying part, one per game
    (AppShell::runs), stepped every emulated frame:
      - finds the game's IRONRUNS mailbox (Duotone's src/mailboxes/IRONRUNS.json, version 8 or
        later) and reads the run through its `record` pointer (record 4: the dungeon, the run
        number, its Rolls and their states, the run loot);
      - answers the game's asks for a Roll: rollAsk names the run and rollIndex which of its Rolls,
        the draw is the engine's (IronEngine::RunDraw, seeded rollOwner << 32 | rollAsk: a reload
        without saving draws the same Roll again; a run joined in co-op by its first player's owner
        and number, so both games draw the same), written into rollCodes and then rollAnswer =
        rollAsk (last). Developer builds: IRON_RUN_TEST_ROLL=0x1002,0x2002,... (or "@<file>" holding
        them) answers with those codes instead (tests force a Roll; the run's Rolls apart by ";",
        one without codes of its own is drawn);
      - hands the run to the engine whenever it changes (IronEngine::SetRun: the next battle in
        the dungeon's rooms plays with all its Rolls);
      - carries a run shared with the co-op partner ("Built: run-coop"): our run as it is
        now, or none, to the co-op client (CoopSession::runFrame), and its orders into the mailbox
        (joinDungeon ... sharedRolls, joinRolls: the partner's run, which ours joins when it starts
        in there, and its Rolls once drawn), all 0 when alone. Beside a partner's run without one of our own
        (the dungeon is cleared here) the engine plays our battles with the partner's Rolls (help), and holds no loot of ours;
      - keeps what the run card and badge show (RunCard.h): the run, its Rolls, the loot held, and
        the Rolls that arrived while this app watched (the card shows each once);
      - carries the run loot ("Built: run-loot"): a run battle's drops the engine held
        (IronEngine::TakeRunFinds) handed to the game's finds inbox in a batch (findSeq ...
        findDone; a developer's Material too: addTestFind): finds that come while the game hasn't
        taken the batch yet are added to it, so a battle's drops all reach the game at its first
        field step after the battle; the game's store asks answered through the Pocket's store
        (PocketKeeper::pcChange run_loot: a Material into the Materials then the Crates, an item
        into the Crates if the Crates take it), storeTaken then storeAnswer in the same step as
        the store's change; and the clear's report read into payout() (what went to the Bag, the
        Materials, the Crates, what of the clear's waits), for the payout card.
        What is the player's at once ("Built: run-share": a find the engine let them keep, the
        paid part of a prize) and what is held are events (takeEvents: the card's toast);
      - reads what a run lost without its boss beaten had still held into lost(), for the lost card;
      - says which outfit props the run has (duo_run_props: once, at the run's start) and how likely
        one turns up; the game holds them itself (run.cpp rule 18), and each one held is an event.
      - takes the dungeons a new badge opened again for the notice (takeReopened; the words are the
        engine's, duo_run_open_again).
    Nothing here decides a rule: what a roll does and which battle it touches are the engine's;
    what is held, paid, owed and lost is the game's (run.cpp rules 12-14, 20); where the store puts a thing
    is the store's; what the partner's run means for ours is the co-op client's
    (coop/client/src/run.rs).

    Every handshake is with one game: a new boot or a save state loaded (AppShell::forgetGame)
    forgets them all (forgetGame), as does a new mailbox.

    Threads: step() on the emulator thread; run(), version(), state(), forgetGame() with the
    shell's lock held (the shell steps it inside its frame(), under that lock).
*/
#ifndef RUNLINK_H
#define RUNLINK_H

#include <array>
#include <deque>
#include <optional>
#include <utility>
#include <vector>

#include <QJsonObject>

#include "DsRam.h"
#include "IRONRUNS_reader.h"
#include "RunEvents.h"
#include "types.h"

class CoopSession;
class PocketKeeper;

class RunLink
{
public:
    // One line of run loot held for this run (an owed line, already won, isn't shown).
    struct Loot
    {
        melonDS::u16 id = 0;
        melonDS::u8 count = 0;
        melonDS::u8 kind = 0;   // IRONRUNS LootKind (LootItem, LootMaterial, LootProp)
        bool operator==(const Loot& o) const { return id == o.id && count == o.count && kind == o.kind; }
    };
    // A run's Rolls (IRONRUNS.json RunRecord): at most three, four slots each.
    static constexpr int MaxRolls = 3, RollSlots = 4, MaxCodes = MaxRolls * RollSlots;
    // The run as record 4 has it now.
    struct Run
    {
        bool on = false;                  // a run is on (record 4's state: running)
        melonDS::u16 dungeon = 0;         // its id in Duotone's src/dungeons.json
        melonDS::u32 number = 0;          // record 4's run number
        melonDS::u8 rollStates[MaxRolls] = {};   // each Roll's IRONRUNS RollState (none, asked, drawn)
        melonDS::u16 codes[MaxCodes] = {};       // the Rolls once drawn, one after the other (list << 12 | id; 0 = an empty slot)
        melonDS::u8 rollCount = 0;        // record 4's rollCount: the Rolls the player's milestones gave it
        melonDS::u32 rolls = 0;           // how many it has in all, drawn or ahead (the mailbox's runRolls)
        melonDS::u8 drawn() const;        // the Rolls drawn: bit i = Roll i
        // the name both games know the run by: its first player's owner and run number (ours, but
        // for a run joined in co-op)
        melonDS::u32 firstOwner = 0, firstNumber = 0;
        bool joined = false;              // it is the partner's run, joined at the Way in
        std::vector<Loot> held;           // the run loot held for this run
        melonDS::u32 money = 0;           // prize money held (work/run-loot fills it)
        bool operator==(const Run& o) const;
    };

    // A run won: what its clear paid and where (the payout card; run.cpp rule 14).
    struct Payout
    {
        melonDS::u32 run = 0;                 // its run number (0: none yet)
        melonDS::u32 money = 0;               // the prize money paid
        std::vector<Loot> bag;                // into the Bag
        std::vector<Loot> props;              // outfit props, into the collection
        std::vector<Loot> materials, crates;  // into the store (the Materials, the Crates)
        std::vector<Loot> waiting;            // the clear's lines still owed: waiting for room (Q7)
    };
    // A run left or lost with something still held: what went with it (the lost card; run.cpp rule 20).
    struct Lost
    {
        melonDS::u32 run = 0;                 // its run number (0: none yet)
        melonDS::u32 money = 0;
        std::vector<Loot> loot;
    };

    // `pocket`: the Pocket's store for the game's store asks (null: none answered). `coop`: the
    // session a run is shared through. `follower`: the save's record 8 (null: none), whose waiting find
    // of the day may be an outfit prop.
    void step(melonDS::NDS* nds, PocketKeeper* pocket, CoopSession& coop, const melonDS::u8* follower);
    // The save's record 4 as it is now (none: no game with runs).
    using Record = std::array<melonDS::u8, IronMailbox::Runs::RunRecord::Size>;
    std::optional<Record> record(melonDS::NDS* nds) const;
    // The game in memory is another one (a new boot, a save state loaded): the finds not yet
    // handed (another game's battles) are dropped, and every handshake starts afresh with the
    // mailbox as it now is (the batch handed, the store ask answered, the report seen, the rolls).
    void forgetGame();

    const Run& run() const { return now; }
    melonDS::u32 version() const { return ver; }   // changes when run() or freshRolls() changes
    // The Rolls taken while this app watched the mailbox (its `rolls` count went up: not a Roll
    // already in a loaded save), bit i = Roll i, until the card says they were shown; 0 = none.
    melonDS::u8 freshRolls() const { return fresh; }
    void rollShown() { if (fresh) { fresh = 0; ver++; } }
    // What happened to the run loot since the last call that the player should hear (emulator thread;
    // RunCard's toast, Q12): what was held for a run that has ended since is no longer among them.
    std::vector<RunEvent> takeEvents() { return events.take(); }
    // A find the game itself put into the run loot (the follower's: FollowerLink.h): an event too. (An outfit
    // prop is one already: noteProps.)
    void heldByTheGame(melonDS::u16 item, melonDS::u8 count);
    // The last run won's payout, and a number that changes with each new one.
    const Payout& payout() const { return paid; }
    melonDS::u32 payoutVersion() const { return paidVer; }
    // The same for the last run whose held loot was lost.
    const Lost& lost() const { return gone; }
    melonDS::u32 lostVersion() const { return goneVer; }
    // The items the game put into the Bag from the finds since the last call: the toast tells them, so
    // the map's item card doesn't (FieldPopups::toldElsewhere).
    std::vector<melonDS::u16> takeBagged() { return std::exchange(bagged, {}); }
    // The dungeons a new badge opened again that the player hasn't been told of yet (the game's
    // `reopened`: bit id - 1 each; run.cpp rule 19), taken once `free` (the player walks) has held for
    // FreeFrames: not in the gap between a Gym's battle, its words and its scene. 0 = none.
    melonDS::u32 takeReopened(melonDS::NDS* nds, bool free);
    // Developer builds (control port run_find): a find handed to the game as a run battle's would
    // be (kind IRONRUNS LootItem / LootMaterial, | FindKept: the player's at once), for the run on now.
    void addTestFind(melonDS::u8 kind, melonDS::u16 id, melonDS::u16 count);

    // control port: state.run {found, on, dungeon, number, roll_state and codes (the first Roll's),
    // rolls [{state, codes}], roll_count, run_rolls, held, money, fresh,
    // answered, answers, handed, finds_waiting, finds_handed, find_batches, find_results,
    // store_answers, payout {run, money, bag, props, materials, crates, waiting},
    // money_paid (all put in the wallet at once since power-on), lost {run, money, loot},
    // reopened (not told yet), joined, first_owner, first_number, coop {join, rolled, help}}
    QJsonObject state() const;

private:
    static Loot readLine(melonDS::NDS* nds, melonDS::u32 at);
    bool boxLive(melonDS::NDS* nds, melonDS::u32 a) const;
    void readRun(melonDS::NDS* nds, melonDS::u32 box, Run& out) const;
    void answer(melonDS::NDS* nds, melonDS::u32 box, const Run& next);
    void share(melonDS::NDS* nds, melonDS::u32 box, const Run& next, CoopSession& coop);
    void hand(melonDS::NDS* nds);
    void seeBox(melonDS::NDS* nds, melonDS::u32 box);
    void handFinds(melonDS::NDS* nds, melonDS::u32 box, const Run& next);
    void answerStore(melonDS::NDS* nds, melonDS::u32 box, PocketKeeper* pocket);
    void readPayout(melonDS::NDS* nds, melonDS::u32 box);
    void readLost(melonDS::NDS* nds, melonDS::u32 box);
    void noteMoneyPaid(melonDS::NDS* nds, melonDS::u32 box);
    void noteMoney(const Run& next);
    void sayProps(melonDS::NDS* nds, melonDS::u32 box, const Run& next, const melonDS::u8* follower);
    void noteProps(const Run& next);

    // A find on its way to the game's inbox.
    struct Find
    {
        melonDS::u32 run = 0;
        Loot loot;
    };
    // The batch in the inbox, from its handing until the game takes it (findDone = seq).
    struct Batch
    {
        melonDS::u32 seq = 0;             // its findSeq (0: none handed)
        melonDS::u32 run = 0;             // its finds' run
        std::vector<Loot> lines;
    };

    // The co-op client's orders of this frame (coop.h CoopRunOrders; all 0 when alone).
    struct Shared
    {
        melonDS::u16 joinDungeon = 0;     // the partner's run waits to be joined here
        melonDS::u8 rolled = 0;           // the shared run's Rolls on their way to the game: bit i = Roll i
        melonDS::u16 helpDungeon = 0;     // the partner's run we are beside without one of our own
        melonDS::u16 helpCodes[MaxCodes] = {};   // ... its Rolls
    };

    MailboxWatch watch;
    Shared shared;
    Run now;
    melonDS::u32 ver = 0;
    melonDS::u8 fresh = 0;               // freshRolls()
    static constexpr melonDS::u32 Unseen = ~0u;   // (no mailbox is there)
    melonDS::u32 seenBox = Unseen;       // the mailbox the handshakes below are with (0: none; Unseen: forgotten)
    melonDS::u32 seenRolls = 0;          // its rolls taken when last looked (more = a fresh roll)
    melonDS::u32 answered = 0;           // the last ask this app answered (a run number)
    melonDS::u32 answers = 0;            // answers written since start (tests)
    // what the engine was last handed (dungeon 0 = no run; whether it is our own) and to which of its links
    // (IronEngine::LinkGeneration: a link made anew, after IronEngine::Forget, is handed the run
    // again), so it is handed only on a change
    melonDS::u16 handedDungeon = 0xFFFF;
    bool handedOwn = false;
    unsigned handedLink = 0;
    melonDS::u16 handedCodes[MaxCodes] = {};
    // the run loot (see the top)
    std::deque<Find> finds;              // waiting for the inbox
    Batch batch;                         // in the inbox
    melonDS::u32 findsHanded = 0;        // handed since start (tests)
    melonDS::u32 batches = 0;            // batches written since start, an added-to batch counted again (tests)
    std::vector<int> findResults;        // FindResult of each taken (tests; the last 16)
    melonDS::u32 storeAnswered = 0;      // the last store ask answered (its number)
    melonDS::u32 storeAnswers = 0;       // answered since start (tests)
    Payout coming;                       // a clear's store part (run: its storeClear), until its report comes
    Payout paid;
    melonDS::u32 paidVer = 0, seenPay = 0;     // (seen: the run of the mailbox's last report)
    Lost gone;
    melonDS::u32 goneVer = 0, seenLost = 0;
    melonDS::u32 moneyPaid = 0;          // the mailbox's, as last seen
    std::vector<melonDS::u16> bagged;    // takeBagged()
    static constexpr int FreeFrames = 30;   // (half a second)
    int freeFor = 0;                     // frames the player has been free with a notice due
    melonDS::u32 reopened = 0;           // the mailbox's, as last seen (tests)
    RunEvents events;
};

#endif
