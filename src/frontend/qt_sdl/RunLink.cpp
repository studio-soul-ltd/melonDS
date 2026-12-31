/*
    Duotone: a dungeon run from the app's side (RunLink.h).
*/
#include "RunLink.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <tuple>
#include <utility>

#include <QFile>
#include <QJsonArray>
#include <QString>
#include <QStringList>

#include "GameBag.h"
#include "IRONRUNS_reader.h"
#include "IronCoop.h"
#include "IronEngine.h"
#include "NDS.h"
#include "PocketKeeper.h"
#include "Wardrobe.h"
#ifdef IRON_COOP
#include "coop.h"
#endif

using melonDS::u8;
using melonDS::u16;
using melonDS::u32;
namespace Mb = IronMailbox::Runs;
namespace Rec = IronMailbox::Runs::RunRecord;
namespace Line = IronMailbox::Runs::LootLine;

namespace
{
static_assert(RunLink::RollSlots == Rec::RollCount && RunLink::MaxRolls == 1 + Rec::LaterRollStatesCount &&
              RunLink::MaxCodes == Mb::SharedRollsCount, "a run's Rolls (IRONRUNS.json)");
static_assert(DUO_RUN_RECORD == Rec::Size && DUO_WARDROBE == std::tuple_size_v<Wardrobe::Bytes>, "the engine reads the save's own layouts");

// A developer's forced Roll (IRON_RUN_TEST_ROLL: up to four codes, "0x1002,0x2002", the run's Rolls
// apart by ";"; "@<file>": read from that file at each ask, so a test can change them while the app
// runs, and an empty or missing file forces nothing, as the engine's IRON_AFFIX_TEST does): true
// and the codes when Roll `index` is forced. The player build has no such switch (a forced roll would be a cheat; the
// name is on tools/release/check.py's list of strings a player build must not hold).
bool testRoll(u32 index, u16 out[RunLink::RollSlots])
{
#ifdef IRON_RELEASE
    (void)index; (void)out;
    return false;
#else
    const char* e = std::getenv("IRON_RUN_TEST_ROLL");
    if (!e || !*e) return false;
    QString v = QString::fromUtf8(e);
    if (v.startsWith('@'))
    {
        QFile f(v.mid(1));
        v = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
    }
    const QStringList parts = v.split(';').value(int(index)).split(',', Qt::SkipEmptyParts);
    if (parts.isEmpty()) return false;
    for (int i = 0; i < RunLink::RollSlots; i++) out[i] = i < parts.size() ? u16(parts[i].trimmed().toUInt(nullptr, 0)) : 0;
    return true;
#endif
}
// `l` onto `lines`: onto a line of the same thing if its count stays a line's (two owed lines of
// one item, an earlier run's and this one's, are one line on the card), else a line of its own.
void addLine(std::vector<RunLink::Loot>& lines, const RunLink::Loot& l)
{
    for (RunLink::Loot& x : lines)
        if (x.id == l.id && x.kind == l.kind && x.count + l.count <= 255) { x.count = u8(x.count + l.count); return; }
    lines.push_back(l);
}
}  // namespace

// (the fork builds as C++17: no defaulted ==; every field is in the one tie, the loot lines
// compared by Loot's own ==)
bool RunLink::Run::operator==(const Run& o) const
{
    auto fields = [](const Run& r) { return std::tie(r.on, r.dungeon, r.number, r.firstOwner, r.firstNumber, r.joined, r.rollCount, r.rolls, r.money, r.held); };
    return fields(*this) == fields(o) && std::memcmp(rollStates, o.rollStates, sizeof(rollStates)) == 0 &&
           std::memcmp(codes, o.codes, sizeof(codes)) == 0;
}

u8 RunLink::Run::drawn() const
{
    u8 mask = 0;
    for (int i = 0; i < MaxRolls; i++) if (rollStates[i] == Mb::RollDrawn) mask |= u8(1 << i);
    return mask;
}

