/*
    Duotone: talking to the follower Pokemon (FollowerCard.h).
*/
#include "FollowerCard.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <QJsonArray>

#include "FieldPlace.h"
#include "GameData.h"
#include "IRONFOLW_reader.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PokeSprite.h"
#include "TextUI.h"

using melonDS::s32;
using melonDS::u8;
using melonDS::u16;
using melonDS::u32;
namespace Folw = IronMailbox::Folw;

namespace
{
constexpr float TileUnits = 16 * 4096.0f;   // the mailbox's place: map units, 20.12, 16 a tile
constexpr float Beside = 2.1f;   // tiles: next to the player, or a step behind on the way there (the game asks again: talk.cpp)

// duo/portraits.bin (Duotone's tools/followers/portraits.py): the magic, u32 Pokemon, then an
// entry each: u32 offset, u32 size, u8 the picture for each feeling
const char* const FacesFile = "duo/portraits.bin";
constexpr char FacesMagic[] = "DUOPORT1";
constexpr u32 FacesHead = 12, Feelings = 16, FaceEntry = 8 + Feelings;
constexpr int NoFace = 0xFF, FaceSize = 40;

u32 Word(const u8* at) { return at[0] | at[1] << 8 | at[2] << 16 | u32(at[3]) << 24; }

// The picture of a Pokemon with a feeling; null = it has none
QImage Face(melonDS::NDS* nds, int species, int feeling)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    u32 size = 0;
    const u8* file = cart ? PokeSprite::RomFile(cart->GetROM(), cart->GetROMLength(), FacesFile, size) : nullptr;
    if (!file || size < FacesHead || std::memcmp(file, FacesMagic, 8) != 0) return {};
    const u32 count = Word(file + 8), entry = FacesHead + (u32(species) - 1) * FaceEntry;
    if (species < 1 || u32(species) > count || u32(feeling) >= Feelings || size < FacesHead + count * FaceEntry) return {};
    const u32 at = Word(file + entry), length = Word(file + entry + 4);
    const int cell = file[entry + 8 + feeling];
    if (cell == NoFace || at > size || length > size - at) return {};
    return QImage::fromData(file + at, int(length), "PNG").copy(cell * FaceSize, 0, FaceSize, FaceSize);
}

QJsonArray Rect(const QRectF& r)
{
    if (r.isEmpty()) return {};
    return {int(r.x()), int(r.y()), int(r.width()), int(r.height())};
}
}  // namespace

void FollowerCard::frame(const AppFrame& f)
{
    mailbox.step(f.nds, Folw::MagicA, Folw::Size, Folw::OffFrames, [&](u32 a) {
        return Rd32(f.nds, a + 4) == Folw::MagicB && Rd32(f.nds, a + Folw::OffVersion) == Folw::Version && Rd32(f.nds, a + Folw::OffSelf) == a;
    });
    const bool before = talking, showed = visible();
    if (!mailbox.running())   // (no field runs: a battle, a menu)
    {
        talking = false;
        status = Folw::FollowerNobody;
        tapped = false;
    }
    else
    {
        status = Rd8(f.nds, mailbox.box + Folw::OffState);
        species = Rd16(f.nds, mailbox.box + Folw::OffSpecies);
        form = Rd8(f.nds, mailbox.box + Folw::OffForm);
        slot = Rd8(f.nds, mailbox.box + Folw::OffSlot);
        feeling = Rd8(f.nds, mailbox.box + Folw::OffFeeling);
        personality = Rd8(f.nds, mailbox.box + Folw::OffPersonality);
        situation = Rd8(f.nds, mailbox.box + Folw::OffSituation);
        line = Rd16(f.nds, mailbox.box + Folw::OffLine);
        talks = Rd16(f.nds, mailbox.box + Folw::OffTalks);
        doing = Rd8(f.nds, mailbox.box + Folw::OffDoing);
        searchTime = Rd16(f.nds, mailbox.box + Folw::OffSearchTime);
        talking = Rd8(f.nds, mailbox.box + Folw::OffTalking) != 0;
        auto tiles = [&](u32 i) { return float(s32(Rd32(f.nds, mailbox.box + Folw::OffPlace + 4 * i))) / TileUnits; };
        east = tiles(0); up = tiles(1); south = tiles(2);
        if (tapped) Wr32(f.nds, mailbox.box + Folw::OffTapAsked, Rd32(f.nds, mailbox.box + Folw::OffTapTaken) + 1);
        tapped = false;
    }
    // (a form of its own, a Rotom's or a Deerling's, has no pictures: the first form's would be another Pokemon's face)
    if (talking && !before) face = form == 0 ? Face(f.nds, species, feeling) : QImage();
    if (talking != before || visible() != showed) { ver++; host.redraw(); }
}

QString FollowerCard::called(melonDS::NDS* nds, u32 party) const
{
    const std::vector<DuoMon> mons = GameData::Party(nds, party);
    u16 nickname[11] = {};
    if (size_t(slot) < mons.size() && GameData::Nickname(mons[slot], nickname)) return GameData::Name(nickname, 10);
    return GameData::SpeciesName(species);
}

bool FollowerCard::tappable() const
{
    const GameFacts& g = host.game();
    const bool beside = std::abs(east) + std::abs(south) <= Beside;
    return topAlone && mailbox.box && status == Folw::FollowerOut && beside && !talking &&
           g.field && !g.fieldEvent && !g.seasonCard && !g.training && !g.naming;
}

QRectF FollowerCard::tapArea() const
{
    if (!tappable() || !topScreen) return {};
    float x = 0, y = 0, size = 0;
    FieldPlace::Place(east, south, up, host.topViewGiven(), x, y, size);
    const qreal half = size / 2;   // (a square as high as a person: the big ones reach over it, a finger finds it)
    return topScreen->mapRect(QRectF(x - half, y - half, size, size));
}

bool FollowerCard::press(QPoint at)
{
    if (!tapArea().contains(at)) return false;
    tapped = true;
    return true;
}

void FollowerCard::paint(QPainter& p, const AppView& v)
{
    if (v.keeps()) card = {};
    if (!talking || face.isNull() || !host.overField()) return;
    const std::vector<TextUI::PaintedMessage> boxes = text.paintedMessages();
    if (boxes.empty()) return;
    const QRectF box = boxes.back().box;
    // as big as the game would draw it (a picture's pixel = a DS pixel), in whole screen pixels
    const qreal dpr = p.device()->devicePixelRatioF();
    const int k = std::max(1, int(std::lround(v.winH * dpr / 192)));
    const qreal side = FaceSize * k / dpr, frame = side * 0.08, gap = side * 0.06;
    const bool above = box.center().y() > v.winH / 2.0;   // the box is at the bottom
    const QRectF r(box.left(), above ? box.top() - gap - side - 2 * frame : box.bottom() + gap, side + 2 * frame, side + 2 * frame);
    PanelStyle::DuoCard(p, r, frame * 1.6);
    TextUI::DrawSprite(p, face, r.topLeft() + QPointF(frame, frame), k, dpr);
    if (v.keeps()) card = r;
}

QJsonObject FollowerCard::state() const
{
    return {{"known", known()}, {"state", status}, {"talking", talking}, {"species", species}, {"form", form}, {"feeling", feeling},
            {"personality", personality}, {"situation", situation}, {"line", line}, {"talks", talks},
            {"portrait", talking && !face.isNull()}, {"card", talking ? Rect(card) : QJsonArray()}, {"tap", Rect(tapArea())},
            {"doing", doing}, {"place", QJsonArray{east, south}}, {"search_time", searchTime}};
}
