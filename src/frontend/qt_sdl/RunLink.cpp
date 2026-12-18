/*
    Duotone: a dungeon run from the app's side (RunLink.h).
*/
#include "RunLink.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <tuple>

#include <QFile>
#include <QJsonArray>
#include <QString>
#include <QStringList>

#include "GameBag.h"
#include "IRONRUNS_reader.h"
#include "IronEngine.h"
#include "PocketKeeper.h"

using melonDS::u8;
using melonDS::u16;
using melonDS::u32;
namespace Mb = IronMailbox::Runs;
namespace Rec = IronMailbox::Runs::RunRecord;
namespace Line = IronMailbox::Runs::LootLine;

namespace
{
// A developer's forced roll (IRON_RUN_TEST_ROLL: up to four codes, "0x1002,0x2002"; "@<file>":
// the codes read from that file at each ask, so a test can change them while the app runs, and an
// empty or missing file forces nothing, as the engine's IRON_AFFIX_TEST does): true and the codes
// when one is forced. The player build has no such switch (a forced roll would be a cheat; the
// name is on tools/release/check.py's list of strings a player build must not hold).
bool testRoll(u16 out[4])
{
#ifdef IRON_RELEASE
    (void)out;
    return false;
#else
    const char* e = std::getenv("IRON_RUN_TEST_ROLL");
    if (!e || !*e) return false;
    QString v = QString::fromUtf8(e);
    if (v.startsWith('@'))
    {
        QFile f(v.mid(1));
        v = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
        if (v.isEmpty()) return false;
    }
    const QStringList parts = v.split(',', Qt::SkipEmptyParts);
    for (int i = 0; i < 4; i++) out[i] = i < parts.size() ? u16(parts[i].trimmed().toUInt(nullptr, 0)) : 0;
    return true;
#endif
}
}  // namespace

// (the fork builds as C++17: no defaulted ==; every field is in the one tie, the loot lines
// compared by Loot's own ==)
bool RunLink::Run::operator==(const Run& o) const
{
    auto fields = [](const Run& r) { return std::tie(r.on, r.dungeon, r.number, r.rollState, r.money, r.held); };
    return fields(*this) == fields(o) && std::memcmp(codes, o.codes, sizeof(codes)) == 0;
}