bool RunLink::boxLive(melonDS::NDS* nds, u32 a) const
{
    // (version 8 brings the finds kept at once and the lost report, which this app reads; a later version only adds fields after it.
    // A ROM before it has no mailbox here, so no roll either: a release pairs the ROM and the app)
    return Rd32(nds, a + Mb::OffMagic) == Mb::MagicA && Rd32(nds, a + Mb::OffMagic + 4) == Mb::MagicB &&
           Rd32(nds, a + Mb::OffVersion) >= Mb::Version && Rd32(nds, a + Mb::OffSelf) == a;
}

void RunLink::readRun(melonDS::NDS* nds, u32 box, Run& out) const
{
    out = Run{};
    const u32 rec = Rd32(nds, box + Mb::OffRecord);
    if (!InMainRam(rec) || !InMainRam(rec + Rec::Size - 1)) return;
    if (Rd8(nds, rec + Rec::OffState) != Mb::StateRunning) return;
    out.on = true;
    out.dungeon = Rd16(nds, rec + Rec::OffDungeon);
    out.number = Rd32(nds, rec + Rec::OffRunNumber);
    const u32 sharedNumber = Rd32(nds, rec + Rec::OffSharedRun);
    out.joined = sharedNumber != 0;
    out.firstOwner = Rd32(nds, rec + (out.joined ? Rec::OffSharedOwner : Rec::OffOwner));
    out.firstNumber = out.joined ? sharedNumber : out.number;
    out.rollCount = Rd8(nds, rec + Rec::OffRollCount);
    out.rolls = Rd32(nds, box + Mb::OffRunRolls);
    for (u32 i = 0; i < u32(MaxRolls); i++)
    {
        // (the first Roll where record 4's version 1 had its only one, the others after it)
        out.rollStates[i] = Rd8(nds, rec + (i ? Rec::OffLaterRollStates + i - 1 : Rec::OffRollState));
        if (out.rollStates[i] != Mb::RollDrawn) continue;
        const u32 at = rec + (i ? Rec::OffLaterRolls + 2 * RollSlots * (i - 1) : Rec::OffRoll);
        for (u32 s = 0; s < u32(RollSlots); s++) out.codes[RollSlots * i + s] = Rd16(nds, at + 2 * s);
    }
    out.money = Rd32(nds, rec + Rec::OffMoney);
    const u32 lines = std::min<u32>(Rd8(nds, rec + Rec::OffLootCount), Rec::LootCount);
    for (u32 i = 0; i < lines; i++)
    {
        const u32 l = rec + Rec::OffLoot + IronMailbox::Runs::LootLine::Size * i;
        const u8 kind = Rd8(nds, l + IronMailbox::Runs::LootLine::OffKind);
        if (kind & Mb::LootOwed) continue;   // (won already: not this run's)
        out.held.push_back(Loot{Rd16(nds, l + IronMailbox::Runs::LootLine::OffId), Rd8(nds, l + IronMailbox::Runs::LootLine::OffCount),
                                u8(kind & Mb::LootWhat)});
    }
}

// The game asks for a roll it hasn't got an answer to: draw it and answer (codes first, then
// rollAnswer = rollAsk, which the game takes as "the codes are in").
void RunLink::answer(melonDS::NDS* nds, u32 box, const Run& next)
{
    const u32 ask = Rd32(nds, box + Mb::OffRollAsk);
    if (!ask || Rd32(nds, box + Mb::OffRollAnswer) == ask) return;
    const u32 index = Rd32(nds, box + Mb::OffRollIndex);
    u16 codes[RollSlots] = {};
    if (!testRoll(index, codes))
    {
        // (the run's name in both games: a shared run is drawn the same whoever asks first)
        const bool joined = next.on && next.joined && next.number == ask;
        const unsigned long long seed = joined ? (unsigned long long)next.firstOwner << 32 | next.firstNumber
                                               : (unsigned long long)Rd32(nds, box + Mb::OffRollOwner) << 32 | ask;
        IronEngine::RunDraw(Rd32(nds, box + Mb::OffRollDungeon), seed, index, codes);   // (none: empty, the run goes on unrolled)
    }
    for (u32 s = 0; s < Mb::RollCodesCount; s++) Wr16(nds, box + Mb::OffRollCodes + 2 * s, codes[s]);
    Wr32(nds, box + Mb::OffRollAnswer, ask);
    answered = ask;
    answers++;
}

