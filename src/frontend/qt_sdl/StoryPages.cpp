/*
    Duotone: the story's once-per-save pages (GPL-3.0, same as melonDS). StoryPages.h.
*/
#include "StoryPages.h"

#include <cstring>

#include "IronDebug.h"
#include "NDS.h"

using namespace melonDS;

namespace
{
u32 Rd32(NDS* nds, u32 addr) { u32 v = 0; memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 4); return v; }
u16 Rd16(NDS* nds, u32 addr) { u16 v = 0; memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 2); return v; }
u8 Rd8(NDS* nds, u32 addr) { return nds->MainRAM[addr & nds->MainRAMMask]; }
}

bool StoryPages::frame(NDS* nds, const Field& f, MenuScreens& menus)
{
    const bool a = beatenFrame(nds, f, menus);
    const bool b = deckFrame(nds, f, menus);
    return a || b;
}

// ---- "You've beaten Duotone - for now!" (MenuBeaten.cpp, screen 95) --------------------------
// The first release's story ends at Cheren's badge. Once his battle is won (trainer flag 0x5F0 +
// 156, or + 764: the event work + 0x35E, a bit per flag) and story variable 0x407A
// (src/events_vars.json) is still 0, the page opens as soon as the field has been free of events
// for BeatenIdleFrames (his after-battle lines and the badge are one script: it waits for all of
// it), and 0x407A becomes 1 in the event work, saved with the game: once per save. Nothing of
// the game changes: it goes on as Black 2 does. Not in the dev rooms; IRON_NO_BEATEN=1 = off.
namespace { const int BeatenIdleFrames = 45; const u32 BeatenVar = 0x407A; const int CherenIds[2] = {156, 764}; }

bool StoryPages::beatenFrame(NDS* nds, const Field& f, MenuScreens& menus)
{
    static const bool envOff = qEnvironmentVariableIntValue("IRON_NO_BEATEN") == 1;
    const u32 ps = f.playerState;
    MenuBeatenSetPlayerState(ps);
    const u32 ew = ps ? Rd32(nds, ps - 0x114 + 0x1AC) : 0;
    if (!ps || ew < 0x02000000 || ew >= 0x02400000) { beaten.idle = 0; return false; }
    auto flagAddr = [&](u32 f) { return ew + 0x35E + f / 8; };
    const u32 varAddr = ew + (BeatenVar - 0x4000) * 2;
    if (beaten.wantCheren)
    {
        const u32 f = 0x5F0 + CherenIds[0];
        nds->MainRAM[flagAddr(f) & nds->MainRAMMask] |= u8(1u << (f & 7));
        beaten.wantCheren = false;
    }
    if (beaten.wantReset)
    {
        nds->MainRAM[varAddr & nds->MainRAMMask] = 0;
        nds->MainRAM[(varAddr + 1) & nds->MainRAMMask] = 0;
        beaten.wantReset = false;
    }
    bool cheren = false;
    for (int id : CherenIds)
    {
        const u32 f = 0x5F0 + id;
        if (Rd8(nds, flagAddr(f)) >> (f & 7) & 1) cheren = true;
    }
    beaten.cheren = cheren;
    beaten.var = Rd16(nds, varAddr);
    const bool free = f.free;
    const bool due = beaten.autoOn && !envOff && cheren && beaten.var == 0 && !f.devRoom;
    if (!(due || beaten.wantShow) || !free) { beaten.idle = 0; return false; }
    if (!beaten.wantShow && ++beaten.idle < BeatenIdleFrames) return false;
    if (!menus.openLocal(95)) return false;
    if (!beaten.wantShow)   // (the real trigger: once per save)
    {
        nds->MainRAM[varAddr & nds->MainRAMMask] = 1;
        nds->MainRAM[(varAddr + 1) & nds->MainRAMMask] = 0;
        beaten.var = 1;
    }
    beaten.last = beaten.wantShow ? "shown on request" : "shown after Cheren";
    IronDebug::Event(0, "menu", "beaten for now: %s", beaten.last.toUtf8().constData());
    beaten.wantShow = false;
    beaten.idle = 0;
    beaten.opened++;
    return true;
}

