/*
    Duotone: the day's Rift from the app's side (RiftLink.h).
*/
#include "RiftLink.h"

#include <QDate>
#include <QJsonDocument>

#include "FieldPopups.h"
#include "IRONRIFT_reader.h"
#include "NDS.h"
#include "RouteDex.h"
#include "duo_engine.h"

using melonDS::u8;
using melonDS::u32;
namespace Mb = IronMailbox::Rift;
namespace Rec = IronMailbox::Rift::RiftRecord;

static_assert(DUO_RIFT_PLAYER == Mb::RiftPlayer::Size && DUO_RIFT_RECORD == Rec::Size && DUO_RIFT_DAY == Mb::RiftDay::Size,
              "the engine reads and writes the game's own layouts");

namespace
{
// (DRAFTS, 2026-12-25)
const char* const NoteTitle = "A RIFT HAS OPENED";
const char* const NoteLine = "There's a tear in the air at %1. A new Rift opens somewhere every day: look for its mark on your Town Map.";

u32 DeviceDay() { return u32(QDate(1970, 1, 1).daysTo(QDate::currentDate())); }

template <size_t N>
void Read(melonDS::NDS* nds, u32 at, u8 (&out)[N])
{
    for (size_t i = 0; i < N; i++) out[i] = Rd8(nds, at + u32(i));
}

QJsonObject SpotWords(int id)
{
    char* json = duo_rift_spot(u8(id));
    if (!json) return {};
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    duo_string_free(json);
    return o;
}
}

// (The player build has no such switch: its name is on tools/release/check.py's list.)
std::optional<u32> RiftLink::StartDay()
{
#ifndef IRON_RELEASE
    bool number = false;
    const uint day = qEnvironmentVariable("IRON_RIFT_DAY").toUInt(&number);
    if (number) return day;
#endif
    return std::nullopt;
}

void RiftLink::offer(melonDS::NDS* nds, u32 record, const Asked& now)
{
    const u32 request = Rd32(nds, now.box + Mb::OffRequest);
    if (request != Mb::RiftNoRequest && request != Mb::RiftOffer) return;   // (a developer's: answered once the game took it)
    answered = now;
    u8 player[DUO_RIFT_PLAYER], kept[DUO_RIFT_RECORD], rift[DUO_RIFT_DAY];
    Read(nds, now.box + Mb::OffPlayer, player);
    Read(nds, record, kept);
    if (!duo_rift_offer(now.day, player, kept, rift)) return;
    for (u32 i = 0; i < DUO_RIFT_DAY; i++) Wr8(nds, now.box + Mb::OffToday + i, rift[i]);
    Wr32(nds, now.box + Mb::OffRequest, Mb::RiftOffer);
    offers++;
}

// What the save says of today's: the Town Map's mark, and the note of the first.
void RiftLink::see(melonDS::NDS* nds, u32 record, FieldPopups& popups, RouteDex& places)
{
    const bool open = record && Rd8(nds, record + Rec::OffState) == Mb::RiftOpen;
    const int id = open ? Rd8(nds, record + Rec::OffToday + Mb::RiftDay::OffSpot) : 0;
    if (id != spotId)
    {
        spotId = id;
        spot = id ? SpotWords(id) : QJsonObject();
        places.riftZone = spot["zone"].toInt(-1);
    }
    if (spot.isEmpty() || Rd8(nds, record + Rec::OffNoted)) return;
    Wr8(nds, record + Rec::OffNoted, 1);   // (theirs for good with the next save)
    popups.appNote(NoteTitle, QString(NoteLine).arg(spot["name"].toString()));
    notes++;
}

void RiftLink::step(melonDS::NDS* nds, FieldPopups& popups, RouteDex& places)
{
    const auto live = [&](u32 a) {
        return Rd32(nds, a + Mb::OffMagic) == Mb::MagicA && Rd32(nds, a + Mb::OffMagic + 4) == Mb::MagicB &&
               Rd32(nds, a + Mb::OffVersion) >= Mb::Version && Rd32(nds, a + Mb::OffSelf) == a;
    };
    today = testDay.value_or(DeviceDay());
    // (no app has written a day into a copy the game has just loaded: that one replaces a stale one. Slow:
    // a player's ROM has no Rifts, so all of RAM is searched only every 450th frame; the module lies in the top part)
    watch.step(nds, Mb::MagicA, Mb::Size, live, [&](u32 a) { return today && Rd32(nds, a + Mb::OffDay) == 0; }, true);
    u32 record = 0;
    if (watch.box)
    {
        Wr32(nds, watch.box + Mb::OffDay, today);
        record = Rd32(nds, watch.box + Mb::OffRecord);
        if (!InMainRam(record) || !InMainRam(record + Rec::Size - 1)) record = 0;
        const Asked now{watch.box, Rd32(nds, watch.box + Mb::OffAsk), today};
        if (record && now.ask && now.day && !(answered == now)) offer(nds, record, now);
    }
    see(nds, record, popups, places);
}

QJsonObject RiftLink::state() const
{
    return {{"found", watch.box != 0}, {"day", qint64(today)}, {"ask", answered ? qint64(answered->ask) : 0}, {"offers", offers},
            {"open", spotId != 0}, {"spot", spot}, {"notes", notes}};
}
