/*
    Duotone: reading and writing the DS's main RAM (GPL-3.0, same as melonDS). Little-endian
    values at a game address (0x02xxxxxx; masked into MainRAM, as the DS mirrors it), unaligned
    reads allowed. Emulator thread only, as anything else touching the NDS.
*/
#ifndef DSRAM_H
#define DSRAM_H

#include <algorithm>
#include <cstring>
#include <vector>

#include "NDS.h"

inline melonDS::u32 Rd32(melonDS::NDS* nds, melonDS::u32 addr)
{
    melonDS::u32 v = 0;
    std::memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 4);
    return v;
}
inline melonDS::u16 Rd16(melonDS::NDS* nds, melonDS::u32 addr)
{
    melonDS::u16 v = 0;
    std::memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 2);
    return v;
}
inline melonDS::u8 Rd8(melonDS::NDS* nds, melonDS::u32 addr) { return nds->MainRAM[addr & nds->MainRAMMask]; }
inline void Wr32(melonDS::NDS* nds, melonDS::u32 addr, melonDS::u32 v) { std::memcpy(&nds->MainRAM[addr & nds->MainRAMMask], &v, 4); }
inline void Wr16(melonDS::NDS* nds, melonDS::u32 addr, melonDS::u16 v) { std::memcpy(&nds->MainRAM[addr & nds->MainRAMMask], &v, 2); }
inline void Wr8(melonDS::NDS* nds, melonDS::u32 addr, melonDS::u8 v) { nds->MainRAM[addr & nds->MainRAMMask] = v; }

// Whether `addr` is a game address in main RAM (a pointer read from the game, checked before use).
inline bool InMainRam(melonDS::u32 addr) { return addr >= 0x02000000 && addr < 0x02400000; }

// The game's GameData in RAM (the game's data while it runs): the field's player state sits inside
// it at +0x114 (so GameData = player state - 0x114), the party at +0x194 (u32 capacity 6, u32
// count, then 220-byte Pokemon records), a pointer to the event work at +0x1AC. The one place for
// these offsets (older screens still carry their own copies: move them here as they are touched).
namespace GameRam
{
constexpr melonDS::u32 PlayerStateAt = 0x114, PartyAt = 0x194, EventWorkAt = 0x1AC;
constexpr melonDS::u32 PartyCount = 4, PartyRecords = 8, RecordBytes = 220;   // in the party
// GameData from the player state `ps`, and back (0 stays 0: nothing read yet)
inline melonDS::u32 GameDataOf(melonDS::u32 ps) { return ps ? ps - PlayerStateAt : 0; }
inline melonDS::u32 PlayerStateOf(melonDS::u32 gameData) { return gameData ? gameData + PlayerStateAt : 0; }
// The party's records at `party` as they lie there (encrypted), one after another: what the engine's
// party questions take, and what tells that the party changed. At most six; the caller has checked
// the address. Emulator thread.
inline std::vector<melonDS::u8> PartyRecordsAt(melonDS::NDS* nds, melonDS::u32 party)
{
    std::vector<melonDS::u8> records(std::min<melonDS::u32>(Rd32(nds, party + PartyCount), 6) * RecordBytes);
    for (size_t i = 0; i < records.size(); i++) records[i] = Rd8(nds, party + PartyRecords + melonDS::u32(i));
    return records;
}
// The party's address for the player state `ps` (0 = none, or not in main RAM)
inline melonDS::u32 Party(melonDS::NDS* nds, melonDS::u32 ps)
{
    const melonDS::u32 gd = GameDataOf(ps);
    const melonDS::u32 party = gd >= 0x02000000 && gd < 0x02400000 ? Rd32(nds, gd + PartyAt) : 0;
    return party >= 0x02000000 && party < 0x02400000 ? party : 0;
}
}  // namespace GameRam

// Story variables (Duotone's src/events_vars.json) live in the event work, saved with the game:
// the event work = *(GameData + 0x1AC) (GameRam); variable v (0x4000 and up) at + (v - 0x4000) *
// 2, a u16.
// The event work's address for the player state `ps` (0 = no player state or not in main RAM).
inline melonDS::u32 EventWork(melonDS::NDS* nds, melonDS::u32 ps)
{
    const melonDS::u32 ew = ps ? Rd32(nds, GameRam::GameDataOf(ps) + GameRam::EventWorkAt) : 0;
    return ew >= 0x02000000 && ew < 0x02400000 ? ew : 0;
}
inline melonDS::u32 StoryVarAt(melonDS::u32 eventWork, melonDS::u32 var) { return eventWork + (var - 0x4000) * 2; }
inline melonDS::u16 StoryVar(melonDS::NDS* nds, melonDS::u32 eventWork, melonDS::u32 var) { return Rd16(nds, StoryVarAt(eventWork, var)); }
inline void SetStoryVar(melonDS::NDS* nds, melonDS::u32 eventWork, melonDS::u32 var, melonDS::u16 v) { Wr16(nds, StoryVarAt(eventWork, var), v); }
// The player's place in tiles (x, z: a tile's middle is n + 0.5) and ground height (tiles), from
// the field's player state `ps` (+4 / +8 / +0xC, fx32: 65536 a tile). false = not in main RAM.
inline bool PlayerPlace(melonDS::NDS* nds, melonDS::u32 ps, float& x, float& z, float& h)
{
    if (!InMainRam(ps)) return false;
    x = melonDS::s32(Rd32(nds, ps + 4)) / 65536.0f;
    h = melonDS::s32(Rd32(nds, ps + 8)) / 65536.0f;
    z = melonDS::s32(Rd32(nds, ps + 0xC)) / 65536.0f;
    return true;
}

