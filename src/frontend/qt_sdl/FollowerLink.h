/*
    Duotone: what the follower Pokemon finds, from the app's side (GPL-3.0, same as melonDS). Duotone's
    docs/FOLLOWERS_PLAN.md "Built: the finds"; the game's side is Duotone's src/code/follower/finds.cpp.

    The game keeps the finds (record 8 of its save block, FollowerRecord) and gives them to the player; the engine owns
    the rules (duo_follower_next); the app knows the date and carries. One per game (AppShell::followerFinds), stepped every
    emulated frame: finds the game's IRONFIND mailbox (Duotone's src/mailboxes/IRONFIND.json; a build without
    followers has none, and then nothing here does anything) and writes what the rules say now into its `answer`. It
    remembers nothing of the game, so another game or a save state loaded needs no forgetting.

    Threads: step() on the emulator thread; state(), comeNow() with the shell's lock held (the shell steps it inside
    its frame(), under that lock).
*/
#ifndef FOLLOWERLINK_H
#define FOLLOWERLINK_H

#include <array>
#include <optional>

#include <QJsonObject>

#include "DsRam.h"
#include "IRONFIND_reader.h"
#include "types.h"

class RunLink;

class FollowerLink
{
public:
    // A find the player has just reached.
    struct Find
    {
        melonDS::u16 item;
        melonDS::u8 count;
        melonDS::u8 outcome;    // FindOutcome (IRONFIND.json): OutcomeHeld = run loot now, as RunLink::Loot
        QString note(melonDS::NDS* nds) const;   // what to say of one that isn't run loot
        // Whether the note stands under the Pokemon's name. Not a full Bag's: it would read as the Pokemon's own words.
        bool named() const { return outcome != IronMailbox::Find::OutcomeFull; }
    };
    // `today`: days since 1970-01-01, 0 = not known. `runs`: the run's own props are drawn first, so that its finds are others.
    std::optional<Find> step(melonDS::NDS* nds, melonDS::u32 today, const RunLink& runs);
    // The save's record 8 as it was in the last frame (null: none), DUO_FOLLOWER_RECORD bytes.
    const melonDS::u8* record() const { return found ? kept.data() : nullptr; }
    // Developer builds (control port follower_find): it runs off now, to a find if there is one, and the player is there
    // at once. `only` = it only runs off: the rest is for the game's own movement.
    void comeNow(bool only) { now = only ? Now::RunsOff : Now::Collected; }

    // control port: state.follower_finds {found, today, dungeon, run, out, wanted, slot, pending, reached, outcome, last {item, count, state},
    // walked_outside, walked_dungeon, since_gesture (seconds), gesture (one is due), outings, day, day_find, finds_run, run_finds}
    QJsonObject state() const;

private:
    enum class Now { No, RunsOff, Collected };

    MailboxWatch watch;
    Now now = Now::No;
    melonDS::u32 seenBox = 0, seenReached = 0;
    // The mailbox and the save's record as they were in the last frame (state(), and what the engine is asked with).
    bool found = false;
    std::array<melonDS::u8, IronMailbox::Find::Size> game{};
    std::array<melonDS::u8, IronMailbox::Find::FollowerRecord::Size> kept{};
};

#endif