bool RunLink::boxLive(melonDS::NDS* nds, u32 a) const
{
    // (version 2 brings the roll's ask; a later version only adds fields after it)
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
    out.rollState = Rd8(nds, rec + Rec::OffRollState);
    if (out.rollState == Mb::RollDrawn)
        for (u32 s = 0; s < Rec::RollCount; s++) out.codes[s] = Rd16(nds, rec + Rec::OffRoll + 2 * s);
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
void RunLink::answer(melonDS::NDS* nds, u32 box)
{
    const u32 ask = Rd32(nds, box + Mb::OffRollAsk);
    if (!ask || Rd32(nds, box + Mb::OffRollAnswer) == ask) return;
    u16 codes[4] = {};
    if (!testRoll(codes))
    {
        const unsigned long long seed = (unsigned long long)Rd32(nds, box + Mb::OffRollOwner) << 32 | ask;
        IronEngine::RunDraw(Rd32(nds, box + Mb::OffRollDungeon), seed, codes);   // (none: empty, the run goes on unrolled)
    }
    for (u32 s = 0; s < Mb::RollCodesCount; s++) Wr16(nds, box + Mb::OffRollCodes + 2 * s, codes[s]);
    Wr32(nds, box + Mb::OffRollAnswer, ask);
    answered = ask;
    answers++;
}

// The engine gets the run whenever it changed, or its link is a new one (dungeon 0 = none; a run
// before its roll point: its dungeon with an empty roll, which no battle plays with).
void RunLink::hand(melonDS::NDS* nds)
{
    const u16 dungeon = now.on ? now.dungeon : 0;
    if (dungeon == handedDungeon && std::memcmp(now.codes, handedCodes, sizeof(handedCodes)) == 0 &&
        IronEngine::LinkGeneration(nds) == handedLink)
        return;
    handedLink = IronEngine::SetRun(nds, dungeon, now.codes);
    handedDungeon = dungeon;
    std::memcpy(handedCodes, now.codes, sizeof(handedCodes));
}

// --- the run loot ("Built: run-loot"; run.cpp rules 12-14) ---------------------------------------

// The finds inbox, one find at a time: the last one's result read once the game took it (a held
// one is an event: the card's note), then the next handed (its fields, then findSeq: last).
void RunLink::handFinds(melonDS::NDS* nds, u32 box)
{
    if (inFlightSeq)
    {
        if (Rd32(nds, box + Mb::OffFindDone) != inFlightSeq) return;
        const u8 result = Rd8(nds, box + Mb::OffFindResult);
        findResults.push_back(result);
        if (findResults.size() > 16) findResults.erase(findResults.begin());
        if (result == Mb::FindHeld) events.push_back(Event{Event::Held, inFlight.loot, 0, false});
        inFlightSeq = 0;
        ver++;
    }
    if (finds.empty()) return;
    inFlight = finds.front();
    finds.pop_front();
    u32 seq = Rd32(nds, box + Mb::OffFindSeq) + 1;
    if (!seq) seq = 1;
    Wr32(nds, box + Mb::OffFindRun, inFlight.run);
    Wr16(nds, box + Mb::OffFindId, inFlight.loot.id);
    Wr16(nds, box + Mb::OffFindCount, inFlight.loot.count);
    Wr8(nds, box + Mb::OffFindKind, inFlight.loot.kind);
    Wr32(nds, box + Mb::OffFindSeq, seq);   // (last: the game takes what this names)
    inFlightSeq = seq;
    findsHanded++;
}

void RunLink::addTestFind(u8 kind, u16 id, u16 count)
{
#ifdef IRON_RELEASE   // (the player build: no developer's finds)
    (void)kind; (void)id; (void)count;
#else
    finds.push_back(Find{now.on ? now.number : 0, Loot{id, u8(std::min<u16>(count, 255)), kind}});
#endif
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
    // (a clear's ask comes before its report: its part goes on the payout card, a later retry's
    // is a note)
    const bool clearing = Rd32(nds, box + Mb::OffClears) != clearsSeen;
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
        Payout& into = coming;
        if (toMaterials)
        {
            if (clearing) into.materials.push_back(Loot{id, u8(toMaterials), what});
            else events.push_back(Event{Event::Stored, Loot{id, u8(toMaterials), what}, 0, false});
        }
        if (toCrates)
        {
            if (clearing) into.crates.push_back(Loot{id, u8(toCrates), what});
            else events.push_back(Event{Event::Stored, Loot{id, u8(toCrates), what}, 0, true});
        }
    }
    Wr32(nds, box + Mb::OffStoreAnswer, ask);   // (last)
    storeAnswered = ask;
    storeAnswers++;
}

// A clear's report (payRun new): what it paid into the Bag and its money (the game's), the
// store's part (this app's, kept since its ask) and what still waits (record 4's owed lines).
void RunLink::readPayout(melonDS::NDS* nds, u32 box)
{
    const u32 run = Rd32(nds, box + Mb::OffPayRun);
    if (!run || run == paid.run) return;
    Payout p = coming;
    coming = Payout{};
    p.run = run;
    p.money = Rd32(nds, box + Mb::OffPayMoney);
    const u32 n = std::min<u32>(Rd32(nds, box + Mb::OffPayCount), Mb::PayBagCount);
    for (u32 i = 0; i < n; i++)
    {
        const u32 l = box + Mb::OffPayBag + Line::Size * i;
        p.bag.push_back(Loot{Rd16(nds, l + Line::OffId), Rd8(nds, l + Line::OffCount), Mb::LootItem});
    }
    const u32 rec = Rd32(nds, box + Mb::OffRecord);
    if (InMainRam(rec) && InMainRam(rec + Rec::Size - 1))
    {
        const u32 count = std::min<u32>(Rd8(nds, rec + Rec::OffLootCount), Rec::LootCount);
        for (u32 i = 0; i < count; i++)
        {
            const u32 l = rec + Rec::OffLoot + Line::Size * i;
            const u8 kind = Rd8(nds, l + Line::OffKind);
            if (kind & Mb::LootOwed)
                p.waiting.push_back(Loot{Rd16(nds, l + Line::OffId), Rd8(nds, l + Line::OffCount), u8(kind & Mb::LootWhat)});
        }
    }
    paid = p;
    paidVer++;
    clearsSeen = Rd32(nds, box + Mb::OffClears);
    ver++;
}

