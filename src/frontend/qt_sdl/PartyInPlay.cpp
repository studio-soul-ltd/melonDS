/*
    Duotone: the party the game plays with (GPL-3.0, same as melonDS): PartyInPlay.h.
*/
#include "PartyInPlay.h"

#include "DsRam.h"
#include "GameData.h"
#include "duo_engine.h"

using namespace melonDS;

PartyInPlay::Read PartyInPlay::read(NDS* nds, std::vector<u8>& records) const
{
    records.clear();
    const u32 party = GameRam::Party(nds, playerState);
    if (!party) return Read::None;
    std::vector<u8> now = GameRam::PartyRecordsAt(nds, party);
    if (now.empty()) return Read::None;
    u32 print = duo_party_print(now.data(), int(now.size() / GameRam::RecordBytes));
    if (stamp)
    {
        const DuoGameMemory mem = GameData::Memory(nds);
        if (duo_party_read(&mem, playerState, stamp, now.data(), &print, nullptr) < 0) print = 0;
    }
    if (!print) return Read::HalfOpen;
    records = std::move(now);
    return stamp ? Read::Whole : Read::Unstamped;
}
