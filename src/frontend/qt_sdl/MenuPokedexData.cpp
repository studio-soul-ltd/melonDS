#include "MenuPokedexData.h"

#include <algorithm>
#include <cstring>

#include "SpriteCredits.h"

namespace PokedexScreen
{
void DexDb::sync(const std::string& romDir)
{
    if (dir != romDir)
    {
        dir = romDir;
        GameData::Open(romDir);
        SpriteCredits::Load(romDir);
    }
    const uint32_t now = duo_data_generation();
    if (now == generation) return;
    generation = now;
    GameData::SpriteForms(sprites);
    encounters.clear(); filePlaces.clear(); fileSeasons.clear();
    const std::vector<int32_t> zones = GameData::List(DUO_LIST_ZONES);   // zone, encounter file
    for (size_t i = 0; i + 2 <= zones.size(); i += 2)
    {
        const QString place = GameData::Text(DUO_TEXT_ZONE_PLACE, zones[i]);
        if (zones[i + 1] < 0 || place.isEmpty()) continue;
        QStringList& l = filePlaces[zones[i + 1]];
        if (!l.contains(place)) l.append(place);
    }
    std::vector<DuoEncounter> buf(256);
    for (int file : GameData::List(DUO_LIST_ENCOUNTER_FILES))
    {
        size_t n = duo_data_encounters(u16(file), buf.data(), buf.size());
        if (n > buf.size()) { buf.resize(n); n = std::min(n, duo_data_encounters(u16(file), buf.data(), buf.size())); }
        for (size_t k = 0; k < n; k++)
        {
            const DuoEncounter& d = buf[k];
            encounters.emplace(d.species, Enc{file, d.season, d.method, d.min_level, d.max_level, d.chance});
            int& seasons = fileSeasons[file];
            seasons = std::max(seasons, d.season + 1);
        }
    }
}

void DexDb::loadRom(const u8* r, u32 len)
{
    if (r == rom) return;
    rom = r;
    count = 0;
    chain.clear(); national.clear(); alpha.clear(); letters.clear(); shapes.clear(); regional.clear(); base.clear(); colors.clear();
    formFacts.clear(); footprints.clear();
    for (auto& v : sized) v.clear();
    categories.clear(); entries.clear(); heights.clear(); weights.clear(); formNames.clear();
    sprites.setRom(r, len);
    if (!r) return;
    u32 n = 0;
    auto words = [](const std::vector<u8>& d) {
        std::vector<u16> out(d.size() / 2);
        for (size_t i = 0; i < out.size(); i++) out[i] = u16(d[2 * i] | d[2 * i + 1] << 8);
        return out;
    };
    const u8* lists = sprites.romFile("a/0/9/7", n);
    if (!lists) return;
    chain = words(PokeSprite::NarcMember(lists, n, 0));
    letters = PokeSprite::NarcMember(lists, n, 1);
    shapes = PokeSprite::NarcMember(lists, n, 2);
    national = words(PokeSprite::NarcMember(lists, n, 3));
    alpha = words(PokeSprite::NarcMember(lists, n, 5));
    for (int i = 0; i < 4; i++) sized[i] = words(PokeSprite::NarcMember(lists, n, 6 + i));
    if (national.empty() || chain.size() < national.size() + 2) { national.clear(); return; }
    u32 bn = 0;
    if (const u8* narc = sprites.romFile("a/0/1/6", bn))
    {
        for (int i = 0; i <= int(national.size()); i++)
        {
            const std::vector<u8> d = PokeSprite::NarcMember(narc, bn, i);
            base.push_back(d.size() > 0x12 ? std::array<u8, 3>{d[6], d[7], d[0x12]} : std::array<u8, 3>{0, 0, 255});
            colors.push_back(d.size() > 0x21 ? d[0x21] & 0x3F : 0xFF);   // (the two bits over it: how the sprite may be turned)
        }
        regional = words(PokeSprite::NarcMember(narc, bn, RegionalFile));
    }
    u32 tn = 0;
    if (const u8* narc = sprites.romFile("a/0/0/2", tn))
    {
        categories = GameData::TextLines(narc, tn, 464);
        entries = GameData::TextLines(narc, tn, 442);
        heights = GameData::TextLines(narc, tn, 451);
        weights = GameData::TextLines(narc, tn, 471);
        formNames = GameData::TextLines(narc, tn, 450);
    }
    count = int(national.size());
    map.load(r, len);   // (false on a ROM without the Town Map's files: the Area tab is a list)
}

// a form's Pokedex index (its text): the species itself for form 0, else along the chain
int DexDb::index(int species, int form) const
{
    int i = species;
    for (int f = 0; f < form; f++)
    {
        if (i < 0 || i >= int(chain.size()) || chain[i] == 0) return species;
        i = chain[i];
    }
    return i;
}

const QString& DexDb::line(const std::vector<QString>& v, int i)
{
    static const QString none;
    return i >= 0 && i < int(v.size()) ? v[i] : none;
}

QString DexDb::name(int species)
{
    const QString n = GameData::SpeciesName(species);
    return n.isEmpty() ? QString("Pokémon %1").arg(species) : n;
}

// our own forms' names (F lines: the reader's test forms list, by its index)
QString DexDb::ourForm(int species, int form)
{
    const std::vector<int32_t> v = GameData::List(DUO_LIST_TEST_FORMS);   // species, form
    for (size_t i = 0; i + 2 <= v.size(); i += 2)
        if (v[i] == species && v[i + 1] == form) return GameData::Text(DUO_TEXT_TEST_FORM, int(i / 2));
    return QString();
}

QString DexDb::formName(int species, int form) const
{
    const QString& s = line(formNames, index(species, form));
    if (!s.isEmpty() && (form == 0 || index(species, form) != species)) return s;
    QString ours = ourForm(species, form);
    if (!ours.isEmpty()) return ours;
    return form == 0 ? name(species) : QString("%1 (form %2)").arg(name(species)).arg(form + 1);
}

bool DexDb::canBe(int species, bool female) const
{
    const int g = gender(species);
    if (g == 255) return !female;          // no sex: shown as the male look
    return female ? g != 0 : g != 254;
}

// A species' base data (a/0/1/6) says at +0x1C where its forms' own begin, at +0x20 how many forms it has
const DexDb::FormFacts& DexDb::factsOf(int species, int form)
{
    const auto [at, first] = formFacts.try_emplace({species, form});
    if (!first || form < 1) return at->second;
    u32 n = 0;
    const u8* narc = sprites.romFile("a/0/1/6", n);
    const std::vector<u8> own = PokeSprite::NarcMember(narc, n, species);
    if (own.size() <= 0x20 || form >= own[0x20]) return at->second;
    const int from = own[0x1C] | own[0x1D] << 8;
    const std::vector<u8> d = from ? PokeSprite::NarcMember(narc, n, from + form - 1) : std::vector<u8>();
    if (d.size() <= 0x18) return at->second;
    at->second.types = {d[6]};
    if (d[7] != d[6]) at->second.types.push_back(d[7]);
    at->second.ability = d[0x18];
    return at->second;
}

// a/1/6/5, five files on: a picture of 4 x 2 tiles, the foot's upper half in the lower row's first two, its lower half
// over that. A species Black 2 hasn't got has a blank there
const QImage& DexDb::footprint(int species)
{
    constexpr int Own = 649, First = 5, Tiles = 48, TileBytes = 32, Ink = 4;
    const auto [at, first] = footprints.try_emplace(species);
    if (!first || species < 1 || species > Own) return at->second;
    u32 n = 0;
    const u8* narc = sprites.romFile("a/1/6/5", n);
    const std::vector<u8> d = PokeSprite::NarcMember(narc, n, species + First);
    if (d.size() < Tiles + 8 * TileBytes || memcmp(d.data(), "RGCN", 4)) return at->second;
    QImage img(16, 16, QImage::Format_ARGB32);
    img.fill(0);
    QRect ink;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
        {
            const int tile = (y < 8 ? 4 : 0) + x / 8, dots = d[Tiles + tile * TileBytes + y % 8 * 4 + x % 8 / 2];
            if (((dots >> (x % 2 * 4)) & 15) != Ink) continue;
            img.setPixel(x, y, 0xFF000000);
            ink |= QRect(x, y, 1, 1);
        }
    if (!ink.isEmpty()) at->second = img.copy(ink);
    return at->second;
}

std::vector<DexDb::Mega> DexDb::megas(int species)
{
    std::vector<Mega> out;
    const std::vector<int32_t> all = GameData::List(DUO_LIST_MEGAS);   // item, species, form
    for (size_t i = 0; i + 3 <= all.size(); i += 3)
        if (all[i + 1] == species) out.push_back({all[i + 2], all[i]});
    return out;
}

bool DexDb::isMega(int species, int form)
{
    const std::vector<Mega> all = megas(species);
    return std::any_of(all.begin(), all.end(), [&](const Mega& m) { return m.form == form; });
}

DexDb& Db()
{
    static DexDb db;
    return db;
}

}  // namespace PokedexScreen
