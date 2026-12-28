/*
    Duotone: the team's pictures for /team (see AccountCards.h). GPL-3.0, like melonDS.
*/
#include "AccountCards.h"

#include <QFile>

#include "AccountCardLook.h"
#include "AccountPng.h"
#include "AffixRead.h"
#include "GameData.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "UiLook.h"

namespace
{
AccountCardLook::Mon Shown(const AccountTeam& team, const DuoMon& mon, PokeSprite& sprites)
{
    AccountCardLook::Mon m;
    m.name = mon.nicknamed ? GameData::Name(mon.nickname, 12) : QString();
    if (m.name.isEmpty()) m.name = GameData::SpeciesNamed(mon.species);
    m.gender = mon.gender;
    m.level = mon.level;
    m.affixesOn = team.affixes;
    if (team.affixes || mon.rarity > 0) m.rarity = mon.rarity;
    if (team.affixes)
        for (const AffixLines::Line& line : AffixRead::Of(mon)) m.affixes.push_back({line.prefix, line.plain.name, line.plain.text});
    DuoSpeciesFacts sp;
    if (duo_data_species(mon.species, &sp))
        for (int i = 0; i < (sp.types[0] == sp.types[1] ? 1 : 2); i++) m.types[i] = GameData::TypeIcon(sp.types[i]);
    m.icon = GameData::MonIcon(mon.species);
    PokeSprite::Anim front, back;
    if (sprites.render(mon.species, mon.form, mon.gender == 1, mon.shiny, false, front, back)) m.front = PokeSprite::Picture(front, 1);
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

    std::vector<AccountCardLook::Mon> mons;
    for (const DuoMon& mon : team.mons) mons.push_back(Shown(team, mon, sprites));
    const AccountCardLook::Who who{player, team.trainer, team.rosa};
    std::vector<QByteArray> all{AccountPng::Of(AccountCardLook::Team(*art, who, mons))};
    for (int i = 0; i < int(mons.size()); i++) all.push_back(AccountPng::Of(AccountCardLook::One(*art, who, mons, i)));
    for (const QByteArray& png : all)
        if (png.isEmpty()) return std::vector<QByteArray>();
    return all;
}
