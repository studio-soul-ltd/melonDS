/*
    Duotone: the move offer's mailbox link (GPL-3.0, same as melonDS). What it is: MoveOfferLink.h.
*/
#include "MoveOfferLink.h"

#include <algorithm>

#include "GameData.h"
#include "IRONMOVE_reader.h"
#include "NDS.h"

using namespace melonDS;
namespace Mb = IronMailbox::Move;

bool MoveOfferLink::boxLive(NDS* nds, u32 a) const
{
    return Rd32(nds, a + Mb::OffMagic) == Mb::MagicA && Rd32(nds, a + Mb::OffMagic + 4) == Mb::MagicB &&
           Rd32(nds, a + Mb::OffVersion) == Mb::Version && Rd32(nds, a + Mb::OffSelf) == a;
}

void MoveOfferLink::openFrom(NDS* nds, u32 b)
{
    offer = Offer{};
    offer.ask = Rd32(nds, b + Mb::OffAsk);
    offer.where = Rd8(nds, b + Mb::OffWhere);
    offer.move = Rd16(nds, b + Mb::OffMove);
    offer.item = Rd16(nds, b + Mb::OffItem);
    offer.battleId = Rd8(nds, b + Mb::OffBattleId);
    const int slot = Rd8(nds, b + Mb::OffPartyIndex);
    const u32 party = Rd32(nds, b + Mb::OffParty);
    who = MovesMon{};
    // the record for its name (the mailbox has the rest; the record may be the battle's copy)
    if (!rom.readMon(nds, MovesRom::PartyRecord(party, std::clamp(slot, 0, 5)), slot, who))
    {
        who.valid = true;
        who.slot = slot;
        who.name = GameData::SpeciesNamed(Rd16(nds, b + Mb::OffSpecies));
    }
    who.species = Rd16(nds, b + Mb::OffSpecies);
    who.form = Rd8(nds, b + Mb::OffForm);
    who.level = Rd8(nds, b + Mb::OffLevel);
    for (int k = 0; k < 4; k++)
        who.known[k] = MoveKnown{Rd16(nds, b + Mb::OffMoves + 2 * k), Rd8(nds, b + Mb::OffPp + k), Rd8(nds, b + Mb::OffMaxPp + k)};
    isOpen = true;
    offers++;
    opened++;
    changeCount++;
}

void MoveOfferLink::writeAnswer(NDS* nds)
{
    const u32 box = watch.box;
    if (!isOpen || offer.answered < 0 || offer.sent || offer.pretend || !box) return;
    if (Rd32(nds, box + Mb::OffAsk) != offer.ask) return;   // (the game moved on: mailbox() closes it)
    nds->MainRAM[(box + Mb::OffChoice) & nds->MainRAMMask] = u8(offer.answered);
    Wr32(nds, box + Mb::OffAnswer, offer.ask);   // (last: the game reads the choice once this matches)
    offer.sent = true;
}

// What is open comes from the mailbox's state, every frame, never from a change of `ask` (a save
// state loaded mid-offer, a lost frame, an offer this app forgot all meet the same rules):
//   - our offer is over: the game carried our answer out (done), moved on or gave up (`ask`
//     changed), the mailbox went (a reset), or our answer isn't in RAM any more (a save state from
//     before it): closed; in the last case it opens again just below;
//   - asking and not attached (attach neither ask nor ~ask): attach and open; switched off, decline
//     (~ask: the game's own screens run);
//   - attached, not answered, not open: open (switched off or not: the game waits for us).
// A test's pretend offer open holds a real one back (not attached in time, it falls back).
// The mailbox is found and kept by a MailboxWatch (DsRam.h): it looks every other frame until it
// knows the live copy, well inside the game's attach wait (kAttachFrames).
void MoveOfferLink::mailbox(NDS* nds)
{
    auto at = [&](u32 b, u32 off) { return Rd32(nds, b + off); };
    auto waitingIn = [&](u32 b) { const u32 ask = at(b, Mb::OffAsk); return ask && at(b, Mb::OffAnswer) != ask && at(b, Mb::OffAttach) != ~ask; };
    bool lost = false;
    const u32 asking = watch.step(nds, Mb::MagicA, Mb::Size, [&](u32 a) { return boxLive(nds, a); }, waitingIn, false, &lost);
    if (lost) changeCount++;
    if (isOpen && !offer.pretend)
    {
        const u32 b = watch.box;
        const bool over = !b || at(b, Mb::OffAsk) != offer.ask ||
                          (offer.sent && (at(b, Mb::OffDone) == offer.ask || at(b, Mb::OffAnswer) != offer.ask));
        if (over) { isOpen = false; changeCount++; }
    }
    if (!asking || (isOpen && offer.pretend)) return;
    const u32 ask = at(asking, Mb::OffAsk);
    if (at(asking, Mb::OffAttach) != ask)
    {
        if (!on) { Wr32(nds, asking + Mb::OffAttach, ~ask); declined++; return; }
        Wr32(nds, asking + Mb::OffAttach, ask);
        openFrom(nds, asking);
    }
    else if (!isOpen) openFrom(nds, asking);   // (an open offer here is this one: other stamps closed above)
}

void MoveOfferLink::takePretend(NDS* nds)
{
    if (!pretendWant) return;
    pretendWant = false;
    const u32 party = MovesRom::FindParty(nds);
    MovesMon m;
    if (!party || !rom.readMon(nds, MovesRom::PartyRecord(party, pretendSlot), pretendSlot, m)) return;
    who = m;
    offer = Offer{};
    offer.pretend = true;
    offer.where = pretendWhere;
    offer.move = pretendMove;
    offer.battleId = pretendWhere == Mb::WhereBattle ? 0 : 0xFF;
    isOpen = true;
    opened++;
    changeCount++;
}

void MoveOfferLink::step(NDS* nds)
{
    mailbox(nds);
    writeAnswer(nds);
    takePretend(nds);
}

bool MoveOfferLink::answer(int choice)
{
    if (!waiting()) return false;
    offer.answered = choice;
    if (offer.pretend) isOpen = false;   // (nothing to wait for)
    changeCount++;
    return true;
}

void MoveOfferLink::pretend(int slot, int move, int where)
{
    pretendWant = true;
    pretendSlot = std::clamp(slot, 0, 5);
    pretendMove = move;
    pretendWhere = where;
}