// The engine gets the run whenever it changed, or its link is a new one (dungeon 0 = none; a run
// before its first Roll point: its dungeon with no effects, which no battle plays with). Without a run
// of our own, the partner's we are beside: a battle together plays with its Rolls whoever hosts it, and its finds are
// the player's own (the Bag: there is no run of ours to hold them).
void RunLink::hand(melonDS::NDS* nds)
{
    const u16 dungeon = now.on ? now.dungeon : shared.helpDungeon;
    const u16* codes = now.on ? now.codes : shared.helpCodes;
    if (dungeon == handedDungeon && now.on == handedOwn && std::memcmp(codes, handedCodes, sizeof(handedCodes)) == 0 &&
        IronEngine::LinkGeneration(nds) == handedLink)
        return;
    handedLink = IronEngine::SetRun(nds, dungeon, codes, MaxCodes, now.on);
    handedDungeon = dungeon;
    handedOwn = now.on;
    std::memcpy(handedCodes, codes, sizeof(handedCodes));
}

// --- a run shared with the co-op partner ("Built: run-coop") --------------------------------------

// Our run to the co-op client; its orders into the mailbox (`box` 0: a game without runs, which the
// client must hear too). The game takes the Rolls only while the run it names is on, so the name goes
// in with it every frame.
void RunLink::share(melonDS::NDS* nds, u32 box, const Run& next, CoopSession& coop)
{
    shared = Shared{};
#ifdef IRON_COOP
    CoopRunHere here{};
    if (box && next.on)
    {
        here.owner = next.firstOwner;
        here.number = next.firstNumber;
        here.dungeon = next.dungeon;
        here.joined = next.joined;
        here.roll_count = u8(next.rolls);   // (those in use: record 4's own count is 0 in a run from before version 2)
        here.rolled = next.drawn();
        static_assert(sizeof(here.rolls) == sizeof(next.codes), "the client's Rolls (coop.h)");
        std::memcpy(here.rolls, next.codes, sizeof(here.rolls));
    }
    CoopRunOrders out{};
    coop.runFrame(box ? &here : nullptr, out);
    shared.joinDungeon = out.join_dungeon;
    shared.rolled = out.rolled;
    shared.helpDungeon = out.help_dungeon;
    std::memcpy(shared.helpCodes, out.help_rolls, sizeof(shared.helpCodes));
    if (!box) return;
    Wr32(nds, box + Mb::OffJoinOwner, out.join_owner);
    Wr32(nds, box + Mb::OffJoinRun, out.join_number);
    Wr32(nds, box + Mb::OffJoinRolls, out.join_rolls);
    Wr32(nds, box + Mb::OffJoinDungeon, out.join_dungeon);
    Wr32(nds, box + Mb::OffSharedOwner, next.firstOwner);
    Wr32(nds, box + Mb::OffSharedRun, next.firstNumber);
    for (u32 s = 0; s < u32(MaxCodes); s++) Wr16(nds, box + Mb::OffSharedRolls + 2 * s, out.rolls[s / RollSlots][s % RollSlots]);
    Wr32(nds, box + Mb::OffSharedRolled, out.rolled);
#else
    (void)nds; (void)box; (void)next; (void)coop;
#endif
}

// --- the run loot ("Built: run-loot"; run.cpp rules 12-14) ---------------------------------------

