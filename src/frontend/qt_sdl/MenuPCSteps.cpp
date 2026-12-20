/*
    Duotone: the PC page's answers to the game and the store steps among them (GPL-3.0, same as
    melonDS): PcSteps (MenuPCSteps.h). Every answer goes through it, the game's boxes' as well as
    the store's; what a step is: MenuPCStore.h.
*/
#include "MenuPCSteps.h"

#include <QJsonDocument>
#include <QStringList>
#include <cstdio>
#include <utility>

#include "MenuPCGrid.h"

namespace PcPage
{
// A refused store change in words: the room, the land's clearing (Pocket piece 4c-1: the card
// offers only those who can, so these come from a drop, or a race), the factory's (4c-2: the
// cards check first, the store again; 4c-3b: a crate picked up whose things the other Crates
// can't take, a crate or a plant set a worker), else the store's own key
static QString StoreRefusal(const PcStore::Step& st, const QString& why, const StoreGrid& store)
{
    const QString what = st.change["do"].toString();
    if (why == "no_room" && what == "remove_machine") return "Your other Crates have no room for what it holds.";
    if (what == "take_from_crates" || what == "put_in")
    {
        // (a material's moves: the Crate Terminal checks first, so these come from a race)
        if (why == "no_room") return "The Materials in your Bag can hold no more of that.";
        if (why == "not_enough") return what == "put_in" ? "Your Bag doesn't hold that many any more." : "Your Crates don't hold that any more.";
    }
    if (why == "no_room") return QString("%1 has no room.").arg(store.placeLabel(st.place));
    if (why == "locked") return "That needs another badge first.";
    if (what == "clear")
    {
        if (why == "not_reached") return "Clear a way to it first.";
        if (why == "too_many") return "Too many Pokemon are clearing already.";
        if (why == "nothing_to_clear") return "There's nothing left to clear there.";
    }
    if (why == "not_cleared") return "The land there isn't cleared yet.";
    if (why == "tile_taken") return "Something already stands there.";
    if (why == "not_enough") return "There aren't enough materials in your Crates or your Bag.";
    if (why == "no_such_machine") return "That machine isn't there any more.";
    if (why == "no_such_route") return "That route isn't there any more.";
    if (why == "bad_route") return "Nothing can be carried that way.";
    if (why == "not_placeable") return "The land placed that: it stays where it is.";
    if (why == "no_building") return "Nothing like that can be built there.";
    if (why == "already_built" && what == "build_on") return "Something is built over it already.";
    if (why == "already_built" && what == "build_upgrade") return "That's built already.";
    if (why == "no_job") return "Nobody works that.";
    if (why == "no_more_steps") return "It's fully upgraded.";
    if (why == "too_many") return what == "add_route" ? "The island has too many routes." : "The island has too many machines.";
    return QString("That didn't work (%1).").arg(why);
}

using namespace IronMailbox::Menu;

// The store and the items' names, as the Bag moves see them (MenuPCBagMoves.h)
static StoreDoor Door(MenuHost& host)
{
    return [&host](const QJsonObject& change) { return host.storeChange(change); };
}
static QString ItemName(int item) { return Db().itemName(item); }

void PcSteps::bag(const std::vector<BagMove>& moves)
{
    for (BagStep& st : BagMoves::batch(moves)) queue.push_back({0, 0, 0, 0, std::nullopt, std::move(st)});
}

void PcSteps::restart()
{
    // the Bag moves still queued or in flight end as everywhere else (BagMoves::end, at the next
    // finishConfirmed: it has the store): one in flight with the end it had, or with no count (the
    // opening that would have said it is gone), the queued ones Closed. An Undo among them is the
    // only copy of its items: logged LOST and said with "please report this"
    if (bagMove)
    {
        fprintf(stderr, "Duotone: pc page: a new opening with a Bag move of item %d in flight\n", bagMove->move.item);
        unended.push_back({std::move(*bagMove), bagEnd.value_or(BagEnd{BagEnd::Kind::NoCount, -1})});
    }
    for (Answer& a : queue)
        if (a.bag) unended.push_back({std::move(*a.bag), BagEnd{BagEnd::Kind::Closed, 0}});
    queue.clear();
    inFlight.reset();
    bagMove.reset();
    bagEnd.reset();
    confirmed = false;
    held = false;
}

PcSteps::Done PcSteps::bagEnded(BagMoves::Ended e)
{
    if (e.undo) queue.push_front({0, 0, 0, 0, std::nullopt, std::move(e.undo)});   // (the only copy of its items: first)
    Done d;
    if (e.said)
    {
        d.say = true;
        d.message = *e.said;
    }
    return d;
}

bool PcSteps::pending() const
{
    if (busy() || !unended.empty()) return true;
    for (const Answer& a : queue) if (a.bag || (a.step && a.step->kind != PcStore::StepKind::Store)) return true;
    return false;
}

bool PcSteps::touching(u32 member) const
{
    if (inFlight && inFlight->touches(member)) return true;
    for (const Answer& a : queue) if (a.step && a.step->touches(member)) return true;
    return false;
}

std::vector<int> PcSteps::onTheirWay() const
{
    std::vector<int> keys;
    auto add = [&keys](const PcStore::Step& st) {
        if (st.kind == PcStore::StepKind::Out)
        {
            keys.push_back(PcStore::memberKey(st.id));
            keys.push_back(st.back);   // (the game place it goes to: a Pokemon there comes into the store)
        }
        else if (st.moves())
        {
            keys.push_back(PcStore::memberKey(st.id));
            if (st.with != 0) keys.push_back(PcStore::memberKey(st.with));
        }
        else if (st.kind == PcStore::StepKind::In)
            keys.push_back(st.back);
    };
    if (inFlight) add(*inFlight);
    for (const Answer& a : queue) if (a.step) add(*a.step);
    return keys;
}

PcSteps::Next PcSteps::next(MenuHost& host, const StoreGrid& store, const PcGame& game)
{
    Next n;
    if (queue.empty() || busy()) return n;
    Answer a = queue.front();
    queue.pop_front();
    if ((a.cmd == CmdPcGame || a.cmd == CmdPcBack) && held)
    {
        // (leaving would end our page: the next opening clears the hand)
        n.sent = Sent::Dropped;
        n.message = "A Pokemon is held in the PC: it can't close now. Please report this.";
        return n;
    }
    if (a.bag)
    {
        // a Crate Terminal move: its first half (BagMoves::begin), then the game's command. Not
        // while the hand holds a Pokemon (the game writes its count there): it ends unsent, its
        // batch still says its line (an Undo's items as lost, loudly)
        BagStep st = std::move(*a.bag);
        n.sent = Sent::Store;
        if (held)
        {
            n.done = bagEnded(BagMoves::end(Door(host), st, {BagEnd::Kind::Dropped, 0}, ItemName));
            return n;
        }
        const BagMoves::Begun b = BagMoves::begin(Door(host), st, ItemName);
        if (!b.send)
        {
            n.done = bagEnded({b.said, std::nullopt});
            return n;
        }
        bagMove = std::move(st);
        n.sent = Sent::Game;
        n.answer = {b.cmd, b.a0, b.a1, 0, std::nullopt, std::nullopt};
        return n;
    }
    if (a.step && a.step->kind == PcStore::StepKind::Store)
    {
        n.sent = Sent::Store;
        n.answer = a;
        n.done = finish(host, *a.step, {}, false, store, game);
        return n;
    }
    if (a.step && held)
    {
        n.sent = Sent::Dropped;
        n.message = "A Pokemon is held in the PC: nothing more can be moved now.";
        return n;
    }
    if (a.step && a.step->toPartyEnd)
    {
        // (the party as it is now: an earlier step may have filled the row it was queued for)
        if (game.leftCount >= 6)
        {
            n.sent = Sent::Dropped;
            n.message = "The party is full.";
            return n;
        }
        a.step->back = int(PcStore::PlaceParty) + game.leftCount;
        a.a1 = a.step->a1 = u32(a.step->back);
    }
    if (a.step)
    {
        // a step: the hand gets its record first (writeRam goes before the answer)
        if (!a.step->lend.empty() && MenuReader::ram(game.hand)) host.writeRam(game.hand, a.step->lend);
        inFlight = a.step;
    }
    n.sent = Sent::Game;
    n.answer = std::move(a);
    return n;
}

void PcSteps::gameDone(const MenuReader& r, u32 hand)
{
    if (bagMove)
    {
        // a Bag move: how many moved, as the game says it (pc_screen.h pcMoved: the hand's first
        // u32), checked by BagMoves (gameCount, then end: [1, asked], else a break, said)
        bagEnd = BagMoves::gameCount(MenuReader::ram(hand) ? std::optional<u32>(r.rd32(hand)) : std::nullopt);
        confirmed = true;
        return;
    }
    if (!inFlight || !MenuReader::ram(hand)) return;
    // the game carried out the step's half: the hand as it left it (finishConfirmed does the store's)
    handAfter.assign(PcStore::RecordBytes, 0);
    r.read(hand, handAfter.data(), PcStore::RecordBytes);
    confirmed = true;
}

std::optional<PcSteps::Done> PcSteps::finishConfirmed(MenuHost& host, const StoreGrid& store, const PcGame& game)
{
    if (!unended.empty())
    {
        // the Bag moves a new opening cut short (restart): their batches' lines, together
        QStringList said;
        for (auto& [st, how] : unended)
            if (const Done one = bagEnded(BagMoves::end(Door(host), st, how, ItemName)); one.say) said << one.message;
        unended.clear();
        Done d;
        d.say = !said.isEmpty();
        d.message = said.join(" ");
        return d;
    }
    if (!confirmed) return std::nullopt;
    if (bagMove && bagEnd)
    {
        BagStep st = std::move(*bagMove);
        const BagEnd how = *bagEnd;
        bagMove.reset();
        bagEnd.reset();
        confirmed = false;
        return bagEnded(BagMoves::end(Door(host), st, how, ItemName));
    }
    if (!inFlight) return std::nullopt;
    const PcStore::Step st = *inFlight;
    inFlight.reset();
    confirmed = false;
    return finish(host, st, handAfter, ReadMon(handAfter.data(), false).valid, store, game);
}

PcSteps::Refusal PcSteps::refused(int why)
{
    if (bagMove)
    {
        // (the game moved nothing: finishConfirmed ends it, a take out's items back to the Crates)
        bagEnd = BagEnd{BagEnd::Kind::Refused, why};
        confirmed = true;
        return Refusal::Said;
    }
    const bool gaveBack = inFlight && inFlight->kind == PcStore::StepKind::GiveBack;
    inFlight.reset();   // (the game did nothing: the store does nothing)
    confirmed = false;
    if (!gaveBack) return Refusal::Step;
    // (never seen: the place it goes back to is empty and was just its own) the hand keeps the
    // only copy: nothing may write it, and the player is told not to close the PC
    held = true;
    fprintf(stderr, "Duotone: pc page: a give-back was refused (%d): the hand holds a Pokemon nothing else does\n", why);
    return Refusal::HandHeld;
}

// A step's end: the store's half of what the game carried out (MenuPCStore.h). A refusal is said
// as it is; a Pokemon the game left in the hand always gets a home (the store, or back to the
// game: GiveBack).
PcSteps::Done PcSteps::finish(MenuHost& host, const PcStore::Step& st, const std::vector<u8>& handNow, bool handHolds, const StoreGrid& store, const PcGame& game)
{
    Done d;
    auto say = [&](const QString& m) { d.say = true; d.message = m; };
    if (st.kind == PcStore::StepKind::GiveBack)
    {
        say("The Pocket Dimension couldn't take it: it went back where it came from.");
        return d;
    }
    const QJsonObject change = PcStore::storeHalf(st, handNow, handHolds);
    if (change.isEmpty())
    {
        if (st.kind == PcStore::StepKind::Edit)
        {
            fprintf(stderr, "Duotone: pc page: the hand didn't hold member %u after the game's change: the store left as it was\n", st.id);
            say("That change reached only the game's copy: the Pocket Dimension kept its own as it was.");
            d.dropDone = true;
        }
        return d;
    }
    const QJsonObject a = host.storeChange(change);
    if (st.quiet) return d;   // (the island's automatic spots: a refusal is reported again next layout)
    if (a["ok"].toBool())
    {
        if (st.kind == PcStore::StepKind::Store) say(st.done);
        if (st.kind == PcStore::StepKind::In && a.contains("id")) d.select = PcStore::memberKey(u32(a["id"].toDouble()));
        return d;
    }
    const QString why = a["error"].toString();
    fprintf(stderr, "Duotone: pc page: the store refused %s: %s\n", QJsonDocument(change).toJson(QJsonDocument::Compact).constData(), why.toUtf8().constData());
    d.dropDone = true;
    switch (st.kind)
    {
    case PcStore::StepKind::In:
        // (the page checked for room first: the store's absolute limit, or it can't be written now)
        giveBack(st, game);
        break;
    case PcStore::StepKind::Out:
        if (handHolds)
        {
            // the swap refused: the party's Pokemon in the hand goes into the Place all the same
            PcStore::Step in;
            in.kind = PcStore::StepKind::In;
            in.place = st.place;
            in.back = st.back;
            const QJsonObject r = host.storeChange(PcStore::storeHalf(in, handNow, true));
            if (!r["ok"].toBool()) giveBack(in, game, true);   // (the swap undone: T itself, the stored record back in the hand: a copy)
            say(QString("The swap went only halfway (%1): both are kept, nothing was lost.").arg(why));
        }
        else say(QString("It came out, but the Pocket Dimension still lists it (%1).").arg(why));
        break;
    case PcStore::StepKind::Release: say(QString("Released, but the Pocket Dimension still lists it (%1).").arg(why)); break;
    case PcStore::StepKind::Edit: say(QString("That change reached only the game's copy (%1).").arg(why)); break;
    case PcStore::StepKind::Store: say(StoreRefusal(st, why, store)); break;
    case PcStore::StepKind::GiveBack: break;
    }
    return d;
}

// The hand's Pokemon back to an empty game place, as a step of its own (MenuPCStore.h GiveBack):
// the party's end, the Battle Box's first free slot (it is kept packed), or the box space it
// left. `undo` = an Out swap's own place T (the stored Pokemon's record comes back into the hand:
// it is still in the store, a copy)
void PcSteps::giveBack(const PcStore::Step& in, const PcGame& game, bool undo)
{
    const int back = undo ? in.back
                   : PcStore::isParty(in.back) ? int(PcStore::PlaceParty) + game.leftCount
                   : PcStore::isBattleBox(in.back) ? int(PcStore::PlaceBattleBox) + game.battleBoxCount() : in.back;
    PcStore::Step gb;
    gb.kind = PcStore::StepKind::GiveBack;
    gb.back = back;
    gb.cmd = CmdPcMove; gb.a0 = PcStore::PlaceHand; gb.a1 = u32(back);
    queue.push_front({gb.cmd, gb.a0, gb.a1, gb.a2, std::move(gb), std::nullopt});
}
}  // namespace PcPage
