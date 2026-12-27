/*
    Duotone: what the Pokedex knows of every Pokemon (GPL-3.0, same as melonDS; the page: MenuPokedexPage.h): the
    ROM's lists, texts and types, where each one lives, its pictures. Where each comes from: MenuPokedex.cpp.
*/
#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include <QImage>
#include <QString>
#include <QStringList>

#include "GameData.h"
#include "PokeSprite.h"
#include "UnovaMap.h"

namespace PokedexScreen
{
using namespace melonDS;

const int TypeCount = 18, ShapeCount = 14, RegionalFile = 826, NotRegional = 999;

const int ShakingGrass = 2;   // DuoEncounter's method for shaking grass
struct Enc
{
    int file = 0, season = 0, method = 0, lo = 0, hi = 0, chance = 0;   // method: DuoEncounter's (2 = shaking grass)
};

// What doesn't change while a ROM runs
struct DexDb
{
    const u8* rom = nullptr;
    std::string dir;
    int count = 0;                                  // species 1..count
    std::vector<u16> chain, national, alpha, sized[4];   // sized: tall, short, heavy, light
    std::vector<u8> letters, shapes;
    std::vector<u16> regional;                      // per species: its Unova number (999 none)
    std::vector<std::array<u8, 3>> base;            // per base-data entry: type 1, type 2, gender ratio
    std::vector<u8> colors;                         // ... its color, PokedexLook::Colors' order
    std::vector<QString> categories, entries, heights, weights, formNames;
    // the encounter tables turned round (built from the reader's tables, again when they change)
    uint32_t generation = 0;
    std::multimap<int, Enc> encounters;                // by species
    std::map<int, QStringList> filePlaces;             // encounter file -> the places that use it
    std::map<int, int> fileSeasons;                    // encounter file -> seasons it has
    PokeSprite sprites;
    UnovaMap map;                                      // the region (UnovaMap.h): the Area tab's picture

    void sync(const std::string& romDir);

    void loadRom(const u8* r, u32 len);
    int index(int species, int form) const;
    static const QString& line(const std::vector<QString>& v, int i);
    static QString name(int species);
    static QString ourForm(int species, int form);
    QString formName(int species, int form) const;
    int type(int species, int which) const { return species >= 0 && species < int(base.size()) ? base[species][which] : 0; }
    int gender(int species) const { return species >= 0 && species < int(base.size()) ? base[species][2] : 255; }
    bool canBe(int species, bool female) const;
    int regionalNo(int species) const { return species >= 0 && species < int(regional.size()) ? regional[species] : NotRegional; }
    // The new look's (MenuPokedexView.cpp)
    int color(int species) const { return species >= 0 && species < int(colors.size()) ? colors[species] : -1; }
    struct FormFacts { std::vector<int> types; int ability = 0; };
    const FormFacts& factsOf(int species, int form);   // a form's own; empty: it has none of its own
    const QImage& footprint(int species);              // as large as it is, in black; null: it has none
    struct Mega { int form = 0, stone = 0; };          // stone: the item
    static std::vector<Mega> megas(int species);
    static bool isMega(int species, int form);
    static QImage typeIcon(int type) { return GameData::TypeIcon(type); }
    static QImage monIcon(int sp) { return GameData::MonIconSheet(sp); }

private:
    std::map<std::pair<int, int>, FormFacts> formFacts;   // as they were asked for
    std::map<int, QImage> footprints;
};

DexDb& Db();
}  // namespace PokedexScreen
