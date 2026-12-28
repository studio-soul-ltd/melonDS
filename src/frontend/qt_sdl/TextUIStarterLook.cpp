/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).
    The starter choice and Bianca's support gift in the new look: what the ROM and the game's data say about
    the six, and the choice as TextUIStarter.cpp reads it, handed to the paint (StarterLook.h).
*/
#include <algorithm>
#include <cmath>

#include "GameData.h"
#include "StarterLook.h"
#include "TextUI.h"
#include "TextUIShared.h"
#include "TouchControls.h"
#include "duo_engine.h"

using namespace TextUIShared;

namespace
{
constexpr int GiftLevel = 5;

// What no file says: a word for what each is good at, its two abilities (src/species/) in a few words
struct Told { StarterLook::Theme theme; const char *kind, *after, *role; StarterLook::Ability ability, hidden; };
using StarterLook::Theme;
const Told Tells[2][3] = {
    {{Theme::Grass, "Grass", "-type Pokémon", "Fast and sturdy", {"Overgrow", "Grass moves hit harder at low HP."}, {"Contrary", "Hidden: stat changes flip."}},
     {Theme::Fire, "Fire", "-type Pokémon", "Hard hitter", {"Blaze", "Fire moves hit harder at low HP."}, {"Thick Fat", "Hidden: Fire and Ice hurt less."}},
     {Theme::Water, "Water", "-type Pokémon", "All-rounder", {"Torrent", "Water moves hit harder at low HP."}, {"Shell Armor", "Hidden: can't be hit critically."}}},
    {{Theme::Dark, "Fighter", " Pokémon", "Shed Skin", {"Shed Skin", "May shake off a status each turn."}, {"Moxie", "Hidden: each KO raises its Attack."}},
     {Theme::Fighting, "Speed control", " Pokémon", "Fake Out", {"Inner Focus", "It can't flinch."}, {"Reckless", "Hidden: recoil moves hit harder."}},
     {Theme::Fairy, "Redirection", " Pokémon", "Friend Guard", {"Friend Guard", "Its partner takes less damage."}, {"Magic Guard", "Hidden: only attacks hurt it."}}}};
const char* const Names[2][3] = {{"Snivy", "Tepig", "Oshawott"}, {"Scraggy", "Mienfoo", "Cleffa"}};

// The step to a stage: the ROM's evolution method and what it needs
QString StepTo(int method, int param)
{
    if (method == 4) return QString("Lv %1").arg(param);
    if (method >= 1 && method <= 3) return "Friendship";
    if (method == 5 || method == 6) return "Trade";
    if (method == 8 || method == 19 || method == 20) return GameData::ItemName(param);
    return "Special";
}

// The four moves it comes with: the last ones learned by then
std::array<StarterLook::Move, 4> MovesOf(const std::vector<std::pair<int, int>>& learned)
{
    std::vector<int> ids;
    for (const auto& [level, move] : learned)
        if (level <= GiftLevel)
        {
            ids.erase(std::remove(ids.begin(), ids.end(), move), ids.end());
            ids.push_back(move);
        }
    std::array<StarterLook::Move, 4> moves;
    const size_t from = ids.size() > moves.size() ? ids.size() - moves.size() : 0;
    for (size_t i = from; i < ids.size(); i++)
    {
        GameData::MoveInfo facts;
        moves[i - from] = GameData::Move(ids[i], facts) ? StarterLook::Move{facts.name, facts.type} : StarterLook::Move{QString("Move %1").arg(ids[i]), 0};
    }
    return moves;
}

std::vector<QImage> TypesOf(int species)
{
    DuoSpeciesFacts facts{};
    if (!duo_data_species(uint16_t(species), &facts)) return {};
    std::vector<QImage> signs{GameData::TypeIcon(facts.types[0])};
    if (facts.types[1] != facts.types[0]) signs.push_back(GameData::TypeIcon(facts.types[1]));
    return signs;
}

// "<player> received <it>!", out of the game's message
QString Received(const QString& said)
{
    const int end = said.indexOf('!');
    return (end < 0 ? said : said.left(end + 1)).simplified();
}
}

