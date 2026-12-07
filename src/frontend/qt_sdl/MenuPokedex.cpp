/*
    Duotone: the Pokedex in the Duotone look (GPL-3.0, same as melonDS). A screen on the menu
    framework (MenuScreens.h, docs/MENUS.md "The Pokedex"), from mock-up B
    (build/mockups/B/pokedex-list.html, pokedex-entry.html).

    X -> Pokedex in our X menu opens this instead of the game's Pokedex (overlay 302): the field
    menu keeps holding the field and the game's side (src/code/menu/dex_screen.h) only changes the
    mailbox's screen to 80. The Pokedex only reads.

    Where everything comes from:
      seen / caught        the game's side, through the game's own functions (IronSave answers them
                           from our record of 2,048 species): two bit arrays (bit species - 1);
                           one species' looks (forms, sexes, shiny) on request (CmdDexLook)
      National unlocked    the game's Pokedex block +4 bit 0 (DexData +0x25)
      the lists            the ROM's a/0/9/7 (tools/pokedex_lists.py): 0 the form chain over
                           Pokedex indexes, 1 first letters, 2 shapes, 3 national order, 5 A-Z,
                           6-9 tallest / shortest / heaviest / lightest (species | form << 10)
      Unova numbers        base data a/0/1/6 entry 826: u16 per species (999 = not in it)
      types, sexes         base data a/0/1/6 (+6 / +7 types, +0x12 the gender ratio)
      text                 system text a/0/0/2: 464 categories, 442 entries, 451 heights, 471
                           weights, 450 form names (all by Pokedex index); names, type names,
                           encounters (E / Z lines), sprite entries (X) from battle_data.tsv
      pictures             PokeSprite (the battle sprites read from the ROM: animated front, back,
                           shiny, female, forms), build/icons (PC icons), build/type_icons;
                           the Area tab's region = UnovaMap (the Town Map's geometry, from the ROM)
      credits              SpriteCredits (battle_data.tsv V lines): the line under the picture, the
                           card on the Forms tab, the hold card
      cry                  IronMusic::playCry on the emulator thread (BattlePanel takes the request)

    The game's data (the mailbox's +0x40 block for screen 80, dex_screen.h DexData):
      +0x00 the game's Pokedex block, +0x04 caught bits, +0x08 seen bits (256 bytes each),
      +0x0C the player's info, +0x10 u16 species filled, +0x12 u16 the Look's species, +0x14 u32
      looks, +0x18 u32[2] forms seen (normal, shiny), +0x20 u8[4] seen as male, male shiny, female,
      female shiny, +0x24 u8 forms, +0x25 u8 National unlocked, +0x26 u8 flags are per form.
*/
#include "MenuScreens.h"

#include <QDate>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <set>

#include "MenuIcons.h"
#include "MenuScroll.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PlaceBanner.h"
#include "PokeSprite.h"
#include "RouteDex.h"
#include "SpriteCredits.h"
#include "UnovaMap.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

namespace
{
// the game's side (dex_screen.h): its commands, refusals and results are IronMailbox::Menu's (IRONMENU_reader.h)

const int TypeCount = 18, ShapeCount = 14, RegionalFile = 826, NotRegional = 999;
const char* ShapeNames[ShapeCount] = {"Head", "Head + legs", "Fins", "Insect body", "Four legs", "Four wings", "Many bodies",
                                      "Tentacles", "Head + base", "Two legs + tail", "Human shape", "Two wings", "Serpent", "Head + arms"};
const char* OrderNames[6] = {"No.", "A-Z", "Heavy", "Light", "Tall", "Short"};
const char* OrderKeys[6] = {"number", "name", "heavy", "light", "tall", "short"};
const char* SeasonNames[4] = {"Spring", "Summer", "Autumn", "Winter"};
const char* TabNames[4] = {"Info", "Area", "Forms", "Cry"};
const char* TabKeys[4] = {"info", "area", "forms", "cry"};

// the screen is turned off (the game's Pokedex opens from our X menu): a test window's switch, and
// menu_act {"act": "dex_screen", "on": false}
bool g_dexWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_DEX");
// the cry asked for (a species; taken by BattlePanel on the emulator thread) and how it went
std::atomic<int> g_cry{0}, g_cryAsked{0}, g_cryPlayed{0}, g_cryFailed{0};

struct Enc
{
    int file = 0, season = 0, lo = 0, hi = 0, chance = 0;
    QString method;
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
    std::vector<QString> categories, entries, heights, weights, formNames;
    std::map<int, QString> names, typeName;
    std::map<std::pair<int, int>, QString> ourForms;   // F lines
    std::multimap<int, Enc> encounters;                // by species
    std::map<int, QStringList> filePlaces;             // encounter file -> the places that use it
    std::map<int, int> fileSeasons;                    // encounter file -> seasons it has
    std::map<int, QString> zoneName;                   // zone -> its place's name (Z lines)
    std::map<int, QImage> monIcons, typeIcons;
    PokeSprite sprites;
    UnovaMap map;                                      // the region (UnovaMap.h): the Area tab's picture

    void loadTsv(const std::string& romDir)
    {
        if (dir == romDir) return;
        dir = romDir;
        names.clear(); typeName.clear(); ourForms.clear(); encounters.clear(); filePlaces.clear(); fileSeasons.clear();
        zoneName.clear();
        monIcons.clear(); typeIcons.clear();
        QFile f(QString::fromStdString(romDir + "/battle_data.tsv"));
        if (!f.open(QIODevice::ReadOnly)) return;
        while (!f.atEnd())
        {
            const QList<QByteArray> c = f.readLine().trimmed().split('\t');
            if (c.size() < 3 || c[0].size() != 1) continue;
            const int id = c[1].toInt();
            switch (c[0][0])
            {
            case 'S': names[id] = QString::fromUtf8(c[2]); break;
            case 'T': typeName[id] = QString::fromUtf8(c[2]); break;
            case 'F': if (c.size() >= 4) ourForms[{id, c[2].toInt()}] = QString::fromUtf8(c[3]); break;
            case 'X':   // a form's battle sprite entries: species, form, base, palette, shiny palette
                if (c.size() >= 6) sprites.setForm(id, c[2].toInt(), PokeSprite::Entries{c[3].toInt(), c[4].toInt(), c[5].toInt()});
                break;
            case 'Z':   // zone, encounter file, place
                if (c.size() >= 4) zoneName[id] = QString::fromUtf8(c[3]);
                if (c.size() >= 4 && c[2].toInt() >= 0)
                {
                    QStringList& l = filePlaces[c[2].toInt()];
                    const QString place = QString::fromUtf8(c[3]);
                    if (!l.contains(place)) l.append(place);
                }
                break;
            case 'E':   // file, season, method, species, min, max, chance
                if (c.size() >= 8)
                {
                    Enc e;
                    e.file = id;
                    e.season = c[2].toInt();
                    e.method = QString::fromUtf8(c[3]);
                    e.lo = c[5].toInt();
                    e.hi = c[6].toInt();
                    e.chance = c[7].toInt();
                    encounters.emplace(c[4].toInt(), e);
                    int& n = fileSeasons[id];
                    n = std::max(n, e.season + 1);
                }
                break;
            default: break;
            }
        }
        SpriteCredits::Load(romDir);
    }

    // a system text file's lines (tools/data/text.py: per line an XOR key that turns); 0xFFFE = a
    // new line, the game's own sex signs as Unicode's
    static std::vector<QString> textFile(const u8* narc, u32 n, int file)
    {
        std::vector<QString> out;
        const std::vector<u8> t = PokeSprite::NarcMember(narc, n, file);
        if (t.size() <= 16) return out;
        auto u16at = [&](size_t o) { return o + 1 < t.size() ? u16(t[o] | t[o + 1] << 8) : u16(0); };
        auto u32at = [&](size_t o) { return u32(u16at(o)) | u32(u16at(o + 2)) << 16; };
        const int lines = u16at(2);
        const size_t base = u32at(12);
        for (int i = 0; i < lines; i++)
        {
            const size_t off = base + u32at(base + 4 + 8 * i);
            const int units = u16at(base + 4 + 8 * i + 4);
            u16 key = u16(0x7C89 + i * 0x2983);
            QString s;
            for (int k = 0; k < units && off + 2 * k + 1 < t.size(); k++)
            {
                const u16 ch = u16at(off + 2 * k) ^ key;
                key = u16(key << 3 | key >> 13);
                if (ch == 0xFFFF) break;
                if (ch == 0xFFFE) s += '\n';
                else if (ch == 0x246D) s += QChar(0x2642);
                else if (ch == 0x246E) s += QChar(0x2640);
                else if (ch == 0xF000) break;   // (codes: none in these files)
                else s += QChar(ch);
            }
            out.push_back(s);
        }
        return out;
    }

    void loadRom(const u8* r, u32 len)
    {
        if (r == rom) return;
        rom = r;
        count = 0;
        chain.clear(); national.clear(); alpha.clear(); letters.clear(); shapes.clear(); regional.clear(); base.clear();
        for (auto& v : sized) v.clear();
        categories.clear(); entries.clear(); heights.clear(); weights.clear(); formNames.clear();
        if (!r) return;
        sprites.setRom(r, len);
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
            }
            regional = words(PokeSprite::NarcMember(narc, bn, RegionalFile));
        }
        u32 tn = 0;
        if (const u8* narc = sprites.romFile("a/0/0/2", tn))
        {
            categories = textFile(narc, tn, 464);
            entries = textFile(narc, tn, 442);
            heights = textFile(narc, tn, 451);
            weights = textFile(narc, tn, 471);
            formNames = textFile(narc, tn, 450);
        }
        count = int(national.size());
        map.load(r, len);   // (false on a ROM without the Town Map's files: the Area tab is a list)
    }

    // a form's Pokedex index (its text): the species itself for form 0, else along the chain
    int index(int species, int form) const
    {
        int i = species;
        for (int f = 0; f < form; f++)
        {
            if (i < 0 || i >= int(chain.size()) || chain[i] == 0) return species;
            i = chain[i];
        }
        return i;
    }
    static const QString& line(const std::vector<QString>& v, int i)
    {
        static const QString none;
        return i >= 0 && i < int(v.size()) ? v[i] : none;
    }
    QString name(int species) const
    {
        auto it = names.find(species);
        return it != names.end() ? it->second : QString("Pokémon %1").arg(species);
    }
    QString formName(int species, int form) const
    {
        const QString& s = line(formNames, index(species, form));
        if (!s.isEmpty() && (form == 0 || index(species, form) != species)) return s;
        auto it = ourForms.find({species, form});
        if (it != ourForms.end()) return it->second;
        return form == 0 ? name(species) : QString("%1 (form %2)").arg(name(species)).arg(form + 1);
    }
    int type(int species, int which) const { return species >= 0 && species < int(base.size()) ? base[species][which] : 0; }
    int gender(int species) const { return species >= 0 && species < int(base.size()) ? base[species][2] : 255; }
    bool canBe(int species, bool female) const
    {
        const int g = gender(species);
        if (g == 255) return !female;          // no sex: shown as the male look
        return female ? g != 0 : g != 254;
    }
    int regionalNo(int species) const { return species >= 0 && species < int(regional.size()) ? regional[species] : NotRegional; }
    const QImage& picture(std::map<int, QImage>& cache, const char* folder, const QString& file, int key)
    {
        auto it = cache.find(key);
        if (it == cache.end()) it = cache.emplace(key, QImage(QString::fromStdString(dir) + "/" + folder + "/" + file)).first;
        return it->second;
    }
    const QImage& typeIcon(int type) { return picture(typeIcons, "type_icons", QString("type_%1.png").arg(type), type); }
    const QImage& monIcon(int sp) { return picture(monIcons, "icons", QString("%1.png").arg(sp), sp); }
};

