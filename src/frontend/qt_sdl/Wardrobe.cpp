/*
    Duotone: what the player's Pokemon wear (GPL-3.0, same as melonDS). Wardrobe.h.
*/
#include "Wardrobe.h"

#include <algorithm>

#include "DsRam.h"
#include "GameData.h"
#include "MovesRom.h"
#include "NDS.h"
#include "NDSCart.h"
#include "NewGameSetup.h"
#include "OutfitDraw.h"

using namespace melonDS;

namespace
{
namespace Save = IronMailbox::Save;
// before a record's data: u16 id, u16 version, u32 length (save_block.cpp)
const u32 HeadBytes = 8, HeadVersion = 2, HeadLength = 4;

// The wardrobe's address (0 = none we can read: outfits off in this ROM, an older ROM's record, or no save loaded yet)
u32 Address(NDS* nds)
{
    const u32 box = NewGameSetup::SaveMailbox(nds);
    const u32 at = box ? Rd32(nds, box + Save::OffWardrobe) : 0;
    if (!InMainRam(at) || !InMainRam(at + Save::WardrobeRecord::Size - 1)) return 0;
    const u32 head = at - HeadBytes;
    return Rd16(nds, head + HeadVersion) >= Save::WardrobeRecordVersion && Rd32(nds, head + HeadLength) >= Save::WardrobeRecord::Size ? at : 0;
}

const u8* Entry(const Wardrobe::Bytes& wardrobe, u32 i) { return wardrobe.data() + Save::WardrobeRecord::OffOutfits + i * Save::OutfitEntry::Size; }
u32 Word(const u8* at) { return at[0] | at[1] << 8 | at[2] << 16 | u32(at[3]) << 24; }

// Nothing is kept there: an everyday look with nothing on (IRONSAVE_reader.h, OffProps).
bool Free(const u8* entry)
{
    const u8* props = entry + Save::OutfitEntry::OffProps;
    const u32 look = entry[Save::OutfitEntry::OffLook] | entry[Save::OutfitEntry::OffLook + 1] << 8;
    return look == Save::LookEveryday && std::all_of(props, props + Save::OutfitEntry::PropsCount, [](u8 prop) { return prop == 0; });
}
}  // namespace

bool Wardrobe::Busy(NDS* nds)
{
    const u32 box = NewGameSetup::SaveMailbox(nds);
    return box && Rd32(nds, box + Save::OffBusy);
}

std::optional<Wardrobe::Bytes> Wardrobe::Read(NDS* nds)
{
    const u32 at = Address(nds);
    if (!at) return std::nullopt;
    Bytes bytes;
    for (u32 i = 0; i < bytes.size(); i++) bytes[i] = Rd8(nds, at + i);
    return bytes;
}

bool Wardrobe::Edit(NDS* nds, const std::function<void(Bytes&)>& change)
{
    // (the game stands still while this runs, one thread: the answer holds until the bytes are written)
    const std::optional<Bytes> before = Busy(nds) ? std::nullopt : Read(nds);
    if (!before) return false;
    Bytes bytes = *before;
    change(bytes);
    const u32 at = Address(nds);
    for (u32 i = 0; i < bytes.size(); i++) if (bytes[i] != (*before)[i]) Wr8(nds, at + i, bytes[i]);
    return true;
}

DuoOutfitWho Wardrobe::Who(const DuoMon& mon, int form)
{
    return {mon.pid, u32(mon.tid) | u32(mon.sid) << 16, u16(mon.species), u8(form)};
}

std::optional<DuoOutfit> Wardrobe::Of(NDS* nds, const DuoOutfitWho& who)
{
    const std::optional<Bytes> bytes = Read(nds);
    DuoOutfit out;
    if (!bytes || duo_outfit_find(bytes->data(), bytes->size(), &who, &out) != 1) return std::nullopt;
    return out;
}

std::vector<u8> Wardrobe::EntriesOf(const Bytes& wardrobe, const std::set<u32>& pids)
{
    std::vector<u8> out;
    for (u32 i = 0; i < Save::WardrobeRecord::OutfitsCount; i++)
        if (const u8* entry = Entry(wardrobe, i); !Free(entry) && pids.count(Word(entry + Save::OutfitEntry::OffPid)))
            out.insert(out.end(), entry, entry + Save::OutfitEntry::Size);
    return out;
}