void TextUI::paintStarterLook(QPainter& p, int winW, int winH, const RomArt& art)
{
    const Starter& st = state.starter;
    const long long now = clock.nowMs();
    const bool first = starterLastMs == 0;
    starterLastMs = now;
    if (first) starterMotion.reset();
    else if (st.sel != starterShownSel && descOpen)
    {
        descOpen = false;
        stateVersion++;
    }
    starterShownSel = st.sel;

    StarterLook::View v;
    v.goal.picked = st.sel;
    v.goal.asking = st.step > int(PselChoose) || st.chosen;
    v.goal.open = descOpen && !v.goal.asking;
    const UiRoom room = TouchControls::PageRoom(winW, winH, StarterLook::Low());
    starterMotion.aim(v.goal, room.phone, now);
    v.moment = starterMotion.at(now);

    const std::array<int, 3> frame = starterFramesAt(now, first);
    for (int i = 0; i < 3; i++)
    {
        const Told& told = Tells[st.set][i];
        const MonMore& rom = monMore[st.set][i];
        StarterLook::Mon& mon = v.mons[i];
        mon = {told.theme, Names[st.set][i], told.role, told.kind, told.after, MovesOf(rom.learn), {}, told.ability, told.hidden, {}};
        for (const MonStage& s : rom.evo)
            mon.stages.push_back({GameData::SpeciesName(s.species), mon.stages.empty() ? QString() : StepTo(s.method, s.param), s.pic, TypesOf(s.species)});
        DuoSpeciesFacts facts{};
        if (!rom.evo.empty() && duo_data_species(uint16_t(rom.evo.front().species), &facts))
            mon.base = {facts.base[0], facts.base[1], facts.base[2], facts.base[4], facts.base[5], facts.base[3]};   // (the game has Speed before the two special ones)
        if (starterFrames[i].empty()) continue;
        v.pictures[i] = starterFrames[i][frame[i]];
        v.stances[i] = {starterDrawn[i].front(), starterDrawn[i][frame[i]]};
    }

    if (st.step == int(PselAsk))
    {
        v.answer = (st.set ? st.yesNo : starterYesNo) ? StarterLook::Answer::No : StarterLook::Answer::Yes;
        v.question = st.set ? QStringList{QString("So you'd like %1?").arg(Names[1][st.sel]), "Does that sound good to you?"} : QStringList{"Is this the Pokémon", "you want?"};
    }
    else if (st.set && st.chosen)
        for (const Message& m : state.messages)
        {
            QString said;
            for (const Line& l : m.lines)
            {
                for (const Run& r : l) said += r.text;
                said += ' ';
            }
            if (said.contains("received")) v.received = Received(said);
        }

    const double happy = starterHappyFor(now);
    if (happy < HappySecs)
    {
        // three quick hops with a side-to-side wiggle, dying away
        const double fade = 1.0 - happy / HappySecs;
        v.hop = std::fabs(std::sin(happy * M_PI * 3.0 / HappySecs)) * 0.07 * fade;
        v.tilt = std::sin(happy * 2 * M_PI * 5.0) * 7.0 * fade;
    }
    starterAnimating = starterMotion.moving(now) || happy < HappySecs;

    UiTargets targets;
    {
        UiPage page(p, room, art, st.rosa, targets, true);
        StarterLook::Paint(p, page, v, st.rosa, QSizeF(winW, winH), [this](int action) { return controlHint ? controlHint(action) : KeyBindings::Hint(); });
    }
    // (in the order they were drawn: clickAt asks the last one first)
    const std::pair<QString, int> codes[] = {{QString(StarterLook::MonTarget) + "0", 0}, {QString(StarterLook::MonTarget) + "1", 1}, {QString(StarterLook::MonTarget) + "2", 2},
                                             {StarterLook::PaperTarget, 30}, {StarterLook::MoreTarget, 20}, {StarterLook::YesTarget, 10}, {StarterLook::NoTarget, 11}};
    for (const auto& [name, code] : codes)
        if (const QRectF at = targets.rect(name); !at.isEmpty()) starterRects.push_back({at, code});
}
