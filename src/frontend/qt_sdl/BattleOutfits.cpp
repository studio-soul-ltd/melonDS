/*
    Duotone: what the player's dressed Pokemon wear, in battle (GPL-3.0, same as melonDS). BattleOutfits.h.
*/
#include "BattleOutfits.h"

#include <QJsonObject>
#include <algorithm>

#include "DsRam.h"
#include "GPU.h"
#include "GameData.h"
#include "IRONFLIP_reader.h"
#include "NDS.h"
#include "Wardrobe.h"

using namespace melonDS;

namespace
{
namespace Flip = IronMailbox::Flip;

// TexParam's fields (GBATEK: 0x040004A8)
const u32 EightBitColours = 4u << 26, FirstClear = 1u << 29, Side64 = 3u << 20 | 3u << 23;
const size_t MostColours = 255;

// (the affixes' effects have the first of AddedPolygons' slots)
const u32 OurSlot = 1, OurTextureAt = (AddedPolygons::FirstSlot + OurSlot) * AddedPolygons::SlotBytes;
AddedPolygons::TextureSlot& TextureOf(AddedPolygons& picture) { return picture.Textures[OurSlot]; }

u16 Colour555(QRgb c) { return u16(qRed(c) >> 3 | (qGreen(c) >> 3) << 5 | (qBlue(c) >> 3) << 10); }

// `c`, `amount` sixteenths of the way to `to` (as the game fades a sprite's palette)
u16 Faded(u16 c, u16 to, int amount)
{
    u16 out = 0;
    for (int shift = 0; shift < 15; shift += 5)
    {
        const int from = c >> shift & 31;
        out |= u16((from + (((to >> shift & 31) - from) * amount >> 4)) << shift);
    }
    return out;
}
}  // namespace

BattleOutfits::BattleOutfits(const u8* rom, u32 length)
{
    sprites.setRom(rom, length);
    outfits.setRom(rom, length);
}

std::unique_ptr<BattleOutfits> BattleOutfits::Of(const u8* rom, u32 length)
{
    OutfitDraw outfits;
    outfits.setRom(rom, length);
    return outfits.props() ? std::make_unique<BattleOutfits>(rom, length) : nullptr;
}

BattleOutfits::Whose BattleOutfits::Chosen(Choice choice, const SharedWardrobe& friends)
{
    return {choice != Choice::None, choice == Choice::Everyones, friends};
}

void BattleOutfits::frame(NDS* running, bool battleLoaded, u32 ps, const Whose& dressed)
{
    nds = running;
    if (battleLoaded && !battle)
    {
        GameData::SpriteForms(sprites);
        seen = {};
        members.clear();
    }
    battle = battleLoaded;
    playerState = ps;
    whose = dressed;
}

void BattleOutfits::collect(const GPU3D& gpu3d, const std::vector<BattleSprites::Sprite>& onScreen, AddedPolygons& picture, OutfitPolygons::Ids& ids)
{
    shown.clear();
    if (!battle || !AddedPolygons::Room(nds->GPU, TextureOf(picture).Slot)) return;
    pictures++;
    for (const BattleSprites::Sprite& sprite : onScreen) dress(gpu3d, sprite, picture, ids);
    for (const Shown& s : shown) picture.Quads.insert(picture.Quads.end(), s.quads.begin(), s.quads.end());
}