std::optional<DuoOutfit> Wardrobe::OfFriend(const Bytes& wardrobe, u32 pid, int species, int form)
{
    for (u32 i = 0; i < Save::WardrobeRecord::OutfitsCount; i++)
    {
        const u8* entry = Entry(wardrobe, i);
        if (Free(entry) || Word(entry + Save::OutfitEntry::OffPid) != pid) continue;
        const DuoOutfitWho who{pid, Word(entry + Save::OutfitEntry::OffTrainer), u16(species), u8(form)};
        DuoOutfit out;
        if (duo_outfit_find(wardrobe.data(), wardrobe.size(), &who, &out) == 1) return out;
    }
    return std::nullopt;
}

Wardrobe::Dressed Wardrobe::Dress(NDS* nds, const DuoOutfitWho& who, const DuoOutfit& outfit)
{
    int done = DUO_OUTFIT_BAD;
    if (!Edit(nds, [&](Bytes& bytes) { done = duo_outfit_put(bytes.data(), bytes.size(), &who, &outfit); }))
        return Busy(nds) ? Dressed::Busy : Dressed::NoWardrobe;
    if (done == DUO_OUTFIT_FULL) return Dressed::Full;
    return done == DUO_OUTFIT_DONE ? Dressed::Done : Dressed::NotAnOutfit;
}

QJsonArray Wardrobe::ToJson(const DuoOutfit& outfit)
{
    auto place = [](const DuoOutfitPlace& p) { return QJsonArray{p.x, p.y, int(p.hidden), p.tilt}; };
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
    if (answer == Dressed::NotAnOutfit) return "not an outfit: a place is at most 31 pixels away, 3 steps tilted";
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
        const auto small = [&](int i) { return int8_t(std::clamp(a.at(i).toInt(), -128, 127)); };
        return DuoOutfitPlace{small(0), small(1), uint8_t(a.at(2).toInt() != 0), small(3)};
    };
    DuoOutfit outfit{};
    for (const QJsonValue& v : command["worn"].toArray())
    {
        const QJsonObject w = v.toObject();
        const int where = w["slot"].toInt(-1), prop = w["prop"].toInt(-1);
        if (!draw.fits(prop, where)) return QString("prop %1 doesn't go in slot %2").arg(prop).arg(where);
        outfit.worn[where] = DuoWorn{1, uint8_t(prop), place(w["front"]), place(w["back"])};
    }
    const DuoOutfitWho who = Who(mon, draw.spriteForm(mon.species, mon.form));
    if (const Dressed answer = Dress(nds, who, outfit); answer != Dressed::Done) return Why(answer);
    // (the player owns whatever is worn, or the collection wouldn't add up)
    const bool given = Edit(nds, [&](Bytes& bytes) {
        const DuoOutfit bare{};
        duo_outfit_put(bytes.data(), bytes.size(), &who, &bare);
        const DuoDressBody body{who, who.form, 0, nullptr, 0};
        for (const DuoWorn& w : outfit.worn)
        {
            if (!w.on) continue;
            const auto same = [&](const DuoWorn& other) { return other.on && other.prop == w.prop; };
            std::array<DuoDressProp, Save::WardrobeRecord::OwnedCount> props{};
            duo_dressing_props(bytes.data(), bytes.size(), &body, props.data(), props.size());
            const int needed = int(std::count_if(std::begin(outfit.worn), std::end(outfit.worn), same));
            if (w.prop < props.size() && props[w.prop].spare < needed)
                duo_props_give(bytes.data(), bytes.size(), w.prop, needed - props[w.prop].spare);
        }
        duo_outfit_put(bytes.data(), bytes.size(), &who, &outfit);
    });
    return given ? "" : Why(Dressed::Busy);
}

QString Wardrobe::GiveTest(NDS* nds, const QJsonObject& command)
{
    int given = DUO_OUTFIT_BAD;
    const bool done = Edit(nds, [&](Bytes& bytes) {
        given = duo_props_give(bytes.data(), bytes.size(), command["prop"].toInt(-1), command["count"].toInt(1));
    });
    if (!done) return Why(Busy(nds) ? Dressed::Busy : Dressed::NoWardrobe);
    return given > 0 ? "" : "none taken: no such prop, or 99 of it already";
}
#endif
