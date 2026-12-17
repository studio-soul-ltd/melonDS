/*
    Duotone: the Crate Terminal's item moves (GPL-3.0, same as melonDS): MenuPCBagMoves.h.
*/
#include "MenuPCBagMoves.h"

#include <QStringList>
#include <algorithm>
#include <cstdio>

#include "IRONMENU_reader.h"
#include "MenuPCStore.h"

namespace PcPage
{
namespace
{
using namespace IronMailbox::Menu;
using Way = BagMove::Way;
using Line = BagTally::Line;

QJsonObject Change(const char* what, int item, int count)
{
    return {{"do", what}, {"want", PcStore::ItemWant(item)}, {"count", count}};
}

// a store refusal's key in words (duo_pocket_pc's errors a Crate Terminal move can meet)
QString StoreWords(const QString& why)
{
    if (why == "not_writable") return "the Pocket Dimension can't be changed just now";
    if (why == "island_closed") return "the island isn't open";
    if (why == "not_ready") return "the Pocket Dimension isn't ready yet";
    return why;
}

// a game refusal of an Out or In in words (IRONMENU's WhyPc...)
QString GameWords(int why)
{
    if (why == WhyPcNotOnIsland) return "Use the Pocket Key at a PC to take things out of your Crates or put them in.";
    if (why == WhyPcCantStore) return "That can't go in your Crates.";
    if (why == WhyPcBagFull) return "Your Bag has no room for it.";
    if (why == WhyPcNoItem) return "That isn't in your Bag any more.";
    return QString("The game didn't take that (reason %1).").arg(why);
}

QString Times(const ItemNamer& name, int item, int n) { return QString("%1 ×%2").arg(name(item)).arg(n); }

// what a move asked the game for (CmdPcBagAdd / CmdPcBagSub's count: begin's a1)
int Asked(const BagStep& step) { return step.move.way == Way::Out ? step.took : step.move.count; }

const char* WayName(Way w) { return w == Way::Out ? "take out" : w == Way::In ? "put in" : "undo"; }

// An Undo's items that couldn't go back: onto its In's line (which said them as staying in the
// Bag), so the batch says one thing about them. False when the line isn't in the batch
bool CorrectInLine(BagTally& tally, int item, int lost)
{
    for (auto l = tally.lines.rbegin(); l != tally.lines.rend(); ++l)
        if (l->way == Way::In && l->item == item && !l->storeWhy.isEmpty() && l->stayed >= lost)
        {
            l->stayed -= lost;
            l->lost += lost;
            return true;
        }
    return false;
}

// "Poke Ball ×3, Potion ×2": the lines of `way` with a count in `field`
QString Amounts(const BagTally& tally, Way way, int Line::*field, const ItemNamer& name, int* total = nullptr)
{
    QStringList parts;
    for (const Line& l : tally.lines)
        if (l.way == way && l.*field > 0)
        {
            parts << Times(name, l.item, l.*field);
            if (total) *total += l.*field;
        }
    return parts.join(", ");
}

// the store gets back `n` of `item` the Bag didn't take (never refused for room: only when it
// can't be written, and then the store follows the save again at the next session)
void GiveBack(const StoreDoor& store, int item, int n)
{
    if (n <= 0) return;
    const QJsonObject back = store(Change("return_to_crates", item, n));
    if (!back["ok"].toBool())
        fprintf(stderr, "Duotone: pc page: %d of item %d couldn't go back into the Crates (%s): the store follows the save again at the next session\n", n, item,
                back["error"].toString().toUtf8().constData());
}

// A move ended: its line (if any) into its batch, and the batch's words once it was the last
std::optional<QString> Finish(const BagStep& step, const Line& line, const ItemNamer& name)
{
    BagTally& tally = *step.tally;
    if (line.moved || line.stayed || line.lost || !line.storeWhy.isEmpty() || line.count != Line::Count::Right) tally.lines.push_back(line);
    if (--tally.left > 0) return std::nullopt;
    return BagMoves::words(tally, name);
}
}  // namespace

namespace BagMoves
{
BagEnd gameCount(std::optional<melonDS::u32> said)
{
    if (said && *said >= 1 && *said <= melonDS::u32(ItemMost)) return {BagEnd::Kind::Moved, int(*said)};
    return {BagEnd::Kind::NoCount, !said ? -1 : int(std::min<melonDS::u32>(*said, 0x7FFFFFFF))};
}

std::vector<BagStep> batch(const std::vector<BagMove>& moves)
{
    std::vector<BagStep> steps;
    if (moves.empty()) return steps;
    auto tally = std::make_shared<BagTally>();
    tally->left = int(moves.size());
    for (const BagMove& m : moves) steps.push_back({m, 0, tally});
    return steps;
}

Begun begin(const StoreDoor& store, BagStep& step, const ItemNamer& name)
{
    const BagMove& m = step.move;
    Begun b;
    if (m.way == Way::Out)
    {
        // the store gives first: the items out of the Crates, held by the move
        const QJsonObject took = store(Change("take_from_crates", m.item, m.count));
        step.took = took["ok"].toBool() ? took["count"].toInt() : 0;
        if (step.took <= 0)
        {
            Line line{m.item, m.way};
            line.storeWhy = took["ok"].toBool() ? QString("not_enough") : took["error"].toString();
            b.said = Finish(step, line, name);
            return b;
        }
        if (step.took > m.count)
            fprintf(stderr, "Duotone: pc page: the Crates gave %d of item %d, %d asked: all of them go to the Bag\n", step.took, m.item, m.count);
    }
    b.send = true;
    b.cmd = m.way == Way::In ? CmdPcBagSub : CmdPcBagAdd;
    b.a0 = melonDS::u32(m.item);
    b.a1 = melonDS::u32(m.way == Way::Out ? step.took : m.count);
    return b;
}

Ended end(const StoreDoor& store, const BagStep& step, BagEnd how, const ItemNamer& name)
{
    using Kind = BagEnd::Kind;
    const BagMove& m = step.move;
    BagTally& tally = *step.tally;
    Ended e;
    Line line{m.item, m.way};
    // the game's count: in [1, asked], else a protocol break (logged; the batch says it)
    const int asked = Asked(step);
    const int n = how.kind == Kind::Moved ? how.n : 0;
    if (how.kind == Kind::NoCount)
    {
        fprintf(stderr, "Duotone: pc page: no count from the game for the %s of item %d (%d, %d asked): taken as nothing moved\n", WayName(m.way), m.item, how.n, asked);
        line.count = Line::Count::None;
    }
    else if (n > asked)
    {
        fprintf(stderr, "Duotone: pc page: the game says the %s of item %d moved %d, %d asked: the game's count kept\n", WayName(m.way), m.item, n, asked);
        line.count = Line::Count::PastAsked;
        line.asked = asked;
    }
    const bool sent = how.kind == Kind::Moved || how.kind == Kind::Refused || how.kind == Kind::NoCount;
    if (m.way != Way::Undo && !sent)
    {
        // (never sent: an Out's Crates gave nothing yet, an In's Bag nothing)
        (how.kind == Kind::Closed ? tally.closed : tally.dropped)++;
    }
    else if (m.way == Way::Out)
    {
        // the Bag took n of what the Crates gave (none when refused or no count); the rest goes back
        line.moved = n;
        if (how.kind == Kind::Refused)
        {
            if (how.n == WhyPcBagFull) line.stayed = step.took;
            tally.gameWhy = how.n;
            GiveBack(store, m.item, step.took);
        }
        else if (how.kind == Kind::NoCount) GiveBack(store, m.item, step.took);
        else
        {
            line.stayed = std::max(0, step.took - n);
            GiveBack(store, m.item, line.stayed);
        }
    }
    else if (m.way == Way::In)
    {
        if (how.kind == Kind::Refused) tally.gameWhy = how.n;
        else if (n > 0)
        {
            // the Bag gave n: all of them into the Crates (the game's count is the truth, even past what was asked)
            const QJsonObject in = store(Change("put_in", m.item, n));
            if (in["ok"].toBool()) line.moved = n;
            else
            {
                // (only while the store can't be written) back into the Bag, before anything else
                line.storeWhy = in["error"].toString();
                line.stayed = n;
                fprintf(stderr, "Duotone: pc page: the Crates refused %d of item %d from the Bag (%s): back into the Bag\n", n, m.item,
                        line.storeWhy.toUtf8().constData());
                e.undo = BagStep{{m.item, n, Way::Undo}, 0, step.tally};
                tally.left++;
            }
        }
    }
    else
    {
        // an Undo: the only copy of these items; whatever didn't go back is lost, and said so
        // (on its In's line, so the batch doesn't also say they stay in the Bag)
        // (only fewer than asked is a loss: a count past it is said as a break above)
        if (n < m.count)
        {
            const char* why = how.kind == Kind::Refused ? "the game refused it"
                            : how.kind == Kind::Moved   ? "the game's count"
                            : how.kind == Kind::NoCount ? "no count from the game"
                            : how.kind == Kind::Closed  ? "never sent: the PC's opening ended first"
                                                        : "never sent: a Pokemon is held in the hand";
            fprintf(stderr, "Duotone: pc page: LOST: %d of item %d went back into the Bag of %d the Crates refused (%s, %d)\n", n, m.item, m.count, why, how.n);
            if (!CorrectInLine(tally, m.item, m.count - n)) line.lost = m.count - n;
        }
        line.moved = n;   // (not said: its In's line says them as staying; kept for a count past what was asked)
    }
    e.said = Finish(step, line, name);
    return e;
}

QString words(const BagTally& tally, const ItemNamer& name)
{
    QStringList said, broke;   // (broke: protocol breaks and lost items, then "Please report this." once)
    if (const QString s = Amounts(tally, Way::Out, &Line::moved, name); !s.isEmpty()) said << QString("Into your Bag: %1.").arg(s);
    if (const QString s = Amounts(tally, Way::In, &Line::moved, name); !s.isEmpty()) said << QString("Into your Crates: %1.").arg(s);
    int stayedOut = 0;
    if (const QString s = Amounts(tally, Way::Out, &Line::stayed, name, &stayedOut); !s.isEmpty())
        said << QString("No room in your Bag for %1: %2 in your Crates.").arg(s, stayedOut == 1 ? "it stays" : "they stay");
    for (const Line& l : tally.lines)
    {
        if (l.storeWhy.isEmpty()) continue;
        if (l.way == Way::In)
        {
            const QString refused = QString("Your Crates couldn't take %1 (%2)").arg(Times(name, l.item, l.stayed + l.lost), StoreWords(l.storeWhy));
            if (l.lost == 0) said << QString("%1: %2 in your Bag.").arg(refused, l.stayed == 1 ? "it stays" : "they stay");
            else if (l.stayed == 0) broke << QString("%1, and %2 couldn't go back into your Bag.").arg(refused, l.lost == 1 ? "it" : "they");
            else broke << QString("%1: %2 stayed in your Bag, %3 couldn't go back into it.").arg(refused, Times(name, l.item, l.stayed), Times(name, l.item, l.lost));
        }
        else if (l.storeWhy == "not_enough")
            said << QString("Your Crates don't hold %1 any more.").arg(name(l.item));
        else
            said << QString("%1 couldn't come out of your Crates (%2).").arg(name(l.item), StoreWords(l.storeWhy));
    }
    if (const QString s = Amounts(tally, Way::Undo, &Line::lost, name); !s.isEmpty()) broke << QString("%1 couldn't go back into your Bag.").arg(s);
    for (const Line& l : tally.lines)
    {
        if (l.count == Line::Count::PastAsked) broke << QString("The game moved %1 of the %2 asked.").arg(Times(name, l.item, l.moved)).arg(l.asked);
        if (l.count == Line::Count::None) broke << QString("The game didn't say how many %1 moved.").arg(name(l.item));
    }
    if (tally.dropped > 0) said << "A Pokemon is held in the PC: nothing more could be moved.";
    if (tally.closed > 0) said << "The PC closed before the rest could be moved.";
    // (a full Bag is said by the "No room" line already)
    if (tally.gameWhy != 0 && !(tally.gameWhy == WhyPcBagFull && stayedOut > 0)) said << GameWords(tally.gameWhy);
    if (!broke.isEmpty()) said << broke << "Please report this.";
    return said.isEmpty() ? QString("Nothing moved.") : said.join(" ");
}
}  // namespace BagMoves
}  // namespace PcPage
