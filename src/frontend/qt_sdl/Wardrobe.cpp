/*
    Duotone: what the player's Pokemon wear (GPL-3.0, same as melonDS). Wardrobe.h.
*/
#include "Wardrobe.h"

#include <algorithm>
#include <array>

#include "DsRam.h"
#include "GameData.h"
#include "IRONSAVE_reader.h"
#include "MovesRom.h"
#include "NDS.h"
#include "NDSCart.h"
#include "NewGameSetup.h"
#include "OutfitDraw.h"

using namespace melonDS;

namespace
{
namespace Save = IronMailbox::Save;
using Bytes = std::array<u8, Save::WardrobeRecord::Size>;

// The game is reading or writing its save's block. It stands still while this runs (one thread), so
// the answer holds for the whole of a Dress.
bool Busy(NDS* nds)
{
    const u32 box = NewGameSetup::SaveMailbox(nds);
    return box && Rd32(nds, box + Save::OffBusy);
}

// The wardrobe's address (0 = none: outfits off in this ROM, or no save loaded yet)
u32 Address(NDS* nds)
{
    const u32 box = NewGameSetup::SaveMailbox(nds);
    const u32 at = box ? Rd32(nds, box + Save::OffWardrobe) : 0;
    return InMainRam(at) && InMainRam(at + Save::WardrobeRecord::Size - 1) ? at : 0;
}

Bytes Read(NDS* nds, u32 at)
{
    Bytes bytes;
    for (u32 i = 0; i < bytes.size(); i++) bytes[i] = Rd8(nds, at + i);
    return bytes;
}
}  // namespace

std::optional<DuoOutfit> Wardrobe::Of(NDS* nds, const DuoOutfitWho& who)
{
    const u32 at = Address(nds);
    if (!at) return std::nullopt;
    const Bytes bytes = Read(nds, at);
    DuoOutfit out;
    if (duo_outfit_find(bytes.data(), bytes.size(), &who, &out) != 1) return std::nullopt;
    return out;
}

Wardrobe::Dressed Wardrobe::Dress(NDS* nds, const DuoOutfitWho& who, const DuoOutfit& outfit)
{
    const u32 at = Address(nds);
    if (!at) return Dressed::NoWardrobe;
    if (Busy(nds)) return Dressed::Busy;
    const Bytes before = Read(nds, at);
    Bytes bytes = before;
    const int done = duo_outfit_put(bytes.data(), bytes.size(), &who, &outfit);
    if (done == DUO_OUTFIT_FULL) return Dressed::Full;
    if (done != DUO_OUTFIT_DONE) return Dressed::NotAnOutfit;
    for (u32 i = 0; i < bytes.size(); i++) if (bytes[i] != before[i]) Wr8(nds, at + i, bytes[i]);
    return Dressed::Done;
}

QJsonArray Wardrobe::ToJson(const DuoOutfit& outfit)
{
    auto place = [](const DuoOutfitPlace& p) { return QJsonArray{p.x, p.y, int(p.hidden)}; };
    QJsonArray out;
    for (int slot = 0; slot < DUO_OUTFIT_SLOTS; slot++)
        if (const DuoWorn& w = outfit.worn[slot]; w.on)
            out.append(QJsonObject{{"slot", slot}, {"prop", int(w.prop)}, {"front", place(w.front)}, {"back", place(w.back)}});
    return out;
}

#ifndef IRON_RELEASE
static QString Why(Wardrobe::Dressed answer)
{
    using Dressed = Wardrobe::Dressed;
    if (answer == Dressed::Busy) return "the game is at its save: ask again";
    if (answer == Dressed::Full) return "the wardrobe is full";
    if (answer == Dressed::NoWardrobe) return "this game has no wardrobe (outfits off, or no save loaded)";
    if (answer == Dressed::NotAnOutfit) return "not an outfit: a place is at most 63 pixels away";
    return "";
}

QString Wardrobe::DressTest(NDS* nds, const QJsonObject& command)
{
    const u32 party = MovesRom::FindParty(nds);
    const int slot = command["place"].toInt(-1);
    DuoMon mon;
    if (!party || slot < 0 || slot >= int(Rd32(nds, party + GameRam::PartyCount)) || !GameData::Record(nds, MovesRom::PartyRecord(party, slot), mon))
        return "no Pokemon at that place in the party";
    if (mon.egg) return "an Egg can't be dressed";
    OutfitDraw draw;
    if (auto* cart = nds->NDSCartSlot.GetCart()) draw.setRom(cart->GetROM(), cart->GetROMLength());

    auto place = [](const QJsonValue& v) {
        const QJsonArray a = v.toArray();
        return DuoOutfitPlace{int8_t(std::clamp(a.at(0).toInt(), -128, 127)), int8_t(std::clamp(a.at(1).toInt(), -128, 127)), uint8_t(a.at(2).toInt() != 0)};
    };
    DuoOutfit outfit{};
    for (const QJsonValue& v : command["worn"].toArray())
    {
        const QJsonObject w = v.toObject();
        const int where = w["slot"].toInt(-1), prop = w["prop"].toInt(-1);
        if (!draw.fits(prop, where)) return QString("prop %1 doesn't go in slot %2").arg(prop).arg(where);
        outfit.worn[where] = DuoWorn{1, uint8_t(prop), place(w["front"]), place(w["back"])};
    }
    return Why(Dress(nds, DuoOutfitWho{mon.pid, u32(mon.tid) | u32(mon.sid) << 16, u16(mon.species), u8(draw.spriteForm(mon.species, mon.form))}, outfit));
}
#endif
