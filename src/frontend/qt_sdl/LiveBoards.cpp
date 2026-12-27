/*
    Duotone: the gates' live lines, into the game (LiveBoards.h).
*/
#include "LiveBoards.h"

#include <algorithm>
#include <vector>

#include <QDateTime>

#include "BoardsFeed.h"

using melonDS::u8;
using melonDS::u32;
namespace Mb = IronMailbox::Bord;

static_assert(DUO_BOARDS_GATE == Mb::BoardGate::Size && DUO_BOARDS_LINES == Mb::LinesCount * Mb::BoardLine::Size,
              "the engine reads and writes the game's own layouts");

namespace
{
constexpr std::chrono::seconds MakeEvery{10};   // (a line's time comes, a new feed is here, the switch)
}

bool LiveBoards::holds(melonDS::NDS* nds, u32 box) const
{
    if (Rd32(nds, box + Mb::OffCount) != want.count) return false;
    for (u32 i = 0; i < want.bytes.size(); i++)
        if (Rd8(nds, box + Mb::OffLines + i) != want.bytes[i]) return false;
    return true;
}

LiveBoards::Lines LiveBoards::onNow(melonDS::NDS* nds, u32 box, const QString& romFile)
{
    BoardsFeed* service = BoardsFeed::Shared();
    const QByteArray feed = service ? service->forGame() : QByteArray();
    if (feed.isEmpty()) return {};
    if (!font || fontFrom != romFile)
    {
        // (reads all of the ROM's screen art, some milliseconds once: the library opens no font alone)
        font.reset(duo_screen_art_open(romFile.toUtf8().constData()));
        fontFrom = romFile;
    }
    const u32 table = Rd32(nds, box + Mb::OffGates);
    const u32 gates = InMainRam(table) ? std::min(Rd32(nds, box + Mb::OffGateCount), Mb::EveryOtherGate) : 0;
    std::vector<u8> ids(gates * Mb::BoardGate::Size);
    for (u32 i = 0; i < ids.size(); i++) ids[i] = Rd8(nds, table + i);

    Lines lines;
    const int count = duo_boards_lines(font.get(), reinterpret_cast<const uint8_t*>(feed.constData()), size_t(feed.size()),
                                       QDateTime::currentSecsSinceEpoch(), ids.data(), gates, lines.bytes.data());
    lines.count = u32(std::max(count, 0));
    return lines;
}

void LiveBoards::step(melonDS::NDS* nds, const QString& romFile)
{
    const BoardsFeed* service = BoardsFeed::Shared();
    if (!service || !service->possible()) return;   // (no service: no search for the mailbox)
    const auto live = [&](u32 a) {
        return Rd32(nds, a + Mb::OffMagic) == Mb::MagicA && Rd32(nds, a + Mb::OffMagic + 4) == Mb::MagicB &&
               Rd32(nds, a + Mb::OffVersion) >= Mb::Version && Rd32(nds, a + Mb::OffSelf) == a &&
               Rd32(nds, a + Mb::OffSelfEnd) == a;   // (both ends: a reset may give the middle to somebody else)
    };
    // (slow: a game without live lines has no such mailbox. A copy that holds the lines already may be one a map
    // left behind, so the watch keeps looking for one that doesn't)
    watch.step(nds, Mb::MagicA, Mb::Size, live, [&](u32 a) { return !known || !holds(nds, a); }, true);
    const u32 box = watch.box;
    if (!box) return;
    shown = Rd32(nds, box + Mb::OffShown);

    const auto now = std::chrono::steady_clock::now();
    if (!known || now - madeAt >= MakeEvery)
    {
        want = onNow(nds, box, romFile);
        known = true;
        madeAt = now;
    }
    if (holds(nds, box)) return;
    for (u32 i = 0; i < want.bytes.size(); i++) Wr8(nds, box + Mb::OffLines + i, want.bytes[i]);
    Wr32(nds, box + Mb::OffCount, want.count);
}

QJsonObject LiveBoards::state() const
{
    const BoardsFeed* service = BoardsFeed::Shared();
    return {{"found", watch.box != 0}, {"count", int(want.count)}, {"shown", int(shown)},
            {"feed", service ? service->state() : QJsonObject()}};
}