QString StoryPages::beatenControl(const QJsonObject& c)
{
    if (c.contains("auto")) beaten.autoOn = c["auto"].toBool(true);
    if (c["cheren"].toBool(false)) beaten.wantCheren = true;
    if (c["reset"].toBool(false)) beaten.wantReset = true;
    if (c["show"].toBool(false)) beaten.wantShow = true;
    return {};
}

// ---- Bianca's tier deck (MenuTierDeck.cpp, screen 96; her lesson's demo: BiancaLesson.h) ---------
// The tier deck once per save after her lesson: story var 16547 (0x40A3: 0 before, 1 once she has
// left, 2 after Alder) seen at 0 on Route 19 in this run (so a save past her, or the Veteran start
// that sets it to 1 at once, never gets it), then 1, story var 0x407B (src/events_vars.json) 0, the
// field free for 45 frames: the deck opens and 0x407B becomes 1 (saved with the game). Not with
// "Affixes off"; not in the dev rooms; IRON_NO_BIANCA=1 = off.
namespace { const int DeckIdleFrames = 45; const u32 LessonVar = 0x40A3, DeckVar = 0x407B; const u16 LessonZone = 437; }

bool StoryPages::deckFrame(NDS* nds, const Field& f, MenuScreens& menus)
{
    static const bool envOff = qEnvironmentVariableIntValue("IRON_NO_BIANCA") == 1;
    const u32 ps = f.playerState;
    const u32 ew = ps ? Rd32(nds, ps - 0x114 + 0x1AC) : 0;
    if (!ps || ew < 0x02000000 || ew >= 0x02400000) { deck.idle = 0; return false; }
    const u32 lessonAddr = ew + (LessonVar - 0x4000) * 2, varAddr = ew + (DeckVar - 0x4000) * 2;
    if (deck.wantReset)
    {
        nds->MainRAM[varAddr & nds->MainRAMMask] = 0;
        nds->MainRAM[(varAddr + 1) & nds->MainRAMMask] = 0;
        deck.wantReset = false;
    }
    deck.lesson = Rd16(nds, lessonAddr);
    deck.var = Rd16(nds, varAddr);
    if (deck.lesson == 0 && f.zone == LessonZone) deck.armed = true;
    const bool free = f.free;
    const bool affixes = f.affixes;
    const bool due = deck.autoOn && !envOff && affixes && deck.armed && deck.lesson == 1 && deck.var == 0 && !f.devRoom;
    if (!(due || deck.wantShow) || !free) { deck.idle = 0; return false; }
    if (!deck.wantShow && ++deck.idle < DeckIdleFrames) return false;
    if (!menus.openLocal(96)) return false;
    if (!deck.wantShow)   // (the real trigger: once per save)
    {
        nds->MainRAM[varAddr & nds->MainRAMMask] = 1;
        nds->MainRAM[(varAddr + 1) & nds->MainRAMMask] = 0;
        deck.var = 1;
    }
    deck.last = deck.wantShow ? "shown on request" : "shown after Bianca's lesson";
    IronDebug::Event(0, "menu", "bianca tier deck: %s", deck.last.toUtf8().constData());
    deck.wantShow = false;
    deck.idle = 0;
    deck.opened++;
    return true;
}

QString StoryPages::deckControl(const QJsonObject& c)
{
    if (c.contains("auto")) deck.autoOn = c["auto"].toBool(true);
    if (c["reset"].toBool(false)) deck.wantReset = true;
    if (c["arm"].toBool(false)) deck.armed = true;
    if (c["deck"].toBool(false)) deck.wantShow = true;
    return {};
}

QJsonObject StoryPages::deckState() const
{
    return QJsonObject{{"auto", deck.autoOn}, {"armed", deck.armed}, {"lesson", deck.lesson}, {"var", deck.var}, {"idle", deck.idle},
                       {"opened", deck.opened}, {"last", deck.last}};
}

QJsonObject StoryPages::beatenState() const
{
    return QJsonObject{{"auto", beaten.autoOn}, {"cheren", beaten.cheren}, {"var", beaten.var}, {"idle", beaten.idle},
                       {"opened", beaten.opened}, {"last", beaten.last}};
}
