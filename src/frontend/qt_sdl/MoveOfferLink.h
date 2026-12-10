/*
    Duotone: the move offer's mailbox link (GPL-3.0, same as melonDS). Duotone's
    docs/MOVES_SCREEN.md "The app"; GLOSSARY.md "Move offer".

    The game's side (src/code, the IRONMOVE mailbox: src/mailboxes/IRONMOVE.json ->
    IRONMOVE_reader.h, namespace IronMailbox::Move) publishes an offer when the game would ask
    "forget which move?" (a battle's level-up, Rare Candy, a TM, an evolution, a tutor) and asks;
    this link attaches at once (attach = ask) and answers with `choice` (0-3 = forget that slot and
    learn the move, 4 = don't learn it), then answer = ask (last). The game writes the move with its
    own code and messages and sets done = answer. Switched off, it declines (attach = ~ask): the
    game's own screens run. Not listening (tests only: setListening), it leaves the mailbox alone
    and a test script attaches in its place.

    What is open is worked out from the mailbox every frame, not from a change of `ask`: an offer
    attached but not answered (a save state loaded mid-offer, say) opens again (step()).

    No drawing and no input here: the offer's card (MoveOfferScreen.h) shows what is open and
    answers through answer().

    Threads: step() on the emulator thread (RAM); the rest from any thread holding the shell's lock.
    An answer made on the GUI thread is written by the next step().
*/
#ifndef MOVEOFFERLINK_H
#define MOVEOFFERLINK_H

#include "DsRam.h"
#include "MovesRom.h"
#include "types.h"

namespace melonDS { class NDS; }

class MoveOfferLink
{
public:
    struct Offer
    {
        melonDS::u32 ask = 0;               // its stamp (the mailbox's ask)
        int where = 0, move = 0, item = 0, battleId = 0xFF;
        bool pretend = false;               // a test's offer (act "offer"): no mailbox to answer
        int answered = -1;                  // the choice made (-1 none yet)
        bool sent = false;                  // ... and written into the mailbox
    };

    explicit MoveOfferLink(const MovesRom& rom) : rom(rom) {}

    // Emulator thread, every frame: close / attach / open from the mailbox's state, write a queued
    // answer, take a test's pretend offer; not listening, only the pretend offer (an open real one
    // closes)
    void step(melonDS::NDS* nds);

    bool open() const { return isOpen; }                                // an offer is on (answered or not)
    bool waiting() const { return isOpen && offer.answered < 0; }       // ... waiting for the player's answer
    const Offer& current() const { return offer; }
    const MovesMon& mon() const { return who; }
    melonDS::u32 serial() const { return opened; }                      // +1 for every offer opened
    melonDS::u32 changes() const { return changeCount; }                // +1 whenever what is open changed
    // The player's answer (0-3 learn over that slot, 4 don't learn); false = nothing waits for one.
    // A pretend offer closes at once (nothing to wait for).
    bool answer(int choice);
    // a test's pretend offer from the party in RAM (taken by the next step()); no mailbox behind it
    void pretend(int slot, int move, int where);

    bool enabled() const { return on; }
    void setEnabled(bool v) { on = v; }
    // Tests only (control `moves {"act": "listen", "on": false}`): the app leaves the mailbox
    // alone, neither attaching nor declining, so a test script can attach and answer in its place
    // (tools/debug/move_offer.py's game-side steps). Not listening, an open offer closes.
    bool listening() const { return listen; }
    void setListening(bool v) { listen = v; }
    melonDS::u32 box() const { return watch.box; }
    int offers() const { return offerCount; }        // offers attached and opened
    int declined() const { return declineCount; }    // offers declined (switched off)

    // The mailbox's rules apart from RAM (mailbox() reads the fields and carries the answer out),
    // so they can be checked without a running game. Its four stamps:
    struct Stamps { melonDS::u32 ask = 0, attach = 0, answer = 0, done = 0; };
    // Is our open offer (stamp `ask`, our answer written: `sent`) over? present = the live mailbox
    // is still there. Over: it went (a reset), the game moved on or gave up (`ask` changed), it
    // carried our answer out (done), or our answer isn't in RAM any more (a save state from before
    // it: the offer opens again by Next).
    static bool Over(bool present, const Stamps& b, melonDS::u32 ask, bool sent);
    // A mailbox that asks (ask set, not answered, not declined): what to do with it.
    enum class Next { Nothing, Attach, Decline, Reopen };
    // not attached yet: attach (on) or decline (off); attached and we have nothing open: open it
    // again (switched off or not: the game waits for us)
    static Next ForAsking(const Stamps& b, bool on, bool open);

private:
    bool boxLive(melonDS::NDS* nds, melonDS::u32 a) const;
    void mailbox(melonDS::NDS* nds);
    void openFrom(melonDS::NDS* nds, melonDS::u32 box);
    void writeAnswer(melonDS::NDS* nds);
    void takePretend(melonDS::NDS* nds);

    const MovesRom& rom;
    bool on = true;
    bool listen = true;
    bool isOpen = false;
    Offer offer;
    MovesMon who;
    melonDS::u32 opened = 0, changeCount = 0;
    int offerCount = 0, declineCount = 0;
    MailboxWatch watch;                     // the live IRONMOVE (DsRam.h)

    // a test's pretend offer, waiting for step()
    bool pretendWant = false;
    int pretendSlot = 0, pretendMove = 0, pretendWhere = 2;
};

#endif