// A loot line in the mailbox at `at`.
RunLink::Loot RunLink::readLine(melonDS::NDS* nds, u32 at)
{
    return Loot{Rd16(nds, at + Line::OffId), Rd8(nds, at + Line::OffCount), Rd8(nds, at + Line::OffKind)};
}

// The finds inbox, a batch at a time (findSeq ... findDone). A batch the game has taken: each
// find's result read (one in the Bag is an event whatever became of the run; a held one while `next`, the run as it is now,
// is still the one that held it: a run that ended in the same game step gets no note, as loot
// dropped with a lost run (the blackout's hook takes a batch, then resets) or won at once (the
// payout card lists it)). Then the finds waiting go in: added
// to the batch the game hasn't taken yet (one run's, FindLines at most), else into a new one; its
// lines and count, then findSeq (last: the game takes what it names, the whole batch at once).
// Never over a batch this app didn't hand (a save state's, findSeq ahead of findDone): the game
// takes that first.
void RunLink::handFinds(melonDS::NDS* nds, u32 box, const Run& next)
{
    u32 seq = Rd32(nds, box + Mb::OffFindSeq);
    const u32 done = Rd32(nds, box + Mb::OffFindDone);
    if (batch.seq && seq != batch.seq) batch = Batch{};   // (not ours any more: a state loaded over it)
    if (batch.seq && done == batch.seq)
    {
        for (u32 i = 0; i < batch.lines.size(); i++)
        {
            const u8 result = Rd8(nds, box + Mb::OffFindResults + i);
            findResults.push_back(result);
            const Loot& l = batch.lines[i];
            const u8 what = l.kind & Mb::LootWhat;
            if (result == Mb::FindToBag)
            {
                events.add({RunEvent::Kind::Gained, l.id, what, l.count});
                bagged.push_back(l.id);
            }
            else if (result == Mb::FindHeld && next.on && next.number == batch.run)
                events.add({RunEvent::Kind::Held, l.id, what, l.count});
        }
        while (findResults.size() > 16) findResults.erase(findResults.begin());
        batch = Batch{};
        ver++;
    }
    if (finds.empty() || (!batch.seq && seq != done)) return;
    if (!batch.seq) batch.run = finds.front().run;
    const size_t had = batch.lines.size();
    while (!finds.empty() && finds.front().run == batch.run && batch.lines.size() < Mb::FindLines)
    {
        batch.lines.push_back(finds.front().loot);
        finds.pop_front();
    }
    if (batch.lines.size() == had) return;   // (the next run's finds wait for this batch to be taken)
    for (u32 i = had; i < batch.lines.size(); i++)
    {
        const u32 l = box + Mb::OffFindLines + Line::Size * i;
        Wr16(nds, l + Line::OffId, batch.lines[i].id);
        Wr8(nds, l + Line::OffCount, batch.lines[i].count);
        Wr8(nds, l + Line::OffKind, batch.lines[i].kind);
    }
    Wr32(nds, box + Mb::OffFindRun, batch.run);
    Wr8(nds, box + Mb::OffFindCount, u8(batch.lines.size()));
    if (!++seq) seq = 1;
    Wr32(nds, box + Mb::OffFindSeq, seq);   // (last)
    batch.seq = seq;
    findsHanded += u32(batch.lines.size() - had);
    batches++;
}

void RunLink::addTestFind(u8 kind, u16 id, u16 count)
{
#ifdef IRON_RELEASE   // (the player build: no developer's finds)
    (void)kind; (void)id; (void)count;
#else
    finds.push_back(Find{now.on ? now.number : 0, Loot{id, u8(std::min<u16>(count, 255)), kind}});
#endif
}

void RunLink::heldByTheGame(u16 item, u8 count)
{
    if (now.on && item < IronMailbox::Save::PropItem) events.add({RunEvent::Kind::Held, item, Mb::LootItem, count});
}

