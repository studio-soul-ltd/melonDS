/*
    Duotone: a cutscene a game script asks for (GPL-3.0, same as melonDS). What it is: FieldCutscene.h.
*/
#include "FieldCutscene.h"

#include <QJsonDocument>
#include <cstdlib>

#include "DsRam.h"
#include "IronDebug.h"
#include "NDS.h"
#include "NDSCart.h"
#include "OpeningScreen.h"
#include "PokeSprite.h"
#include "RouteDex.h"

using namespace melonDS;

namespace
{
// the story variables (Duotone's src/events_vars.json; tools/data/cutscenes.py CUTSCENE_VAR, CUTSCENE_ANSWER_VAR)
const u32 AskVar = 0x4081, AnswerVar = 0x4082;
const char* TableFile = "duo/cutscenes.json";   // (Duotone's tools/data/cutscenes.py CUTSCENES_FILE)

// Rosa or Nate as the game has them now: the zone mailbox's player state is GameData + 0x114, and
// GameData + 0x134 (the player state + 0x20) is the player's info itself, u8 +0x1D sex, 1 = Rosa
// (as FieldPopups and MenuScreens read it); IRON_PANEL_SEX (tests) wins, as everywhere
Opening::Role You(NDS* nds, u32 playerState)
{
    if (const char* sx = std::getenv("IRON_PANEL_SEX")) return std::atoi(sx) == 1 ? Opening::Role::Girl : Opening::Role::Boy;
    return InMainRam(playerState) && Rd8(nds, playerState + 0x20 + 0x1D) == 1 ? Opening::Role::Girl : Opening::Role::Boy;
}
}

void FieldCutscene::readTable(NDS* nds)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    const u8* rom = cart ? cart->GetROM() : nullptr;
    if (rom == tableRom) return;
    tableRom = rom;
    names.clear();
    if (!rom) return;
    u32 len = 0;
    const u8* f = PokeSprite::RomFile(rom, cart->GetROMLength(), TableFile, len);
    if (!f) return;   // (a ROM without cutscenes: a vanilla game, an older Duotone)
    const QJsonObject all = QJsonDocument::fromJson(QByteArray((const char*)f, int(len))).object()["cutscenes"].toObject();
    for (auto it = all.begin(); it != all.end(); ++it) names[it.key().toInt()] = it.value().toString();
    IronDebug::Event(0, "field", "cutscenes: %d from %s", int(names.size()), TableFile);
}

void FieldCutscene::answer(NDS* nds, u32 eventWork, Answer a)
{
    SetStoryVar(nds, eventWork, AnswerVar, u16(a));
    answered = a;
}

bool FieldCutscene::writePending(const AppFrame& f)
{
    if (pending == None) return true;
    const u32 ew = EventWork(f.nds, routeDex.playerState(f.nds));
    if (!ew) return false;   // (kept for a frame that can read it)
    answer(f.nds, ew, pending);
    pending = None;
    return true;
}

void FieldCutscene::frame(const AppFrame& f)
{
    // another ROM (or none): an answer for the last game is not this one's
    auto* cart = f.nds->NDSCartSlot.GetCart();
    const u8* rom = cart ? cart->GetROM() : nullptr;
    if (rom != frameRom) { frameRom = rom; pending = None; playingName.clear(); }   // (ours, if any, ended with that game)
    // ours ended (its last picture may still be fading into the game): only one that played to its
    // end (or was skipped) is Done; failed or stopped is a can't, so the script shows the moment
    // its own way
    if (!playingName.isEmpty() && !opening.busy())
    {
        const OpeningScreen::Ended how = opening.lastEnded();
        const bool seen = how == OpeningScreen::Ended::Done;
        IronDebug::Event(f.instance, "field", "cutscene %s: %s", playingName.toUtf8().constData(),
                         seen ? "done" : how == OpeningScreen::Ended::Failed ? "failed" : "stopped");
        if (!seen) error = how == OpeningScreen::Ended::Failed ? "the opening failed" : "the opening was stopped";
        playingName.clear();
        pending = seen ? Done : Cant;
    }
    if (!writePending(f)) return;
    const u32 ps = f.game.field ? routeDex.playerState(f.nds) : 0;
    const u32 ew = EventWork(f.nds, ps);
    if (!ew) return;
    asked = StoryVar(f.nds, ew, AskVar);
    answered = StoryVar(f.nds, ew, AnswerVar);
    if (!asked || !playingName.isEmpty()) return;
    if (answered == Playing)
    {
        // (the game waits on a cutscene this app isn't playing: a save state made during it,
        // loaded into a fresh app): say done, or it would wait for ever
        answer(f.nds, ew, Done);
        return;
    }
    if (answered != None) return;
    readTable(f.nds);
    const auto it = names.find(asked);
    // (an opening already busy, the new game's prologue say, is never cut short for this)
    error = it == names.end() ? QString("no cutscene %1 in the ROM's %2").arg(asked).arg(TableFile)
            : opening.busy()  ? QString("the opening is busy")
                              : opening.play(it->second, You(f.nds, ps));
    if (!error.isEmpty())
    {
        IronDebug::Event(f.instance, "field", "cutscene %d: can't play (%s)", asked, error.toUtf8().constData());
        answer(f.nds, ew, Cant);
        return;
    }
    playingName = it->second;
    IronDebug::Event(f.instance, "field", "cutscene %d: %s", asked, playingName.toUtf8().constData());
    answer(f.nds, ew, Playing);
}

QJsonObject FieldCutscene::state() const
{
    QJsonObject o;
    o["asked"] = asked;
    o["answer"] = answered;
    o["name"] = playingName;
    o["playing"] = !playingName.isEmpty();
    o["error"] = error;
    return o;
}
