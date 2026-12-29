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
      Unova / National     both lists from the start of the game: trainers use species the Unova
                           list doesn't have. The game's own flag (its block +4 bit 0) isn't asked
      the lists            the ROM's a/0/9/7 (tools/pokedex_lists.py): 0 the form chain over
                           Pokedex indexes, 1 first letters, 2 shapes, 3 national order, 5 A-Z,
                           6-9 tallest / shortest / heaviest / lightest (species | form << 10)
      Unova numbers        base data a/0/1/6 entry 826: u16 per species (999 = not in it)
      types, sexes         base data a/0/1/6 (+6 / +7 types, +0x12 the gender ratio)
      text                 system text a/0/0/2: 464 categories, 442 entries, 451 heights, 471
                           weights, 450 form names (all by Pokedex index); names, type names,
                           our forms' names, encounters, places and sprite entries from the game
                           data reader (GameData.h; the encounter index is rebuilt when its tables
                           change)
      pictures             PokeSprite (the battle sprites read from the ROM: animated front, back,
                           shiny, female, forms), PC and type icons through GameData;
                           the Area tab's region = UnovaMap (the Town Map's geometry, from the ROM)
      credits              SpriteCredits (battle_data.tsv V lines): the line under the picture, the
                           card on the Forms tab, the hold card
      cry                  IronMusic::playCry on the emulator thread (AppShell takes the request)

    The game's data (the mailbox's +0x40 block for screen 80, dex_screen.h DexData):
      +0x00 the game's Pokedex block, +0x04 caught bits, +0x08 seen bits (256 bytes each),
      +0x0C the player's info, +0x10 u16 species filled, +0x12 u16 the Look's species, +0x14 u32
      looks, +0x18 u32[2] forms seen (normal, shiny), +0x20 u8[4] seen as male, male shiny, female,
      female shiny, +0x24 u8 forms, +0x26 u8 flags are per form.
*/
#include "MenuPokedexPage.h"
#include "AppScreen.h"

#include <QDate>
#include <QJsonArray>
#include <algorithm>
#include <atomic>
#include <cmath>

#include "NDS.h"
#include "NDSCart.h"
#include "PlaceBanner.h"
#include "RouteDex.h"
#include "SpriteCredits.h"
#include "UiLook.h"

using namespace melonDS;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace PokedexScreen;