// The game offers owed loot to the store (storeAsk, storeLines): each offered line given to the
// store (a Material by its number, an item 0x8000 | id if the Crates take it at all), what it took
// written per line, then storeAnswer = storeAsk (last), all in this one step: the store's change
// and the game's are saved together (the store before the game's save). Without the store (null,
// closed) every line is answered 0: the lines stay owed.
void RunLink::answerStore(melonDS::NDS* nds, u32 box, PocketKeeper* pocket)
{
    const u32 ask = Rd32(nds, box + Mb::OffStoreAsk);
    if (!ask || Rd32(nds, box + Mb::OffStoreAnswer) == ask || ask == storeAnswered) return;
    const u32 rec = Rd32(nds, box + Mb::OffRecord);
    if (!InMainRam(rec) || !InMainRam(rec + Rec::Size - 1)) return;
    const u32 lines = Rd32(nds, box + Mb::OffStoreLines);
    const u32 count = std::min<u32>(Rd8(nds, rec + Rec::OffLootCount), Rec::LootCount);
    // the item facts the Crates' rule reads (GameBag.h: one table for every screen, read once per
    // ROM; without it no item is the Crates')
    if (auto* cart = nds->NDSCartSlot.GetCart()) GameBag::Items().loadRom(cart->GetROM(), cart->GetROMLength());
    // (a clear's ask, storeClear its run: its part goes on its payout card; a later retry's is a
    // note)
    const u32 clear = Rd32(nds, box + Mb::OffStoreClear);
    if (clear && coming.run != clear) { coming = Payout{}; coming.run = clear; }
    for (u32 i = 0; i < Mb::StoreTakenCount; i++)
    {
        u32 taken = 0, toCrates = 0;
        const u32 l = rec + Rec::OffLoot + Line::Size * i;
        const u8 kind = Rd8(nds, l + Line::OffKind), what = kind & Mb::LootWhat;
        const u16 id = Rd16(nds, l + Line::OffId);
        const u8 n = Rd8(nds, l + Line::OffCount);
        const bool offered = (lines >> i & 1) && i < count && (kind & Mb::LootOwed) && id && n;
        const bool storable = what == Mb::LootMaterial || (what == Mb::LootItem && GameBag::CratesTake(id));
        if (offered && storable && pocket)
        {
            const int want = what == Mb::LootMaterial ? id : 0x8000 | id;
            const QJsonObject a = pocket->pcChange(QJsonObject{{"do", "run_loot"}, {"want", want}, {"count", n}});
            toCrates = std::min<u32>(a["crates"].toInt(), n);
            taken = std::min<u32>(a["materials"].toInt() + toCrates, n);
        }
        Wr8(nds, box + Mb::OffStoreTaken + i, u8(taken));
        if (!taken) continue;
        const u32 toMaterials = taken - toCrates;
        if (toMaterials)
        {
            if (clear) addLine(coming.materials, Loot{id, u8(toMaterials), what});
            else events.add({RunEvent::Kind::ToMaterials, id, what, toMaterials});
        }
        if (toCrates)
        {
            if (clear) addLine(coming.crates, Loot{id, u8(toCrates), what});
            else events.add({RunEvent::Kind::ToCrates, id, what, toCrates});
        }
    }
    Wr32(nds, box + Mb::OffStoreAnswer, ask);   // (last)
    storeAnswered = ask;
    storeAnswers++;
}