DexDb& Db()
{
    static DexDb db;
    return db;
}

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
QString MethodName(const QString& m)
{
    if (m == "grass") return "Tall grass";
    if (m == "dark_grass") return "Dark grass";
    if (m == "rustling_grass") return "Shaking grass";
    if (m == "surf") return "Surfing";
    if (m == "surf_ripples") return "Rippling water";
    if (m == "fishing") return "Fishing";
    if (m == "fishing_ripples") return "Fishing in ripples";
    return m;
}
}  // namespace

// The X menu asks: is the Pokedex ours, and for how many species? (MenuXMenu.cpp)
bool MenuPokedexWanted() { return g_dexWanted; }
void MenuPokedexSetWanted(bool on) { g_dexWanted = on; }
// (emulator thread: the ROM's lists; 0 = not a ROM we can read: the game's own Pokedex)
int MenuPokedexSpecies(NDS* nds)
{
    DexDb& db = Db();
    if (auto* cart = nds ? nds->NDSCartSlot.GetCart() : nullptr) db.loadRom(cart->GetROM(), cart->GetROMLength());
    return db.count;
}
// BattlePanel (emulator thread): the cry to play now (0 none), and how IronMusic::playCry went
int MenuPokedexTakeCry() { return g_cry.exchange(0); }
void MenuPokedexCryResult(bool ok) { (ok ? g_cryPlayed : g_cryFailed)++; }

class MenuPokedex : public MenuScreen
{
public:
    // ---- reading (emulator thread) -------------------------------------------------------------
    bool read(const MenuReader& r) override
    {
        DexDb& db = Db();
        if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr) db.loadRom(cart->GetROM(), cart->GetROMLength());
        const u32 caughtAt = r.d32(DexData::OffCaught), seenAt = r.d32(DexData::OffSeen);
        if (!g_dexWanted || db.count == 0 || !MenuReader::ram(caughtAt) || !MenuReader::ram(seenAt)) return false;
        std::array<u8, 256> c{}, s{};
        r.read(caughtAt, c.data(), 256);
        r.read(seenAt, s.data(), 256);
        const bool nat = r.d8(DexData::OffNational) != 0;
        if (c != caught || s != seen || nat != national || !filled)
        {
            caught = c;
            seen = s;
            national = nat;
            filled = true;
            if (!national && mode == National) mode = Unova;
            dirty = true;
        }
        Look l;
        l.species = r.d16(DexData::OffLookSpecies);
        l.forms[0] = r.d32(DexData::OffLookForms);
        l.forms[1] = r.d32(DexData::OffLookForms + 4);
        for (int i = 0; i < 4; i++) l.sex[i] = r.d8(DexData::OffLookSex + i) != 0;
        l.formCount = std::max<int>(1, r.d8(DexData::OffLookFormCount));
        l.perForm = r.d8(DexData::OffHasForms) != 0;
        l.serial = r.d32(DexData::OffLooks);
        if (l.serial != look.serial || l.species != look.species)
        {
            look = l;
            if (view == Entry && look.species == entrySpecies) defaultLook();
            redraw();
        }
        readReached(r);
        if (dirty) rebuild();
        // the hold card, and the sprite's next frame
        if (holdStart >= 0 && !cardShown && clock.elapsed() - holdStart >= SpriteCredits::HoldMs && SpriteCredits::HoldEnabled())
        {
            cardShown = true;
            redraw();
        }
        const PokeSprite::Anim& a = showBack && back.ok ? back : front;
        const int step = a.ok ? a.frameAt(spriteStep()) : -1;
        if (step != shownStep) { shownStep = step; redraw(); }
        return true;
    }

    void opened() override
    {
        if (!clock.isValid()) clock.start();
        // (a Look's answer asks a new question: the page stays as it is)
        if (lookWait) { lookWait = false; return; }
        view = List;
        searchOpen = false;
        cardShown = false;
        holdStart = -1;
        message.clear();
        dirty = true;
    }

    // ---- the buttons (emulator thread) ---------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override
    {
        host = &h;
        message.clear();
        if (cardShown) { cardShown = false; holdStart = -1; h.redraw(); if (p.b) return; }
        if (p.start) { h.close(); return; }
        if (view == Entry) { padEntry(h, p); return; }
        if (searchOpen) { padSearch(h, p); return; }
        const int n = int(rows.size());
        // (a focus left out of view by a drag: the first press brings it to the nearest row in view)
        if ((p.dy || p.dx) && n && !sc.visible(cursor)) { cursor = std::clamp(sc.nearestVisible(cursor), 0, n - 1); follow(); h.redraw(); }
        else if (p.dy && n) { cursor = std::clamp(cursor + p.dy, 0, n - 1); follow(); h.redraw(); }
        else if (p.dx && n) { cursor = std::clamp(cursor + p.dx * lastRows, 0, n - 1); follow(); h.redraw(); }
        if (p.l || p.r) { setMode(mode == Unova && national ? National : Unova); h.redraw(); }
        if (p.x) { searchOpen = true; searchFocus = QString("order:%1").arg(order); h.redraw(); return; }
        if (p.select) { order = (order + 1) % 6; dirty = true; h.redraw(); }
        if (p.y) cry(h, selectedSpecies());
        if (p.a) openEntry(h, selectedSpecies());
        if (p.b) h.answer(CmdDexBack);
    }

    // ---- drawing (GUI thread) ------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        host = &h;
        const Theme& t = h.theme();
        DexDb& db = Db();
        db.loadTsv(h.dataDir());
        const Layout L = layout(c);
        Hits hits;
        hits.panel = L.panel;
        p.setRenderHint(QPainter::Antialiasing);
        MenuStyle::Dim(p, QRectF(0, 0, p.device()->width(), p.device()->height()));
        MenuStyle::Panel(p, c, L.panel, t);
        if (view == Entry) paintEntry(p, c, t, L, hits);
        else paintList(p, c, t, L, hits);
        // the footer: what the game would say, the keys, Back / Close
        const QString hint = view == Entry ? QString("◀▶ tabs · ▲▼ previous / next · A look · Y cry · B back")
                             : searchOpen ? QString("A choose · B / X done")
                             : QString("▲▼ choose · ◀▶ page · A entry · X search · L / R %1 · Y cry · B back").arg(national ? "Unova / National" : "Unova");
        MenuStyle::Strip(p, c, L.strip, t, message.isEmpty() ? stripText() : message);
        if (!c.phone)
        {
            Font(p, c, 9);
            Text(p, L.hint, Qt::AlignRight | Qt::AlignVCenter | Qt::TextWordWrap, hint, t.textDim);
        }
        button(p, c, t, L.close, c.phone ? QString("✕") : view == Entry ? QString("Back") : QString("Close"), false, false, true);
        hits.close = L.close;
        if (view == List && searchOpen) paintSearch(p, c, t, L, hits);
        if (cardShown && !hits.sprite.isEmpty())
        {
            const int sp = view == Entry ? entrySpecies : selectedSpecies();
            SpriteCredits::PaintCard(p, hits.sprite, L.panel, SpriteCredits::CardFor(sp, view == Entry ? lookNow.form : 0, showBack, view == Entry && lookNow.shiny, false), c.k, t.rosa);
        }
        if (keep) lastHits = hits;
    }

    // ---- touch (GUI thread) --------------------------------------------------------------------
    void press(MenuHost& h, QPointF at) override
    {
        host = &h;
        if (!clock.isValid()) clock.start();
        holdStart = lastHits.sprite.contains(at) && !searchOpen ? clock.elapsed() : -1;
        // the list follows the finger (MenuScroll: docs/MENUS.md "Scrolling")
        if (view == List && !searchOpen && !cardShown && sc.press(at, lastHits.list, lastHits.bar)) h.redraw();
    }
    void drag(MenuHost& h, QPointF, QPointF to) override
    {
        if (sc.drag(to)) { holdStart = -1; h.redraw(); }
    }
    void wheel(MenuHost& h, int steps) override
    {
        if (view == List && !searchOpen) { sc.wheel(steps); h.redraw(); }
    }
    bool animating() override { return view == List && sc.moving(); }
    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        host = &h;
        const Hits& H = lastHits;
        auto same = [&](const QRectF& r) { return !r.isEmpty() && r.contains(from) && r.contains(to); };
        holdStart = -1;
        if (sc.lift(to)) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
        if (cardShown) { cardShown = false; h.redraw(); return; }
        message.clear();
        for (const auto& [key, r] : H.keys)
            if (same(r) && (!searchOpen || H.searchBox.contains(r.center()))) { const QString k = key; tap(h, k); return; }
        if (searchOpen)
        {
            if (!H.searchBox.contains(from) && !H.searchBox.contains(to)) { searchOpen = false; h.redraw(); }
            return;
        }
        if (same(H.close)) { goBack(h); return; }
        if (same(H.sprite)) { cry(h, view == Entry ? entrySpecies : selectedSpecies()); return; }
        if (view == List)
        {
            // (a drag over the list or its bar scrolled it: MenuScroll, above) a tap picks, again opens
            for (const auto& [index, r] : H.rows)
                if (same(r))
                {
                    if (cursor == index) openEntry(h, selectedSpecies());
                    else { cursor = index; h.redraw(); }
                    return;
                }
        }
        if (!H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to)) goBack(h);
    }

    bool key(MenuHost& h, int qtKey, const QString&) override
    {
        host = &h;
        if (qtKey == Qt::Key_Escape) { goBack(h); return true; }
        return false;
    }

    void refused(int why) override
    {
        lookWait = false;
        message = QString("The game didn't take that (reason %1).").arg(why);
    }

    // ---- control port --------------------------------------------------------------------------
    QJsonObject state() const override
    {
        const DexDb& db = Db();
        QJsonArray visible, keys, all;
        for (const auto& [index, r] : lastHits.rows)
            if (index >= 0 && index < int(rows.size()))
            {
                const Row& row = rows[index];
                visible.append(QJsonObject{{"index", index}, {"species", row.species}, {"number", row.number}, {"seen", row.seen},
                                           {"caught", row.caught}, {"name", row.seen ? db.name(row.species) : QString("?????")},
                                           {"rect", RectJson(r)}});
            }
        for (const Row& row : rows) all.append(row.species);
        for (const auto& [key, r] : lastHits.keys) keys.append(QJsonObject{{"key", key}, {"rect", RectJson(r)}});
        QJsonObject o{{"view", view == Entry ? "entry" : "list"}, {"mode", mode == National ? "national" : "unova"},
                      {"national_unlocked", national}, {"species_count", db.count}, {"rows", int(rows.size())}, {"row_species", all},
                      {"seen", seenCount}, {"caught", caughtCount}, {"seen_all", countBits(seen)}, {"caught_all", countBits(caught)},
                      {"cursor", cursor}, {"scroll", sc.top()}, {"scroller", sc.json()}, {"scroll_list", RectJson(lastHits.list)}, {"scroll_bar", RectJson(lastHits.bar)}, {"selected", selectedSpecies()}, {"visible", visible}, {"keys", keys},
                      {"message", message}, {"strip", stripText()}, {"panel", RectJson(lastHits.panel)}, {"close", RectJson(lastHits.close)},
                      {"sprite_rect", RectJson(lastHits.sprite)}, {"list_rect", RectJson(lastHits.list)},
                      {"cries_asked", g_cryAsked.load()}, {"cries_played", g_cryPlayed.load()}, {"cries_failed", g_cryFailed.load()},
                      {"credits_card", cardShown}, {"texts", int(db.entries.size())}};
        QJsonArray types;
        for (int ty : searchTypes) types.append(ty);
        o["search"] = QJsonObject{{"open", searchOpen}, {"order", OrderKeys[order]}, {"types", types}, {"letter", letter}, {"shape", shape},
                                  {"focus", searchFocus}, {"box", RectJson(lastHits.searchBox)}};
        const int sp = view == Entry ? entrySpecies : selectedSpecies();
        QJsonObject sprite{{"species", spriteSpecies}, {"ok", front.ok}, {"back_ok", back.ok}, {"frames", int(front.frames.size())},
                           {"back_frames", int(back.frames.size())}, {"flipbook", front.flipbook}, {"frame", shownStep},
                           {"back", showBack}, {"form", spriteForm}, {"female", spriteFemale}, {"shiny", spriteShiny}};
        o["sprite"] = sprite;
        if (view == Entry && sp > 0)
        {
            const int idx = db.index(sp, lookNow.form);
            const bool isCaught = bit(caught, sp);
            QJsonArray looks, areas, typesNow;
            for (const LookKey& k : looksSeen())
                looks.append(QJsonObject{{"form", k.form}, {"female", k.female}, {"shiny", k.shiny}, {"name", lookName(k)}});
            bool moreAreas = false;
            const std::vector<Area> shown = shownAreas(sp, season, moreAreas);
            for (const Area& a : shown)
                areas.append(QJsonObject{{"place", a.place}, {"method", a.method}, {"min", a.lo}, {"max", a.hi}, {"chance", a.chance}});
            QJsonArray lit, drawn;   // the map's places lit for this species and season / every place drawn (reached)
            {
                const std::vector<UnovaMap::Mark> marks = areaMarks(shown);
                for (size_t i = 0; i < marks.size(); i++)
                {
                    if (marks[i].hidden) continue;
                    auto z = db.zoneName.find(db.map.places()[i].zone);
                    const QString name = z != db.zoneName.end() ? z->second : QString();
                    drawn.append(name);
                    if (marks[i].seen) lit.append(name);
                }
            }
            typesNow.append(db.type(sp, 0));
            if (db.type(sp, 1) != db.type(sp, 0)) typesNow.append(db.type(sp, 1));
            const SpriteCredits::Card card = SpriteCredits::CardFor(sp, lookNow.form, showBack, lookNow.shiny, false);
            o["entry"] = QJsonObject{{"species", sp}, {"tab", TabKeys[tab]}, {"name", db.name(sp)}, {"number", numberOf(sp)},
                                     {"caught", isCaught}, {"category", isCaught ? DexDb::line(db.categories, sp) : QString()},
                                     {"height", isCaught ? DexDb::line(db.heights, idx) : QString()},
                                     {"weight", isCaught ? DexDb::line(db.weights, idx) : QString()},
                                     {"text", isCaught ? entryText(sp) : QString()}, {"types", typesNow},
                                     {"credits", SpriteCredits::PokedexLine(sp, lookNow.form)}, {"credits_ours", card.ours},
                                     {"credits_card", card.lines.join(" / ")},
                                     {"looks", looks}, {"look_ready", look.species == sp},
                                     {"look", QJsonObject{{"form", lookNow.form}, {"female", lookNow.female}, {"shiny", lookNow.shiny}, {"back", showBack}}},
                                     {"form_name", db.formName(sp, lookNow.form)}, {"season", season}, {"areas", areas},
                                     {"map", db.map.ok()}, {"map_lit", lit}, {"map_drawn", drawn}, {"areas_more", moreAreas},
                                     {"fog", true}, {"reached_ready", reachedBuilt}};
            // the start zoom on the places reached (map pixels; zoom 1 = the whole region), at the last paint
            const QRectF sh = db.map.shown(), ar = db.map.reachedArea(areaMarks(shown));
            QJsonObject e = o["entry"].toObject();
            e["map_zoom"] = db.map.zoom();
            e["map_shown"] = QJsonArray{sh.x(), sh.y(), sh.width(), sh.height()};
            e["reached_area"] = QJsonArray{ar.x(), ar.y(), ar.width(), ar.height()};
            o["entry"] = e;
        }
        return o;
    }

    // menu_act: {"act": "back"}, {"act": "mode", "to": "unova" | "national"}, {"act": "select",
    // "species": n}, {"act": "open", "species": n}, {"act": "tab", "to": "info" ...}, {"act": "step",
    // "by": 1 | -1}, {"act": "look", "form", "female", "shiny", "back"}, {"act": "cry"}, {"act":
    // "season", "to": 0-3}, {"act": "search", "open", "order", "types": [..], "letter", "shape",
    // "reset"}, {"act": "dex_screen", "on": false}, {"act": "raw_look", "species": n} (tests)
    QString act(MenuHost& h, const QJsonObject& a) override
    {
        host = &h;
        const QString what = a["act"].toString();
        if (what == "dex_screen") { g_dexWanted = a["on"].toBool(true); return {}; }
        if (what == "back") { goBack(h); return {}; }
        if (what == "mode")
        {
            const bool nat = a["to"].toString() == "national";
            if (nat && !national) return "the National Pokedex isn't unlocked";
            setMode(nat ? National : Unova);
            rebuild();
            h.redraw();
            return {};
        }
        if (what == "select" || what == "open")
        {
            const int sp = a["species"].toInt();
            if (dirty) rebuild();
            for (int i = 0; i < int(rows.size()); i++)
                if (rows[i].species == sp)
                {
                    view = List;
                    cursor = i;
                    follow();
                    h.redraw();
                    if (what == "open") return openEntry(h, sp) ? QString() : QString("that Pokemon hasn't been seen");
                    return {};
                }
            return "that Pokemon isn't in this list";
        }
        if (what == "cry") { cry(h, view == Entry ? entrySpecies : selectedSpecies()); return {}; }
        // (tests: a Look as it is, e.g. species 0, which the game refuses)
        if (what == "raw_look") { lookWait = true; h.answer(CmdDexLook, u32(a["species"].toInt())); return {}; }
        if (what == "search")
        {
            if (view != List) return "the list isn't up";
            if (a.contains("open")) searchOpen = a["open"].toBool();
            if (a["reset"].toBool()) resetSearch();
            if (a.contains("order"))
                for (int i = 0; i < 6; i++) if (a["order"].toString() == OrderKeys[i]) order = i;
            if (a.contains("types"))
            {
                searchTypes.clear();
                for (const QJsonValue& v : a["types"].toArray()) if (searchTypes.size() < 2) searchTypes.push_back(v.toInt());
            }
            if (a.contains("letter")) letter = a["letter"].toInt(-1);
            if (a.contains("shape")) shape = a["shape"].toInt(-1);
            rebuild();
            h.redraw();
            return {};
        }
        if (view != Entry) return "no entry is open";
        if (what == "tab")
        {
            for (int i = 0; i < 4; i++) if (a["to"].toString() == TabKeys[i]) { tab = i; h.redraw(); return {}; }
            return "no such tab";
        }
        if (what == "step") { return stepEntry(h, a["by"].toInt(1)) ? QString() : QString("no other entry that way"); }
        if (what == "season") { season = std::clamp(a["to"].toInt(), 0, 3); h.redraw(); return {}; }
        if (what == "look")
        {
            LookKey k = lookNow;
            if (a.contains("form")) k.form = a["form"].toInt();
            if (a.contains("female")) k.female = a["female"].toBool();
            if (a.contains("shiny")) k.shiny = a["shiny"].toBool();
            if (a.contains("back")) showBack = a["back"].toBool();
            bool ok = false;
            for (const LookKey& s : looksSeen()) ok = ok || (s.form == k.form && s.female == k.female && s.shiny == k.shiny);
            if (!ok) return "that look hasn't been seen";
            lookNow = k;
            h.redraw();
            return {};
        }
        return "unknown act";
    }

