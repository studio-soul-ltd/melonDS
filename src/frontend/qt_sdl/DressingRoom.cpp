/*
    Duotone: the dressing room, without its picture (GPL-3.0, same as melonDS). DressingRoom.h.
*/
#include "DressingRoom.h"

#include <QJsonArray>
#include <algorithm>
#include <iterator>

#include "DsRam.h"
#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "NewGameSetup.h"
#include "PocketKeeper.h"

using namespace melonDS;
using Answer = DressingRoom::Answer;

namespace
{
// The props' names: a file of the game's system texts, and the line of its prop 0 (Duotone's tools/data/musical.py)
const char* const SystemTexts = "a/0/0/2";
const int PropNames = 93, FirstPropName = 3;
const int LookEvery = 60;   // frames between two looks at the party (EvolvedOutfits)

Answer AnswerOf(int engines)
{
    switch (engines)
    {
    case DUO_DRESS_DONE: return Answer::Done;
    case DUO_DRESS_EGG: return Answer::Egg;
    case DUO_DRESS_NO_PLACE: return Answer::NoPlace;
    case DUO_DRESS_NOT_OWNED: return Answer::NotOwned;
    case DUO_DRESS_ALL_WORN: return Answer::AllWorn;
    case DUO_DRESS_NOTHING_THERE: return Answer::NothingThere;
    case DUO_DRESS_FULL: return Answer::Full;
    default: return Answer::Refused;
    }
}

// The running cart's props and points
void Follow(OutfitDraw& outfits, NDS* nds)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    outfits.setRom(cart ? cart->GetROM() : nullptr, cart ? cart->GetROMLength() : 0);
}

// The party's evolved ones settled, in the wardrobe's bytes
void SettleEvolved(NDS* nds, OutfitDraw& outfits, u32 party, Wardrobe::Bytes& bytes)
{
    const std::vector<DuoMon> mons = GameData::Party(nds, party);
    std::vector<std::vector<u8>> fits;
    std::vector<DuoDressBody> bodies;
    for (const DuoMon& mon : mons)
    {
        if (!mon.species) continue;
        const int form = outfits.spriteForm(mon.species, mon.form);
        fits.push_back(outfits.fitsOn(mon.species, form));
        // (the vector's own bytes stay where they are when `fits` grows)
        bodies.push_back({Wardrobe::Who(mon, form), u8(form), u8(mon.egg != 0), fits.back().data(), fits.back().size()});
    }
    if (!bodies.empty()) duo_dressing_evolved(bytes.data(), bytes.size(), bodies.data(), bodies.size());
}

// By prop id
std::vector<QString> NamesOf(NDS* nds, const OutfitDraw& outfits)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    u32 len = 0;
    const u8* texts = cart ? PokeSprite::RomFile(cart->GetROM(), cart->GetROMLength(), SystemTexts, len) : nullptr;
    const std::vector<QString> lines = texts ? GameData::TextLines(texts, len, PropNames, ' ') : std::vector<QString>();
    std::vector<QString> out(size_t(outfits.props()));
    for (size_t id = 0; id < out.size(); id++)
        if (const size_t line = size_t(FirstPropName + outfits.gameNumber(int(id))); line < lines.size()) out[id] = lines[line];
    return out;
}
}  // namespace

Answer DressingRoom::open(NDS* nds, const DuoMon& mon, const Whereabouts& where)
{
    close();
    Follow(outfits, nds);
    if (!outfits.props() || !Wardrobe::Read(nds)) return Answer::NoWardrobe;
    const bool settled = Wardrobe::Edit(nds, [&](Wardrobe::Bytes& bytes) {
        const u32 party = GameRam::Party(nds, where.playerState);
        if (!party) return;
        SettleEvolved(nds, outfits, party, bytes);
        if (where.settled && where.pocket)
            where.pocket->giveBackProps(nds, bytes.data(), bytes.size(), party, NewGameSetup::CurrentSettings(nds, where.playerState) & NewGameSetup::PocketOn);
    });
    if (!settled) return Answer::Busy;

    names = NamesOf(nds, outfits);
    who = Wardrobe::Who(mon, outfits.spriteForm(mon.species, mon.form));
    egg = mon.egg != 0;
    choices = {who.form};
    const std::vector<int32_t> megas = GameData::List(DUO_LIST_MEGAS);   // item, species, form
    for (size_t i = 0; i + 2 < megas.size() && !egg; i += 3)
        if (megas[i + 1] == who.species && std::find(choices.begin(), choices.end(), megas[i + 2]) == choices.end())
            choices.push_back(megas[i + 2]);
    visit.reset(duo_dressing_new(&who));
    choose(who.form);
    return Answer::Done;
}