// A clear's report (payRun new): what it paid into the Bag and its money (the game's), the
// store's part (this app's, kept since its ask for that clear) and what of the clear still waits
// (payWaiting: record 4's lines, read now, before the game moves them).
void RunLink::readPayout(melonDS::NDS* nds, u32 box)
{
    const u32 run = Rd32(nds, box + Mb::OffPayRun);
    if (!run || run == seenPay) return;
    seenPay = run;
    Payout p = coming.run == run ? coming : Payout{};
    coming = Payout{};
    p.run = run;
    p.money = Rd32(nds, box + Mb::OffPayMoney);
    const u32 n = std::min<u32>(Rd32(nds, box + Mb::OffPayCount), Mb::PayBagCount);
    for (u32 i = 0; i < n; i++)
    {
        const Loot l = readLine(nds, box + Mb::OffPayBag + Line::Size * i);
        (l.kind == Mb::LootProp ? p.props : p.bag).push_back(l);
    }
    const u32 rec = Rd32(nds, box + Mb::OffRecord);
    if (InMainRam(rec) && InMainRam(rec + Rec::Size - 1))
    {
        const u32 count = std::min<u32>(Rd8(nds, rec + Rec::OffLootCount), Rec::LootCount);
        const u32 waiting = Rd32(nds, box + Mb::OffPayWaiting);
        for (u32 i = 0; i < count; i++)
        {
            const u32 l = rec + Rec::OffLoot + Line::Size * i;
            const u8 kind = Rd8(nds, l + Line::OffKind);
            if ((waiting >> i & 1) && (kind & Mb::LootOwed))
                p.waiting.push_back(Loot{Rd16(nds, l + Line::OffId), Rd8(nds, l + Line::OffCount), u8(kind & Mb::LootWhat)});
        }
    }
    paid = p;
    paidVer++;
    ver++;
}

// A run ended without its boss beaten and dropped what it held (lostRun new): the game's report.
void RunLink::readLost(melonDS::NDS* nds, u32 box)
{
    const u32 run = Rd32(nds, box + Mb::OffLostRun);
    if (!run || run == seenLost) return;
    seenLost = run;
    gone = Lost{};
    gone.run = run;
    gone.money = Rd32(nds, box + Mb::OffLostMoney);
    const u32 n = std::min<u32>(Rd32(nds, box + Mb::OffLostCount), Mb::LostBagCount);
    for (u32 i = 0; i < n; i++) gone.loot.push_back(readLine(nds, box + Mb::OffLostBag + Line::Size * i));
    goneVer++;
    ver++;
}

// Prize money put in the wallet at once since the last step: an event, whatever became of the run.
void RunLink::noteMoneyPaid(melonDS::NDS* nds, u32 box)
{
    const u32 all = Rd32(nds, box + Mb::OffMoneyPaid);
    if (all > moneyPaid) events.add({RunEvent::Kind::MoneyPaid, 0, 0, all - moneyPaid});
    moneyPaid = all;
}

// Every handshake starts afresh with `box` as it is now (a new mailbox, or after forgetGame): no
// batch of ours in it, no store ask answered (the game numbers its asks from 1 at each boot), its
// reports, its money paid and its rolls already seen (they are of a game before this app looked).
void RunLink::seeBox(melonDS::NDS* nds, u32 box)
{
    seenBox = box;
    seenRolls = box ? Rd32(nds, box + Mb::OffRolls) : 0;
    seenPay = box ? Rd32(nds, box + Mb::OffPayRun) : 0;
    seenLost = box ? Rd32(nds, box + Mb::OffLostRun) : 0;
    moneyPaid = box ? Rd32(nds, box + Mb::OffMoneyPaid) : 0;
    batch = Batch{};
    storeAnswered = 0;
    coming = Payout{};
}

void RunLink::forgetGame()
{
    finds.clear();   // (another game's battles: a state loaded undid them, or the game rebooted)
    events.clear();
    bagged.clear();
    paid = Payout{};   // (nor a card put off: RunCard)
    paidVer++;
    gone = Lost{};
    goneVer++;
    fresh = 0;
    seenBox = Unseen;   // (the next step sees the mailbox afresh: seeBox)
    ver++;
}

// Prize money held since the last step (the same run's `money` went up): an event.
void RunLink::noteMoney(const Run& next)
{
    if (next.on && now.on && next.number == now.number && next.money > now.money)
        events.add({RunEvent::Kind::Money, 0, 0, next.money - now.money});
}

// --- outfit props (run.cpp rule 18) --------------------------------------------------------------