// Event flags: a bit each from the event work + 0x35E (flag f: bit f % 8 of byte f / 8).
constexpr melonDS::u32 StoryFlagsAt = 0x35E;
inline bool StoryFlag(melonDS::NDS* nds, melonDS::u32 eventWork, melonDS::u32 flag) { return Rd8(nds, eventWork + StoryFlagsAt + flag / 8) >> (flag & 7) & 1; }

// Our game modules live in PMC's pool at the top of main RAM (Duotone's docs/SAVE_BLOCK.md
// "Memory"), so a mailbox scan looks at the top 512 KB; `full` = the whole of RAM (the slow
// fallback a caller runs now and then).
constexpr melonDS::u32 MailboxTopScan = 512 * 1024;

// The first mailbox in main RAM whose first word is `magicA` and that `live(address)` accepts (the
// mailbox's own checks: the second magic word, `self`, the versions it reads); 0 = none. `size` =
// the mailbox's size. `live` is any callable bool(u32), usually a lambda.
template <typename Live>
melonDS::u32 FindMailbox(melonDS::NDS* nds, melonDS::u32 magicA, melonDS::u32 size, bool full, Live live)
{
    const melonDS::u32 ram = nds->MainRAMMask + 1;
    const melonDS::u32 from = full || ram <= MailboxTopScan ? 0 : ram - MailboxTopScan;
    for (melonDS::u32 o = from; o + size <= ram; o += 4)
        if (Rd32(nds, 0x02000000 + o) == magicA && live(0x02000000 + o)) return 0x02000000 + o;
    return 0;
}

// One mailbox the game may ask through at any boot (IRONBOOT: AppSignal.cpp, IRONNEWG:
// NewGameSetup.cpp). It keeps the live copy and needs no idea of when a boot starts: the game's soft
// reset is pure software and NumFrames never goes back on a reset. Every frame, step() returns the
// box when it is waiting for the app (asking, not yet answered), else 0:
//   - the known copy gone or not live any more (a reset, or the module's image before the game set
//     `self`): forgotten, `*lost` = true, and the next scan runs at once;
//   - the known copy waiting: returned, no scan;
//   - no copy known: the top of RAM (PMC's pool, where the modules are) every other frame, all of it
//     every 15th scan (every 225th with `slow`: the 4 MB pass is the cost, not the 512 KB one);
//   - a copy known but not waiting: the top every 30th frame, all of it every 450th, for another
//     copy that is waiting (a reset may load the module elsewhere and leave the old one behind);
//     only a waiting copy replaces the known one, and a copy answered but still asking counts as
//     not waiting, so a stale copy never hides the live one.
// `live` / `waiting`: bool(u32 address), the mailbox's own checks (usually lambdas).
struct MailboxWatch
{
    melonDS::u32 box = 0;   // the live copy's address (0 = none known)

    template <typename Live, typename Waiting>
    melonDS::u32 step(melonDS::NDS* nds, melonDS::u32 magicA, melonDS::u32 size, Live live, Waiting waiting,
                      bool slow = false, bool* lost = nullptr)
    {
        if (box && !live(box)) { box = 0; wait = 0; if (lost) *lost = true; }
        if (box && waiting(box)) return box;
        if (wait > 0) { wait--; return 0; }
        const bool watching = box != 0;
        wait = watching ? WatchEvery : LookEvery;
        const bool full = ++scans % (slow && !watching ? SlowFullEvery : FullEvery) == 0;
        const melonDS::u32 found = FindMailbox(nds, magicA, size, full, [&](melonDS::u32 a) { return live(a) && (!watching || waiting(a)); });
        if (!found) return 0;
        box = found;
        return waiting(box) ? box : 0;
    }

private:
    static constexpr int LookEvery = 1, WatchEvery = 29, FullEvery = 15, SlowFullEvery = 225;
    int wait = 0;    // frames until the next scan
    int scans = 0;   // scans so far (every FullEvery-th covers all of RAM)
};

// One mailbox whose module counts field frames in it (`frames`). Each map loads the module anew and
// a reset may leave a copy behind, `self` and all, that stands still: the live copy is the one that
// moves. Every frame, step() keeps the known copy while it moves and looks for another once it has
// stood still for `lookEvery` frames (also when none is known): then every `lookEvery` frames, the top
// of RAM, and all of it every `fullEvery`th look. A copy that runs and has nothing to say is kept.
struct MovingMailbox
{
    constexpr MovingMailbox(int lookEvery, int fullEvery) : lookEvery(lookEvery), fullEvery(fullEvery) {}

    melonDS::u32 box = 0;   // the copy's address (0 = none known)
    bool moved = false;     // it counted since the last step (false on the step that finds it)
    bool running() const { return box && still < lookEvery; }

    // `live`: bool(u32 address), the mailbox's own checks; `framesAt`: where its `frames` is
    template <typename Live>
    void step(melonDS::NDS* nds, melonDS::u32 magicA, melonDS::u32 size, melonDS::u32 framesAt, Live live)
    {
        moved = false;
        if (box && !live(box)) box = 0;
        if (box)
        {
            const melonDS::u32 frames = Rd32(nds, box + framesAt);
            moved = frames != lastFrames;
            still = moved ? 0 : still + 1;
            lastFrames = frames;
        }
        if (--wait > 0 || running()) return;
        wait = lookEvery;
        const bool full = ++scans % fullEvery == 0;
        const melonDS::u32 found = FindMailbox(nds, magicA, size, full, [&](melonDS::u32 a) { return a != box && live(a); });
        if (!found) return;
        box = found;
        lastFrames = Rd32(nds, box + framesAt);
        still = 0;
    }

private:
    int lookEvery, fullEvery;
    int still = 0;           // frames it hasn't moved
    int wait = 0;            // frames until the next look
    int scans = 0;           // looks so far
    melonDS::u32 lastFrames = 0;
};

#endif
