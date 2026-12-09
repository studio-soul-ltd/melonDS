/*
    Duotone: the app's side of the game data reader (GPL-3.0, same as melonDS). GameData.h says
    what is here; Duotone's docs/GAME_DATA_READER.md the rest.
*/
#include "GameData.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

#include "NDS.h"
#include "PokeSprite.h"

using namespace melonDS;

namespace
{
const u32 MainRam = 0x02000000, MainRamSize = 0x400000;

// The reader's read function: `user` is the NDS; only main RAM is readable.
int ReadRam(void* user, uint32_t addr, uint8_t* out, uint32_t len)
{
    const auto* nds = static_cast<const NDS*>(user);
    if (!nds || addr < MainRam || len > MainRamSize || addr - MainRam > MainRamSize - len) return 0;
    std::memcpy(out, nds->MainRAM + ((addr - MainRam) & nds->MainRAMMask), len);
    return 1;
}

// The one icon cache: pictures by folder and number, emptied when the reader's generation moves
// on (new tables or a changed icon folder). Screens draw from the GUI thread, but a screen's
// emulator-thread code may ask too: one lock.
struct Icons
{
    std::mutex lock;
    std::string dir;
    uint32_t generation = 0;
    std::map<std::pair<int, int>, QImage> pictures;   // (folder, number)
};
Icons& Cache()
{
    static Icons icons;
    return icons;
}

enum Folder { MonFolder, ItemFolder, TypeFolder, MonSheetFolder, CategoryFolder };

QImage Picture(Folder folder, int id)
{
    Icons& c = Cache();
    std::lock_guard<std::mutex> hold(c.lock);
    const uint32_t now = duo_data_generation();
    if (now != c.generation) { c.pictures.clear(); c.generation = now; }
    auto it = c.pictures.find({folder, id});
    if (it != c.pictures.end()) return it->second;
    static const char* names[] = {"/icons/%1.png", "/item_icons/%1.png", "/type_icons/type_%1.png", "/icons/%1.png",
                                  "/type_icons/category_%1.png"};
    static const char* categories[] = {"status", "physical", "special"};
    const QString file = folder == CategoryFolder ? QString(names[folder]).arg(categories[std::clamp(id, 0, 2)])
                                                  : QString(names[folder]).arg(id);
    QImage img(QString::fromStdString(c.dir) + file);
    if (folder == MonFolder && img.width() >= 32 && img.height() >= 64) img = img.copy(0, 0, 32, 32);
    c.pictures.emplace(std::make_pair(int(folder), id), img);
    return img;
}
}  // namespace