std::optional<RunLink::Record> RunLink::record(melonDS::NDS* nds) const
{
    const u32 rec = watch.box ? Rd32(nds, watch.box + Mb::OffRecord) : 0;
    if (!InMainRam(rec) || !InMainRam(rec + Rec::Size - 1)) return std::nullopt;
    Record bytes;
    for (u32 i = 0; i < bytes.size(); i++) bytes[i] = Rd8(nds, rec + i);
    return bytes;
}

// The run's props while the game has none for it, and always how likely the loot's turns up (a mailbox
// that is new after a load has neither). A game without outfits has no wardrobe, and so no props.
void RunLink::sayProps(melonDS::NDS* nds, u32 box, const Run& next, const u8* follower)
{
    if (!next.on) return;
    if (!Rd8(nds, box + Mb::OffPropPercent)) Wr8(nds, box + Mb::OffPropPercent, u8(duo_run_props_percent()));
    if (Rd32(nds, box + Mb::OffPropsFor) == next.number) return;
    const auto run = record(nds);
    if (!run || (*run)[Rec::OffBossProp] != Mb::RunPropUndrawn) return;
    const auto wardrobe = Wardrobe::Read(nds);
    u8 props[2];
    if (!wardrobe || duo_run_props(wardrobe->data(), run->data(), follower, props) != 1) return;
    Wr8(nds, box + Mb::OffBossProp, props[0]);
    Wr8(nds, box + Mb::OffLootProp, props[1]);
    Wr32(nds, box + Mb::OffPropsFor, next.number);   // (last)
}

// The props held since the last step (the same run has more of one than before, a second on its first's line too): events.
void RunLink::noteProps(const Run& next)
{
    if (!next.on || !now.on || next.number != now.number) return;
    for (const Loot& l : next.held)
    {
        if (l.kind != Mb::LootProp) continue;
        const auto before = std::find_if(now.held.begin(), now.held.end(), [&](const Loot& h) { return h.kind == l.kind && h.id == l.id; });
        const u8 had = before == now.held.end() ? 0 : before->count;
        if (l.count > had) events.add({RunEvent::Kind::Held, l.id, l.kind, u32(l.count - had)});
    }
}

void RunLink::step(melonDS::NDS* nds, PocketKeeper* pocket, CoopSession& coop, const u8* follower)
{
    auto asking = [&](u32 b) { const u32 ask = Rd32(nds, b + Mb::OffRollAsk); return ask && Rd32(nds, b + Mb::OffRollAnswer) != ask; };
    // (the watch keeps the live copy; `waiting` = an ask to answer: a copy that is asking replaces a
    // stale one, as every mailbox the game may ask through at any boot)
    watch.step(nds, Mb::MagicA, Mb::Size, [&](u32 a) { return boxLive(nds, a); }, asking);
    Run next;
    for (const IronEngine::RunFind& f : IronEngine::TakeRunFinds(nds))
        finds.push_back(Find{now.on ? now.number : 0, Loot{f.item, u8(std::min<unsigned short>(f.count, 255)), u8(Mb::LootItem | (f.kept ? Mb::FindKept : 0))}});
    if (watch.box)
    {
        readRun(nds, watch.box, next);
        answer(nds, watch.box, next);
        sayProps(nds, watch.box, next, follower);
    }
    share(nds, watch.box, next, coop);
    // a Roll taken while watched (the game counts each in the mailbox's `rolls`; a new mailbox, as
    // after a reload, starts the count afresh): the card shows it once. Which: those the run before
    // hadn't drawn, or drew otherwise (the partner's taken over ours)
    if (watch.box != seenBox) seeBox(nds, watch.box);
    else if (seenBox && Rd32(nds, seenBox + Mb::OffRolls) != seenRolls)
    {
        seenRolls = Rd32(nds, seenBox + Mb::OffRolls);
        const bool same = now.on && now.number == next.number;
        for (int i = 0; i < MaxRolls; i++)
            if ((next.drawn() >> i & 1) && (!same || !(now.drawn() >> i & 1) ||
                                            std::memcmp(next.codes + RollSlots * i, now.codes + RollSlots * i, RollSlots * sizeof(u16))))
                fresh |= u8(1 << i);
        ver++;
    }
    // what a run held that is over before it was said: gone with it, or on the payout card
    if (next.number != now.number || !next.on) events.runOver();
    if (!next.on && fresh) { fresh = 0; ver++; }   // (the run ended before the card showed)
    if (watch.box)
    {
        handFinds(nds, watch.box, next);
        answerStore(nds, watch.box, pocket);
        readPayout(nds, watch.box);
        readLost(nds, watch.box);
        noteMoneyPaid(nds, watch.box);
    }
    noteMoney(next);
    noteProps(next);
    if (!(next == now)) { now = next; ver++; }
    hand(nds);
}

