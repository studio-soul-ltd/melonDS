/*
    Duotone: what every screen about EVs needs (GPL-3.0, same as melonDS): the stats' names and the
    player's EV ceiling. The rules are the engine's (duo_ev_*).
*/
#ifndef EVFACTS_H
#define EVFACTS_H

#include "DsRam.h"
#include "MenuScreens.h"
#include "NDS.h"
#include "NewGameSetup.h"
#include "duo_engine.h"

namespace EvFacts
{
constexpr int Stats = 6;
constexpr const char* StatNames[Stats] = {"HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def"};   // (the game's order: DUO_EV_*)

// The most EVs a stat may be given now. `gameData`, `trainerCard`: their addresses (IRONMENU PartyData)
inline int Ceiling(melonDS::NDS* nds, melonDS::u32 gameData, melonDS::u32 trainerCard)
{
    const bool capOff = NewGameSetup::CurrentSettings(nds, GameRam::PlayerStateOf(gameData)) & NewGameSetup::NoLevelCap;
    // (the badges' bits follow the money)
    const int badges = MenuReader::ram(trainerCard) ? __builtin_popcount(Rd32(nds, trainerCard + 4) & 0xFF) : -1;
    return duo_ev_ceiling(badges, capOff);
}
}

#endif
