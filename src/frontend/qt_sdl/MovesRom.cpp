/*
    Duotone: the Moves screen's ROM files and party records (GPL-3.0, same as melonDS). What it is:
    MovesRom.h.
*/
#include "MovesRom.h"

#include <algorithm>

#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "duo_engine.h"

using namespace melonDS;

u32 MovesRom::FindParty(NDS* nds)
{
    const std::vector<u32> parties = GameData::FindParties(nds);
    return parties.empty() ? 0 : 0x02000000 + parties.front();
}

void MovesRom::load(NDS* nds)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    const u8* r = cart ? cart->GetROM() : nullptr;
    if (r == rom) return;
    rom = r;
    personal = learnsets = evolutions = nullptr;
    personalLen = learnsetsLen = evolutionsLen = 0;
    movePp.clear();
    if (!r) return;
    const u32 len = cart->GetROMLength();
    personal = PokeSprite::RomFile(r, len, "a/0/1/6", personalLen);
    learnsets = PokeSprite::RomFile(r, len, "a/0/1/8", learnsetsLen);
    evolutions = PokeSprite::RomFile(r, len, "a/0/1/9", evolutionsLen);
    // the move data (a/0/2/1, 36 bytes a move: +5 the PP; Duotone's tools/data/moves.py)
    u32 n = 0;
    if (const u8* narc = PokeSprite::RomFile(r, len, "a/0/2/1", n))
        for (int i = 0; i < 1024; i++)
        {
            const std::vector<u8> m = PokeSprite::NarcMember(narc, n, i);
            if (m.empty()) break;
            movePp.push_back(m.size() > 5 ? m[5] : 0);
        }
}

int MovesRom::basePp(int move) const
{
    if (move > 0 && move < int(movePp.size()) && movePp[move]) return movePp[move];
    GameData::MoveInfo mi;
    return GameData::Move(move, mi) ? mi.pp : 0;
}

bool MovesRom::monOf(const DuoMon& d, MovesMon& m) const
{
    if (!d.species || d.egg) return false;
    m.valid = true;
    m.pid = d.pid;
    m.species = d.species;
    m.form = d.form;
    m.level = d.level;
    m.taught = d.taught;
    m.name = GameData::Name(d.nickname, 11);
    if (m.name.isEmpty()) m.name = GameData::SpeciesNamed(d.species);
    for (int k = 0; k < 4; k++)
    {
        const int base = basePp(d.moves[k]);
        m.known[k] = MoveKnown{d.moves[k], d.pp[k], base * (5 + d.pp_ups[k]) / 5};
    }
    return true;
}

bool MovesRom::readMon(NDS* nds, u32 record, int slot, MovesMon& m) const
{
    DuoMon d;
    if (!InRAM(record) || !GameData::Record(nds, record, d, true) || !monOf(d, m)) return false;
    m.record = record;
    m.slot = slot;
    return true;
}

bool MovesRom::readBytes(const u8* bytes, size_t len, MovesMon& m) const
{
    DuoMon d;
    return bytes && GameData::Decode(bytes, d, len) && monOf(d, m);
}

std::vector<int> MovesRom::newMoves(const MovesMon& m, int fromLevel) const
{
    std::vector<MoveRow> rows = learnable(m, 0, 256);
    std::vector<int> out;
    // (learnable is newest first: walked back, lowest level first)
    for (auto it = rows.rbegin(); it != rows.rend(); ++it)
        if (it->from == 0 && it->level > fromLevel && it->level <= m.level && !m.knows(it->move)
            && std::find(out.begin(), out.end(), it->move) == out.end())
            out.push_back(it->move);
    return out;
}

int MovesRom::madeRoom(const MovesMon& m) const
{
    if (!m.taught || !m.knows(m.taught)) return 0;
    std::vector<int> newest;
    for (const MoveRow& r : learnable(m, 0, 256))
        if (r.from == 0 && r.level > 0 && r.level <= m.level && newest.size() < 4 && std::find(newest.begin(), newest.end(), r.move) == newest.end())
            newest.push_back(r.move);
    if (newest.size() < 4) return 0;   // (a free slot took it)
    newest.erase(std::remove_if(newest.begin(), newest.end(), [&](int move) { return m.knows(move); }), newest.end());
    return newest.size() == 1 ? newest.front() : 0;
}

std::vector<MoveRow> MovesRom::learnable(const MovesMon& m, int pick, int max) const
{
    std::vector<MoveRow> rows;
    std::vector<DuoLearnable> out(size_t(std::max(0, max)));
    const int n = duo_learnable(personal, personalLen, learnsets, learnsetsLen, evolutions, evolutionsLen, u16(m.species), u8(m.form),
                                u8(m.level), out.data(), out.size());
    for (int i = 0; i < std::min<int>(n, int(out.size())); i++) rows.push_back(MoveRow{out[i].mv, out[i].level, out[i].from});
    const auto first = [&](int move, int level) {
        if (!move) return;
        auto it = std::find_if(rows.begin(), rows.end(), [&](const MoveRow& r) { return r.move == move; });
        const MoveRow r = it != rows.end() ? *it : MoveRow{move, level, 0};
        if (it != rows.end()) rows.erase(it);
        rows.insert(rows.begin(), r);
    };
    first(m.taught, MoveRow::ByMew);
    first(pick, MoveRow::Asked);   // (the Pocket Dimension's "!")
    if (int(rows.size()) > max) rows.resize(size_t(max));
    return rows;
}
