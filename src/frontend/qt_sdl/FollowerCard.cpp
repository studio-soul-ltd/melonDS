/*
    Duotone: talking to the follower Pokemon (FollowerCard.h).
*/
#include "FollowerCard.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <QJsonArray>
#include <QLineF>

#include "FieldPlace.h"
#include "GameData.h"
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
    const int before = with;
    const bool showed = visible();
    if (!mailbox.running())   // (no field runs: a battle, a menu)
    {
        with = WhoNobody;
        status = Folw::FollowerNobody;
        theirsStatus = Folw::TheirsNobody;
        own.out = friends.out = false;
        answers = asked = WhoNobody;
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
        theirsStatus = Rd8(f.nds, mailbox.box + Folw::OffTheirsState);
        answers = Rd8(f.nds, mailbox.box + Folw::OffAnswers);
        with = Rd8(f.nds, mailbox.box + Folw::OffTalking);
        talkSpecies = Rd16(f.nds, mailbox.box + Folw::OffTalkSpecies);
        auto place = [&](bool out, u32 at) {
            auto tiles = [&](u32 i) { return float(s32(Rd32(f.nds, mailbox.box + at + 4 * i))) / TileUnits; };
            return OnMap{out, tiles(0), tiles(1), tiles(2)};
        };
        own = place(status == Folw::FollowerOut, Folw::OffPlace);
        friends = place(theirsStatus == Folw::TheirsOut, Folw::OffTheirsPlace);
        if (asked != WhoNobody)
        {
            Wr8(f.nds, mailbox.box + Folw::OffTapWho, u8(asked));
            Wr32(f.nds, mailbox.box + Folw::OffTapAsked, Rd32(f.nds, mailbox.box + Folw::OffTapTaken) + 1);
        }
        asked = WhoNobody;
    }
    // (a form of its own, a Rotom's or a Deerling's, has no pictures: the first form's would be another Pokemon's face)
    if (with != WhoNobody && with != before)
        face = Rd8(f.nds, mailbox.box + Folw::OffTalkForm) == 0 ? Face(f.nds, talkSpecies, feeling) : QImage();
    if (with != before || visible() != showed) { ver++; host.redraw(); }
}

QString FollowerCard::called(melonDS::NDS* nds, u32 party) const
{
    const std::vector<DuoMon> mons = GameData::Party(nds, party);
    u16 nickname[11] = {};
    if (size_t(slot) < mons.size() && GameData::Nickname(mons[slot], nickname)) return GameData::Name(nickname, 10);
    return GameData::SpeciesName(species);
}

bool FollowerCard::tappable(const OnMap& one) const
{
    const GameFacts& g = host.game();
    const bool beside = std::abs(one.east) + std::abs(one.south) <= Beside;
    return topAlone && mailbox.box && one.out && beside && with == WhoNobody &&
           g.field && !g.fieldEvent && !g.seasonCard && !g.training && !g.naming;
}

QRectF FollowerCard::tapArea(const OnMap& one) const
{
    if (!tappable(one) || !topScreen) return {};
    float x = 0, y = 0, size = 0;
    FieldPlace::Place(one.east, one.south, one.up, host.topViewGiven(), x, y, size);
    const qreal half = size / 2;   // (a square as high as a person: the big ones reach over it, a finger finds it)
    return topScreen->mapRect(QRectF(x - half, y - half, size, size));
}

FollowerCard::Who FollowerCard::tapped(QPoint at) const
{
    const QRectF mine = tapArea(own), theirs = tapArea(friends);
    const bool onMine = mine.contains(at), onTheirs = theirs.contains(at);
    if (onMine && onTheirs)
    {
        auto off = [&](const QRectF& r) { return QLineF(r.center(), at).length(); };
        return off(theirs) < off(mine) ? WhoTheirs : WhoMine;
    }
    return onMine ? WhoMine : onTheirs ? WhoTheirs : WhoNobody;
}

bool FollowerCard::press(QPoint at)
{
    asked = tapped(at);
    return asked != WhoNobody;
}

void FollowerCard::paint(QPainter& p, const AppView& v)
{
    if (v.keeps()) card = {};
    if (with == WhoNobody || face.isNull() || !host.overField()) return;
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
    const bool talking = with != WhoNobody;
    return {{"known", known()}, {"state", status}, {"talking", talking}, {"species", species}, {"form", form}, {"feeling", feeling},
            {"personality", personality}, {"situation", situation}, {"line", line}, {"talks", talks},
            {"portrait", talking && !face.isNull()}, {"card", talking ? Rect(card) : QJsonArray()}, {"tap", Rect(tapArea(own))},
            {"doing", doing}, {"place", QJsonArray{own.east, own.south}}, {"search_time", searchTime},
            {"with", with}, {"talk_species", talkSpecies}, {"answers", answers},
            {"theirs", QJsonObject{{"state", theirsStatus}, {"place", QJsonArray{friends.east, friends.south}}, {"tap", Rect(tapArea(friends))}}}};
}
