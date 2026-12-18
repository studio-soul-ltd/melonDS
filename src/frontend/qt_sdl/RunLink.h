/*
    Duotone: a dungeon run from the app's side (GPL-3.0, same as melonDS). Duotone's
    docs/DUNGEON_REVAMP.md "Built: run-roll" (plan seams 7-9); the game's side is Duotone's
    src/code/dungeon/run.cpp, the words GLOSSARY.md Run, Roll, Roll point, Run loot.

    The game owns the run (record 4 of its save block); the engine owns the effects (the lists,
    the draw, every rule); the app only carries and shows. This is the carrying part, one per game
    (AppShell::runs), stepped every emulated frame:
      - finds the game's IRONRUNS mailbox (Duotone's src/mailboxes/IRONRUNS.json, version 2 or
        later) and reads the run through its `record` pointer (record 4: the dungeon, the run
        number, the roll and its state, the run loot);
      - answers the game's roll ask: rollAsk names the run, the draw is the engine's
        (IronEngine::RunDraw, seeded rollOwner << 32 | rollAsk: a reload without saving draws the
        same roll again), written into rollCodes and then rollAnswer = rollAsk (last). Developer
        builds: IRON_RUN_TEST_ROLL=0x1002,0x2002,... (or "@<file>" holding them) answers with those
        codes instead (tests force a roll);
      - hands the run to the engine whenever it changes (IronEngine::SetRun: the next battle in
        the dungeon's rooms plays with the roll);
      - keeps what the run card and badge show (RunCard.h): the run, its roll, the loot held, and
        a roll that arrived while this app watched (the card shows it once).
    Nothing here decides a rule: what a roll does and which battle it touches are the engine's.

    Threads: step() on the emulator thread; run(), version(), state() with the shell's lock held
    (the shell steps it inside its frame(), under that lock).
*/
#ifndef RUNLINK_H
#define RUNLINK_H

#include <vector>

#include <QJsonObject>

#include "DsRam.h"
#include "types.h"

class RunLink
{
public:
    // One line of run loot held for this run (an owed line, already won, isn't shown).
    struct Loot
    {
        melonDS::u16 id = 0;
        melonDS::u8 count = 0;
        melonDS::u8 kind = 0;   // IRONRUNS LootKind (LootItem, LootMaterial)
        bool operator==(const Loot& o) const { return id == o.id && count == o.count && kind == o.kind; }
    };
    // The run as record 4 has it now.
    struct Run
    {
        bool on = false;                  // a run is on (record 4's state: running)
        melonDS::u16 dungeon = 0;         // its id in Duotone's src/dungeons.json
        melonDS::u32 number = 0;          // record 4's run number
        melonDS::u8 rollState = 0;        // IRONRUNS RollState (none, asked, drawn)
        melonDS::u16 codes[4] = {};       // the roll once drawn (list << 12 | id; 0 = an empty slot)
        std::vector<Loot> held;           // the run loot held for this run
        melonDS::u32 money = 0;           // prize money held (work/run-loot fills it)
        bool operator==(const Run& o) const;
    };

    void step(melonDS::NDS* nds);

    const Run& run() const { return now; }
    melonDS::u32 version() const { return ver; }   // changes when run() or freshRoll() changes
    // The run number whose roll was taken while this app watched the mailbox (its `rolls` count
    // went up: not a roll already in a loaded save), until the card says it was shown; 0 = none.
    melonDS::u32 freshRoll() const { return fresh; }
    void rollShown() { if (fresh) { fresh = 0; ver++; } }

    // control port: state.run {found, on, dungeon, number, roll_state, codes, held, money, fresh,
    // answered, answers, handed}
    QJsonObject state() const;

private:
    bool boxLive(melonDS::NDS* nds, melonDS::u32 a) const;
    void readRun(melonDS::NDS* nds, melonDS::u32 box, Run& out) const;
    void answer(melonDS::NDS* nds, melonDS::u32 box);
    void hand(melonDS::NDS* nds);

    MailboxWatch watch;
    Run now;
    melonDS::u32 ver = 0;
    melonDS::u32 fresh = 0;
    melonDS::u32 seenBox = 0;            // the mailbox whose `rolls` count seenRolls is
    melonDS::u32 seenRolls = 0;          // its rolls taken when last looked (more = a fresh roll)
    melonDS::u32 answered = 0;           // the last ask this app answered (a run number)
    melonDS::u32 answers = 0;            // answers written since start (tests)
    // what the engine was last handed (dungeon 0 = no run) and to which of its links
    // (IronEngine::LinkGeneration: a link made anew, after IronEngine::Forget, is handed the run
    // again), so it is handed only on a change
    melonDS::u16 handedDungeon = 0xFFFF;
    unsigned handedLink = 0;
    melonDS::u16 handedCodes[4] = {};
};

#endif