private:
    enum View { List, Entry };
    enum Mode { Unova, National };
    enum { TabInfo = 0, TabArea, TabForms, TabCry };
    struct Row { int species = 0, number = 0; bool seen = false, caught = false; };
    struct Look
    {
        int species = 0, formCount = 1;
        u32 forms[2] = {0, 0}, serial = 0;
        bool sex[4] = {false, false, false, false}, perForm = false;
    };
    struct LookKey { int form = 0; bool female = false, shiny = false; };
    struct Area { QString place, method; int lo = 0, hi = 0, chance = 0; };

    // ---- the fog of war (RouteDex::reached: the route Pokedex's and the Town Map's own rule) ----
    // Which of the map's places the player has reached, made on the emulator thread when the
    // flags, the place or the seen file change. A place not reached is never drawn or named here:
    // the Area tab says only that there are more places (no names, no count).
    void readReached(const MenuReader& r)
    {
        DexDb& db = Db();
        RouteDex* rd = host ? host->routeDex() : nullptr;
        if (!rd || !db.map.ok() || !r.nds) return;
        std::vector<u8> fl;
        rd->readFlags(r.nds, fl);
        if (reachedBuilt && fl == reachFlags && rd->zone() == reachZone && rd->visitedCount() == reachVisited && db.map.places().size() == reachedPlace.size())
            return;
        rd->addOurPlaces(db.map);   // (the generated dungeons: shown once reached, like the route Pokedex)
        std::vector<std::string> names(db.map.places().size());
        std::vector<bool> game(names.size(), false);
        for (size_t i = 0; i < names.size(); i++)
        {
            const UnovaMap::Place& pl = db.map.places()[i];
            if (pl.kind == UnovaMap::Hidden) continue;
            names[i] = rd->placeName(pl.zone);
            if (!names[i].empty()) game[i] = rd->gameRecord(pl.arriveFlag, names[i], fl);
        }
        int here = -1;
        reachedPlace = rd->reached(db.map, names, game, reachLastHere, here);
        reachedPlace.resize(names.size(), false);
        reachedNames.clear();
        for (size_t i = 0; i < names.size(); i++)
            if (reachedPlace[i] && !names[i].empty()) reachedNames.insert(QString::fromStdString(names[i]));
        reachFlags = fl; reachZone = rd->zone(); reachVisited = rd->visitedCount();
        reachedBuilt = true;
        redraw();
    }
    bool placeReached(const QString& place) const { return reachedNames.count(place) > 0; }
    // the areas the player may see named (reached), and whether there are others
    std::vector<Area> shownAreas(int species, int inSeason, bool& more) const
    {
        std::vector<Area> out;
        more = false;
        for (const Area& a : areasFor(species, inSeason))
        {
            if (placeReached(a.place)) out.push_back(a);
            else more = true;
        }
        return out;
    }
    struct Hits
    {
        QRectF panel, close, list, bar, sprite, searchBox;
        std::vector<std::pair<int, QRectF>> rows;
        std::vector<std::pair<QString, QRectF>> keys;   // every button / chip by its key
        qreal rowStep = 1;
    };
    // The page on the 1024 x 576 canvas (a phone: 1280 x 576): everything from the panel's corner
    struct Layout
    {
        const Canvas* c;
        qreal ox, oy, pw;   // the panel's corner in window pixels, its width in canvas units
        bool phone;
        QRectF panel, close, strip, hint;
        qreal left, x0, tabH, tabsRight;   // the left column's width, where the right part starts
        int rows;
        qreal E = 0, bodyH = 400;   // units of height past the 576 design; the body's height (400 + E)
        QRectF at(qreal x, qreal y, qreal w, qreal h) const { return QRectF(ox + c->u(x), oy + c->u(y), c->u(w), c->u(h)); }
    };
    Layout layout(const Canvas& c) const
    {
        Layout L;
        L.c = &c;
        L.phone = c.phone;
        const qreal cx = c.area.center().x() - c.u(c.phone ? 640 : 512), cy = c.top576();
        const qreal E = L.E = c.extraH();
        L.bodyH = 400 + E;
        L.pw = c.phone ? 1200 : 988;
        L.ox = cx + c.u(c.phone ? 64 : 18);
        L.oy = cy + c.u(c.phone ? 16 : 18);
        L.panel = L.at(0, 0, L.pw, (c.phone ? 544 : 540) + E);
        L.left = c.phone ? 330 : 300;
        L.x0 = 24 + L.left + 16;
        L.tabH = c.phone ? 46 : 40;
        L.rows = 7 + int(E / (400.0 / 7));   // (whole rows where they fit; the rest makes them taller)
        if (c.phone)
        {
            L.close = L.at(L.pw - 24 - 56, 12, 56, 52);
            L.strip = L.at(24, 484 + E, L.pw - 48, 44);
            L.tabsRight = L.pw - 24 - 56 - 12;
        }
        else
        {
            L.close = L.at(L.pw - 24 - 110, 480 + E, 110, 46);
            L.strip = L.at(24, 482 + E, L.pw - 48 - 110 - 12 - 250, 42);
            L.hint = L.at(L.pw - 24 - 110 - 12 - 244, 482 + E, 238, 42);
            L.tabsRight = L.pw - 24;
        }
        return L;
    }

    // ---- data ------------------------------------------------------------------------------------
    static bool bit(const std::array<u8, 256>& a, int species) { return species >= 1 && species <= 2048 && (a[(species - 1) >> 3] >> ((species - 1) & 7)) & 1; }
    static int countBits(const std::array<u8, 256>& a)
    {
        int n = 0;
        for (u8 b : a) n += __builtin_popcount(b);
        return n;
    }
    int numberOf(int species) const { return mode == Unova ? Db().regionalNo(species) : species; }
    bool matches(int sp) const
    {
        const DexDb& db = Db();
        for (int ty : searchTypes) if (db.type(sp, 0) != ty && db.type(sp, 1) != ty) return false;
        if (letter >= 0 && (sp >= int(db.letters.size()) || db.letters[sp] != letter)) return false;
        if (shape >= 0 && (sp >= int(db.shapes.size()) || db.shapes[sp] != shape)) return false;
        return true;
    }
    bool filtered() const { return !searchTypes.empty() || letter >= 0 || shape >= 0; }
    // The list: by number every row up to the last one seen (unseen ones as ?????, as the game's);
    // sorted or searched, only what has been seen.
    void rebuild()
    {
        const DexDb& db = Db();
        dirty = false;
        const int keep = selectedSpecies();
        std::vector<int> pool;   // the mode's species in number order
        if (mode == National) for (u16 sp : db.national) pool.push_back(sp);
        else
        {
            for (int sp = 1; sp <= db.count; sp++) if (db.regionalNo(sp) != NotRegional) pool.push_back(sp);
            std::stable_sort(pool.begin(), pool.end(), [&](int a, int b) { return db.regionalNo(a) < db.regionalNo(b); });
        }
        seenCount = caughtCount = 0;
        for (int sp : pool) { seenCount += bit(seen, sp); caughtCount += bit(caught, sp); }
        std::vector<int> listed;
        if (order == 0 && !filtered())
        {
            int last = -1;
            for (int i = 0; i < int(pool.size()); i++) if (bit(seen, pool[i])) last = i;
            listed.assign(pool.begin(), pool.begin() + (last + 1));
        }
        else
        {
            const std::set<int> in(pool.begin(), pool.end());
            std::vector<int> src;
            if (order == 0) src = pool;
            else if (order == 1) for (u16 sp : db.alpha) src.push_back(sp);
            else
            {
                // heavy 2, light 3, tall 0, short 1 of `sized`; species | form << 10: the species' own size only
                static const int which[6] = {0, 0, 2, 3, 0, 1};
                for (u16 v : db.sized[which[order]]) if ((v >> 10) == 0) src.push_back(v & 0x3FF);
            }
            for (int sp : src) if (in.count(sp) && bit(seen, sp) && matches(sp)) listed.push_back(sp);
        }
        rows.clear();
        for (int sp : listed) rows.push_back(Row{sp, numberOf(sp), bit(seen, sp), bit(caught, sp)});
        cursor = 0;
        for (int i = 0; i < int(rows.size()); i++) if (rows[i].species == keep) cursor = i;
        if (keep == 0)   // (first time: on the first Pokemon seen)
            for (int i = 0; i < int(rows.size()); i++) if (rows[i].seen) { cursor = i; break; }
        follow();
    }
    void setMode(Mode m) { if (m != mode) { mode = m; dirty = true; rebuild(); } }
    void resetSearch() { order = 0; searchTypes.clear(); letter = -1; shape = -1; dirty = true; }
    int selectedSpecies() const { return cursor >= 0 && cursor < int(rows.size()) ? rows[cursor].species : 0; }
    void follow()
    {
        sc.show(cursor);   // (the view moves only when the focus would leave it)
    }
    void redraw() { if (host) host->redraw(); }
    long long spriteStep() const { return clock.isValid() ? clock.elapsed() * 60 / 1000 : 0; }

    // ---- what the player does ----------------------------------------------------------------------
    void goBack(MenuHost& h)
    {
        if (searchOpen) { searchOpen = false; h.redraw(); return; }
        if (view == Entry) { view = List; showBack = false; h.redraw(); return; }
        h.answer(CmdDexBack);
    }
    void cry(MenuHost& h, int species)
    {
        if (species <= 0 || !bit(seen, species)) return;
        g_cryAsked++;
        g_cry = species;
        if (species > 649) message = QString("%1's cry isn't in this game yet.").arg(Db().name(species));
        h.redraw();
    }
    bool openEntry(MenuHost& h, int species)
    {
        if (species <= 0 || !bit(seen, species)) { message = "That Pokémon hasn't been seen yet."; h.redraw(); return false; }
        view = Entry;
        searchOpen = false;
        entrySpecies = species;
        showBack = false;
        lookNow = LookKey();
        formPage = 0;
        season = QDate::currentDate().month() % 4;
        if (look.species == species) defaultLook();
        else { lookWait = true; h.answer(CmdDexLook, u32(species)); }
        h.redraw();
        return true;
    }
    bool stepEntry(MenuHost& h, int by)
    {
        int at = -1;
        for (int i = 0; i < int(rows.size()); i++) if (rows[i].species == entrySpecies) at = i;
        for (int i = at + by; i >= 0 && i < int(rows.size()); i += by)
            if (rows[i].seen)
            {
                cursor = i;
                follow();
                const int keepTab = tab;
                openEntry(h, rows[i].species);
                tab = keepTab;
                return true;
            }
        return false;
    }
    // every look seen of the entry's species, in the game's order (forms, then sexes, then shiny)
    std::vector<LookKey> looksSeen() const
    {
        std::vector<LookKey> out;
        if (look.species != entrySpecies) return out;
        const DexDb& db = Db();
        for (int shiny = 0; shiny < 2; shiny++)
            for (int f = 0; f < look.formCount; f++)
            {
                if (!(look.forms[shiny] >> (look.perForm ? f : 0) & 1)) continue;
                for (int female = 0; female < 2; female++)
                {
                    if (!db.canBe(entrySpecies, female)) continue;
                    if (!look.perForm && !look.sex[female * 2 + shiny] && db.gender(entrySpecies) != 255) continue;
                    // (a form's own sprite: one look, the male one; a species that is only ever female,
                    // Wormadam, has its forms' looks as the female: 2026-12-03, its cloaks were never offered)
                    if (look.perForm && female && f > 0 && db.canBe(entrySpecies, false)) continue;
                    out.push_back(LookKey{f, female != 0, shiny != 0});
                }
            }
        return out;
    }
    void defaultLook()
    {
        const std::vector<LookKey> l = looksSeen();
        lookNow = l.empty() ? LookKey() : l[0];
    }
    void nextLook(int by)
    {
        const std::vector<LookKey> l = looksSeen();
        if (l.empty()) return;
        int at = 0;
        for (int i = 0; i < int(l.size()); i++) if (l[i].form == lookNow.form && l[i].female == lookNow.female && l[i].shiny == lookNow.shiny) at = i;
        lookNow = l[((at + by) % int(l.size()) + int(l.size())) % int(l.size())];
    }
    QString lookName(const LookKey& k) const
    {
        const DexDb& db = Db();
        QString s = look.formCount > 1 ? db.formName(entrySpecies, k.form) : db.name(entrySpecies);
        const int g = db.gender(entrySpecies);
        if (g != 255 && g != 0 && g != 254 && !(look.perForm && k.form > 0)) s += k.female ? " ♀" : " ♂";
        if (k.shiny) s += " ✦";
        return s;
    }
    QString entryText(int species) const
    {
        const DexDb& db = Db();
        QString s = DexDb::line(db.entries, db.index(species, lookNow.form));
        if (s.isEmpty()) s = DexDb::line(db.entries, species);
        return s.replace('\n', ' ').simplified();
    }
    // where the species is found in `season` (a file with one season is there all year); shaking
    // grass only once it is caught (the route Pokedex keeps those a surprise)
    std::vector<Area> areasFor(int species, int inSeason) const
    {
        const DexDb& db = Db();
        std::vector<Area> out;
        auto range = db.encounters.equal_range(species);
        for (auto it = range.first; it != range.second; ++it)
        {
            const Enc& e = it->second;
            auto fs = db.fileSeasons.find(e.file);
            const int seasons = fs != db.fileSeasons.end() ? fs->second : 1;
            if (e.season != (seasons > 1 ? inSeason : 0)) continue;
            if (e.method == "rustling_grass" && !bit(caught, species)) continue;
            auto fp = db.filePlaces.find(e.file);
            if (fp == db.filePlaces.end() || fp->second.isEmpty()) continue;
            Area a;
            a.place = fp->second[0];
            a.method = MethodName(e.method);
            a.lo = e.lo; a.hi = e.hi; a.chance = e.chance;
            bool dup = false;
            for (const Area& o : out) dup = dup || (o.place == a.place && o.method == a.method);
            if (!dup) out.push_back(a);
        }
        std::stable_sort(out.begin(), out.end(), [](const Area& a, const Area& b) { return a.place == b.place ? a.chance > b.chance : a.place < b.place; });
        return out;
    }
    QString stripText() const
    {
        const DexDb& db = Db();
        if (view == Entry)
        {
            if (tab == TabArea) return QString("%1 in %2.").arg(db.name(entrySpecies), SeasonNames[season]);
            if (tab == TabForms) return QString("%1: the looks you have seen.").arg(db.name(entrySpecies));
            return QString("%1. Tap the picture to hear its cry; hold it for its artists.").arg(db.name(entrySpecies));
        }
        if (rows.empty()) return filtered() || order ? QString("No Pokémon seen match that.") : QString("No Pokémon seen yet.");
        const Row* r = cursor >= 0 && cursor < int(rows.size()) ? &rows[cursor] : nullptr;
        if (!r || !r->seen) return QString("Not seen yet.");
        return QString("%1 · %2.").arg(db.name(r->species), r->caught ? "caught" : "seen");
    }

    // a tap / a control-port key on a button or chip
    void tap(MenuHost& h, const QString& key)
    {
        if (key == "unova") { setMode(Unova); h.redraw(); }
        else if (key == "national") { if (national) setMode(National); h.redraw(); }
        else if (key == "search") { searchOpen = !searchOpen; searchFocus = QString("order:%1").arg(order); h.redraw(); }
        else if (key == "open") openEntry(h, selectedSpecies());
        else if (key == "cry") cry(h, view == Entry ? entrySpecies : selectedSpecies());
        else if (key == "up") stepEntry(h, -1);
        else if (key == "down") stepEntry(h, +1);
        else if (key == "find") { tab = TabArea; h.redraw(); }
        else if (key == "flip") { showBack = !showBack; h.redraw(); }
        else if (key == "male" || key == "female" || key == "shiny")
        {
            LookKey k = lookNow;
            if (key == "shiny") k.shiny = !k.shiny;
            else k.female = key == "female";
            for (const LookKey& s : looksSeen())
                if (s.form == k.form && s.female == k.female && s.shiny == k.shiny) lookNow = k;
            h.redraw();
        }
        else if (key == "reset") { resetSearch(); rebuild(); h.redraw(); }
        else if (key == "show") { searchOpen = false; h.redraw(); }
        else if (key.startsWith("tab:")) { tab = std::clamp(key.mid(4).toInt(), 0, 3); h.redraw(); }
        else if (key.startsWith("season:")) { season = std::clamp(key.mid(7).toInt(), 0, 3); h.redraw(); }
        else if (key.startsWith("look:"))
        {
            const std::vector<LookKey> l = looksSeen();
            const int i = key.mid(5).toInt();
            if (i >= 0 && i < int(l.size())) lookNow = l[i];
            h.redraw();
        }
        else if (key == "lookpage") { formPage++; h.redraw(); }
        else if (key.startsWith("order:")) { order = std::clamp(key.mid(6).toInt(), 0, 5); rebuild(); h.redraw(); }
        else if (key.startsWith("type:"))
        {
            const int ty = key.mid(5).toInt();
            auto it = std::find(searchTypes.begin(), searchTypes.end(), ty);
            if (it != searchTypes.end()) searchTypes.erase(it);
            else { if (searchTypes.size() >= 2) searchTypes.erase(searchTypes.begin()); searchTypes.push_back(ty); }
            rebuild();
            h.redraw();
        }
        else if (key.startsWith("letter:")) { const int v = key.mid(7).toInt(); letter = letter == v ? -1 : v; rebuild(); h.redraw(); }
        else if (key.startsWith("shape:")) { const int v = key.mid(6).toInt(); shape = shape == v ? -1 : v; rebuild(); h.redraw(); }
    }

    void padEntry(MenuHost& h, const MenuPad& p)
    {
        if (p.b) { goBack(h); return; }
        if (p.dx) { tab = ((tab + p.dx) % 4 + 4) % 4; h.redraw(); }
        if (p.dy) { if (!stepEntry(h, p.dy)) h.redraw(); return; }
        if (p.y) cry(h, entrySpecies);
        if (p.select || p.x) { showBack = !showBack; h.redraw(); }
        if (p.l || p.r)
        {
            if (tab == TabArea) season = ((season + (p.r ? 1 : -1)) % 4 + 4) % 4;
            else nextLook(p.r ? 1 : -1);
            h.redraw();
        }
        if (p.a)
        {
            if (tab == TabCry) cry(h, entrySpecies);
            else if (tab == TabArea) season = (season + 1) % 4;
            else nextLook(1);
            h.redraw();
        }
    }
    // the search panel: the focus walks its chips by where they were drawn
    void padSearch(MenuHost& h, const MenuPad& p)
    {
        if (p.b || p.x) { searchOpen = false; h.redraw(); return; }
        if (p.dx || p.dy)
        {
            QRectF from;
            std::vector<std::pair<QString, QRectF>> chips;
            for (const auto& [key, r] : lastHits.keys)
                if (lastHits.searchBox.contains(r.center()))
                {
                    chips.emplace_back(key, r);
                    if (key == searchFocus) from = r;
                }
            if (chips.empty()) return;
            if (from.isEmpty()) { searchFocus = chips[0].first; h.redraw(); return; }
            qreal best = 1e18;
            for (const auto& [key, r] : chips)
            {
                const qreal ax = r.center().x() - from.center().x(), ay = r.center().y() - from.center().y();
                const qreal along = p.dx ? ax * p.dx : ay * p.dy, across = std::abs(p.dx ? ay : ax);
                if (along < 1) continue;
                // (a row's neighbour before another row's: across counts double; same row first)
                const qreal cost = along + across * (p.dx ? 6 : 2);
                if (cost < best) { best = cost; searchFocus = key; }
            }
            h.redraw();
        }
        if (p.a) { const QString key = searchFocus; tap(h, key); }
    }

    // ---- drawing helpers ---------------------------------------------------------------------------
    static QPainterPath rounded(const QRectF& r, qreal rad)
    {
        QPainterPath path;
        path.addRoundedRect(r, rad, rad);
        return path;
    }
    void card(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal rad = 14)
    {
        const QPainterPath path = rounded(r, c.u(rad));
        p.fillPath(path, t.surfaceBand);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    // a button: primary = the player's fill; selected = the travelling selection round it
    void button(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, bool primary, bool selected,
                bool flat = false, qreal font = 15, bool enabled = true)
    {
        p.save();
        const qreal rad = c.u(12);
        const QPainterPath path = rounded(r, rad);
        p.fillPath(rounded(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3)), t.edge);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        QColor rim = t.frame.lighter(135);
        if (primary && enabled) { g = MenuStyle::SelectionFill(r, t); rim = t.accent(AccentPokedex); }
        else if (flat) { g.setColorAt(0, t.surfaceRaised); g.setColorAt(1, t.surfaceBand); rim = t.frame; }
        else { g.setColorAt(0, t.surfaceHigh); g.setColorAt(1, t.surfaceRaised); }
        p.fillPath(path, g);
        if (selected) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
        else { p.setPen(QPen(rim, std::max<qreal>(1, c.u(flat ? 2 : 3)))); p.setBrush(Qt::NoBrush); p.drawPath(path); }
        Font(p, c, font);
        Text(p, r, Qt::AlignCenter, label, enabled ? t.text : t.textDim);
        p.restore();
    }
    // a tab / chip: the chosen one is white with the Pokedex's accent along its bottom
    void chip(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, bool chosen, bool focused,
              qreal font = 14, bool enabled = true, const QColor& fill = QColor())
    {
        p.save();
        const qreal rad = c.u(10);
        const QPainterPath path = rounded(r, rad);
        if (chosen && !fill.isValid())
        {
            p.fillPath(path, MenuStyle::White);
            p.save();
            p.setClipPath(path);
            p.fillRect(QRectF(r.left(), r.bottom() - c.u(4), r.width(), c.u(4)), t.accent(AccentPokedex));
            p.restore();
        }
        else p.fillPath(path, fill.isValid() ? fill : t.surfaceRaised);
        if (focused) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
        else
        {
            p.setPen(QPen(chosen && fill.isValid() ? MenuStyle::White : t.frame, std::max<qreal>(1, c.u(chosen && fill.isValid() ? 3 : 2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        Font(p, c, font);
        const QColor ink = fill.isValid() ? MenuStyle::White : chosen ? QColor(0x1a, 0x1c, 0x25) : enabled ? t.text : t.textDim;
        Text(p, chosen && !fill.isValid() ? r.adjusted(0, 0, 0, -c.u(3)) : r, Qt::AlignCenter, label, ink);
        p.restore();
    }
    void status(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, bool isCaught)
    {
        const QColor col = isCaught ? Duo::Green : t.textDim;
        QColor fill = col;
        fill.setAlpha(46);
        p.fillPath(rounded(r, r.height() / 2), fill);
        Font(p, c, 9);
        Text(p, r, Qt::AlignCenter, isCaught ? "CAUGHT" : "SEEN", col);
    }
    // the game's type icons, left to right from `at`; returns the right edge
    qreal types(QPainter& p, const Canvas& c, const QRectF& row, int species)
    {
        DexDb& db = Db();
        qreal x = row.left();
        const int a = db.type(species, 0), b = db.type(species, 1);
        for (int k = 0; k < (a == b ? 1 : 2); k++)
        {
            const QRectF box(x, row.top(), row.height() * 2, row.height());
            MenuIcons::Draw(p, box, db.typeIcon(k ? b : a));
            x += box.width() + c.u(6);
        }
        return x;
    }
    // the species' sprite for the look asked (rendered once per look, kept while it shows)
    void spriteFor(int species, int form, bool female, bool shiny)
    {
        if (species == spriteSpecies && form == spriteForm && female == spriteFemale && shiny == spriteShiny) return;
        spriteSpecies = species;
        spriteForm = form;
        spriteFemale = female;
        spriteShiny = shiny;
        front = back = PokeSprite::Anim();
        if (species > 0) Db().sprites.render(species, form, female, shiny, false, front, back);
        shownStep = -2;
    }
    // the sprite standing on the bottom of `area`, pixel-sharp (as the summary card's)
    void paintSprite(QPainter& p, const Canvas& c, const QRectF& area, int species, bool seenIt)
    {
        if (!seenIt)
        {
            Font(p, c, 40);
            Text(p, area, Qt::AlignCenter, "?", host->theme().textDim);
            return;
        }
        const PokeSprite::Anim* a = showBack && back.ok ? &back : &front;
        if (!a->ok || a->frames.empty())
        {
            const QImage& ic = Db().monIcon(species);
            if (!ic.isNull()) MenuIcons::DrawCentred(p, area.center(), std::max(1, int(c.u(3) * DeviceScale(p))), ic, QRect(0, 0, 32, 32));
            return;
        }
        QRect box = front.box;
        if (back.ok) box = box.united(back.box);
        const qreal d = DeviceScale(p);
        qreal k = std::min({area.width() / box.width(), (area.height() - c.u(16)) / box.height(), c.u(2.6)});
        if (k * d >= 2) k = std::floor(k * d) / d;
        const qreal cx = std::round((area.center().x() - (box.x() + box.width() / 2.0) * k) * d) / d;
        // (standing a little under the middle: the room left over is shared 62 / 38 above / below)
        const qreal spare = std::max<qreal>(0, area.height() - c.u(10) - box.height() * k);
        const qreal feet = std::round((area.bottom() - c.u(10) - spare * 0.38 - (box.y() + box.height()) * k) * d) / d;
        const qreal mid = cx + (box.x() + box.width() / 2.0) * k;
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 70));
        const qreal w = std::max(c.u(24), box.width() * k * 0.62);
        p.drawEllipse(QPointF(mid, feet - c.u(2)), w / 2, w * 0.11);
        const QImage& img = a->frames[std::clamp(a->frameAt(spriteStep()), 0, int(a->frames.size()) - 1)];
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(QRectF(cx + a->box.x() * k, feet + a->box.y() * k, a->box.width() * k, a->box.height() * k), img);
        p.restore();
    }
    void tabs(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits, const std::vector<std::pair<QString, QString>>& items,
              const QString& chosen, const std::vector<qreal>& widths)
    {
        qreal x = L.tabsRight;
        for (int i = int(items.size()) - 1; i >= 0; i--)
        {
            x -= widths[i];
            const QRectF r = L.at(x, 16, widths[i], L.tabH);
            chip(p, c, t, r, items[i].second, items[i].first == chosen, false, c.phone ? 15 : 14);
            hits.keys.emplace_back(items[i].first, r);
            x -= 8;
        }
    }

    // ---- the list ----------------------------------------------------------------------------------
    void paintList(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
    {
        DexDb& db = Db();
        Font(p, c, 24);
        Text(p, L.at(24, 16, 160, L.tabH), Qt::AlignLeft | Qt::AlignVCenter, "Pokédex", t.accent(AccentPokedex));
        Font(p, c, 12);
        Text(p, L.at(150, 16, 260, L.tabH), Qt::AlignLeft | Qt::AlignVCenter,
             QString("Seen %1 · Caught %2").arg(seenCount).arg(caughtCount), t.textDim);
        std::vector<std::pair<QString, QString>> items{{"unova", "Unova"}};
        std::vector<qreal> widths{96};
        if (national) { items.emplace_back("national", "National"); widths.push_back(110); }
        QString searchLabel = "Search";
        if (order || filtered()) searchLabel = QString("Search · %1").arg(OrderNames[order]);
        items.emplace_back("search", searchLabel);
        widths.push_back(order || filtered() ? 150 : 100);
        tabs(p, c, t, L, hits, items, mode == National ? "national" : "unova", widths);

        // the selected one, on the left
        const QRectF pv = L.at(24, 68, L.left, L.bodyH);
        card(p, c, t, pv);
        const Row* row = cursor >= 0 && cursor < int(rows.size()) ? &rows[cursor] : nullptr;
        const QRectF sbox = QRectF(pv.left() + c.u(16), pv.top() + c.u(42), pv.width() - c.u(32), c.u(170 + L.E));   // (the extra height: a bigger picture)
        const qreal dy = c.u(L.E);   // (what's under the picture moves down with it)
        p.fillPath(rounded(sbox, c.u(12)), t.surface);
        if (row)
        {
            Font(p, c, 14);
            Text(p, QRectF(pv.left() + c.u(16), pv.top() + c.u(10), c.u(120), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter,
                 QString("#%1").arg(row->number, 3, 10, QChar('0')), t.textDim);
            if (row->seen) status(p, c, t, QRectF(pv.right() - c.u(16 + 74), pv.top() + c.u(12), c.u(74), c.u(22)), row->caught);
            spriteFor(row->seen ? row->species : 0, 0, row->seen && !db.canBe(row->species, false), false);
            paintSprite(p, c, sbox, row->species, row->seen);
            if (row->seen) hits.sprite = sbox;
            Font(p, c, 22);
            Text(p, QRectF(pv.left() + c.u(16), pv.top() + dy + c.u(218), pv.width() - c.u(32), c.u(32)), Qt::AlignLeft | Qt::AlignVCenter,
                 row->seen ? db.name(row->species) : QString("?????"), t.text);
            Font(p, c, 12);
            Text(p, QRectF(pv.left() + c.u(16), pv.top() + dy + c.u(250), pv.width() - c.u(32), c.u(22)), Qt::AlignLeft | Qt::AlignVCenter,
                 row->caught ? DexDb::line(db.categories, row->species) : QString("????? Pokémon"), t.textDim);
            if (row->seen) types(p, c, QRectF(pv.left() + c.u(16), pv.top() + dy + c.u(278), pv.width() - c.u(32), c.u(22)), row->species);
            Font(p, c, 12);
            Text(p, QRectF(pv.left() + c.u(16), pv.top() + dy + c.u(308), pv.width() - c.u(32), c.u(22)), Qt::AlignLeft | Qt::AlignVCenter,
                 QString("HT %1   WT %2").arg(row->caught ? DexDb::line(db.heights, row->species) : QString("?????"),
                                              row->caught ? DexDb::line(db.weights, row->species) : QString("?????")), t.textDim);
        }
        const QRectF openR = QRectF(pv.left() + c.u(16), pv.bottom() - c.u(16 + 46), (pv.width() - c.u(32 + 8)) * 0.62, c.u(46));
        const QRectF cryR = QRectF(openR.right() + c.u(8), openR.top(), pv.right() - c.u(16) - openR.right() - c.u(8), c.u(46));
        const bool can = row && row->seen;
        button(p, c, t, openR, "Open entry", true, false, false, 15, can);
        button(p, c, t, cryR, "♪ Cry", false, false, false, 15, can);
        hits.keys.emplace_back("open", openR);
        hits.keys.emplace_back("cry", cryR);

        // the list
        const qreal lw = L.pw - L.x0 - 24 - 22;
        const qreal step = L.bodyH / L.rows;
        hits.list = L.at(L.x0, 68, lw, L.bodyH);
        hits.rowStep = c.u(step);
        lastRows = L.rows;
        const int n = int(rows.size());
        if (n == 0)
        {
            Font(p, c, 14);
            Text(p, hits.list, Qt::AlignCenter, stripText(), t.textDim);
        }
        sc.layout(c.u(step), L.rows, n);
        sc.step();
        p.save();
        p.setClipRect(hits.list.adjusted(-c.u(4), 0, c.u(4), 0));   // (rows half scrolled out are cut at the list's edges)
        for (int k = 0; k < sc.drawCount() && sc.top() + k < n; k++)
        {
            const int i = sc.top() + k;
            const Row& r = rows[i];
            const QRectF rr = L.at(L.x0, 68 + step * k, lw, step - 7).translated(0, -sc.offsetPx());
            const bool sel = i == cursor && !searchOpen;
            MenuStyle::Tile(p, c, rr, c.u(12), t, r.seen, sel);
            // the mark: a ball = caught, a ring = seen, faint = not seen
            const QPointF mc(rr.left() + c.u(26), rr.center().y());
            const qreal mr = c.u(9);
            p.save();
            if (r.caught)
            {
                QPainterPath ball;
                ball.addEllipse(mc, mr, mr);
                p.setClipPath(ball);
                p.fillRect(QRectF(mc.x() - mr, mc.y() - mr, 2 * mr, mr), t.accent(AccentPokedex));
                p.fillRect(QRectF(mc.x() - mr, mc.y(), 2 * mr, mr), MenuStyle::White);
                p.setClipping(false);
                p.setPen(QPen(QColor(0x1a, 0x1c, 0x25), std::max<qreal>(1, c.u(2))));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(mc, mr, mr);
                p.drawLine(QPointF(mc.x() - mr, mc.y()), QPointF(mc.x() + mr, mc.y()));
            }
            else
            {
                p.setPen(QPen(r.seen ? MenuStyle::Grey : t.frame, std::max<qreal>(1, c.u(2))));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(mc, mr, mr);
            }
            p.restore();
            Font(p, c, 14);
            Text(p, QRectF(rr.left() + c.u(46), rr.top(), c.u(56), rr.height()), Qt::AlignLeft | Qt::AlignVCenter,
                 QString("#%1").arg(r.number, 3, 10, QChar('0')), t.textDim);
            if (r.seen)
            {
                const QImage& ic = db.monIcon(r.species);
                if (!ic.isNull())
                    MenuIcons::DrawCentred(p, QPointF(rr.left() + c.u(124), rr.center().y()), std::max(1, int(c.u(1.25) * DeviceScale(p))), ic, QRect(0, 0, 32, 32));
            }
            Font(p, c, 17);
            Text(p, QRectF(rr.left() + c.u(156), rr.top(), rr.width() - c.u(156 + 150), rr.height()), Qt::AlignLeft | Qt::AlignVCenter,
                 r.seen ? db.name(r.species) : QString("?????"), r.seen ? t.text : t.textDim);
            if (r.seen)
            {
                const int a = db.type(r.species, 0), b = db.type(r.species, 1);
                const qreal th = c.u(18), tw = th * 2;
                qreal x = rr.right() - c.u(14) - tw;
                if (a != b) { MenuIcons::Draw(p, QRectF(x, rr.center().y() - th / 2, tw, th), db.typeIcon(b)); x -= tw + c.u(6); }
                MenuIcons::Draw(p, QRectF(x, rr.center().y() - th / 2, tw, th), db.typeIcon(a));
            }
            hits.rows.emplace_back(i, rr.intersected(hits.list));
        }
        p.restore();
        // the bar: where the window is in the list (drag / tap to jump)
        const QRectF bar = L.at(L.pw - 24 - 12, 68, 12, L.bodyH - 7);
        hits.bar = bar.adjusted(-c.u(12), 0, c.u(12), 0);
        p.fillPath(rounded(bar, c.u(6)), t.surfaceBand);
        const QRectF thumb = sc.thumb(bar, c.u(28));
        if (!thumb.isEmpty()) p.fillPath(rounded(thumb, c.u(6)), MenuStyle::Grey2);
    }

    // ---- the search panel ----------------------------------------------------------------------------
    void paintSearch(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
    {
        DexDb& db = Db();
        // (a phone's chips are 44 tall: a wider panel with more chips to a row)
        const qreal w = c.phone ? 720 : 500, ph = (c.phone ? 544 : 540) + L.E;
        const int typeCols = c.phone ? 9 : 6, shapeCols = c.phone ? 7 : 5;
        const qreal ch = c.phone ? 44 : 34, th = c.phone ? 44 : 30, lh = c.phone ? 44 : 30, sh = c.phone ? 44 : 28;
        const qreal gap = c.phone ? 5 : 6, lab = c.phone ? 16 : 18;
        const QRectF box = L.at(L.pw - w, 0, w, ph);
        p.fillRect(L.panel.adjusted(0, 0, -box.width(), 0), QColor(10, 12, 18, 120));
        MenuStyle::Panel(p, c, box, t);
        hits.searchBox = box;
        const qreal x = L.pw - w + 22, iw = w - 44;
        auto put = [&](const QString& key, const QRectF& r, const QString& label, bool chosen, qreal font, const QColor& fill = QColor()) {
            chip(p, c, t, r, label, chosen, key == searchFocus, font, true, fill);
            hits.keys.emplace_back(key, r);
        };
        auto label = [&](qreal y, const QString& s) {
            Font(p, c, 10);
            Text(p, L.at(x, y, iw, lab), Qt::AlignLeft | Qt::AlignVCenter, s, t.textDim);
        };
        auto cell = [&](int i, int cols, qreal y, qreal h) {
            return L.at(x + (i % cols) * (iw + gap) / cols, y + (i / cols) * (h + gap), (iw + gap) / cols - gap, h);
        };
        Font(p, c, 22);
        Text(p, L.at(x, 10, 140, 34), Qt::AlignLeft | Qt::AlignVCenter, "Search", t.accent(AccentPokedex));
        Font(p, c, 12);
        Text(p, L.at(x + 110, 10, iw - 110, 34), Qt::AlignLeft | Qt::AlignVCenter, QString("%1 match").arg(rows.size()), t.textDim);
        qreal y = c.phone ? 44 : 52;
        label(y, "ORDER");
        y += lab;
        for (int i = 0; i < 6; i++) put(QString("order:%1").arg(i), cell(i, 6, y, ch), OrderNames[i], order == i, 12);
        y += ch + gap + 2;
        label(y, "TYPE (ANY TWO)");
        y += lab;
        static const char* fallback[TypeCount] = {"Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
                                                  "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy"};
        for (int i = 0; i < TypeCount; i++)
        {
            const bool on = std::find(searchTypes.begin(), searchTypes.end(), i) != searchTypes.end();
            auto it = db.typeName.find(i);
            QColor fill = TypeColour(i);
            if (!on && !searchTypes.empty()) fill = fill.darker(190);
            put(QString("type:%1").arg(i), cell(i, typeCols, y, th), (it != db.typeName.end() ? it->second : QString(fallback[i])).toUpper(), on, 9, fill);
        }
        y += ((TypeCount + typeCols - 1) / typeCols) * (th + gap) + 2;
        label(y, "NAME STARTS WITH");
        y += lab;
        for (int i = 0; i < 26; i++) put(QString("letter:%1").arg(i), cell(i, 13, y, lh), QString(QChar('A' + i)), letter == i, 12);
        y += 2 * (lh + gap) + 2;
        label(y, "SHAPE");
        y += lab;
        for (int i = 0; i < ShapeCount; i++) put(QString("shape:%1").arg(i), cell(i, shapeCols, y, sh), ShapeNames[i], shape == i, 8);
        const qreal by = ph - (c.phone ? 12 : 18) - 46;
        const QRectF resetR = L.at(x, by, 130, 46), showR = L.at(x + 142, by, iw - 142, 46);
        button(p, c, t, resetR, "Reset", false, searchFocus == "reset");
        button(p, c, t, showR, QString("Show %1").arg(rows.size()), true, searchFocus == "show");
        hits.keys.emplace_back("reset", resetR);
        hits.keys.emplace_back("show", showR);
    }

    // ---- an entry ------------------------------------------------------------------------------------
    void paintEntry(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
    {
        DexDb& db = Db();
        const int sp = entrySpecies;
        const bool isCaught = bit(caught, sp);
        Font(p, c, 24);
        const QString name = db.name(sp);
        Text(p, L.at(24, 16, 300, L.tabH), Qt::AlignLeft | Qt::AlignVCenter, name, t.accent(AccentPokedex));
        const qreal nameW = p.fontMetrics().horizontalAdvance(name) / c.k;
        Font(p, c, 12);
        Text(p, L.at(24 + nameW + 14, 16, 200, L.tabH), Qt::AlignLeft | Qt::AlignVCenter,
             QString("Pokédex · #%1").arg(numberOf(sp), 3, 10, QChar('0')), t.textDim);
        std::vector<std::pair<QString, QString>> items;
        std::vector<qreal> widths;
        for (int i = 0; i < 4; i++) { items.emplace_back(QString("tab:%1").arg(i), TabNames[i]); widths.push_back(c.phone ? 96 : 88); }
        items.emplace_back("up", "▲");
        items.emplace_back("down", "▼");
        widths.push_back(48);
        widths.push_back(48);
        tabs(p, c, t, L, hits, items, QString("tab:%1").arg(tab), widths);

        // the picture, its look and its credits
        const QRectF sbox = L.at(24, 68, L.left, 286 + L.E);   // (the extra height: a bigger picture)
        card(p, c, t, sbox);
        spriteFor(sp, lookNow.form, lookNow.female, lookNow.shiny);
        paintSprite(p, c, sbox.adjusted(c.u(8), c.u(8), -c.u(8), -c.u(4)), sp, true);
        hits.sprite = sbox;
        const std::vector<LookKey> seenLooks = looksSeen();
        auto has = [&](bool female, bool shiny) {
            for (const LookKey& k : seenLooks) if (k.form == lookNow.form && k.female == female && k.shiny == shiny) return true;
            return false;
        };
        const qreal bw = (L.left - 18) / 4;
        struct Toggle { const char* key; QString label; bool chosen, enabled; };
        const int g = db.gender(sp);
        const Toggle toggles[4] = {
            {"male", g == 255 ? "–" : "♂", !lookNow.female && g != 255, has(false, lookNow.shiny) && g != 255},
            {"female", "♀", lookNow.female, has(true, lookNow.shiny)},
            {"shiny", "✦", lookNow.shiny, has(lookNow.female, !lookNow.shiny)},
            {"flip", showBack ? "Front" : "Back", showBack, back.ok},
        };
        for (int i = 0; i < 4; i++)
        {
            const QRectF r = L.at(24 + i * (bw + 6), 362 + L.E, bw, 46);
            chip(p, c, t, r, toggles[i].label, toggles[i].chosen, false, i == 3 ? 12 : 16, toggles[i].enabled);
            if (toggles[i].enabled || toggles[i].chosen) hits.keys.emplace_back(toggles[i].key, r);
        }
        const QRectF cr = L.at(24, 416 + L.E, L.left, 52);
        card(p, c, t, cr, 12);
        Font(p, c, 9);
        Text(p, cr.adjusted(c.u(12), c.u(5), -c.u(10), 0), Qt::AlignLeft | Qt::AlignTop, "SPRITE", t.textDim);
        Font(p, c, 10);
        Text(p, cr.adjusted(c.u(12), c.u(18), -c.u(10), -c.u(3)), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
             SpriteCredits::PokedexLine(sp, lookNow.form), t.text);

        const QRectF area = L.at(L.x0, 68, L.pw - L.x0 - 24, L.bodyH);
        if (tab == TabInfo) paintInfo(p, c, t, area, hits, isCaught);
        else if (tab == TabArea) paintArea(p, c, t, area, hits);
        else if (tab == TabForms) paintForms(p, c, t, area, hits, seenLooks);
        else paintCry(p, c, t, area, hits);
    }

    void paintInfo(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits, bool isCaught)
    {
        DexDb& db = Db();
        const int sp = entrySpecies, idx = db.index(sp, lookNow.form);
        Font(p, c, 16);
        Text(p, QRectF(a.left(), a.top(), c.u(70), c.u(40)), Qt::AlignLeft | Qt::AlignVCenter, QString("#%1").arg(numberOf(sp), 3, 10, QChar('0')), t.textDim);
        Font(p, c, 26);
        const QString nm = look.formCount > 1 && lookNow.form > 0 ? db.formName(sp, lookNow.form) : db.name(sp);
        Text(p, QRectF(a.left() + c.u(64), a.top(), a.width() - c.u(64 + 90), c.u(40)), Qt::AlignLeft | Qt::AlignVCenter, nm, t.text);
        status(p, c, t, QRectF(a.right() - c.u(80), a.top() + c.u(9), c.u(80), c.u(22)), isCaught);
        const qreal tx = types(p, c, QRectF(a.left(), a.top() + c.u(46), a.width(), c.u(24)), sp);
        Font(p, c, 13);
        Text(p, QRectF(tx + c.u(8), a.top() + c.u(46), a.right() - tx - c.u(8), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter,
             isCaught ? DexDb::line(db.categories, sp) : QString("????? Pokémon"), t.textDim);
        // three facts
        const qreal fw = (a.width() - c.u(20)) / 3;
        QString looks;
        const int g = db.gender(sp);
        if (g == 255) looks = look.forms[0] ? "✓" : "–";
        else looks = QString("♂ %1 · ♀ %2").arg(look.species == sp && look.sex[0] ? "✓" : "–", look.species == sp && look.sex[2] ? "✓" : "–");
        if (look.species == sp && (look.forms[1] || look.sex[1] || look.sex[3])) looks += " · ✦";
        const QString facts[3][2] = {{"HEIGHT", isCaught ? DexDb::line(db.heights, idx) : QString("?????")},
                                     {"WEIGHT", isCaught ? DexDb::line(db.weights, idx) : QString("?????")},
                                     {"SEEN", looks}};
        for (int i = 0; i < 3; i++)
        {
            const QRectF r(a.left() + i * (fw + c.u(10)), a.top() + c.u(80), fw, c.u(66));
            card(p, c, t, r, 12);
            Font(p, c, 9);
            Text(p, r.adjusted(c.u(14), c.u(9), 0, 0), Qt::AlignLeft | Qt::AlignTop, facts[i][0], t.textDim);
            Font(p, c, 16);
            Text(p, r.adjusted(c.u(14), c.u(24), -c.u(8), -c.u(6)), Qt::AlignLeft | Qt::AlignVCenter, facts[i][1], t.text);
        }
        // the entry
        const QRectF er(a.left(), a.top() + c.u(156), a.width(), a.height() - c.u(156 + 58));
        card(p, c, t, er);
        Font(p, c, 9);
        Text(p, er.adjusted(c.u(16), c.u(12), 0, 0), Qt::AlignLeft | Qt::AlignTop, "ENTRY", t.textDim);
        Font(p, c, 15);
        Text(p, er.adjusted(c.u(16), c.u(34), -c.u(16), -c.u(10)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
             isCaught ? (entryText(sp).isEmpty() ? QString("—") : entryText(sp)) : QString("Catch it to fill in this entry."),
             isCaught ? t.text : t.textDim);
        const QRectF cryR(a.left(), a.bottom() - c.u(48), c.u(150), c.u(46));
        const QRectF findR(cryR.right() + c.u(10), cryR.top(), c.u(210), c.u(46));
        button(p, c, t, cryR, "♪ Play cry", true, false);
        button(p, c, t, findR, "Where to find it →", false, false);
        hits.keys.emplace_back("cry", cryR);
        hits.keys.emplace_back("find", findR);
    }

    // Area: by season, the places and how (the route Pokedex's data), and the region with those
    // places lit (UnovaMap.h, the route Pokedex page's component), under the same fog as the route
    // Pokedex and the Town Map: only places reached are drawn or named, the view starts zoomed on
    // them; our generated dungeons sit on the map by their entrances (RouteDex::addOurPlaces).
    std::vector<UnovaMap::Mark> areaMarks(const std::vector<Area>& areas) const
    {
        const DexDb& db = Db();
        std::vector<UnovaMap::Mark> marks(db.map.places().size());
        for (size_t i = 0; i < marks.size(); i++)
        {
            const UnovaMap::Place& pl = db.map.places()[i];
            auto z = db.zoneName.find(pl.zone);
            // (a place not reached yet isn't drawn at all: the fog of war, RouteDex::reached)
            marks[i].hidden = pl.kind == UnovaMap::Hidden || z == db.zoneName.end() || i >= reachedPlace.size() || !reachedPlace[i];
            if (marks[i].hidden) continue;
            if (pl.ours) marks[i].dungeon = PlaceBanner::DungeonAccent(pl.zone);
            for (const Area& a : areas) marks[i].seen = marks[i].seen || a.place == z->second;
        }
        return marks;
    }
    bool paintAreaMap(QPainter& p, const Canvas& c, const Theme& t, const QRectF& box, const std::vector<Area>& areas)
    {
        DexDb& db = Db();
        if (!db.map.ok()) return false;
        auto mix = [](const QColor& a, const QColor& b, qreal f) {
            return QColor(int(a.red() + (b.red() - a.red()) * f), int(a.green() + (b.green() - a.green()) * f), int(a.blue() + (b.blue() - a.blue()) * f));
        };
        UnovaMap::Colours col;
        col.sea = t.edge;
        col.land = t.surfaceRaised;
        col.coast = t.frame;
        col.dim = mix(t.frame, t.surfaceHigh, 0.35);
        col.dimEdge = mix(t.frame, t.textDim, 0.35);
        col.lit = t.accent(AccentPokedex);
        col.litEdge = MenuStyle::White;
        col.dungeon = t.accent(AccentPokedex);
        col.you = t.you; col.youLight = t.youLight; col.youDark = t.youDark;
        // the fog over what hasn't been reached (as the route Pokedex's map)
        col.fog = mix(col.land, col.sea, 0.62);
        col.fogCoast = mix(col.coast, col.sea, 0.6);
        col.fogSea = mix(col.sea, QColor(0, 0, 0), 0.3);
        const std::vector<UnovaMap::Mark> marks = areaMarks(areas);
        UnovaMap::View view;
        view.closeUp = true;               // (starts zoomed on the places reached)
        view.area = db.map.reachedArea(marks);
        for (size_t i = 0; i < marks.size(); i++) if (marks[i].seen) { view.focus = int(i); break; }
        view.fog = true;
        p.save();
        p.fillPath(rounded(box, c.u(12)), col.sea);
        p.setClipPath(rounded(box, c.u(12)));
        db.map.paint(p, box, view, marks, col);
        p.restore();
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(rounded(box, c.u(12)));
        return true;
    }
    void paintArea(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits)
    {
        const qreal sw = (a.width() - c.u(18)) / 4;
        for (int i = 0; i < 4; i++)
        {
            const QRectF r(a.left() + i * (sw + c.u(6)), a.top(), sw, c.u(c.phone ? 46 : 40));
            chip(p, c, t, r, SeasonNames[i], season == i, false, 13);
            hits.keys.emplace_back(QString("season:%1").arg(i), r);
        }
        bool more = false;   // (found in places not reached yet: one line, no names, no count)
        const std::vector<Area> areas = shownAreas(entrySpecies, season, more);
        QRectF body(a.left(), a.top() + c.u(54), a.width(), a.height() - c.u(54));
        // the region on the left (its places lit), the list beside it; no map in this ROM: the list alone
        const QRectF mapBox(body.left(), body.top(), body.width() * 0.6, body.height());
        const bool withMap = paintAreaMap(p, c, t, mapBox, areas);
        if (withMap) body.setLeft(mapBox.right() + c.u(10));
        const QString moreLine = "Also found in places you haven't been yet";
        if (areas.empty())
        {
            card(p, c, t, body);
            Font(p, c, withMap ? 13 : 16);
            Text(p, body.adjusted(c.u(10), 0, -c.u(10), 0), Qt::AlignCenter | Qt::TextWordWrap,
                 more ? "Found only in places you haven't been yet" : "Area unknown", t.textDim);
            return;
        }
        const int fullRows = 7;
        const int maxRows = more ? fullRows - 1 : fullRows;
        if (more)
        {
            // the last row says there's more, nothing about where
            const qreal step0 = body.height() / fullRows;
            const QRectF r(body.left(), body.bottom() - step0 + c.u(6), body.width(), step0 - c.u(6));
            Font(p, c, withMap ? 10 : 12);
            Text(p, r.adjusted(c.u(8), 0, -c.u(8), 0), Qt::AlignCenter | Qt::TextWordWrap, moreLine, t.textDim);
            body.setBottom(r.top() - c.u(6));
        }
        const qreal step = body.height() / maxRows;
        for (int i = 0; i < int(areas.size()) && i < maxRows; i++)
        {
            const Area& ar = areas[i];
            const QRectF r(body.left(), body.top() + step * i, body.width(), step - c.u(6));
            card(p, c, t, r, 10);
            if (i == maxRows - 1 && int(areas.size()) > maxRows)
            {
                Font(p, c, 12);
                Text(p, r, Qt::AlignCenter, QString("and %1 more places").arg(int(areas.size()) - maxRows + 1), t.textDim);
                break;
            }
            const QString nums = QString("Lv. %1 · %2%").arg(ar.lo == ar.hi ? QString::number(ar.lo) : QString("%1–%2").arg(ar.lo).arg(ar.hi)).arg(ar.chance);
            if (withMap)
            {
                // (narrow: the place over how / levels / chance)
                Font(p, c, 13);
                Text(p, QRectF(r.left() + c.u(12), r.top() + c.u(3), r.width() - c.u(20), r.height() * 0.5), Qt::AlignLeft | Qt::AlignVCenter, ar.place, t.text);
                Font(p, c, 9);
                Text(p, QRectF(r.left() + c.u(12), r.center().y() - c.u(1), r.width() - c.u(20), r.height() * 0.5), Qt::AlignLeft | Qt::AlignVCenter,
                     QString("%1 · %2").arg(ar.method, nums), t.textDim);
                continue;
            }
            Font(p, c, 15);
            Text(p, r.adjusted(c.u(14), 0, -r.width() * 0.5, 0), Qt::AlignLeft | Qt::AlignVCenter, ar.place, t.text);
            Font(p, c, 12);
            Text(p, r.adjusted(r.width() * 0.5, 0, -c.u(150), 0), Qt::AlignLeft | Qt::AlignVCenter, ar.method, t.textDim);
            Text(p, r.adjusted(0, 0, -c.u(14), 0), Qt::AlignRight | Qt::AlignVCenter, nums, t.text);
        }
    }

    void paintForms(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits, const std::vector<LookKey>& seenLooks)
    {
        const int sp = entrySpecies;
        Font(p, c, 10);
        Text(p, QRectF(a.left(), a.top(), a.width(), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
             look.species == sp ? QString("LOOKS SEEN · %1").arg(seenLooks.size()) : QString("LOOKS SEEN"), t.textDim);
        const int perPage = 8, n = int(seenLooks.size());
        const int pages = std::max(1, (n + perPage - 1) / perPage);
        int at = 0;
        for (int i = 0; i < n; i++) if (seenLooks[i].form == lookNow.form && seenLooks[i].female == lookNow.female && seenLooks[i].shiny == lookNow.shiny) at = i;
        formPage = pages > 1 ? ((formPage % pages) + pages) % pages : 0;
        if (at / perPage != lastLookPage) { formPage = at / perPage; lastLookPage = formPage; }   // (the page follows the look when it changes)
        const qreal bw = (a.width() - c.u(8)) / 2, bh = c.u(c.phone ? 46 : 42), step = bh + c.u(8);
        for (int k = 0; k < perPage && formPage * perPage + k < n; k++)
        {
            const int i = formPage * perPage + k;
            const QRectF r(a.left() + (k % 2) * (bw + c.u(8)), a.top() + c.u(24) + (k / 2) * step, bw, bh);
            button(p, c, t, r, lookName(seenLooks[i]), false, i == at, true, 13);
            hits.keys.emplace_back(QString("look:%1").arg(i), r);
        }
        if (pages > 1)
        {
            const QRectF r(a.right() - c.u(120), a.top() - c.u(4), c.u(120), c.u(24));
            Font(p, c, 10);
            Text(p, r, Qt::AlignRight | Qt::AlignVCenter, QString("%1 / %2 ▾").arg(formPage + 1).arg(pages), t.textDim);
            hits.keys.emplace_back("lookpage", r);
        }
        // the credits of the side, form and colours shown
        const QRectF cr(a.left(), a.top() + c.u(24) + 4 * step + c.u(4), a.width(), a.bottom() - (a.top() + c.u(24) + 4 * step + c.u(4)));
        card(p, c, t, cr);
        const SpriteCredits::Card cardNow = SpriteCredits::CardFor(sp, lookNow.form, showBack, lookNow.shiny, false);
        Font(p, c, 9);
        Text(p, cr.adjusted(c.u(16), c.u(10), 0, 0), Qt::AlignLeft | Qt::AlignTop,
             QString("SPRITE CREDITS · %1").arg(showBack ? "BACK" : "FRONT"), t.textDim);
        QStringList lines = cardNow.lines;
        if (lines.isEmpty()) lines << SpriteCredits::PokedexLine(sp, lookNow.form);
        Font(p, c, 12);
        Text(p, cr.adjusted(c.u(16), c.u(28), -c.u(16), -c.u(26)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, lines.join("\n"), t.text);
        Font(p, c, 9);
        Text(p, cr.adjusted(c.u(16), 0, -c.u(16), -c.u(8)), Qt::AlignLeft | Qt::AlignBottom, "Full credits in Settings → More → Credits", t.textDim);
    }

    void paintCry(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits)
    {
        card(p, c, t, a);
        const QRectF r(a.center().x() - c.u(120), a.center().y() - c.u(50), c.u(240), c.u(64));
        button(p, c, t, r, "♪ Play cry", true, false, false, 18);
        hits.keys.emplace_back("cry", r);
        Font(p, c, 12);
        Text(p, QRectF(a.left(), r.bottom() + c.u(14), a.width(), c.u(40)), Qt::AlignHCenter | Qt::AlignTop,
             entrySpecies > 649 ? QString("This Pokémon's cry isn't in the game yet.") : QString("A or Y plays it; so does a tap on the picture."), t.textDim);
    }

    // ---- state -------------------------------------------------------------------------------------
    MenuHost* host = nullptr;
    QElapsedTimer clock;
    std::array<u8, 256> caught{}, seen{};
    bool filled = false, national = false, dirty = true;
    Look look;
    bool lookWait = false;        // a Look was sent: the next "opened" is its new question
    View view = List;
    Mode mode = Unova;
    std::vector<Row> rows;
    int seenCount = 0, caughtCount = 0;
    int cursor = 0, lastRows = 7;
    MenuScroll sc;   // the list's scroll (rows)
    // the search
    bool searchOpen = false;
    QString searchFocus;
    int order = 0, letter = -1, shape = -1;
    std::vector<int> searchTypes;
    // the entry
    int entrySpecies = 0, tab = TabInfo, season = 0, formPage = 0, lastLookPage = -1;
    LookKey lookNow;
    bool showBack = false;
    // the sprite shown
    int spriteSpecies = -1, spriteForm = 0, shownStep = -2;
    bool spriteFemale = false, spriteShiny = false;
    PokeSprite::Anim front, back;
    // the fog of war (readReached)
    std::vector<bool> reachedPlace;     // per map place
    std::set<QString> reachedNames;
    std::vector<u8> reachFlags;
    std::string reachLastHere;
    int reachZone = -2;
    size_t reachVisited = 0;
    bool reachedBuilt = false;
    // the hold card
    qint64 holdStart = -1;
    bool cardShown = false;
    QString message;
    Hits lastHits;
};

DUO_MENU_SCREEN(ScreenDex, "pokedex", MenuPokedex);