namespace GameData
{
DuoGameMemory Memory(NDS* nds) { return DuoGameMemory{nds, ReadRam}; }

void Open(const std::string& dir)
{
    if (dir.empty()) return;
    {
        Icons& c = Cache();
        std::lock_guard<std::mutex> hold(c.lock);
        if (c.dir == dir) return;
        c.dir = dir;
        c.pictures.clear();
    }
    duo_data_open(dir.c_str());
}

QString Text(int kind, int id)
{
    char small[128];
    const size_t n = duo_data_text(kind, id, small, sizeof small);
    if (n < sizeof small) return QString::fromUtf8(small, int(n));
    // each call reads the tables as they are then: new ones may be swapped in between, so the
    // length used is always the call's own that wrote the bytes (again if it grew)
    std::vector<char> big(n + 1);
    for (;;)
    {
        const size_t m = duo_data_text(kind, id, big.data(), big.size());
        if (m < big.size()) return QString::fromUtf8(big.data(), int(m));
        big.resize(m + 1);
    }
}

namespace
{
// The game's own symbols (its font draws them; ours has none) as Unicode look-alikes, the
// pictures as on the game's name keyboard's Others page (Duotone's docs/GAME_DATA_READER.md
// "GameData::Glyph"; the codes: docs/EMULATOR_OVERLAYS.md "The game's keyboard").
const std::pair<char16_t, const char16_t*> Glyphs[] = {
    {0x2486, u"PK"}, {0x2487, u"MN"}, {0x246D, u"♂"}, {0x246E, u"♀"}, {0x246C, u"…"}, {0xFF65, u"·"},
    {0x2474, u"◎"}, {0x2475, u"○"}, {0x2476, u"□"}, {0x2477, u"△"}, {0x2478, u"◇"},
    {0x246F, u"♠"}, {0x2471, u"♥"}, {0x2472, u"♦"}, {0x2470, u"♣"}, {0x2473, u"★"},
    {0x2479, u"♪"}, {0x247A, u"☀"}, {0x247B, u"☁"}, {0x247C, u"☂"}, {0x247D, u"☃"},
    {0x247E, u"☺"}, {0x247F, u"☻"}, {0x2480, u"⊙"}, {0x2481, u"☹"}, {0x2484, u"Zz"},
    {0x2482, u"⤴"}, {0x2483, u"⤵"}};
}

QString Glyph(char16_t c)
{
    for (const auto& g : Glyphs)
        if (g.first == c)
        {
            // + VS15: drawn as a text symbol, not a colour emoji (macOS / Android would)
            QString s = QString::fromUtf16(g.second);
            return s.size() == 1 && s[0].unicode() >= 0x2190 ? s + QChar(0xFE0E) : s;
        }
    if (c < 0x20 || (c >= 0xE000 && c < 0xF900)) return QString();   // control units
    return QString(QChar(c));
}

char16_t GlyphCode(char32_t c)
{
    for (const auto& g : Glyphs)
        if (QString::fromUtf16(g.second) == QString::fromUcs4(&c, 1)) return g.first;
    if (c == 0x2019) return '\'';   // a phone's curly apostrophe
    return c < 0x10000 ? char16_t(c) : 0;
}

QString Name(const u16* units, int max)
{
    QString s;
    for (int i = 0; i < max && units[i] && units[i] != 0xFFFF; i++) s += Glyph(units[i]);
    return s;
}

bool Decode(const u8* bytes, DuoMon& out, size_t len)
{
    return duo_reader_decode(bytes, len, &out) == 1;
}

bool Record(NDS* nds, u32 addr, DuoMon& out, bool partyForm)
{
    const DuoGameMemory mem = Memory(nds);
    return duo_reader_record(&mem, addr, partyForm ? 1 : 0, &out) == 1;
}

bool Nickname(const DuoMon& m, u16 out[11])
{
    int n = 0;
    if (m.nicknamed)
        for (; n < 10 && m.nickname[n] && m.nickname[n] != 0xFFFF; n++) out[n] = m.nickname[n];
    out[n] = 0;
    return n > 0;
}

std::vector<DuoMon> Party(NDS* nds, u32 addr)
{
    const DuoGameMemory mem = Memory(nds);
    std::vector<DuoMon> out(6);
    out.resize(std::max(0, duo_reader_party(&mem, addr, out.data())));
    return out;
}

std::vector<u32> FindParties(const NDS* nds)
{
    std::vector<u32> out;
    const u8* ram = nds->MainRAM;
    const u32 size = nds->MainRAMMask + 1, entry = 220;
    auto rd32 = [&](u32 o) { u32 v; std::memcpy(&v, ram + o, 4); return v; };
    DuoMon m;
    for (u32 o = 0; o + 8 + 6 * entry <= size; o += 4)
    {
        if (rd32(o) != 6) continue;
        const u32 n = rd32(o + 4);
        if (n < 1 || n > 6) continue;
        bool ok = true;
        for (u32 i = 0; i < n && ok; i++) ok = Decode(ram + o + 8 + i * entry, m);
        if (ok) out.push_back(o);
    }
    return out;
}

bool Move(int id, MoveInfo& out)
{
    DuoMoveFacts f;
    if (id < 0 || id > 0xFFFF || !duo_data_move(u16(id), &f)) return false;
    out.name = Text(DUO_TEXT_MOVE, id);
    out.category = Text(DUO_TEXT_MOVE_CATEGORY, id);
    out.target = Text(DUO_TEXT_MOVE_TARGET, id);
    out.description = Text(DUO_TEXT_MOVE_DESCRIPTION, id);
    out.type = f.kind;
    out.power = f.power;
    out.accuracy = f.accuracy;
    out.pp = f.pp;
    out.priority = Signed(f.priority);
    return true;
}

std::vector<int32_t> List(int list, int key)
{
    // (the tables may be swapped between the two calls: a longer list is just cut short)
    std::vector<int32_t> out(duo_data_list(list, key, nullptr, 0));
    if (!out.empty()) out.resize(std::min(out.size(), duo_data_list(list, key, out.data(), out.size())));
    return out;
}

void SpriteForms(PokeSprite& sprites)
{
    const std::vector<int32_t> v = List(DUO_LIST_SPRITES);   // species, form, base, palette, shiny palette
    for (size_t i = 0; i + 5 <= v.size(); i += 5)
        sprites.setForm(v[i], v[i + 1], PokeSprite::Entries{v[i + 2], v[i + 3], v[i + 4]});
}

QImage MonIcon(int species) { return Picture(MonFolder, species); }
QImage ItemIcon(int item) { return Picture(ItemFolder, item); }
QImage TypeIcon(int type) { return Picture(TypeFolder, type); }
QImage MonIconSheet(int species) { return Picture(MonSheetFolder, species); }
QImage CategoryIcon(const QString& category)
{
    return Picture(CategoryFolder, category == "physical" ? 1 : category == "special" ? 2 : 0);
}
}  // namespace GameData