// Prize money held since the last step (the same run's `money` went up): an event.
void RunLink::noteMoney(const Run& next)
{
    if (next.on && now.on && next.number == now.number && next.money > now.money)
        events.push_back(Event{Event::Money, Loot{}, next.money - now.money, false});
}

void RunLink::step(melonDS::NDS* nds, PocketKeeper* pocket)
{
    auto asking = [&](u32 b) { const u32 ask = Rd32(nds, b + Mb::OffRollAsk); return ask && Rd32(nds, b + Mb::OffRollAnswer) != ask; };
    // (the watch keeps the live copy; `waiting` = an ask to answer: a copy that is asking replaces a
    // stale one, as every mailbox the game may ask through at any boot)
    watch.step(nds, Mb::MagicA, Mb::Size, [&](u32 a) { return boxLive(nds, a); }, asking);
    Run next;
    for (const auto& [item, count] : IronEngine::TakeRunFinds(nds))
        finds.push_back(Find{now.on ? now.number : 0, Loot{item, u8(std::min<unsigned short>(count, 255)), Mb::LootItem}});
    if (watch.box)
    {
        answer(nds, watch.box);
        readRun(nds, watch.box, next);
    }
    // a roll taken while watched (the game counts each in the mailbox's `rolls`; a new mailbox, as
    // after a reload, starts the count afresh): the card shows it once
    if (watch.box != seenBox)
    {
        seenBox = watch.box;
        seenRolls = seenBox ? Rd32(nds, seenBox + Mb::OffRolls) : 0;
        // (a new mailbox, as after a reload: what was in flight went with the old one, and its
        // reports are of that game)
        inFlightSeq = 0;
        clearsSeen = seenBox ? Rd32(nds, seenBox + Mb::OffClears) : 0;
        paid.run = seenBox ? Rd32(nds, seenBox + Mb::OffPayRun) : 0;
        coming = Payout{};
    }
    else if (seenBox && Rd32(nds, seenBox + Mb::OffRolls) != seenRolls)
    {
        seenRolls = Rd32(nds, seenBox + Mb::OffRolls);
        if (next.on && next.rollState == Mb::RollDrawn) { fresh = next.number; ver++; }
    }
    if (!next.on && fresh) { fresh = 0; ver++; }   // (the run ended before the card showed)
    if (watch.box)
    {
        handFinds(nds, watch.box);
        answerStore(nds, watch.box, pocket);
        readPayout(nds, watch.box);
    }
    noteMoney(next);
    if (!(next == now)) { now = next; ver++; }
    hand(nds);
}

QJsonObject RunLink::state() const
{
    QJsonArray codes, held;
    for (u16 c : now.codes) codes.append(int(c));
    for (const Loot& l : now.held) held.append(QJsonObject{{"id", l.id}, {"count", l.count}, {"kind", l.kind}});
    auto lines = [](const std::vector<Loot>& ls) {
        QJsonArray a;
        for (const Loot& l : ls) a.append(QJsonObject{{"id", l.id}, {"count", l.count}, {"kind", l.kind}});
        return a;
    };
    QJsonArray results;
    for (int r : findResults) results.append(r);
    const QJsonObject payout{{"run", int(paid.run)}, {"money", int(paid.money)}, {"bag", lines(paid.bag)},
                             {"materials", lines(paid.materials)}, {"crates", lines(paid.crates)}, {"waiting", lines(paid.waiting)}};
    return QJsonObject{{"found", watch.box != 0}, {"on", now.on}, {"dungeon", now.dungeon}, {"number", int(now.number)},
                       {"roll_state", now.rollState}, {"codes", codes}, {"held", held}, {"money", int(now.money)},
                       {"fresh", int(fresh)}, {"answered", int(answered)}, {"answers", int(answers)},
                       {"handed", handedDungeon == 0xFFFF ? -1 : int(handedDungeon)},
                       {"finds_waiting", int(finds.size()) + (inFlightSeq ? 1 : 0)}, {"finds_handed", int(findsHanded)},
                       {"find_results", results}, {"store_answers", int(storeAnswers)}, {"payout", payout}};
}