namespace
{
// the game's side (dex_screen.h): its commands, refusals and results are IronMailbox::Menu's (IRONMENU_reader.h)

// the screen is turned off (the game's Pokedex opens from our X menu): a test window's switch, and
// menu_act {"act": "dex_screen", "on": false}
bool g_dexWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_DEX");
// the cry asked for (a species; taken by AppShell on the emulator thread) and how it went
std::atomic<int> g_cry{0}, g_cryAsked{0}, g_cryPlayed{0}, g_cryFailed{0};
struct Heard { int species = 0; std::vector<float> loud; };
Heard g_heard;   // the last one played (emulator thread)

// A name as it is looked for: its letters and digits, small, without accents
QString Plain(const QString& words)
{
    QString out;
    for (const QChar c : words.normalized(QString::NormalizationForm_KD)) if (c.isLetterOrNumber()) out += c.toLower();
    return out;
}

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
// DuoEncounter's method (0 grass .. 6 fishing in ripples) in words
QString MethodName(int m)
{
    static const char* words[7] = {"Tall grass", "Dark grass", "Shaking grass", "Surfing", "Rippling water", "Fishing", "Fishing in ripples"};
    return m >= 0 && m < 7 ? QString(words[m]) : QString("Somewhere");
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
// AppShell (emulator thread): the cry to play now (0 none), and how IronMusic::playCry went
int MenuPokedexTakeCry()
{
    const int species = g_cry.exchange(0);
    if (species > 0) g_heard = {species, {}};
    return species;
}
void MenuPokedexCryResult(bool ok, std::vector<float> loudness)
{
    g_heard.loud = std::move(loudness);
    (ok ? g_cryPlayed : g_cryFailed)++;
}

namespace PokedexScreen
{
bool MenuPokedex::read(const MenuReader& r)
{
    DexDb& db = Db();
    auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr;
    db.loadRom(cart ? cart->GetROM() : nullptr, cart ? cart->GetROMLength() : 0);
    const u32 caughtAt = r.d32(DexData::OffCaught), seenAt = r.d32(DexData::OffSeen);
    if (!g_dexWanted || db.count == 0 || !MenuReader::ram(caughtAt) || !MenuReader::ram(seenAt)) return false;
    newLook = UiLook::For(UiLook::Screen::Pokedex, TouchControls::PhoneLayout());
    if (!newLook)   // (it was switched off: today's page has no way to change these)
    {
        if (tab == TabMega) tab = TabForms;
        if (color >= 0 || !typed.isEmpty()) { color = -1; typed.clear(); dirty = true; }
    }
    std::array<u8, 256> c{}, s{};
    r.read(caughtAt, c.data(), 256);
    r.read(seenAt, s.data(), 256);
    if (c != caught || s != seen || !filled)
    {
        caught = c;
        seen = s;
        filled = true;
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
    if (const int played = g_cryPlayed; played != criesHeard)
    {
        criesHeard = played;
        crySpecies = g_heard.species;
        cryLoud = g_heard.loud;
        crySince = clock.elapsed();
    }
    if (newLook && view == Entry && tab == TabCry && heard() != cryStep) { cryStep = heard(); redraw(); }
    return true;
}

// the counts it shows when it opens: those of the list it was left on (Unova's, at first)
bool MenuPokedex::counts(NDS* nds, RouteDex& dex, int& seenNow, int& caughtNow) const
{
    const DexDb& db = Db();
    return db.count > 0 && dex.dexCounts(nds, [&](int sp) { return sp <= db.count && (mode == National || db.regionalNo(sp) != NotRegional); }, seenNow, caughtNow);
}

void MenuPokedex::opened()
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
    searchRow = PokedexSearchView::Order;
    choosing = false;
    for (UiScroll* sign : {&moreRows, &morePlaces, &moreForms}) sign->opened();
}

void MenuPokedex::pad(MenuHost& h, const MenuPad& p)
{
    host = &h;
    message.clear();
    if (cardShown) { cardShown = false; holdStart = -1; h.redraw(); if (p.b) return; }
    if (p.start && !(newLook && searchOpen)) { h.close(); return; }
    if (view == Entry) { newLook ? padEntryLook(h, p) : padEntry(h, p); return; }
    if (searchOpen) { newLook ? padSearchLook(h, p) : padSearch(h, p); return; }
    // (a focus left out of view by a drag: the first press brings it to the nearest row in view)
    if ((p.dy || p.dx) && !rows.empty() && !sc.staysVisible(cursor)) { cursor = std::clamp(sc.nearestVisible(cursor), 0, int(rows.size()) - 1); follow(); h.redraw(); }
    else if (p.dy) { moveBy(p.dy); h.redraw(); }
    else if (p.dx) { moveBy(p.dx * lastRows); h.redraw(); }
    if (p.l || p.r) { setMode(mode == Unova ? National : Unova); h.redraw(); }
    if (p.x) { searchOpen = true; choosing = false; searchFocus = QString("order:%1").arg(order); h.redraw(); return; }
    if (p.select) { order = (order + 1) % 6; dirty = true; h.redraw(); }
    if (p.y) cry(h, selectedSpecies());
    if (p.a) openEntry(h, selectedSpecies());
    if (p.b) h.answer(CmdDexBack);
}

void MenuPokedex::press(MenuHost& h, QPointF at)
{
    host = &h;
    if (!clock.isValid()) clock.start();
    if (newLook) { targets.press(at); h.redraw(); }
    holdStart = (newLook ? targets.pressed() == "picture" : lastHits.sprite.contains(at) && !searchOpen) ? clock.elapsed() : -1;
    // the list follows the finger (MenuScroll: docs/MENUS.md "Scrolling")
    if ((newLook || view == List) && !searchOpen && !cardShown && scroller().press(at, lastHits.list, sign().grip(lastHits.bar))) h.redraw();
}

void MenuPokedex::drag(MenuHost& h, QPointF, QPointF to)
{
    if (newLook) targets.drag(to);
    if (scroller().drag(to)) { targets.lost(); holdStart = -1; h.redraw(); }
}

void MenuPokedex::lost(MenuHost& h)
{
    targets.lost();
    scroller().letGo();
    holdStart = -1;
    h.redraw();
}

bool MenuPokedex::scrollStick(MenuHost& h, float y)
{
    if (!newLook || searchOpen || !h.shell() || lastHits.list.isEmpty() || scroller().maxTop() <= 0) return false;
    if (scroller().stick(y, h.shell()->clock().nowMs())) h.redraw();
    return true;
}

void MenuPokedex::wheel(MenuHost& h, int steps)
{
    if ((newLook || view == List) && !searchOpen) { scroller().wheel(steps); h.redraw(); }
}

QString MenuPokedex::tappedToday(QPointF from, QPointF to) const
{
    const Hits& H = lastHits;
    auto same = [&](const QRectF& r) { return !r.isEmpty() && r.contains(from) && r.contains(to); };
    for (const auto& [key, r] : H.keys)
        if (same(r) && (!searchOpen || H.searchBox.contains(r.center()))) return key;
    if (searchOpen) return !H.searchBox.contains(from) && !H.searchBox.contains(to) ? "show" : QString();
    if (same(H.close)) return "back";
    if (same(H.sprite)) return "picture";
    if (view == List)
        for (const auto& [index, r] : H.rows) if (same(r)) return QString("mon:%1").arg(index);
    return !H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to) ? "back" : QString();
}

QString MenuPokedex::tappedInLook(QPointF from, QPointF to)
{
    const bool beside = targets.at(from).isEmpty() && targets.at(to).isEmpty();
    const QString tapped = targets.lift(to);
    return beside ? "back" : tapped;
}

void MenuPokedex::lift(MenuHost& h, QPointF from, QPointF to)
{
    host = &h;
    holdStart = -1;
    const bool scrolled = scroller().lift(to);
    const QString name = newLook ? tappedInLook(from, to) : tappedToday(from, to);
    if (scrolled) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    if (cardShown) { cardShown = false; h.redraw(); return; }
    message.clear();
    if (!name.isEmpty()) tap(h, name);
    if (newLook) h.redraw();                // (nothing is held any more)
}

void MenuPokedex::refused(int why)
{
    lookWait = false;
    message = QString("The game didn't take that (reason %1).").arg(why);
}

QJsonObject MenuPokedex::state() const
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
                  {"species_count", db.count}, {"rows", int(rows.size())}, {"row_species", all},
                  {"seen", seenCount}, {"caught", caughtCount}, {"seen_all", countBits(seen)}, {"caught_all", countBits(caught)},
                  {"cursor", cursor}, {"scroll", sc.top()}, {"scroller", sc.json()}, {"scroll_list", RectJson(lastHits.list)}, {"scroll_bar", RectJson(lastHits.bar)}, {"selected", selectedSpecies()}, {"visible", visible}, {"keys", keys},
                  {"message", message}, {"strip", stripText()}, {"panel", RectJson(lastHits.panel)}, {"close", RectJson(lastHits.close)},
                  {"sprite_rect", RectJson(lastHits.sprite)}, {"list_rect", RectJson(lastHits.list)},
                  {"cries_asked", g_cryAsked.load()}, {"cries_played", g_cryPlayed.load()}, {"cries_failed", g_cryFailed.load()},
                  {"credits_card", cardShown}, {"texts", int(db.entries.size())}, {"look", newLook != nullptr}, {"held", targets.pressed()}};
    QJsonArray types;
    for (int ty : searchTypes) types.append(ty);
    o["search"] = QJsonObject{{"open", searchOpen}, {"order", OrderKeys[order]}, {"types", types}, {"letter", letter}, {"shape", shape},
                              {"focus", searchFocus}, {"box", RectJson(lastHits.searchBox)}};
    if (newLook) stateOfLook(o);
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
                const QString name = GameData::Text(DUO_TEXT_ZONE_PLACE, db.map.places()[i].zone);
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
// "reset", in the new look "name", "color"}, {"act": "dex_screen", "on": false}, {"act": "raw_look", "species": n} (tests)
QString MenuPokedex::act(MenuHost& h, const QJsonObject& a)
{
    host = &h;
    const QString what = a["act"].toString();
    if (what == "dex_screen") { g_dexWanted = a["on"].toBool(true); return {}; }
    if (what == "back") { goBack(h); return {}; }
    if (what == "mode")
    {
        setMode(a["to"].toString() == "national" ? National : Unova);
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
        if (newLook && a.contains("color")) color = a["color"].toInt(-1);
        if (newLook && a.contains("name")) typed = a["name"].toString();
        rebuild();
        h.redraw();
        return {};
    }
    if (view != Entry) return "no entry is open";
    if (what == "tab")
    {
        for (int i = 0; i < (hasMega() ? 5 : 4); i++) if (a["to"].toString() == TabKeys[i]) { tab = i; formsShown = -1; h.redraw(); return {}; }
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

// Which of the map's places the player has reached, made on the emulator thread when the
// flags, the place or the seen file change. A place not reached is never drawn or named here:
// the Area tab says only that there are more places (no names, no count).
void MenuPokedex::readReached(const MenuReader& r)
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
    hereAt = here;
    reachedPlace.resize(names.size(), false);
    reachedNames.clear();
    for (size_t i = 0; i < names.size(); i++)
        if (reachedPlace[i] && !names[i].empty()) reachedNames.insert(QString::fromStdString(names[i]));
    reachFlags = fl; reachZone = rd->zone(); reachVisited = rd->visitedCount();
    reachedBuilt = true;
    redraw();
}

// the areas the player may see named (reached), and whether there are others
std::vector<MenuPokedex::Area> MenuPokedex::shownAreas(int species, int inSeason, bool& more) const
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

int MenuPokedex::countBits(const std::array<u8, 256>& a)
{
    int n = 0;
    for (u8 b : a) n += __builtin_popcount(b);
    return n;
}

bool MenuPokedex::matches(int sp) const
{
    const DexDb& db = Db();
    for (int ty : searchTypes) if (db.type(sp, 0) != ty && db.type(sp, 1) != ty) return false;
    if (letter >= 0 && (sp >= int(db.letters.size()) || db.letters[sp] != letter)) return false;
    if (shape >= 0 && (sp >= int(db.shapes.size()) || db.shapes[sp] != shape)) return false;
    if (color >= 0 && db.color(sp) != color) return false;
    if (!typed.isEmpty() && !Plain(db.name(sp)).contains(Plain(typed))) return false;
    return true;
}

// The list: by number every row up to the last one seen (unseen ones as ?????, as the game's);
// sorted or searched, only what has been seen.
void MenuPokedex::rebuild()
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

void MenuPokedex::follow()
{
    sc.show(cursor);   // (the view moves only when the focus would leave it)
}

void MenuPokedex::moveBy(int by)
{
    if (rows.empty()) return;
    cursor = std::clamp(cursor + by, 0, int(rows.size()) - 1);
    follow();
}

int MenuPokedex::heard() const
{
    constexpr int Drawn = 4;   // (a picture for each 50th of a second)
    if (crySince < 0 || crySpecies != entrySpecies) return 0;
    const qint64 steps = (clock.elapsed() - crySince) * PokedexLook::CrySteps / 1000 / Drawn * Drawn;
    return int(std::min<qint64>(steps, qint64(cryLoud.size())));
}

void MenuPokedex::goBack(MenuHost& h)
{
    if (searchOpen) { searchOpen = false; h.redraw(); return; }
    if (view == Entry) { view = List; showBack = false; h.redraw(); return; }
    h.answer(CmdDexBack);
}

void MenuPokedex::cry(MenuHost& h, int species)
{
    if (species <= 0 || !bit(seen, species)) return;
    g_cryAsked++;
    g_cry = species;
    if (species > 649) message = QString("%1's cry isn't in this game yet.").arg(Db().name(species));
    h.redraw();
}

bool MenuPokedex::openEntry(MenuHost& h, int species)
{
    if (species <= 0 || !bit(seen, species)) { message = "That Pokémon hasn't been seen yet."; h.redraw(); return false; }
    view = Entry;
    searchOpen = false;
    entrySpecies = species;
    showBack = false;
    lookNow = LookKey();
    formPage = 0;
    crySince = -1;
    megaNow = LookKey();
    formsShown = -1;
    forms.reset();
    places.reset();
    season = QDate::currentDate().month() % 4;
    if (look.species == species) defaultLook();
    else { lookWait = true; h.answer(CmdDexLook, u32(species)); }
    h.redraw();
    return true;
}

bool MenuPokedex::stepEntry(MenuHost& h, int by)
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
            tab = keepTab == TabMega && !hasMega() ? int(TabForms) : keepTab;
            return true;
        }
    return false;
}

