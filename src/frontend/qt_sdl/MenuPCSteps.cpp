/*
    Duotone: the PC page's answers to the game and the store steps among them (GPL-3.0, same as
    melonDS): PcSteps (MenuPCSteps.h). Every answer goes through it, the game's boxes' as well as
    the store's; what a step is: MenuPCStore.h.
*/
#include "MenuPCSteps.h"

#include <QJsonDocument>
#include <QStringList>
#include <algorithm>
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
        if (why == "no_room") return "The Materials in your Bag hold 999 of that already.";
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
    if (why == "no_job") return "Nobody works that.";
    if (why == "no_more_steps") return "It's fully upgraded.";
    if (why == "too_many") return what == "add_route" ? "The island has too many routes." : "The island has too many machines.";
    return QString("That didn't work (%1).").arg(why);
}

using namespace IronMailbox::Menu;

// "Poke Ball ×3, Potion ×2"
static QString BagAmounts(const std::vector<PcStore::BagTally::Line>& lines, int PcStore::BagTally::Line::*count)
{
    QStringList parts;
    for (const auto& l : lines)
        if (l.*count > 0) parts << QString("%1 ×%2").arg(Db().itemName(l.item)).arg(l.*count);
    return parts.join(", ");
}

// What a batch of the Crate Terminal's moves did, in one line: "Into your Bag: Poke Ball ×3. No
// room in your Bag for Oran Berry ×5: they stay in your Crates." (a refusal's words when nothing
// moved at all)
static QString BagWords(const PcStore::BagTally& tally)
{
    std::vector<PcStore::BagTally::Line> out, in;
    for (const auto& l : tally.lines) (l.collect ? out : in).push_back(l);
    QStringList said;
    if (const QString moved = BagAmounts(out, &PcStore::BagTally::Line::moved); !moved.isEmpty()) said << QString("Into your Bag: %1.").arg(moved);
    if (const QString moved = BagAmounts(in, &PcStore::BagTally::Line::moved); !moved.isEmpty()) said << QString("Into your Crates: %1.").arg(moved);
    if (const QString stayed = BagAmounts(out, &PcStore::BagTally::Line::stayed); !stayed.isEmpty())
        said << QString("No room in your Bag for %1: %2 in your Crates.").arg(stayed, out.size() == 1 && out[0].stayed == 1 ? "it stays" : "they stay");
    if (!said.isEmpty()) return said.join(" ");
    switch (tally.why)
    {
    case WhyPcNotOnIsland: return "Use the Pocket Key to take things out of your Crates or put them in.";
    case WhyPcCantStore: return "That can't go in your Crates.";
    case WhyPcBagFull: return "Your Bag has no room for it.";
    case WhyPcNoItem: return "That isn't in your Bag any more.";
    case 0: return "Nothing moved.";
    default: return QString("The game didn't take that (reason %1).").arg(tally.why);
    }
}

void PcSteps::bag(const std::vector<PcStore::BagMove>& moves)
{
    if (moves.empty()) return;
    auto tally = std::make_shared<PcStore::BagTally>();
    tally->left = int(moves.size());
    for (const PcStore::BagMove& m : moves)
    {
        PcStore::Step st;
        st.kind = PcStore::StepKind::Bag;
        st.bag = m;
        st.cmd = m.collect ? CmdPcBagAdd : CmdPcBagSub;
        st.a0 = u32(m.item);
        st.a1 = u32(m.count);
        st.tally = tally;
        step(std::move(st));
    }
}

