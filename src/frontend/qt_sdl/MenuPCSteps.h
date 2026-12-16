/*
    Duotone: the PC page's answers to the game, and the store steps among them (GPL-3.0, same as
    melonDS). MenuPCStore.h says what a step is (the game's half through the hand, then the
    store's); PcSteps carries them out, one at a time:

      queue      the answers the page wants to send, in order (plain game commands, and steps);
      next()     the front one, once nothing is in flight: a step lends the hand its record first
                 (writeRam goes before the answer), and is then in flight; a Store step (no game
                 part) is finished there and then;
      gameDone() the game's `changes` moved while a step was in flight: its half went through,
                 the hand as the game left it is kept;
      finishConfirmed() / finish(): the store's half (storeHalf), a refusal said as it is, and a
                 Pokemon the game left in the hand always given a home (the store, or GiveBack:
                 pushed to the queue's front);
      refused()  the game refused the answer in flight: the store does nothing; a refused GiveBack
                 leaves the hand holding the only copy (handHeld: no step may write it, the page
                 won't close).
    The Crate Terminal's item moves (MenuPCBagMoves.h: their own protocol, BagMoves) share the
    queue, so one thing is in flight at a time: each phase hands a Bag move to BagMoves once
    (next: begin, or end unsent while the hand is held; gameDone: the game's count from the hand,
    BagMoves::gameCount; refused; finishConfirmed: end; restart: the ones cut short, ended at the
    next finishConfirmed). An Undo it gives back goes to the queue's front.

    It talks to the host (MenuScreens.h) only through answer / writeRam / storeChange, and to the
    page through what finish returns (Done): MenuPC applies it.
*/
#ifndef MENUPCSTEPS_H
#define MENUPCSTEPS_H

#include <QString>
#include <deque>
#include <optional>
#include <utility>
#include <vector>

#include "MenuPCBagMoves.h"
#include "MenuPCGame.h"
#include "MenuPCStore.h"
#include "MenuScreens.h"

namespace PcPage
{
class StoreGrid;

class PcSteps
{
public:
    struct Answer
    {
        melonDS::u16 cmd = 0;
        u32 a0 = 0, a1 = 0, a2 = 0;
        std::optional<PcStore::Step> step;
        std::optional<BagStep> bag;   // a Crate Terminal move (cmd and its arguments: BagMoves::begin's)
    };
    // What the page does about a step's end
    struct Done
    {
        bool say = false;      // show `message`
        QString message;
        bool dropDone = false; // the line for "it went through" no longer says what happened
        int select = -1;       // the key to pick (a Pokemon just stored)
    };
    // What next() did
    // (Store: ended without the game: a Store step, or a Bag move that needed or could have no game half)
    enum class Sent { Nothing, Game, Store, Dropped };
    struct Next
    {
        Sent sent = Sent::Nothing;
        Answer answer;         // Game: what to answer (the page answers it); Store: the step finished
        QString message;       // Dropped: why
        Done done;             // Store: its end
    };
    // What a refusal of the answer in flight was (refused())
    enum class Refusal
    {
        Step,       // a step's or a plain answer's: the page says it (its own words for the game's reason)
        HandHeld,   // a give-back's: the hand holds a Pokemon nothing else does
        Said,       // a Bag move's: its end says it (BagMoves::end, through finishConfirmed)
    };

    void send(melonDS::u16 cmd, u32 a0 = 0, u32 a1 = 0, u32 a2 = 0) { queue.push_back({cmd, a0, a1, a2, std::nullopt, std::nullopt}); }
    void step(PcStore::Step st) { queue.push_back({st.cmd, st.a0, st.a1, st.a2, std::move(st), std::nullopt}); }
    // the Crate Terminal's moves of items, one batch (one line said when the last has ended)
    void bag(const std::vector<BagMove>& moves);
    // a new opening: nothing queued or in flight, the hand free (the game clears it). The Bag moves
    // it cuts short end at the next finishConfirmed (their batches' lines said; a lost Undo too)
    void restart();

    // A step or a Bag move queued or in flight (Close waits for them; a queued Store step doesn't count)
    bool pending() const;
    // A give-back was refused: the hand holds a Pokemon nothing else does
    bool handHeld() const { return held; }
    bool busy() const { return inFlight.has_value() || bagMove.has_value(); }
    int queued() const { return int(queue.size()); }
    // A step queued or in flight reads or changes this stored Pokemon: its record and its place
    // are taken when it is queued, so a second one would act on a stale copy (review B1)
    bool touching(u32 member) const;
    // The Pokemon on their way (a move queued or in flight: the island and its strip show them
    // faded where they were): a stored one's key (Out, a Store move), the game place an Out
    // goes to (a Pokemon there swaps into the store), the game place an In leaves (a party row)
    std::vector<int> onTheirWay() const;

    // The next answer, once nothing is in flight. The page sends a Game one itself (after its own
    // leaving: CmdPcGame / CmdPcBack)
    Next next(MenuHost& host, const StoreGrid& store, const PcGame& game);
    // The game's `changes` moved: a step in flight had its half carried out
    void gameDone(const MenuReader& r, u32 hand);
    // The step whose game half went through: its store half now (first, the Bag moves restart cut short)
    std::optional<Done> finishConfirmed(MenuHost& host, const StoreGrid& store, const PcGame& game);
    // The game refused the answer in flight
    Refusal refused(int why);

private:
    Done finish(MenuHost& host, const PcStore::Step& st, const std::vector<u8>& handNow, bool handHolds, const StoreGrid& store, const PcGame& game);
    void giveBack(const PcStore::Step& in, const PcGame& game, bool undo = false);
    // what a Bag move's end means for the page (its batch's line), its Undo queued first
    Done bagEnded(BagMoves::Ended e);

    std::deque<Answer> queue;
    std::optional<PcStore::Step> inFlight;  // the step the game is carrying out (one at a time: the hand)
    bool confirmed = false;                 // its half went through (gameDone)
    std::vector<u8> handAfter;              // the hand then
    bool held = false;                      // a give-back was refused (handHeld)
    std::optional<BagStep> bagMove;         // the Bag move the game is carrying out (instead of a step)
    std::optional<BagEnd> bagEnd;           // how its game half ended (gameDone / refused)
    std::vector<std::pair<BagStep, BagEnd>> unended;   // Bag moves a new opening cut short (restart): finishConfirmed ends them
};
}  // namespace PcPage

#endif
