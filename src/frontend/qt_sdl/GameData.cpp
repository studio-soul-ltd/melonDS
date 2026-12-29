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

std::optional<int> Badges(NDS* nds, u32 playerState)
{
    const DuoGameMemory memory = Memory(nds);
    const u32 save = playerState ? duo_reader_save_from_player_state(&memory, playerState) : 0;
    if (!save) return std::nullopt;
    return duo_reader_badges(&memory, save);
}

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
// "GameData::Glyph"; the codes: docs/EMULATOR_OVERLAYS.md "The game's keyboard"). ♂, ♀ and each
// picture are followed by VS15 (U+FE0E): drawn as a text symbol, not a colour emoji (macOS /
// Android would); `typed` is the look-alike alone (GlyphCode; 0 = none: PK, MN, Zz can't be typed).
struct GlyphEntry { char16_t unit; const char16_t* shown; char32_t typed; };
const GlyphEntry Glyphs[] = {
    {0x2486, u"PK", 0}, {0x2487, u"MN", 0}, {0x2484, u"Zz", 0},
    {0x246D, u"♂\uFE0E", U'♂'}, {0x246E, u"♀\uFE0E", U'♀'}, {0x246C, u"…", U'…'}, {0xFF65, u"·", U'·'},
    {0x2474, u"◎\uFE0E", U'◎'}, {0x2475, u"○\uFE0E", U'○'}, {0x2476, u"□\uFE0E", U'□'}, {0x2477, u"△\uFE0E", U'△'},
    {0x2478, u"◇\uFE0E", U'◇'}, {0x246F, u"♠\uFE0E", U'♠'}, {0x2471, u"♥\uFE0E", U'♥'}, {0x2472, u"♦\uFE0E", U'♦'},
    {0x2470, u"♣\uFE0E", U'♣'}, {0x2473, u"★\uFE0E", U'★'}, {0x2479, u"♪\uFE0E", U'♪'}, {0x247A, u"☀\uFE0E", U'☀'},
    {0x247B, u"☁\uFE0E", U'☁'}, {0x247C, u"☂\uFE0E", U'☂'}, {0x247D, u"☃\uFE0E", U'☃'}, {0x247E, u"☺\uFE0E", U'☺'},
    {0x247F, u"☻\uFE0E", U'☻'}, {0x2480, u"⊙\uFE0E", U'⊙'}, {0x2481, u"☹\uFE0E", U'☹'}, {0x2482, u"⤴\uFE0E", U'⤴'},
    {0x2483, u"⤵\uFE0E", U'⤵'}};
}

QString Glyph(char16_t c)
{
    for (const GlyphEntry& g : Glyphs)
        if (g.unit == c) return QString::fromUtf16(g.shown);
    if (c < 0x20 || (c >= 0xE000 && c < 0xF900)) return QString();   // control units
    return QString(QChar(c));
}

char16_t GlyphCode(char32_t c)
{
    for (const GlyphEntry& g : Glyphs)
        if (g.typed == c && c) return g.unit;
    if (c == 0x2019) return '\'';   // a phone's curly apostrophe
    return c < 0x10000 ? char16_t(c) : 0;
}

QString Name(const QString& raw)
{
    QString s;
    for (QChar c : raw) s += Glyph(c.unicode());
    return s;
}

QString Plain(const u16* u, int len, QChar newline, int shown, const TextCode& code)
{
    QString s;
    const int end = shown >= 0 ? std::min(len, shown) : len;
    for (int i = 0; i < end; i++)
    {
        const u16 c = u[i];
        if (c == 0xFFFF) break;
        if (c == 0xFFFE) { s += newline; continue; }
        if (c == 0xF000)
        {
            if (i + 2 >= len) break;
            const int n = u[i + 2];
            if (code) s += code(u[i + 1], u + i + 3, std::min(n, len - i - 3));
            i += 2 + n;
            continue;
        }
        if (((c >= 0xBD00 && c <= 0xBEFF) || c == 0xFF00) && i + 1 < len && u[i + 1] <= 8)
        {
            i += 1 + u[i + 1];
            continue;
        }
        s += Glyph(c);
    }
    return s;
}