bool PcSteps::pending() const
{
    if (inFlight) return true;
    for (const Answer& a : queue) if (a.step && a.step->kind != PcStore::StepKind::Store) return true;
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
    if (queue.empty() || inFlight) return n;
    Answer a = queue.front();
    queue.pop_front();
    if ((a.cmd == CmdPcGame || a.cmd == CmdPcBack) && held)
    {
        // (leaving would end our page: the next opening clears the hand)
        n.sent = Sent::Dropped;
        n.message = "A Pokemon is held in the PC: it can't close now. Please report this.";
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
    if (a.step && a.step->kind == PcStore::StepKind::Bag)
    {
        // the Crate Terminal's move: a take out's store half first (the items out of the Crates,
        // held by the step); none there any more: it ends here, no game half
        PcStore::Step& st = *a.step;
        if (st.backToBag) st.took = st.bag.count;
        else if (st.bag.collect)
        {
            const QJsonObject took = host.storeChange(
                {{"do", "take_from_crates"}, {"want", 0x8000 | st.bag.item}, {"count", st.bag.count}});
            st.took = took["ok"].toBool() ? took["count"].toInt() : 0;
            if (st.took <= 0)
            {
                n.sent = Sent::Store;
                n.answer = std::move(a);
                n.done = finishBag(host, st, game, 0);
                return n;
            }
            a.a1 = st.a1 = u32(st.took);
        }
        // (the page's Bag as last read: read again after each of the game's answers and every 30
        // frames; nothing but the page's own moves changes the Bag while the page is up)
        st.before = game.bagCount(st.bag.item);
        bagWhy = 0;
        inFlight = st;
        n.sent = Sent::Game;
        n.answer = std::move(a);
        return n;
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
    if (bagInFlight())
    {
        // (no hand: how many moved is the Bag's, read with the page's next reading)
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
    if (!confirmed || !inFlight) return std::nullopt;
    const PcStore::Step st = *inFlight;
    inFlight.reset();
    confirmed = false;
    if (st.kind == PcStore::StepKind::Bag) return finishBag(host, st, game, std::exchange(bagWhy, 0));
    return finish(host, st, handAfter, ReadMon(handAfter.data(), false).valid, store, game);
}

bool PcSteps::refused(int why)
{
    if (bagInFlight())
    {
        // (the game moved nothing: finishConfirmed gives a take out's items back to the Crates)
        bagWhy = why;
        confirmed = true;
        return false;
    }
    const bool gaveBack = inFlight && inFlight->kind == PcStore::StepKind::GiveBack;
    inFlight.reset();   // (the game did nothing: the store does nothing)
    confirmed = false;
    if (!gaveBack) return false;
    // (never seen: the place it goes back to is empty and was just its own) the hand keeps the
    // only copy: nothing may write it, and the player is told not to close the PC
    held = true;
    fprintf(stderr, "Duotone: pc page: a give-back was refused (%d): the hand holds a Pokemon nothing else does\n", why);
    return true;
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
    case PcStore::StepKind::GiveBack:
    case PcStore::StepKind::Bag: break;
    }
    return d;
}

// A Bag move's end (MenuPCStore.h's StepKind::Bag): how many moved is the Bag's count of the item
// now against when it was sent (the page read the Bag again in the read that saw the game's
// half; `why` != 0: refused, nothing moved). A take out gives back what the Bag didn't take; a
// put in puts in what the Bag gave. Its batch's line once it was the last.
PcSteps::Done PcSteps::finishBag(MenuHost& host, const PcStore::Step& st, const PcGame& game, int why)
{
    const PcStore::BagMove& m = st.bag;
    const int now = game.bagCount(m.item);
    const int most = m.collect ? st.took : m.count;
    const int moved = why != 0 ? 0 : std::clamp(m.collect ? now - st.before : st.before - now, 0, most);
    const QJsonValue want = 0x8000 | m.item;
    PcStore::BagTally::Line line{m.item, moved, 0, m.collect};
    if (st.backToBag)
    {
        // (the Crates refused what the Bag gave: back in the Bag; nothing for the store)
        if (moved < st.took)
            fprintf(stderr, "Duotone: pc page: %d of item %d couldn't go back into the Bag\n", st.took - moved, m.item);
        line = {};
    }
    else if (m.collect && st.took > moved)
    {
        line.stayed = st.took - moved;
        const QJsonObject back = host.storeChange({{"do", "return_to_crates"}, {"want", want}, {"count", line.stayed}});
        if (!back["ok"].toBool())
            fprintf(stderr, "Duotone: pc page: %d of item %d couldn't go back into the Crates (%s): the store follows the save again at the next session\n",
                    line.stayed, m.item, back["error"].toString().toUtf8().constData());
    }
    if (!m.collect && moved > 0)
    {
        const QJsonObject in = host.storeChange({{"do", "put_in"}, {"want", want}, {"count", moved}});
        if (!in["ok"].toBool())
        {
            // (only when the store can't be changed now: the page checked the room) back into the
            // Bag, before anything else
            fprintf(stderr, "Duotone: pc page: the Crates refused %d of item %d from the Bag (%s): back into the Bag\n", moved, m.item,
                    in["error"].toString().toUtf8().constData());
            PcStore::Step back = st;
            back.bag = {m.item, moved, true};
            back.backToBag = true;
            back.cmd = CmdPcBagAdd;
            back.a1 = u32(moved);
            if (back.tally) back.tally->left++;
            line.moved = 0;
            line.stayed = 0;
            if (st.tally) st.tally->why = WhyPcCantStore;
            queue.push_front({back.cmd, back.a0, back.a1, back.a2, std::move(back)});
        }
    }
    Done d;
    if (!st.tally) return d;
    PcStore::BagTally& tally = *st.tally;
    if (line.item != 0) tally.lines.push_back(line);
    if (why != 0) tally.why = why;
    if (--tally.left > 0) return d;
    d.say = true;
    d.message = BagWords(tally);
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
    queue.push_front({gb.cmd, gb.a0, gb.a1, gb.a2, std::move(gb)});
}
}  // namespace PcPage