void BattleOutfits::dress(const GPU3D& gpu3d, const BattleSprites::Sprite& sprite, AddedPolygons& to, OutfitPolygons::Ids& ids)
{
    if (sprite.slot < 0 || sprite.slot >= int(seen.size())) return;
    Seen& known = seen[size_t(sprite.slot)];
    if (known.cellsFile != sprite.cellsFile)
    {
        known.cellsFile = sprite.cellsFile;
        known.which = sprites.spriteOf(sprite.cellsFile);
        known.which.form = outfits.spriteForm(known.which.species, known.which.form);
        known.cells = sprites.cells(sprite.cellsFile);
    }
    // (the two differ for the doll, and as a Transform goes: the Pokemon is the other one already, its
    // sprite not yet)
    if (known.which.species != sprite.species) return;
    const auto outfit = outfitOf(sprite.pid, known.which);
    if (!outfit) return;

    OutfitPolygons::Sprite found = OutfitPolygons::Find(gpu3d.RenderPolygonRAM.data(), gpu3d.RenderNumPolygons, sprite.texture, sprite.palette, known.cells);
    if (!found.body.like) return;
    // (a sprite that changes is see-through from the first step to the last)
    const int owner = found.body.like->Translucent ? sprite.slot : Anyones;
    Shown now{sprite, known.which, flipFrame(sprite.slot), owner, 1, found.body.pieces, {}, {}};
    const OutfitDraw::Side side{known.which.species, known.which.form, known.which.back};
    const auto place = [&](OutfitPolygons::Parts& parts) {
        parts.pose.flipFrame = now.flipFrame;
        return outfits.place(parts.pose, side, *outfit);
    };
    const auto texture = [&](const OutfitDraw::Placed& p, int& at) {
        at = keep(p.picture, owner, TextureOf(to));
        return at < 0 ? 0 : (OurTextureAt + u32(at) * PictureBytes) >> 3 | Side64 | EightBitColours | FirstClear;
    };

    now.placed = place(found.body);
    OutfitPolygons::Dress(found.body, now.placed, [&](const OutfitDraw::Placed& p) {
        int at = -1;
        const u32 param = texture(p, at);
        if (!param) return OutfitPolygons::Picture();
        std::vector<u16> colours = kept[size_t(at)].colours;
        for (u16& c : colours) c = Faded(c, sprite.fadeTo, sprite.fade);
        const u32 palette = to.AddPalette(colours.data(), colours.size());
        return OutfitPolygons::Picture{palette ? param : 0, palette};
    }, ids, now.quads);

    if (found.shadow.like)
    {
        // the game's shadow palette: every colour of it is the shadow's
        const std::vector<u16> colours(MostColours, nds->GPU.ReadVRAM_TexPal<u16>((found.shadow.like->TexPalette << 4) + 2));
        const u32 palette = to.AddPalette(colours.data(), colours.size());
        OutfitPolygons::DressShadow(found.shadow, place(found.shadow), [&](const OutfitDraw::Placed& p) {
            int at = -1;
            return OutfitPolygons::Picture{palette ? texture(p, at) : 0, palette};
        }, now.quads);
    }
    shown.push_back(std::move(now));
}

std::optional<DuoOutfit> BattleOutfits::outfitOf(u32 pid, const PokeSprite::Which& which)
{
    const auto theirs = whose.theirs ? Wardrobe::OfFriend(*whose.theirs, pid, which.species, which.form) : std::nullopt;
    const Ours ours = ourMember(pid, which.species);
    // Two copies of one save have the same PIDs: one seen from the front is the rival's own, before it is a
    // foe that has turned into ours.
    if (!ours.any || (!which.back && theirs)) return whose.friends ? theirs : std::nullopt;
    if (!ours.wearer || !whose.ours) return std::nullopt;
    return Wardrobe::Of(nds, {pid, ours.wearer->trainer, u16(which.species), u8(which.form)});
}

BattleOutfits::Ours BattleOutfits::ourMember(u32 pid, int species)
{
    const u32 party = GameRam::Party(nds, playerState);
    if (!party) return {};
    const u32 count = std::min<u32>(Rd32(nds, party + GameRam::PartyCount), 6);
    Ours ours;
    for (u32 i = 0; i < count; i++)
    {
        const u32 record = party + GameRam::PartyRecords + GameRam::RecordBytes * i;
        if (Rd32(nds, record) != pid) continue;
        ours.any = true;
        // The PID is never encrypted; the rest is, and can't be read while the game has the record
        // open (a frame may end just then): so it is read once.
        auto member = members.find({pid, i});
        if (member == members.end())
        {
            DuoMon mon;
            if (!GameData::Record(nds, record, mon)) return {true, nullptr};
            member = members.emplace(std::pair{pid, i}, Member{mon.species, u32(mon.tid) | u32(mon.sid) << 16}).first;
        }
        // (none of the sprite's species: a Transform or an Illusion, the first one's)
        if (!ours.wearer || (ours.wearer->species != species && member->second.species == species)) ours.wearer = &member->second;
    }
    return ours;
}

int BattleOutfits::flipFrame(int slot)
{
    const auto live = [this](u32 a) {
        return Rd32(nds, a) == Flip::MagicA && Rd32(nds, a + 4) == Flip::MagicB && Rd32(nds, a + Flip::OffSelf) == a
            && Rd32(nds, a + Flip::OffVersion) == Flip::Version;
    };
    if (flipMailbox && !live(flipMailbox)) flipMailbox = 0;
    if (!flipMailbox && flipScanWait-- <= 0)
    {
        flipScanWait = 120;   // (a look through the game's memory: at most every two seconds)
        flipMailbox = FindMailbox(nds, Flip::MagicA, Flip::Size, true, live);
    }
    return flipMailbox && u32(slot) < Flip::ShownCount ? Rd16(nds, flipMailbox + Flip::OffShown + 2 * u32(slot)) : 0;
}

