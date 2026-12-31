/*
    Duotone: the direct battle controls' mailbox (GPL-3.0, same as melonDS). DirectMailbox.h.
*/
#include "DirectMailbox.h"

#include <algorithm>
#include <cstring>

#include <QString>

#include "DsRam.h"
#include "IRONDIRC_reader.h"
#include "IronDebug.h"
#include "NDS.h"

using namespace melonDS;
namespace Dirc = IronMailbox::Dirc;

void DirectMailbox::forgetAnswers()
{
    ask = sent = 0;
    replAsk = replSent = 0;
    replPending = false;
    nextAsk = 0;
    nextPick = -1;
    pending.on = false;
}

bool DirectMailbox::asksReplacement(NDS* nds) const
{
    return mb && (Rd8(nds, mb + Dirc::OffNextWaiting) || Rd8(nds, mb + Dirc::OffReplWaiting));
}

void DirectMailbox::find(NDS* nds, bool battle, bool enabled)
{
    const u32 Magic0 = Dirc::MagicA, Magic1 = Dirc::MagicB, Frames = Dirc::OffFrames;
    if (!battle)
    {
        // the module (and its counters) is loaded afresh for every battle: its ask / replAsk start
        // at 1 again, so what we answered last battle must go. A replacement answered as ask 1 in
        // Hugh's battle left replSent = 1, and the next battle's first replacement (replAsk 1)
        // read as already answered: the panel never opened, the game waited on "Tepig fainted!"
        // for ever (2026-12-02, the story pass's ranch_wild_item)
        mb = 0; cands.clear();
        forgetAnswers();
        return;
    }
    if (mb && (Rd32(nds, mb) != Magic0 || Rd32(nds, mb + 4) != Magic1)) mb = 0;
    if (mb)
    {
        u32 f = Rd32(nds, mb + Frames);
        if (f != mbFrames) { mbFrames = f; mbStill = 0; }
        else if (++mbStill > 3600) mb = 0;   // (it only counts while we choose: a turn can take long)
    }
    if (!mb)
    {
        for (auto& c : cands)
            if (Rd32(nds, c.first) == Magic0 && Rd32(nds, c.first + Frames) != c.second) { mb = c.first; break; }
        if (mb) { cands.clear(); mbFrames = Rd32(nds, mb + Frames); mbStill = 0; }
        else
        {
            if (mbScan-- > 0) return;
            mbScan = 20;
            cands.clear();
            for (u32 a = 0x02000000; a < 0x02400000 - Dirc::Size; a += 4)
            {
                if (Rd32(nds, a) != Magic0 || Rd32(nds, a + 4) != Magic1) continue;
                if (Rd32(nds, a + Dirc::OffVersion) == Dirc::Version) cands.push_back({a, Rd32(nds, a + Frames)});
                else IronDebug::MailboxRefused(Dirc::Magic, Rd32(nds, a + Dirc::OffVersion), Dirc::Version);
            }
            return;
        }
    }
    Wr32(nds, mb + Dirc::OffEnabled, enabled ? 1 : 0);
}

u32 DirectMailbox::readField(NDS* nds, u8 pos)
{
    fieldCount = std::min<int>(Rd8(nds, mb + Dirc::OffFieldCount), 6);
    u32 meMon = 0;
    for (int i = 0; i < fieldCount; i++)
    {
        fieldMon[i] = Rd32(nds, mb + Dirc::OffField + Dirc::DirectFieldMon::Size * i);
        fieldPos[i] = Rd8(nds, mb + Dirc::OffField + Dirc::DirectFieldMon::OffPos + Dirc::DirectFieldMon::Size * i);
        fieldId[i] = fieldMon[i] >= 0x02000000 && fieldMon[i] < 0x02400000 ? Rd8(nds, fieldMon[i] + 0x19) : 0xFF;   // (BattleMon +0x19: its ID)
        if (fieldPos[i] == pos && !Rd8(nds, mb + Dirc::OffField + Dirc::DirectFieldMon::OffSide + Dirc::DirectFieldMon::Size * i)) meMon = fieldMon[i];
    }
    return meMon;
}

int DirectMailbox::position(u8 id, u32 ptr) const
{
    for (int i = 0; i < fieldCount; i++)
        if ((id != 0xFF && id == fieldId[i]) || (fieldMon[i] && ptr == fieldMon[i])) return fieldPos[i];
    return id < 24 ? 0x80 | id : 0xFF;
}

// The answers waiting: a replacement's picks (+0x8A.., then replAnswer = replAsk), "Use the next
// Pokemon?" (nextPick, then nextAnswer = nextAsk), or a choice
// (kind / slot / target at +0x70, then answer = ask)
void DirectMailbox::write(NDS* nds, int instance)
{
    if (replPending)
    {
        replPending = false;
        if (mb && Rd8(nds, mb + Dirc::OffReplWaiting) && Rd32(nds, mb + Dirc::OffReplAsk) == replAsk)
        {
            for (int i = 0; i < 3; i++) nds->MainRAM[(mb + Dirc::OffReplPick + i) & nds->MainRAMMask] = u8(i < int(replPicks.size()) ? replPicks[i] : 0xFF);
            Wr32(nds, mb + Dirc::OffReplAnswer, replAsk);
            replSent = replAsk;
            IronDebug::Event(instance, "panel", "direct: replacement %d picked (ask %u)", int(replPicks.size()), replAsk);
        }
    }
    if (nextPick >= 0)
    {
        if (mb && Rd8(nds, mb + Dirc::OffNextWaiting) && Rd32(nds, mb + Dirc::OffNextAsk) == nextAsk)
        {
            nds->MainRAM[(mb + Dirc::OffNextPick) & nds->MainRAMMask] = u8(nextPick);
            Wr32(nds, mb + Dirc::OffNextAnswer, nextAsk);
            IronDebug::Event(instance, "panel", "direct: use next pokemon answered %d (ask %u)", nextPick, nextAsk);
        }
        nextPick = -1;
    }
    if (pending.on)
    {
        pending.on = false;
        if (mb && Rd32(nds, mb + Dirc::OffAsk) == ask && Rd8(nds, mb + Dirc::OffWaiting))
        {
            nds->MainRAM[(mb + Dirc::OffKind) & nds->MainRAMMask] = u8(pending.kind);
            nds->MainRAM[(mb + Dirc::OffSlot) & nds->MainRAMMask] = u8(pending.slot);
            nds->MainRAM[(mb + Dirc::OffTarget) & nds->MainRAMMask] = u8(pending.target);
            nds->MainRAM[(mb + Dirc::OffItemMove) & nds->MainRAMMask] = u8(pending.move);   // an Ether's move (0xFF: the game picks)
            Wr32(nds, mb + Dirc::OffAnswer, ask);
            sent = ask;
            IronDebug::Event(instance, "panel", "direct: kind %d slot %d target %d move %d (ask %u)",
                             pending.kind, pending.slot, pending.target, pending.move, ask);
        }
    }
}

QJsonArray DirectMailbox::fieldState() const
{
    QJsonArray f;
    for (int i = 0; i < fieldCount; i++) f.append(QJsonArray{QString::number(fieldMon[i], 16), int(fieldPos[i]), int(fieldId[i])});
    return f;
}
