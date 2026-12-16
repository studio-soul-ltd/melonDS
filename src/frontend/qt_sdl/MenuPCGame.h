/*
    Duotone: what the PC page read from the game (GPL-3.0, same as melonDS): a Pokemon as the
    page shows it (Mon), its names and icons (Db) and the game's side of the page (PcGame: the
    boxes, the party on the left, the Battle Box). MenuPC.cpp reads it from the mailbox and RAM
    (MenuPC::read); the middle's grids (MenuPCGrid.h) and the store steps (MenuPCSteps.h) show
    and use it. Keys: MenuPCStore.h.
*/
#ifndef MENUPCGAME_H
#define MENUPCGAME_H

#include <QImage>
#include <QString>
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "GameData.h"
#include "MenuPCStore.h"
#include "MenuScreens.h"
#include "types.h"

namespace PcPage
{
using melonDS::u32;
using melonDS::u8;

const int Boxes = 24, Slots = 30, Cols = 6, Rows = 5, BoxedSize = 136, PartySize = 220, Wallpapers = 16;
// PcData's mode: opened as the Battle Box (its team on the left); the Pocket Key's door (the
// island first): IRONMENU's PcMode
const int ModeBattleBox = IronMailbox::Menu::PcModeBattleBox;
// The rows of MenuPC.cpp's wallpaper table that a page picks by name
enum : int { WallForest = 0, WallPokeCenter = 12, WallSimple = 15 };

struct Mon
{
    bool valid = false, egg = false, shiny = false;
    u32 pid = 0, exp = 0;
    int species = 0, form = 0, item = 0, ability = 0, nature = 0, gender = 2, level = 0, marks = 0;
    int hp = -1, maxHp = -1;   // party only
    int rarity = 0, veteranType = -1;
    std::vector<int> prefixes, suffixes;
    QString nickname;
};

// The names and icons, from the game data reader (GameData.h: loaded once for every screen)
struct PcDb
{
    std::string dir;
    void load(const std::string& romDir)
    {
        if (dir == romDir) return;
        dir = romDir;
        GameData::Open(romDir);
    }
    static QString named(const QString& n, const QString& fallback) { return n.isEmpty() ? fallback : n; }
    static QString speciesName(int sp) { return named(GameData::SpeciesName(sp), QString("#%1").arg(sp)); }
    static QString itemName(int it) { return named(GameData::ItemName(it), QString("Item %1").arg(it)); }
    static QString abilityName(int id) { return named(GameData::AbilityName(id), QString::number(id)); }
    static QString typeNamed(int t) { return named(GameData::TypeName(t), t == 17 ? QString("Fairy") : QString()); }   // (tables without a Fairy T line: still a label on the Search button)
    static std::array<int, 2> typesOf(int sp)
    {
        DuoSpeciesFacts f;
        return duo_data_species(melonDS::u16(sp), &f) ? std::array<int, 2>{f.types[0], f.types[1]} : std::array<int, 2>{0, 0};
    }
    static QString affixName(const Mon& m, int id)
    {
        QString n = GameData::Text(DUO_TEXT_AFFIX_NAME, id);
        if (n.isEmpty()) return QString("Affix %1").arg(id);
        if (n.contains("%type%")) n.replace("%type%", m.veteranType >= 0 ? typeNamed(m.veteranType) : QString("?"));
        return n;
    }
    static QString affixText(int id) { return GameData::Text(DUO_TEXT_AFFIX_TEXT, id); }
    static QImage icon(int sp) { return GameData::MonIcon(sp); }
    static QImage itemIcon(int it) { return GameData::ItemIcon(it); }
};
inline PcDb& Db() { static PcDb db; return db; }

// A record (box form, or a party Pokemon's 220 bytes with its battle stats part) read by the game
// data reader (a box Pokemon's level from its EXP there)
inline Mon ReadMon(const u8* pk, bool party)
{
    Mon m;
    DuoMon d;
    if (!GameData::Decode(pk, d, party ? PartySize : BoxedSize) || d.species == 0) return m;
    m.valid = true;
    m.pid = d.pid;
    m.species = d.species;
    m.item = d.item;
    m.exp = d.experience;
    m.ability = d.ability;
    m.marks = d.markings;
    m.egg = d.egg;
    m.gender = d.gender;
    m.form = d.form;
    m.nature = d.nature % 25;
    m.rarity = d.rarity;
    m.veteranType = GameData::Signed(d.veteran_type);
    m.prefixes.assign(d.prefixes, d.prefixes + std::min<int>(d.prefix_count, 4));
    m.suffixes.assign(d.suffixes, d.suffixes + std::min<int>(d.suffix_count, 4));
    m.shiny = d.shiny;
    m.nickname = GameData::Name(d.nickname, 11);
    m.level = d.level;
    if (party) { m.hp = d.hp; m.maxHp = d.stats[0]; }
    return m;
}

// The name the page calls a Pokemon by
inline QString monName(const Mon& m)
{
    if (m.egg) return "Egg";
    return m.nickname.isEmpty() ? Db().speciesName(m.species) : m.nickname;
}

// The game's side of the page, as MenuPC::read last saw it
struct PcGame
{
    std::array<std::array<Mon, Slots>, Boxes> boxes{};
    std::array<QString, Boxes> names{};
    std::array<int, Boxes> walls{};
    std::array<Mon, 6> left{};     // the party (mode 4: the Battle Box's team)
    std::array<Mon, PcStore::BattleBoxSlots> battleBox{};   // the Battle Box's page (not in mode 4)
    int leftCount = 0, boxCount = 8, mode = 0;
    bool locked = false;           // the Battle Box is locked
    u32 hand = 0;                  // PcData.hand: the one record the store steps go through (0: none published)
    u32 battleBoxAt = 0;           // the Battle Box's records (0 in mode 4)
    // the Bag (MenuPC::readBag): each item's count in all five pockets (the Crate Terminal's
    // moves read how many moved from it: Pocket 4c-3b branch 2, MenuPCSteps.h), and the items
    // the Crates take, in the Bag's order (the Items, Medicine and Berries pockets, not Mail; the
    // game also refuses an "important" one, pc_screen.h crateItem)
    std::map<int, int> bag;
    std::vector<std::pair<int, int>> forCrates;

    static int cellPlace(int box, int slot) { return box * 32 + slot; }
    // the Pokemon at a game key (MenuPCStore.h's keys < 0x506); nullptr: nobody, or not a game key
    const Mon* monAt(int key) const
    {
        if (!PcStore::isGame(key)) return nullptr;
        if (PcStore::isBattleBox(key)) { const Mon& m = battleBox[key - PcStore::PlaceBattleBox]; return m.valid ? &m : nullptr; }
        if (key >= int(PcStore::PlaceBattleBox)) return nullptr;
        if (PcStore::isParty(key)) { const Mon& m = left[key - PcStore::PlaceParty]; return m.valid ? &m : nullptr; }
        const int b = key >> 5, s = key & 31;
        return b < Boxes && s < Slots && boxes[b][s].valid ? &boxes[b][s] : nullptr;
    }
    int bagCount(int item) const { const auto it = bag.find(item); return it == bag.end() ? 0 : it->second; }
    int monsIn(int b) const { int n = 0; for (const Mon& m : boxes[b]) n += m.valid ? 1 : 0; return n; }
    int battleBoxCount() const { int n = 0; for (const Mon& m : battleBox) n += m.valid ? 1 : 0; return n; }
    // the Battle Box has a page of its own (it is the left column in mode 4)
    bool battleBoxPage() const { return mode != ModeBattleBox && MenuReader::ram(battleBoxAt); }
};
}  // namespace PcPage

#endif