void DressingRoom::close()
{
    visit.reset();
    outfits.setRom(nullptr, 0);   // (the cart may go while the room is closed)
}

Answer DressingRoom::choose(int wanted)
{
    if (!visit || std::find(choices.begin(), choices.end(), wanted) == choices.end()) return Answer::Refused;
    letGo();
    form = wanted;
    fits = outfits.fitsOn(who.species, form);
    return Answer::Done;
}

DuoDressBody DressingRoom::body() const { return {who, u8(form), u8(egg), fits.data(), fits.size()}; }

DressingRoom::View DressingRoom::view(NDS* nds)
{
    View out;
    const auto bytes = visit ? Wardrobe::Read(nds) : std::nullopt;
    const DuoDressBody now = body();
    DuoDressView shown;
    if (!bytes || duo_dressing_view(bytes->data(), bytes->size(), &now, &shown) != 1) return out;
    out.open = AnswerOf(shown.closed);
    out.busy = Wardrobe::Busy(nds);
    out.ownsNothing = shown.owns_nothing != 0;
    out.canUndo = duo_dressing_can_undo(visit.get()) != 0;
    out.ownLook = shown.own_look != 0;
    out.form = form;
    out.outfit = shown.outfit;
    out.places = shown.places;
    out.unseen = shown.unseen;
    std::vector<DuoDressProp> lines(size_t(outfits.props()));
    const int count = duo_dressing_props(bytes->data(), bytes->size(), &now, lines.data(), lines.size());
    for (int id = 0; id < count; id++)
        if (const DuoDressProp& line = lines[size_t(id)]; line.owned)
            out.props.push_back({id, line.owned, names[size_t(id)], line.spare, line.places, line.worn, AnswerOf(line.no)});
    return out;
}

Answer DressingRoom::change(NDS* nds, const DuoDressChange& what)
{
    if (!visit) return Answer::Refused;
    const DuoDressBody now = body();
    int answer = DUO_DRESS_BAD;
    if (!Wardrobe::Edit(nds, [&](Wardrobe::Bytes& bytes) { answer = duo_dressing_change(visit.get(), bytes.data(), bytes.size(), &now, &what); }))
        return Wardrobe::Busy(nds) ? Answer::Busy : Answer::NoWardrobe;
    return AnswerOf(answer);
}

// (in DuoDressChange's order: what, slot, prop, back, x, y, steps, hidden, to)
Answer DressingRoom::putOn(NDS* nds, int prop, int slot) { return change(nds, {DUO_DRESS_PUT_ON, slot, prop, 0, 0, 0, 0, 0, 0}); }
Answer DressingRoom::takeOff(NDS* nds, int slot) { return change(nds, {DUO_DRESS_TAKE_OFF, slot, 0, 0, 0, 0, 0, 0, 0}); }
Answer DressingRoom::moveOver(NDS* nds, int slot, int to) { return change(nds, {DUO_DRESS_MOVE_OVER, slot, 0, 0, 0, 0, 0, 0, to}); }
Answer DressingRoom::move(NDS* nds, int slot, bool back, int x, int y) { return change(nds, {DUO_DRESS_MOVE, slot, 0, back, x, y, 0, 0, 0}); }
Answer DressingRoom::tilt(NDS* nds, int slot, bool back, int steps) { return change(nds, {DUO_DRESS_TILT, slot, 0, back, 0, 0, steps, 0, 0}); }
Answer DressingRoom::hide(NDS* nds, int slot, bool back, bool hidden) { return change(nds, {DUO_DRESS_HIDE, slot, 0, back, 0, 0, 0, hidden, 0}); }
Answer DressingRoom::likeEveryday(NDS* nds) { return change(nds, {DUO_DRESS_LIKE_EVERYDAY, 0, 0, 0, 0, 0, 0, 0, 0}); }
void DressingRoom::letGo() { duo_dressing_let_go(visit.get()); }