bool BattleOutfits::repaint(const GPU& gpu, AddedPolygons& picture)
{
    bool changed = false;
    for (Shown& s : shown)
    {
        if (s.owner == Anyones) continue;
        if (s.sprite.mosaic)
        {
            std::array<u8, SpriteMosaic::SheetBytes> sheet;
            for (u32 i = 0; i < sheet.size(); i++) sheet[i] = gpu.ReadVRAM_Texture<u8>(s.sprite.texture + i);
            s.blocks = SpriteMosaic::BlockSide(sheet.data(), s.pieces, s.sprite.mosaic);
        }
        for (size_t i = 0; i < kept.size(); i++)
        {
            if (kept[i].owner != s.owner || kept[i].used != pictures || kept[i].blocks == s.blocks) continue;
            paint(i, s.blocks, TextureOf(picture));
            changed = true;
        }
    }
    return changed;
}

int BattleOutfits::keep(const QImage& picture, int owner, Slot& to)
{
    const qint64 key = picture.cacheKey();
    size_t at = 0;
    for (size_t i = 0; i < kept.size(); i++)
    {
        if (kept[i].key == key && kept[i].owner == owner)
        {
            kept[i].used = pictures;
            to.Used = std::max(to.Used, u32(i + 1) * PictureBytes);
            return int(i);
        }
        if (kept[i].used < kept[at].used) at = i;
    }
    Kept& place = kept[at];
    if (place.used == pictures || picture.width() > int(PictureSide) || picture.height() > int(PictureSide)) return -1;

    place = {key, owner, picture.width(), picture.height(), 1, {}, {}, pictures};
    place.pixels.reserve(size_t(place.width * place.height));
    for (int y = 0; y < place.height; y++)
        for (int x = 0; x < place.width; x++)
        {
            const QRgb pixel = picture.pixel(x, y);
            if (!qAlpha(pixel))
            {
                place.pixels.push_back(0);
                continue;
            }
            const u16 colour = Colour555(pixel);
            auto known = std::find(place.colours.begin(), place.colours.end(), colour);
            if (known == place.colours.end())
            {
                if (place.colours.size() < MostColours) known = place.colours.insert(known, colour);
                else --known;
            }
            place.pixels.push_back(u8(known - place.colours.begin() + 1));
        }
    paint(at, 1, to);
    to.Used = std::max(to.Used, u32(at + 1) * PictureBytes);
    return int(at);
}

void BattleOutfits::paint(size_t at, int blocks, Slot& to)
{
    Kept& place = kept[at];
    place.blocks = blocks;
    u8* texels = to.Texels + at * PictureBytes;
    std::fill_n(texels, PictureBytes, u8(0));
    for (int y = 0; y < place.height; y++)
        for (int x = 0; x < place.width; x++)
        {
            const int fromX = SpriteMosaic::Shown(x, blocks, place.width), fromY = SpriteMosaic::Shown(y, blocks, place.height);
            texels[y * int(PictureSide) + x] = place.pixels[size_t(fromY * place.width + fromX)];
        }
}

QJsonArray BattleOutfits::state() const
{
    QJsonArray out;
    for (const Shown& s : shown)
    {
        QJsonArray props;
        for (const OutfitDraw::Placed& p : s.placed)
        {
            const auto it = std::find_if(kept.begin(), kept.end(), [&](const Kept& k) { return k.key == p.picture.cacheKey() && k.owner == s.owner; });
            const int texture = it == kept.end() ? 0 : int(OurTextureAt + u32(it - kept.begin()) * PictureBytes);
            props.append(QJsonObject{{"prop", p.prop}, {"layer", int(p.layer)}, {"texture", texture}});
        }
        out.append(QJsonObject{{"position", s.sprite.position}, {"slot", s.sprite.slot}, {"species", s.which.species},
                               {"form", s.which.form}, {"side", s.which.back ? "back" : "front"}, {"flip_frame", s.flipFrame},
                               {"fade", s.sprite.fade}, {"mosaic", s.sprite.mosaic}, {"blocks", s.blocks}, {"props", props}, {"quads", int(s.quads.size())}});
    }
    return out;
}