std::vector<std::vector<u16>> TextFile(const u8* narc, u32 narcLen, int file)
{
    std::vector<std::vector<u16>> out;
    const std::vector<u8> t = PokeSprite::NarcMember(narc, narcLen, file);
    if (t.size() <= 16) return out;
    auto u16at = [&](size_t o) { return o + 1 < t.size() ? u16(t[o] | t[o + 1] << 8) : u16(0); };
    auto u32at = [&](size_t o) { return u32(u16at(o)) | u32(u16at(o + 2)) << 16; };
    const int lines = u16at(2);
    const size_t base = u32at(12);
    for (int i = 0; i < lines && i < 4096; i++)
    {
        const size_t off = base + u32at(base + 4 + 8 * i);
        const int units = u16at(base + 4 + 8 * i + 4);
        u16 key = u16(0x7C89 + i * 0x2983);
        std::vector<u16> line;
        for (int k = 0; k < units && off + 2 * k + 1 < t.size(); k++)
        {
            const u16 ch = u16at(off + 2 * k) ^ key;
            key = u16(key << 3 | key >> 13);
            if (ch == 0xFFFF) break;
            line.push_back(ch);
        }
        out.push_back(std::move(line));
    }
    return out;
}

std::vector<QString> TextLines(const u8* narc, u32 narcLen, int file, QChar newline)
{
    std::vector<QString> out;
    for (const std::vector<u16>& line : TextFile(narc, narcLen, file)) out.push_back(Plain(line, newline));
    return out;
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

int RewriteRecord(NDS* nds, u32 at, u32 pid, const std::function<bool(const u8* old, u8* neu)>& change)
{
    if (at < 0x02000000 || at >= 0x02400000) return 0;
    u8 old[BoxRecordSize];
    for (u32 i = 0; i < BoxRecordSize; i++) old[i] = nds->MainRAM[(at + i) & nds->MainRAMMask];
    u32 was = 0;
    std::memcpy(&was, old, 4);
    if (was != pid) return 0;   // (the game moved on to another Pokemon)
    u8 neu[BoxRecordSize];
    std::memcpy(neu, old, BoxRecordSize);
    if (!change(old, neu)) return 0;
    // every copy of this record in main RAM, found by its exact old bytes
    u8* ram = nds->MainRAM;
    const u32 size = std::min<u32>(nds->MainRAMMask + 1, 0x400000);
    int n = 0;
    for (u32 off = 0; off + BoxRecordSize <= size; off += 4)
        if (std::memcmp(ram + off, old, 8) == 0 && std::memcmp(ram + off, old, BoxRecordSize) == 0) { std::memcpy(ram + off, neu, BoxRecordSize); n++; }
    return n;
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

std::vector<QString> SystemText(const PokeSprite& sprites, int file)
{
    std::vector<QString> out;
    u32 n = 0;
    if (const u8* narc = sprites.romFile("a/0/0/2", n))
        for (const QString& s : TextLines(narc, n, file)) out.push_back(s.trimmed());
    return out;
}
std::vector<QString> AbilityWords(const PokeSprite& sprites) { return SystemText(sprites, 375); }

QImage MonIcon(int species) { return Picture(MonFolder, species); }
QImage ItemIcon(int item) { return Picture(ItemFolder, item); }
QImage BallIcon(int ball)
{
    constexpr int PokeBall = 4, OldBalls = 16, Apricorn = 17, FirstApricorn = 492, Dream = 25, DreamBall = 576;
    return ItemIcon(ball <= 0 ? PokeBall : ball <= OldBalls ? ball : ball == Dream ? DreamBall : FirstApricorn + ball - Apricorn);
}
QImage TypeIcon(int type) { return Picture(TypeFolder, type); }
QImage MonIconSheet(int species) { return Picture(MonSheetFolder, species); }
int EggIcon(int species)
{
    // (the Eggs follow the last species; X lines: species -1, the Egg 0 or Manaphy's 1, their battle sprite's entry, 20 a species)
    constexpr int Manaphy = 490, Entries = 20;
    const std::vector<int32_t> v = List(DUO_LIST_SPRITES);
    for (size_t i = 0; i + 5 <= v.size(); i += 5)
        if (v[i] == -1 && v[i + 1] == (species == Manaphy)) return v[i + 2] / Entries;
    return 0;
}
QImage CategoryIcon(const QString& category)
{
    return Picture(CategoryFolder, category == "physical" ? 1 : category == "special" ? 2 : 0);
}
}  // namespace GameData
