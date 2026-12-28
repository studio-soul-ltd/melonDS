/*
    Duotone: the player's team, looked at for the account's errands (see AccountTeamWatch.h). GPL-3.0, like melonDS.
*/
#include "AccountTeamWatch.h"

#include "AccountPage.h"
#include "DsRam.h"
#include "GameData.h"
#include "GameFacts.h"
#include "NewGameSetup.h"

using namespace melonDS;

namespace
{
// The save's player as the game holds it now (docs/EVENT_EDITOR.md: GameData +0x198, the block that is saved at 0x19400)
void ReadPlayer(NDS* nds, u32 playerState, AccountTeam& team)
{
    constexpr u32 PlayerAt = 0x198, NameAt = 4, IdAt = 0x14;
    constexpr int Longest = 8;
    const u32 player = Rd32(nds, GameRam::GameDataOf(playerState) + PlayerAt);
    if (player < 0x02000000 || player >= 0x02400000) return;
    u16 units[Longest];
    for (int i = 0; i < Longest; i++) units[i] = Rd16(nds, player + NameAt + 2 * i);
    team.trainer = GameData::Name(units, Longest);
    team.save = Rd32(nds, player + IdAt);
}
}

void AccountTeamWatch::step(NDS* nds, const PartyInPlay& party, const GameFacts& facts, const QString& game, AccountPage& page)
{
    if (++frames < Every) return;
    if (!facts.field || !party.playerState || !page.wantsTeam()) return;
    std::vector<u8> records;
    if (party.read(nds, records) != PartyInPlay::Read::Whole) return;   // (half open: the next frame is tried)
    frames = 0;
    std::optional<AccountTeam> team = AccountTeam::From(records);
    if (!team) return;
    const DuoGameMemory memory = GameData::Memory(nds);
    const u32 save = duo_reader_save_from_player_state(&memory, party.playerState);
    if (!save) return;   // (badges of nothing would look like a badge won, the next time)
    team->badges = duo_reader_badges(&memory, save);
    team->affixes = !(facts.gameSettings & NewGameSetup::NoAffixes);
    team->rosa = facts.rosa;
    ReadPlayer(nds, party.playerState, *team);
    team->game = game;
    page.playing(*team);
}
