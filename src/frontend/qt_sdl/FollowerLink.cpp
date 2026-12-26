/*
    Duotone: what the follower Pokemon finds, from the app's side (FollowerLink.h).
*/
#include "FollowerLink.h"

#include <QJsonArray>

#include "IRONFIND_reader.h"
#include "NDS.h"
#include "duo_engine.h"

using melonDS::u8;
using melonDS::u32;
namespace Mb = IronMailbox::Find;
namespace Rec = IronMailbox::Find::FollowerRecord;
namespace One = IronMailbox::Find::FollowerFind;
namespace Ans = IronMailbox::Find::FindAnswer;

static_assert(DUO_FOLLOWER_BOX == Mb::Size && DUO_FOLLOWER_RECORD == Rec::Size && DUO_FOLLOWER_ANSWER == Ans::Size,
              "the engine reads and writes the game's own layouts");

namespace
{
QJsonObject FindAt(melonDS::NDS* nds, u32 at)
{
    return {{"item", Rd16(nds, at + One::OffItem)}, {"count", Rd8(nds, at + One::OffCount)}, {"state", Rd8(nds, at + One::OffState)}};
}
}

std::optional<FollowerLink::Held> FollowerLink::step(melonDS::NDS* nds, u32 today)
{
    const auto live = [&](u32 a) {
        return Rd32(nds, a + Mb::OffMagic) == Mb::MagicA && Rd32(nds, a + Mb::OffMagic + 4) == Mb::MagicB &&
               Rd32(nds, a + Mb::OffVersion) >= Mb::Version && Rd32(nds, a + Mb::OffSelf) == a;
    };
    // (a copy the game has just loaded has no date in it yet: it replaces a stale one. Slow: a game without followers has no
    // such mailbox, so all of RAM is searched only every 450th frame)
    watch.step(nds, Mb::MagicA, Mb::Size, live, [&](u32 a) { return today && Rd32(nds, a + Mb::OffAnswer + Ans::OffToday) == 0; }, true);
    const u32 box = watch.box;
    u32 record = box ? Rd32(nds, box + Mb::OffRecord) : 0;
    if (!InMainRam(record) || !InMainRam(record + Rec::Size - 1)) record = 0;
    if (!record)
    {
        shown = QJsonObject{{"found", false}};
        return std::nullopt;
    }

    const u32 reached = Rd32(nds, box + Mb::OffReached);
    const bool fresh = box == seenBox && reached != seenReached;
    seenBox = box;
    seenReached = reached;
    if (now == Now::Collected) Wr32(nds, box + Mb::OffRequest, Mb::RequestCollect);
    // (done once it has run off: the request goes on by itself, in the game)
    if (Rd8(nds, box + Mb::OffOut) != Mb::NotOut) now = Now::No;

    u8 game[Mb::Size], kept[Rec::Size], answer[Ans::Size];
    for (u32 i = 0; i < Mb::Size; i++) game[i] = Rd8(nds, box + i);
    for (u32 i = 0; i < Rec::Size; i++) kept[i] = Rd8(nds, record + i);
    if (duo_follower_next(game, kept, today, now != Now::No, answer))
        for (u32 i = 0; i < Ans::Size; i++) Wr8(nds, box + Mb::OffAnswer + i, answer[i]);
    shown = read(nds, record);

    if (!fresh || Rd8(nds, box + Mb::OffOutcome) != Mb::OutcomeHeld) return std::nullopt;
    return Held{Rd16(nds, box + Mb::OffLast + One::OffItem), Rd8(nds, box + Mb::OffLast + One::OffCount)};
}

QJsonObject FollowerLink::read(melonDS::NDS* nds, u32 record) const
{
    const u32 box = watch.box, answer = box + Mb::OffAnswer;
    QJsonArray run;
    for (u32 i = 0; i < Rec::RunFindsCount; i++) run.append(FindAt(nds, record + Rec::OffRunFinds + i * One::Size));
    return {{"found", true},
            {"today", qint64(Rd32(nds, answer + Ans::OffToday))},
            {"dungeon", Rd16(nds, box + Mb::OffDungeon)},
            {"run", qint64(Rd32(nds, box + Mb::OffRunNumber))},
            {"out", Rd8(nds, box + Mb::OffOut)},
            {"wanted", Rd8(nds, answer + Ans::OffRunOff) != 0},
            {"slot", Rd8(nds, answer + Ans::OffSlot)},
            {"pending", now != Now::No || Rd32(nds, box + Mb::OffRequest) != Mb::RequestNothing},
            {"reached", qint64(Rd32(nds, box + Mb::OffReached))},
            {"outcome", Rd8(nds, box + Mb::OffOutcome)},
            {"last", FindAt(nds, box + Mb::OffLast)},
            {"walked_outside", qint64(Rd32(nds, record + Rec::OffWalkedOutside) / Mb::TicksASecond)},
            {"walked_dungeon", qint64(Rd32(nds, record + Rec::OffWalkedDungeon) / Mb::TicksASecond)},
            {"outings", qint64(Rd32(nds, record + Rec::OffOutings))},
            {"day", qint64(Rd32(nds, record + Rec::OffDay))},
            {"day_find", FindAt(nds, record + Rec::OffDayFind)},
            {"finds_run", qint64(Rd32(nds, record + Rec::OffFindsRun))},
            {"run_finds", run}};
}
