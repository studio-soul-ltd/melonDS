/*
    Duotone: the Crate Terminal's item moves between the island's Crates and the game's Bag
    (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md "Plan: 4c-3b branch 2", point 1,
    and its "Review fixes").

    The Crates are the store's (the app), the Bag the game's (its RAM, its save). A move touches
    both, one side at a time, each side giving first, so nothing is ever in both:
      Out   Crates -> Bag (take some out, Collect all): the store takes up to `count` out of the
            Crates first (take_from_crates: held by the move, in neither place), then the game's
            CmdPcBagAdd(item, took) adds what fits, then the store gets back what the Bag didn't
            take (return_to_crates: never refused for room). The game refusing: all of it back.
      In    Bag -> Crates (Put in): the game's CmdPcBagSub(item, count) takes what the Bag holds
            of it, up to that, then the store puts in exactly what the game took (put_in: all of
            it goes in, past the room if need be). The store refusing (only while it can't be
            written): an Undo, queued at once.
      Undo  the items a refused In took out of the Bag, back into the Bag (CmdPcBagAdd). It holds
            the only copy of those items, so it is never dropped quietly: if it can't be sent or
            the game refuses it, it is logged and said as lost, with "please report this", and
            its In's line says the same (never "they stay in your Bag" for what didn't).
    How many moved is the game's to say (pc_screen.h pcMoved: the hand's first u32 once the
    game's `changes` move). The game answers CmdPcBagAdd / CmdPcBagSub and writes that count in
    the same step, and never moves 0 (it refuses: WhyPcBagFull / WhyPcNoItem), so the count is
    always in [1, asked]. Anything else is a protocol break, never guessed quietly: logged, and
    the batch's line says it with "please report this". No count we can read (no hand, 0, past
    ItemMost: gameCount) is taken as nothing moved; a count past what was asked is the game's.

    A batch (Collect all, or one move) shares a tally; the last move to end says what they all
    did in one line (BagMoves::words). PcSteps (MenuPCSteps.h) queues and sends the moves with
    the Pokemon steps (one thing in flight at a time) and calls begin / end; this file talks to
    the store only through a StoreDoor, so it can be tested alone (tests/PcBagMovesTests.cpp).
*/
#ifndef MENUPCBAGMOVES_H
#define MENUPCBAGMOVES_H

#include <QJsonObject>
#include <QString>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "types.h"

namespace PcPage
{
// One move the Crate Terminal asks for: `count` of `item`, which way
struct BagMove
{
    enum class Way { Out, In, Undo };
    int item = 0, count = 0;
    Way way = Way::Out;
};

// What a batch did, said once its last move has ended
struct BagTally
{
    struct Line
    {
        int item = 0;
        BagMove::Way way = BagMove::Way::Out;
        int moved = 0;     // went where it was asked to
        int stayed = 0;    // Out: no room in the Bag, back in the Crates; In: the Crates refused, back in the Bag
        int lost = 0;      // In whose items the Crates refused, or its Undo (when the In's line
                           // isn't in the batch): couldn't go back into the Bag (logged)
        QString storeWhy;  // the store's refusal (its key), if it refused
        // the game's count was a protocol break (logged, said with "please report this"):
        // PastAsked: more than `asked` moved (`moved` is the game's count); None: no count
        enum class Count { Right, PastAsked, None };
        Count count = Count::Right;
        int asked = 0;
    };
    int left = 0;          // moves not ended yet
    std::vector<Line> lines;
    int gameWhy = 0;       // the game's last refusal of an Out or In (IRONMENU's WhyPc...; 0: none)
    int dropped = 0;       // Out / In moves never sent (a Pokemon held in the hand: PcSteps::handHeld)
    int closed = 0;        // Out / In moves never sent (the PC's opening ended first: PcSteps::restart)
};

// A move on its way: the move, what the store took out of the Crates first (Out), its batch
struct BagStep
{
    BagMove move;
    int took = 0;
    std::shared_ptr<BagTally> tally;
};

// How a move's game half ended
struct BagEnd
{
    enum class Kind
    {
        Moved,     // the game moved `n` (1 to ItemMost: gameCount; past what was asked, a break)
        Refused,   // the game refused it: `n` its reason (IRONMENU's WhyPc...)
        NoCount,   // the game's `changes` moved with no count to read (gameCount: `n` what the hand
                   // held, -1 no hand), or the opening ended with the move in flight: taken as
                   // nothing moved, said as a break
        Dropped,   // never sent: a Pokemon held in the hand (PcSteps::handHeld)
        Closed,    // never sent: the PC's opening ended first (PcSteps::restart)
    };
    Kind kind = Kind::Moved;
    int n = 0;
};

// The store as the moves see it (MenuHost::storeChange: a change in, its answer out), and an
// item's name for the words
using StoreDoor = std::function<QJsonObject(const QJsonObject&)>;
using ItemNamer = std::function<QString(int)>;

namespace BagMoves
{
// The most of an item the Bag holds (the game's BagSave_GetItemMax: 999; 1 for a TM, which the
// Crates never take): the most one move asks for, and a count past it is no count
constexpr int ItemMost = 999;

// The game's count, as PcSteps::gameDone reads it from the hand (`said`; none: no hand):
// Moved(said) for 1 to ItemMost, else NoCount. Whether it is past what was asked is end's to
// check (it has the move)
BagEnd gameCount(std::optional<melonDS::u32> said);

// The steps of one batch (each shares its tally)
std::vector<BagStep> batch(const std::vector<BagMove>& moves);

// What begin did: the game command to send (`send`), or the move ended here (nothing for the
// game: an Out whose Crates gave none), with its batch's line if it was the last
struct Begun
{
    bool send = false;
    melonDS::u16 cmd = 0;
    melonDS::u32 a0 = 0, a1 = 0;
    std::optional<QString> said;
};
// A move's first half: an Out's store half (take_from_crates), then the game command for all
Begun begin(const StoreDoor& store, BagStep& step, const ItemNamer& name);

// What end did: its batch's line if it was the last; an Undo to send before anything else (an
// In whose items the Crates refused: already counted in the batch)
struct Ended
{
    std::optional<QString> said;
    std::optional<BagStep> undo;
};
// A move's end: the store's half of what the game did (`how`), or a move never sent (Dropped,
// Closed)
Ended end(const StoreDoor& store, const BagStep& step, BagEnd how, const ItemNamer& name);

// A batch's line: "Into your Bag: Poke Ball ×3. No room in your Bag for Oran Berry ×5: they
// stay in your Crates." (a refusal's words when nothing moved)
QString words(const BagTally& tally, const ItemNamer& name);
}  // namespace BagMoves
}  // namespace PcPage

#endif
