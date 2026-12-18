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

#include "IRONRUNS_reader.h"
#include "IronEngine.h"

using melonDS::u8;
using melonDS::u16;
using melonDS::u32;
namespace Mb = IronMailbox::Runs;
namespace Rec = IronMailbox::Runs::RunRecord;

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

void RunLink::step(melonDS::NDS* nds)
{
    auto asking = [&](u32 b) { const u32 ask = Rd32(nds, b + Mb::OffRollAsk); return ask && Rd32(nds, b + Mb::OffRollAnswer) != ask; };
    // (the watch keeps the live copy; `waiting` = an ask to answer: a copy that is asking replaces a
    // stale one, as every mailbox the game may ask through at any boot)
    watch.step(nds, Mb::MagicA, Mb::Size, [&](u32 a) { return boxLive(nds, a); }, asking);
    Run next;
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
    }
    else if (seenBox && Rd32(nds, seenBox + Mb::OffRolls) != seenRolls)
    {
        seenRolls = Rd32(nds, seenBox + Mb::OffRolls);
        if (next.on && next.rollState == Mb::RollDrawn) { fresh = next.number; ver++; }
    }
    if (!next.on && fresh) { fresh = 0; ver++; }   // (the run ended before the card showed)
    if (!(next == now)) { now = next; ver++; }
    hand(nds);
}

QJsonObject RunLink::state() const
{
    QJsonArray codes, held;
    for (u16 c : now.codes) codes.append(int(c));
    for (const Loot& l : now.held) held.append(QJsonObject{{"id", l.id}, {"count", l.count}, {"kind", l.kind}});
    return QJsonObject{{"found", watch.box != 0}, {"on", now.on}, {"dungeon", now.dungeon}, {"number", int(now.number)},
                       {"roll_state", now.rollState}, {"codes", codes}, {"held", held}, {"money", int(now.money)},
                       {"fresh", int(fresh)}, {"answered", int(answered)}, {"answers", int(answers)},
                       {"handed", handedDungeon == 0xFFFF ? -1 : int(handedDungeon)}};
}
