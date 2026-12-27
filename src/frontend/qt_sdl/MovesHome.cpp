/*
    Duotone: where the Moves page's Pokemon lives (GPL-3.0, same as melonDS): MovesHome.h.
*/
#include "MovesHome.h"

#include <QJsonObject>

#include "DsRam.h"
#include "GameData.h"
#include "PocketKeeper.h"
#include "duo_engine.h"

using namespace melonDS;

MovesRead PartyHome::read(const MovesWhere& w, MovesMon& m)
{
    const u32 party = GameRam::Party(w.nds, w.inPlay.playerState);
    if (!record && party) record = MovesRom::PartyRecord(party, slot);
    if (!record) return MovesRead::Gone;
    if (party && record == MovesRom::PartyRecord(party, slot))
    {
        std::vector<u8> records;
        if (w.inPlay.read(w.nds, records) == PartyInPlay::Read::HalfOpen) return MovesRead::HalfOpen;
    }
    return w.rom->readMon(w.nds, record, slot, m) ? MovesRead::Ok : MovesRead::HalfOpen;
}

int PartyHome::write(const MovesWhere& w, const MovesMon& who, int moveSlot, int move, int pp) const
{
    // every copy in main RAM (GameData::RewriteRecord), the same Pokemon only
    int was = -1;
    const int copies = GameData::RewriteRecord(w.nds, record, who.pid, [&](const u8*, u8* neu) {
        was = duo_record_set_move(neu, GameData::BoxRecordSize, moveSlot, u16(move), u8(pp));
        return was >= 0;
    });
    return copies ? was : -1;
}

MovesRead StoredHome::read(const MovesWhere& w, MovesMon& m)
{
    if (!w.keeper) return MovesRead::Gone;
    const QJsonValue now = w.keeper->pcHead(w.nds)["revision"];
    if (now.isUndefined()) return MovesRead::Gone;   // (the store closed)
    if (now.toDouble() != revision)
    {
        record = w.keeper->memberRecord(w.nds, member);
        revision = now.toDouble();
    }
    return w.rom->readBytes(record.data(), record.size(), m) ? MovesRead::Ok : MovesRead::Gone;
}

// (no PID check here: the store's own "set" refuses another Pokemon)
int StoredHome::write(const MovesWhere& w, const MovesMon&, int moveSlot, int move, int pp) const
{
    // the store's record as it is now (the PC page may have changed its item or markings)
    if (!w.keeper) return -1;
    std::vector<u8> rec = w.keeper->memberRecord(w.nds, member);
    if (rec.size() != size_t(GameData::BoxRecordSize)) return -1;
    const int was = duo_record_set_move(rec.data(), rec.size(), moveSlot, u16(move), u8(pp));
    if (was < 0) return -1;
    return w.keeper->setMemberRecord(member, rec) ? was : -1;
}

void StoredHome::opened(const MovesWhere& w) const
{
    if (w.keeper) w.keeper->memberSeen(w.nds, member);
}