// every look seen of the entry's species, in the game's order (forms, then sexes, then shiny)
std::vector<MenuPokedex::LookKey> MenuPokedex::looksSeen() const
{
    std::vector<LookKey> out;
    if (look.species != entrySpecies) return out;
    const DexDb& db = Db();
    for (int shiny = 0; shiny < 2; shiny++)
        for (int f = 0; f < look.formCount; f++)
        {
            if (!(look.forms[shiny] >> (look.perForm ? f : 0) & 1)) continue;
            if (newLook && f > 0 && DexDb::isMega(entrySpecies, f)) continue;   // (they have a page of their own there)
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

void MenuPokedex::defaultLook()
{
    const std::vector<LookKey> l = looksSeen();
    lookNow = l.empty() ? LookKey() : l[0];
    megaNow = LookKey();
    if (newLook)
        for (const Shown& w : rowsOfMegas())
            if (w.known) { megaNow = {w.form, w.female, w.shiny}; break; }
}

void MenuPokedex::nextLook(int by)
{
    const std::vector<LookKey> l = looksSeen();
    if (l.empty()) return;
    int at = 0;
    for (int i = 0; i < int(l.size()); i++) if (l[i].form == lookNow.form && l[i].female == lookNow.female && l[i].shiny == lookNow.shiny) at = i;
    lookNow = l[((at + by) % int(l.size()) + int(l.size())) % int(l.size())];
}

QString MenuPokedex::lookName(const LookKey& k) const
{
    const DexDb& db = Db();
    QString s = look.formCount > 1 ? db.formName(entrySpecies, k.form) : db.name(entrySpecies);
    const int g = db.gender(entrySpecies);
    if (g != 255 && g != 0 && g != 254 && !(look.perForm && k.form > 0)) s += k.female ? " ♀" : " ♂";
    if (k.shiny) s += " ✦";
    return s;
}

QString MenuPokedex::entryText(int species) const
{
    const DexDb& db = Db();
    QString s = DexDb::line(db.entries, db.index(species, lookNow.form));
    if (s.isEmpty()) s = DexDb::line(db.entries, species);
    return s.replace('\n', ' ').simplified();
}

// where the species is found in `season` (a file with one season is there all year); shaking
// grass only once it is caught (the route Pokedex keeps those a surprise)
std::vector<MenuPokedex::Area> MenuPokedex::areasFor(int species, int inSeason) const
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
        if (e.method == ShakingGrass && !bit(caught, species)) continue;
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

QString MenuPokedex::stripText() const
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
void MenuPokedex::tap(MenuHost& h, const QString& key)
{
    if (key == "close") h.close();
    else if (key == "back") goBack(h);
    else if (key == "picture") cry(h, view == Entry ? entrySpecies : selectedSpecies());
    else if (key.startsWith("mon:"))
    {
        const int i = key.mid(4).toInt();
        if (i == cursor) openEntry(h, selectedSpecies());   // (a tap picks, again opens)
        else if (i >= 0 && i < int(rows.size())) { cursor = i; h.redraw(); }
    }
    else if (key.startsWith("page:")) { moveBy(key.mid(5).toInt() * lastRows); h.redraw(); }
    else if (key == "mode" || key == "mode.other") { setMode(mode == Unova ? National : Unova); h.redraw(); }
    else if (key == "unova") { setMode(Unova); h.redraw(); }
    else if (key == "national") { setMode(National); h.redraw(); }
    else if (key == "search") { searchOpen = !searchOpen; choosing = false; searchFocus = QString("order:%1").arg(order); h.redraw(); }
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
    else if (key.startsWith("tab:")) { tab = std::clamp(key.mid(4).toInt(), 0, hasMega() ? 4 : 3); formsShown = -1; h.redraw(); }
    else if (key.startsWith("season:")) { season = std::clamp(key.mid(7).toInt(), 0, 3); places.reset(); h.redraw(); }
    else if (key.startsWith("look:")) { pickForm(key.mid(5).toInt()); h.redraw(); }
    else if (key == "next") { stepForm(1); h.redraw(); }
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
    else if (key.startsWith("color:")) { const int v = key.mid(6).toInt(); color = color == v ? -1 : v; rebuild(); h.redraw(); }
    else if (key.startsWith("row:"))
    {
        searchRow = PokedexSearchView::Row(std::clamp(key.mid(4).toInt(), 0, PokedexSearchView::Rows - 1));
        searchFocus.clear();
        choosing = naming();   // (the keyboard's letters are the name's from here on)
        openKeys(h);
        h.redraw();
    }
    else if (key == "field") openKeys(h);
    else if (key == "erase") type(typed.chopped(typed.isEmpty() ? 0 : 1));
    else if (key.startsWith("key:")) type(typed + (typed.isEmpty() ? key.mid(4) : key.mid(4).toLower()));
    else if (key.startsWith("result:"))
    {
        const int i = key.mid(7).toInt();
        if (i < 0 || i >= int(rows.size())) return;
        cursor = i;
        follow();
        openEntry(h, rows[i].species);
    }
}

void MenuPokedex::padEntry(MenuHost& h, const MenuPad& p)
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
void MenuPokedex::padSearch(MenuHost& h, const MenuPad& p)
{
    if (p.b || p.x) { searchOpen = false; h.redraw(); return; }
    if (p.dx || p.dy)
    {
        std::vector<std::pair<QString, QRectF>> chips;
        for (const auto& [key, r] : lastHits.keys) if (lastHits.searchBox.contains(r.center())) chips.emplace_back(key, r);
        if (chips.empty()) return;
        searchFocus = stepped(chips, searchFocus, p.dx, p.dy);
        h.redraw();
    }
    if (p.a) { const QString key = searchFocus; tap(h, key); }
}

QString MenuPokedex::stepped(const std::vector<std::pair<QString, QRectF>>& all, const QString& from, int dx, int dy)
{
    const auto at = std::find_if(all.begin(), all.end(), [&](const auto& one) { return one.first == from; });
    if (at == all.end()) return all.empty() ? from : all[0].first;
    qreal best = 1e18;
    QString to = from;
    for (const auto& [key, r] : all)
    {
        const qreal ax = r.center().x() - at->second.center().x(), ay = r.center().y() - at->second.center().y();
        const qreal along = dx ? ax * dx : ay * dy, across = std::abs(dx ? ay : ax);
        if (along < 1) continue;
        // (a row's neighbour before another row's: across counts double; same row first)
        const qreal cost = along + across * (dx ? 6 : 2);
        if (cost < best) { best = cost; to = key; }
    }
    return to;
}

// the species' sprite for the look asked (rendered once per look, kept while it shows)
void MenuPokedex::spriteFor(int species, int form, bool female, bool shiny)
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

// Area: by season, the places and how (the route Pokedex's data), and the region with those
// places lit (UnovaMap.h, the route Pokedex page's component), under the same fog as the route
// Pokedex and the Town Map: only places reached are drawn or named, the view starts zoomed on
// them; our generated dungeons sit on the map by their entrances (RouteDex::addOurPlaces).
std::vector<UnovaMap::Mark> MenuPokedex::areaMarks(const std::vector<Area>& areas) const
{
    const DexDb& db = Db();
    std::vector<UnovaMap::Mark> marks(db.map.places().size());
    for (size_t i = 0; i < marks.size(); i++)
    {
        const UnovaMap::Place& pl = db.map.places()[i];
        const QString place = GameData::Text(DUO_TEXT_ZONE_PLACE, pl.zone);
        // (a place not reached yet isn't drawn at all: the fog of war, RouteDex::reached)
        marks[i].hidden = pl.kind == UnovaMap::Hidden || place.isEmpty() || i >= reachedPlace.size() || !reachedPlace[i];
        if (marks[i].hidden) continue;
        if (pl.ours) marks[i].dungeon = PlaceBanner::DungeonAccent(pl.zone);
        for (const Area& a : areas) marks[i].seen = marks[i].seen || a.place == place;
    }
    return marks;
}
}  // namespace PokedexScreen

// The X menu's row: the Pokemon seen and caught, as this window's Pokedex shows them when it opens; false = not known
// (the ROM's lists can't be read, no player yet). Emulator thread
bool MenuPokedexCounts(MenuHost& host, NDS* nds, int& seen, int& caught)
{
    const auto* page = static_cast<MenuPokedex*>(host.screenOf(ScreenDex));
    return page && host.routeDex() && nds && page->counts(nds, *host.routeDex(), seen, caught);
}

DUO_MENU_SCREEN(ScreenDex, "pokedex", MenuPokedex);
