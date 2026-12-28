/*
    Duotone: what the follower Pokemon finds, from the app's side (FollowerLink.h).
*/
#include "FollowerLink.h"

#include <QJsonArray>

#include "NDS.h"
#include "PropNames.h"
#include "RunLink.h"
#include "Wardrobe.h"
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
template <size_t N> void Copy(melonDS::NDS* nds, u32 from, std::array<u8, N>& to)
{
    for (u32 i = 0; i < N; i++) to[i] = Rd8(nds, from + i);
}

// A little-endian number of `bytes` bytes.
template <size_t N> qint64 Number(const std::array<u8, N>& from, u32 at, u32 bytes)
{
    qint64 n = 0;
    while (bytes--) n = n << 8 | from[at + bytes];
    return n;
}

template <size_t N> QJsonObject FindAt(const std::array<u8, N>& from, u32 at)
{
    return {{"item", Number(from, at + One::OffItem, 2)}, {"count", from[at + One::OffCount]}, {"state", from[at + One::OffState]}};
}
}

QString FollowerLink::Find::note(melonDS::NDS* nds) const
{
    if (outcome == Mb::OutcomeFull) return "Your Bag is full!";
    return QString("+%1 %2").arg(count).arg(PropNames::OfFind(nds, item));
}

std::optional<FollowerLink::Find> FollowerLink::step(melonDS::NDS* nds, u32 today, const RunLink& runs)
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
    found = record != 0;
    if (!found) return std::nullopt;

    const u32 reached = Rd32(nds, box + Mb::OffReached);
    const bool fresh = box == seenBox && reached != seenReached;
    seenBox = box;
    seenReached = reached;
    // (what was asked for is done: the game does a whole outing in one frame, or the walking has begun one)
    if (fresh || Rd8(nds, box + Mb::OffOut) != Mb::NotOut) now = Now::No;
    if (now == Now::Collected) Wr32(nds, box + Mb::OffRequest, Mb::RequestCollect);

    Copy(nds, box, game);
    Copy(nds, record, kept);
    u8 answer[Ans::Size];
    const auto wardrobe = Wardrobe::Read(nds);
    const auto run = runs.record(nds);
    if (duo_follower_next(game.data(), kept.data(), wardrobe ? wardrobe->data() : nullptr, run ? run->data() : nullptr, today, now != Now::No, answer))
        for (u32 i = 0; i < Ans::Size; i++) Wr8(nds, box + Mb::OffAnswer + i, game[Mb::OffAnswer + i] = answer[i]);

    if (!fresh || game[Mb::OffOutcome] == Mb::OutcomeGone) return std::nullopt;
    return Find{melonDS::u16(Number(game, Mb::OffLast + One::OffItem, 2)), game[Mb::OffLast + One::OffCount], game[Mb::OffOutcome]};
}

QJsonObject FollowerLink::state() const
{
    if (!found) return {{"found", false}};
    const u32 answer = Mb::OffAnswer;
    QJsonArray run;
    for (u32 i = 0; i < Rec::RunFindsCount; i++) run.append(FindAt(kept, Rec::OffRunFinds + i * One::Size));
    return {{"found", true},
            {"today", Number(game, answer + Ans::OffToday, 4)},
            {"dungeon", Number(game, Mb::OffDungeon, 2)},
            {"run", Number(game, Mb::OffRunNumber, 4)},
            {"out", game[Mb::OffOut]},
            {"wanted", game[answer + Ans::OffRunOff] != 0},
            {"slot", game[answer + Ans::OffSlot]},
            {"pending", now != Now::No || Number(game, Mb::OffRequest, 4) != Mb::RequestNothing},
            {"reached", Number(game, Mb::OffReached, 4)},
            {"outcome", game[Mb::OffOutcome]},
            {"last", FindAt(game, Mb::OffLast)},
            {"walked_outside", Number(kept, Rec::OffWalkedOutside, 4) / Mb::TicksASecond},
            {"walked_dungeon", Number(kept, Rec::OffWalkedDungeon, 4) / Mb::TicksASecond},
            {"since_gesture", Number(kept, Rec::OffSinceGesture, 2)},
            {"gesture", game[answer + Ans::OffGesture] != 0},
            {"outings", Number(kept, Rec::OffOutings, 2)},
            {"day", Number(kept, Rec::OffDay, 4)},
            {"day_find", FindAt(kept, Rec::OffDayFind)},
            {"finds_run", Number(kept, Rec::OffFindsRun, 4)},
            {"run_finds", run}};
}