Answer DressingRoom::undo(NDS* nds)
{
    if (!visit) return Answer::Refused;
    int madeOn = -1;
    if (!Wardrobe::Edit(nds, [&](Wardrobe::Bytes& bytes) { madeOn = duo_dressing_undo(visit.get(), bytes.data(), bytes.size()); }))
        return Wardrobe::Busy(nds) ? Answer::Busy : Answer::NoWardrobe;
    return madeOn < 0 ? Answer::NothingThere : choose(madeOn);
}

void EvolvedOutfits::frame(NDS* nds, bool battleLoaded, u32 playerState)
{
    if (battleLoaded || --wait > 0) return;
    wait = LookEvery;
    Follow(outfits, nds);
    const u32 party = outfits.props() ? GameRam::Party(nds, playerState) : 0;
    // (busy with a save: the next look)
    if (party) (void)Wardrobe::Edit(nds, [&](Wardrobe::Bytes& bytes) { SettleEvolved(nds, outfits, party, bytes); });
}

#ifndef IRON_RELEASE
static QString Name(Answer answer)
{
    static const char* const names[] = {"done", "busy", "no_wardrobe", "egg", "no_place", "not_owned", "all_worn", "nothing_there", "full", "refused"};
    return names[int(answer)];
}

QJsonObject DressingRoom::test(NDS* nds, const QJsonObject& command, const Whereabouts& where)
{
    const QString act = command["act"].toString();
    const int slot = command["slot"].toInt(-1);
    const bool back = command["back"].toBool();
    Answer answer = Answer::Refused;
    if (act == "open")
    {
        const u32 party = GameRam::Party(nds, where.playerState);
        const std::vector<DuoMon> mons = party ? GameData::Party(nds, party) : std::vector<DuoMon>();
        const size_t place = size_t(command["place"].toInt(-1));
        if (place < mons.size() && mons[place].species) answer = open(nds, mons[place], where);
    }
    else if (act == "close") { close(); answer = Answer::Done; }
    else if (act == "view") answer = Answer::Done;
    else if (act == "choose") answer = choose(command["form"].toInt(-1));
    else if (act == "put_on") answer = putOn(nds, command["prop"].toInt(-1), slot);
    else if (act == "take_off") answer = takeOff(nds, slot);
    else if (act == "move") answer = move(nds, slot, back, command["x"].toInt(), command["y"].toInt());
    else if (act == "let_go") { letGo(); answer = Answer::Done; }
    else if (act == "tilt") answer = tilt(nds, slot, back, command["steps"].toInt());
    else if (act == "hide") answer = hide(nds, slot, back, command["hidden"].toBool());
    else if (act == "like_everyday") answer = likeEveryday(nds);
    else if (act == "undo") answer = undo(nds);

    const View v = view(nds);
    QJsonArray props, looks;
    for (const Prop& p : v.props)
        props.append(QJsonObject{{"id", p.id}, {"name", p.name}, {"picture", QJsonArray{picture(p.id).width(), picture(p.id).height()}}, {"owned", p.owned}, {"spare", p.spare}, {"places", p.places}, {"worn", p.worn}, {"put_on", Name(p.putOn)}});
    for (const int f : choices) looks.append(f);
    return {{"answer", Name(answer)},
            {"view", QJsonObject{{"open", Name(v.open)}, {"busy", v.busy}, {"owns_nothing", v.ownsNothing}, {"can_undo", v.canUndo}, {"own_look", v.ownLook},
                                 {"form", v.form}, {"forms", looks}, {"worn", Wardrobe::ToJson(v.outfit)}, {"places", v.places}, {"unseen", v.unseen}, {"props", props}}}};
}
#endif
