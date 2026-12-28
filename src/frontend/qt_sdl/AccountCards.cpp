/*
    Duotone: the team's pictures for /team (see AccountCards.h). GPL-3.0, like melonDS.
*/
#include "AccountCards.h"

#include <algorithm>

#include <QFile>

#include "AccountCardLook.h"
#include "AccountPng.h"
#include "AffixRead.h"
#include "AffixStats.h"
#include "GameData.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "UiLook.h"

namespace
{
MonFigure FigureOf(const DuoMon& mon, PokeSprite& sprites, const QImage& icon)
{
    PokeSprite::Anim front, back;
    if (!sprites.render(mon.species, mon.form, mon.gender == 1, mon.shiny, false, front, back)) return MonFigure::Of(icon);
    MonFigure f;
    f.picture = front.frames.front();
    f.at = front.box.topLeft();
    f.room = front.box;
    return f;
}

std::array<AccountCardLook::Mon::Stat, 6> StatsOf(const DuoMon& mon, bool affixes)
{
    const AffixStats with = AffixStats::Of(mon, affixes);
    std::array<uint16_t, 6> trained{};
    duo_mon_ev_stats(&mon, trained.data());
    std::array<AccountCardLook::Mon::Stat, 6> all;
    for (int i = 0; i < 6; i++) all[i] = {std::max(0, with.stored[i] - trained[i]), with.stored[i], with.shown[i], mon.evs[i]};
    return all;
}

AccountCardLook::Mon Shown(const AccountTeam& team, const DuoMon& mon, PokeSprite& sprites, const std::vector<QString>& abilityWords)
{
    AccountCardLook::Mon m;
    m.plate.ball = GameData::BallIcon(mon.ball);
    m.plate.species = GameData::SpeciesNamed(mon.species);
    m.plate.name = mon.nicknamed ? GameData::Name(mon.nickname, 12) : QString();
    if (m.plate.name.isEmpty()) m.plate.name = m.plate.species;
    m.plate.gender = mon.gender;
    m.plate.shiny = mon.shiny;
    m.plate.level = mon.level;
    m.affixesOn = team.affixes;
    if (team.affixes || mon.rarity > 0) m.plate.rarity = mon.rarity;
    if (team.affixes)
        for (const AffixLines::Line& line : AffixRead::Of(mon))
        {
            QString& full = line.prefix ? m.plate.before : m.plate.behind;
            if (full.isEmpty()) full = line.plain.name;
            MonAffix one;
            one.prefix = line.prefix;
            one.name = line.plain.name;
            one.text = one.plain = line.plain.text;
            m.affixes.push_back(one);
        }
    DuoSpeciesFacts sp;
    if (duo_data_species(mon.species, &sp))
        for (int i = 0; i < (sp.types[0] == sp.types[1] ? 1 : 2); i++) m.types[i] = GameData::TypeIcon(sp.types[i]);
    m.icon = GameData::MonIcon(mon.species);
    m.figure = FigureOf(mon, sprites, m.icon);
    m.strips.ability = GameData::AbilityName(mon.ability);
    if (mon.ability < abilityWords.size()) m.strips.abilityWords = abilityWords[mon.ability].simplified();
    if (mon.item)
    {
        m.strips.item = GameData::ItemName(mon.item);
        m.strips.itemPicture = GameData::ItemIcon(mon.item);
        m.strips.itemWords = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, mon.item).simplified();
    }
    m.nature = mon.nature;
    for (int i = 0; i < 4; i++)
    {
        if (!mon.moves[i]) continue;
        GameData::MoveInfo info;
        GameData::Move(mon.moves[i], info);
        const QString name = GameData::MoveName(mon.moves[i]);
        m.moves[i] = {name.isEmpty() ? QString("?") : name, GameData::TypeIcon(info.type)};
    }
    m.stats = StatsOf(mon, team.affixes);
    return m;
}
}

AccountTeamPictures::Drawn AccountCards::Draw(const AccountTeam& team, const QString& player)
{
    const RomArt* art = UiLook::For(UiLook::Screen::Account, TouchControls::PhoneLayout());
    if (!art) return {};
    QFile game(team.game);
    const uchar* rom = game.open(QIODevice::ReadOnly) ? game.map(0, game.size()) : nullptr;
    if (!rom) return {};
    PokeSprite sprites;
    sprites.setRom(rom, melonDS::u32(game.size()));
    GameData::SpriteForms(sprites);

    const std::vector<QString> abilityWords = GameData::AbilityWords(sprites);
    std::vector<AccountCardLook::Mon> mons;
    for (const DuoMon& mon : team.mons) mons.push_back(Shown(team, mon, sprites, abilityWords));
    const AccountCardLook::Who who{player, team.trainer, team.rosa};
    std::vector<QByteArray> all{AccountPng::Of(AccountCardLook::Team(*art, who, mons))};
    for (int i = 0; i < int(mons.size()); i++) all.push_back(AccountPng::Of(AccountCardLook::One(*art, who, mons, i)));
    for (const QByteArray& png : all)
        if (png.isEmpty()) return std::vector<QByteArray>();
    return all;
}