u32 RunLink::takeReopened(melonDS::NDS* nds, bool free)
{
    reopened = watch.box ? Rd32(nds, watch.box + Mb::OffReopened) : 0;
    if (!reopened || !free) { freeFor = 0; return 0; }
    if (++freeFor < FreeFrames) return 0;
    freeFor = 0;
    Wr32(nds, watch.box + Mb::OffReopened, 0);
    return std::exchange(reopened, 0);
}

QJsonObject RunLink::state() const
{
    QJsonArray rolls, held;
    for (int i = 0; i < MaxRolls; i++)
    {
        QJsonArray codes;
        for (int s = 0; s < RollSlots; s++) codes.append(int(now.codes[RollSlots * i + s]));
        rolls.append(QJsonObject{{"state", now.rollStates[i]}, {"codes", codes}});
    }
    for (const Loot& l : now.held) held.append(QJsonObject{{"id", l.id}, {"count", l.count}, {"kind", l.kind}});
    auto lines = [](const std::vector<Loot>& ls) {
        QJsonArray a;
        for (const Loot& l : ls) a.append(QJsonObject{{"id", l.id}, {"count", l.count}, {"kind", l.kind}});
        return a;
    };
    QJsonArray results;
    for (int r : findResults) results.append(r);
    const QJsonObject payout{{"run", int(paid.run)}, {"money", int(paid.money)}, {"bag", lines(paid.bag)}, {"props", lines(paid.props)},
                             {"materials", lines(paid.materials)}, {"crates", lines(paid.crates)}, {"waiting", lines(paid.waiting)}};
    const QJsonObject lost{{"run", int(gone.run)}, {"money", int(gone.money)}, {"loot", lines(gone.loot)}};
    const QJsonObject coop{{"join", shared.joinDungeon}, {"rolled", shared.rolled},
                           {"help", shared.helpDungeon}};
    return QJsonObject{{"found", watch.box != 0}, {"on", now.on}, {"dungeon", now.dungeon}, {"number", int(now.number)},
                       {"joined", now.joined}, {"first_owner", qint64(now.firstOwner)}, {"first_number", int(now.firstNumber)},
                       {"coop", coop},
                       {"roll_state", now.rollStates[0]}, {"codes", rolls[0].toObject()["codes"]},
                       {"rolls", rolls}, {"roll_count", now.rollCount}, {"run_rolls", int(now.rolls)}, {"held", held}, {"money", int(now.money)},
                       {"fresh", int(fresh)}, {"reopened", int(reopened)}, {"answered", int(answered)}, {"answers", int(answers)},
                       {"handed", handedDungeon == 0xFFFF ? -1 : int(handedDungeon)}, {"handed_own", handedOwn},
                       {"finds_waiting", int(finds.size() + batch.lines.size())}, {"finds_handed", int(findsHanded)},
                       {"find_batches", int(batches)},
                       {"find_results", results}, {"store_answers", int(storeAnswers)}, {"payout", payout},
                       {"lost", lost}, {"money_paid", qint64(moneyPaid)}};
}
