/*
    Duotone: the party screen in the Duotone look (GPL-3.0, same as melonDS). A screen on the menu
    framework (MenuScreens.h, docs/MENUS.md "The party"), from mock-up A (build/mockups/A/party.html):
    a full page with the six Pokemon as cards on the left (the game's order, two columns of three)
    and on the right the picked one's head (icon, types, ability, item) with everything the game's
    party screen offers for it always shown: Summary, Switch, its field moves, the held item.

    X -> Pokemon in our X menu opens this instead of the game's party screen (overlay 165): the
    field menu keeps holding the field and the game's side (src/code/menu/party_screen.h) changes
    the mailbox's screen to 30. The party is read straight from RAM; every action is a command the
    game's side carries out with the game's own functions and rules:

      Switch, Take, Give (an item picked here from the Bag), Milk Drink / Soft-Boiled happen in
      place: the party stays up and the game's own message for it shows in the strip.
      Summary and the field moves leave: the game's summary (our summary card is drawn over it),
      Fly's map, the move's event on the map. Mail and anything else ours doesn't do: the game's
      own party screen ("Game screen", on the touch screen).

    Picked from our Bag (MenuBag.cpp: Use / Give / Teach), the same screen comes up in a pick mode
    with the item's card on the right and a tag per Pokemon (ABLE / NOT ABLE / LEARNED for TMs and
    evolution items, the HP it would get back for medicine): Give is carried out here, Use and
    Teach go to the game's own party screen with the pick already made (its effect, its HP bar,
    its "forget which move?", an evolution), then the Bag comes back. An item with a rule of ours
    (MonUse.h: a currency item, a candy) is carried out here: its MonUse says what it does to each
    Pokemon, the game writes it and takes the item, a card shows what came of it. An EXP
    candy is one too, but leaves for the game's own party screen once picked, as Use does.

    The game's data (the mailbox's +0x40 block for screen 30, party_screen.h PartyData):
      +0x00 the party, +0x04 the bag, +0x08 GameData, +0x0C the player's info, +0x10 u8 mode (0 X
      menu, 1 give, 2 use, 3 teach, 4 evolution item, 5 an item with a rule of ours), +0x11 what may be done here (PartyAllows), +0x12 u16 the
      pick's item, +0x14 u16 result (1 done, 2 a message, 3 a question), +0x16 u16 its line in the
      party's text (system text 178), +0x18 u16 item, +0x1A u8 slot, +0x1B u8 slot 2, +0x1C u32
      results (+1 each), +0x20 u16[6] each Pokemon's field moves (bit code - 11, as the game's
      sub-menu lists them), +0x2C u8[11] the game's check of each field move here (0 or the
      refusal's line), +0x37 u8 a number (HP restored / the field move refused), +0x38 gsys, +0x3C
      the money / badges block.
*/
#include "MenuPartyPage.h"

#include <QJsonArray>
#include <QLineF>
#include <algorithm>
#include <cstring>
#include <utility>

#include "AffixScreens.h"
#include "AppScreen.h"
#include "DsRam.h"
#include "MenuDressing.h"
#include "MenuTownMap.h"
#include "MovesRom.h"
#include "NDS.h"
#include "NDSCart.h"
#include "NewGameSetup.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "duo_engine.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

namespace
{
// the game's side (party_screen.h): its commands, refusals and results are IronMailbox::Menu's (IRONMENU_reader.h)
const int CodeSummary = 1, CodeGame = 0, SkillFirst = 11, SkillLast = 21, ShareMilk = 22, ShareSoft = 23;
// the field moves' codes in the game's order (overlay 165 0x219D9B8) and their moves
struct Skill { int move, code; const char* key; };
const Skill Skills[] = {{15, 11, "cut"}, {57, 12, "surf"}, {127, 13, "waterfall"}, {70, 14, "strength"}, {19, 15, "fly"},
                        {148, 16, "flash"}, {100, 17, "teleport"}, {91, 18, "dig"}, {230, 19, "sweet_scent"},
                        {448, 20, "chatter"}, {291, 21, "dive"}, {208, 22, "milk_drink"}, {135, 23, "soft_boiled"}};
const Skill* SkillForMove(int move) { for (const Skill& s : Skills) if (s.move == move) return &s; return nullptr; }
const Skill* SkillForCode(int code) { for (const Skill& s : Skills) if (s.code == code) return &s; return nullptr; }

// the party's text (system text 178): lines used here
const int LineChoose = 9, LineMoveWhere = 11, LineGiveWhich = 12, LineUseWhich = 13, LineTeachWhich = 14,
          LineDoWhat = 19;
// the save's pockets, Mail, the items nothing can hold, the items' facts: GameBag.h
using GameBag::BagBytes;
using GameBag::PocketOffset;
using GameBag::PocketSlots;

// the screen is turned off (the game's party opens from our X menu; our Bag's Use / Give / Teach use
// the game's): a test window's switch, and menu_act {"act": "party_screen", "on": false}
bool g_partyWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_PARTY");

u16 R16(const u8* p) { return u16(p[0] | p[1] << 8); }

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }

qint64 NowMs(MenuHost& h) { return h.shell() ? h.shell()->clock().nowMs() : 0; }   // (what moves by itself; a test may stop it)
}  // namespace

// The X menu and the Bag ask: is the party screen ours? (MenuXMenu.cpp, MenuBag.cpp)
bool MenuPartyWanted() { return g_partyWanted; }
void MenuPartySetWanted(bool on) { g_partyWanted = on; }

StatsTrip::Door SummaryDoor(const u8* mailbox)
{
    const auto word = [&](u32 off) { u32 v; std::memcpy(&v, mailbox + off, 4); return v; };
    const u8* data = mailbox + OffData;
    const bool ours = g_partyWanted && u16(word(OffCmd)) == CmdPartyLeave && word(OffArgs + 4) == u32(CodeSummary) && data[PartyData::OffMode] == PickNone;
    const u8 allows = ours ? data[PartyData::OffAllows] : 0;
    return {ours, (allows & AllowsEvs) != 0, (allows & AllowsOverSummary) != 0};
}

namespace PartyScreen
{
void PartyDb::loadRom(const u8* r, u32 len)
{
    GameBag::Items().loadRom(r, len);   // (first: another screen may have let go of them, this ROM's or not)
    if (r == rom) return;
    rom = r;
    romLen = len;
    tmCompat.clear(); evolutions.clear(); text.clear();
    if (!r) return;
    PokeSprite ps;
    ps.setRom(r, len);
    u32 n = 0;
    if (const u8* narc = ps.romFile("a/0/1/6", n))   // base data: TM / HM bits at +40 (13 bytes)
        PokeSprite::EachNarcMember(narc, n, [&](int, const u8* d, u32 size) {
            std::array<u8, 13> bits{};
            if (size >= 53) std::copy(d + 40, d + 53, bits.begin());
            tmCompat.push_back(bits);
        });
    if (const u8* narc = ps.romFile("a/0/1/9", n))   // evolutions: slots of (u16 method, u16 param, u16 target)
        PokeSprite::EachNarcMember(narc, n, [&](int, const u8* d, u32 size) {
            std::vector<std::array<u16, 3>> evo;
            for (u32 o = 0; o + 6 <= size; o += 6) evo.push_back({R16(d + o), R16(d + o + 2), R16(d + o + 4)});
            evolutions.push_back(evo);
        });
    if (const u8* narc = ps.romFile("a/0/0/2", n)) text = GameData::TextFile(narc, n, 178);   // the party's text: system text 178
}

QString PartyDb::expand(int line, const QStringList& words) const
{
    if (line < 0 || line >= int(text.size())) return {};
    const QString out = GameData::Plain(text[line], ' ', [&](u16 code, const u16* params, int n) {
        QString w;
        if ((code >> 8) != 0xBE && (code >> 8) != 0xBD && n >= 1 && params[0] < words.size()) w = words[params[0]];
        if ((code >> 8) == 0xBE) w += ' ';
        return w;
    });
    return out.simplified();
}

PartyDb& Db()
{
    static PartyDb db;
    return db;
}

void MenuParty::cartGoes()
{
    Db().loadRom(nullptr, 0);
    outfits.setRom(nullptr, 0);
    evPage.cartGoes();
    currencyPage.cartGoes();
}

// ---- reading (emulator thread) -------------------------------------------------------------
bool MenuParty::read(const MenuReader& r)
{
    const u32 party = r.d32(PartyData::OffParty);
    if (!g_partyWanted || !MenuReader::ram(party)) return false;
    look = UiLook::For(UiLook::Screen::Party, TouchControls::PhoneLayout());
    statsLook = UiLook::For(UiLook::Screen::Stats, TouchControls::PhoneLayout());
    PartyDb& db = Db();
    if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr)
    {
        db.loadRom(cart->GetROM(), cart->GetROMLength());
        outfits.setRom(cart->GetROM(), cart->GetROMLength());
        dressUp = outfits.props() > 0;
        TownMap::NoteRom(cart->GetROM(), cart->GetROMLength());   // (Fly: can our Town Map be drawn from this ROM?)
    }
    if (GameBag::Items().empty()) return false;   // (not our ROM's layout: the game's screen)
    if (tmMoves.empty()) for (int i = 0; i < GameBag::TmCount; i++) tmMoves.push_back(r.rd16(GameBag::TmTable + 2 * i));
    Data d;
    d.party = party;
    d.gameData = r.d32(PartyData::OffGameData);
    d.mode = r.d8(PartyData::OffMode);
    d.allows = r.d8(PartyData::OffAllows);
    d.item = r.d16(PartyData::OffItem);
    d.results = r.d32(PartyData::OffResults);
    for (int i = 0; i < 11; i++) d.checks[i] = r.d8(PartyData::OffChecks + i);
    // the party's Pokemon, found and decoded by the game data reader (GameData.h)
    const std::vector<DuoMon> got = GameData::Party(r.nds, party);
    for (int i = 0; i < int(got.size()); i++)
    {
        const DuoMon& g = got[i];
        Mon m;
        m.skills = r.d8(PartyData::OffSkills + 2 * i) | r.d8(PartyData::OffSkills + 1 + 2 * i) << 8;
        if (g.species)
        {
            m.valid = true;
            m.record = g;
            m.pid = g.pid;
            m.species = g.species;
            m.item = g.item;
            m.ability = g.ability;
            for (int k = 0; k < 4; k++) m.moves[k] = g.moves[k];
            m.egg = g.egg;
            m.form = g.form;
            m.gender = g.gender;
            m.rarity = g.rarity;
            if (g.nicknamed) m.nickname = GameData::Name(g.nickname, 12);
            m.status = g.status;
            m.level = g.level;
            m.hp = g.hp;
            m.maxHp = g.stats[0];
        }
        d.mons.push_back(m);
    }
    monUse = d.mode != PickMonUse ? nullptr : CandyPick::Is(d.item) ? static_cast<MonUse*>(&candy)
             : ExpPick::Is(d.item) ? static_cast<MonUse*>(&expCandy) : &currency;
    if (currencyPage.up() && !currencyHere()) currencyPage.close();
    std::vector<u8> records;
    bool affixesOn = true;
    if (monUse || pageUp())
    {
        records = GameRam::PartyRecordsAt(r.nds, party);
        affixesOn = !(NewGameSetup::CurrentSettings(r.nds, GameRam::PlayerStateOf(d.gameData)) & NewGameSetup::NoAffixes);
    }
    const MonUse::Source source{r.nds, d.gameData, r.d32(PartyData::OffTrainerCard), d.item, r.levelCap, affixesOn, got, records};
    if (monUse) monUse->read(source);
    if (evPage.up()) evPage.read(source, d.allows & AllowsEvs);
    CurrencyPage::Counts currencies{};   // (how many of each the Bag holds: Fragments are key items)
    // the bag's holdable items (for Give), and how many there are of the pick's item (a key item, a TM: every pocket)
    if (u32 bag = r.d32(PartyData::OffBag); MenuReader::ram(bag))
    {
        std::vector<u8> raw(BagBytes);
        r.read(bag, raw.data(), int(raw.size()));
        for (int p = 0; p < GameBag::Pockets; p++)
            for (int i = 0; i < PocketSlots[p]; i++)
            {
                const u8* e = &raw[PocketOffset[p] + 4 * i];
                const int item = R16(e), count = R16(e + 2);
                if (item == d.item) d.itemCount += count;
                if (const int job = count ? duo_currency_job(u16(item)) : 0; job >= 1 && job <= CurrencyPage::Jobs) currencies[job - 1] += count;
                if (p == GameBag::PocketTMs || p == GameBag::PocketKey || item == 0 || count == 0 || !holdable(item)) continue;
                d.bag.push_back({item, count});
            }
    }
    if (u32 pi = r.d32(PartyData::OffPlayerInfo); MenuReader::ram(pi)) { d.player = r.name(pi); d.rosa = r.rd8(pi + 0x1D) == 1; }
    // the party tier and the count to the next (the engine's rule: PartyTierView.h)
    tierView.update(r.nds, GameRam::PlayerStateOf(r.d32(PartyData::OffGameData)));
    d.tier = tierView.now();
    data = d;
    currencyPage.read(source, currencies);
    framesSinceA++;
    if (wasCalm != pressedCalmly()) { wasCalm = !wasCalm; if (host) host->redraw(); }   // (the "Use it on" button lights up again)
    cursor = std::clamp(cursor, 0, std::max(0, int(data.mons.size()) - 1));
    // the last command's result, once (none counted yet: the party opened anew, partyOpen() starts at 0, so what came last
    // was another opening's and is no result of this one)
    if (!resultsKnown || d.results == 0) { resultsKnown = true; lastResults = d.results; }
    else if (d.results != lastResults)
    {
        lastResults = d.results;
        data.results = lastResults - 1;   // (state()'s "results" moves on only once the result is taken)
        takeResult(r.d16(PartyData::OffResult), r.d16(PartyData::OffLine), r.d16(PartyData::OffResultItem), r.d8(PartyData::OffSlot),
                   r.d8(PartyData::OffSlot2), r.d8(PartyData::OffAmount));
        data.results = lastResults;
    }
    return true;
}

// The summary's CHANGE (StatsTrip.h): the Stats page is up before the first read(), which fills it
void MenuParty::askedFor(MenuHost& h)
{
    host = &h;
    fromSummary = h.statsTrip().leaving();
    if (!fromSummary) return;
    h.statsTrip().arrived();
    cursor = h.statsTrip().slot();
    openStats();
}

void MenuParty::openStats()
{
    evPage.open(cursor);
    evScroll.reset();
    evMore.opened();
}

void MenuParty::opened()
{
    letGoAffixes(true);   // (the party closed under a finger: that touch is no hold here)
    // The game asks again after carrying out an answer (Give from the X menu or a pick from
    // the Bag), so the host calls opened() again once that answer's result is in (taken while
    // it waited): keep what it brought (the "already holding ... switch?" question with its
    // Yes / No, the game's line) instead of wiping it. Only until the player's next input
    // (pad / lift / key / act clear tookResult). Before, the question showed for a frame.
    if (std::exchange(tookResult, false) && !fromSummary) return;
    endPick();
    if (!std::exchange(fromSummary, false))
    {
        evPage.close();
        currencyPage.close();
        if (host) host->statsTrip().end();
    }
    zone = Cards;
    modal = NoModal;
    moving = -1;
    sharing = -1;
    actionFocus = 0;
    flyFrom = -1;
    if (data.mode != PickNone) message.clear();
}

// ---- the buttons (emulator thread) ---------------------------------------------------------
void MenuParty::pad(MenuHost& h, const MenuPad& p)
{
    host = &h;
    const bool calm = pressedCalmly();
    if (p.a) pressedNow();
    if (p.any()) tookResult = false;
    if (evPage.up())
    {
        if (p.start || p.x) { h.close(); return; }
        if (p.b) leaveStats(h);
        else sendEvs(h, evPage.pad(p));
        if (p.dy && evScrolls()) evScroll.go(evScroll.end() * evPage.row() / 5);   // (every row shows, the last one with the page's end)
        if (p.any()) h.redraw();
        return;
    }
    if (currencyPage.up())
    {
        if (p.start || p.x) { h.close(); return; }
        if (p.b) leaveCurrency(h);
        else sendCurrency(h, currencyPage.pad(p, calm, selected() ? monName(*selected()) : QString()));
        if (p.any()) h.redraw();
        return;
    }
    if (!message.isEmpty() && p.any() && modal == NoModal && !messageSticky) { message.clear(); h.redraw(); if (p.a || p.b) return; }
    if (modal == GivePick)
    {
        const int n = int(data.bag.size());
        if (p.b || n == 0) { modal = NoModal; h.redraw(); return; }
        if ((p.dx || p.dy) && !giveScroll.staysVisible(giveFocus / GiveCols))   // (a drag left it out of view: the nearest row in view)
            giveFocus = std::clamp(giveScroll.nearestVisible(giveFocus / GiveCols) * GiveCols + giveFocus % GiveCols, 0, n - 1);
        else if (p.dx) giveFocus = std::clamp(giveFocus + p.dx, 0, n - 1);
        else if (p.dy) giveFocus = std::clamp(giveFocus + p.dy * GiveCols, 0, n - 1);
        if (p.a) give(h, data.bag[giveFocus].item, false);
        clampGive();
        h.redraw();
        return;
    }
    if (modal == SwapAsk)
    {
        if (p.dx || p.dy) confirmYes = !confirmYes;
        if (p.b || (p.a && !confirmYes)) { modal = NoModal; message.clear(); }
        else if (p.a) { modal = NoModal; give(h, askItem, true); }
        h.redraw();
        return;
    }
    if (pick == PickIsDone)   // carried out here (Give, a MonUse): any button goes back to the Bag
    {
        if (p.dy && paperScrolls()) { paperScroll.wheel(p.dy); h.redraw(); }   // (it is read to its end first)
        else if (p.any()) backToBag(h);
        return;
    }
    if (moving >= 0 || sharing >= 0)
    {
        if (p.b) { moving = sharing = -1; h.redraw(); return; }
        if (p.dx || p.dy) stepCursor(p);
        if (p.a || (p.select && moving >= 0)) chooseTarget(h, cursor);
        h.redraw();
        return;
    }
    if (zone == Actions)
    {
        const std::vector<Action> acts = actions();
        if (acts.empty() || p.b || (p.dx < 0 && actionCol(actionFocus) == 0)) { zone = Cards; h.redraw(); return; }
        if (p.dy || p.dx) actionFocus = stepAction(acts, actionFocus, p.dx, p.dy);
        if (p.a && calm) perform(h, acts[std::clamp(actionFocus, 0, int(acts.size()) - 1)].key);
        h.redraw();
        return;
    }
    // the cards
    if (p.b) { h.answer(CmdPartyBack); return; }
    if (p.start || p.x) { h.close(); return; }
    if (data.mode != PickNone)
    {
        if (monUse && p.dx > 0 && cursor % 2 == 1) { zone = Actions; actionFocus = 0; h.redraw(); return; }
        if (p.dx || p.dy) { stepCursor(p); h.redraw(); }
        if (p.a) choose(h, cursor);
        return;
    }
    if (p.l || p.r) { if (validMon(cursor)) perform(h, "summary"); return; }
    if (p.select && validMon(cursor)) { moving = cursor; message.clear(); h.redraw(); return; }
    if (p.dx > 0 && cursor % 2 == 1) { zone = Actions; actionFocus = 0; h.redraw(); return; }
    if (p.dx || p.dy) { stepCursor(p); h.redraw(); return; }
    if (p.a && validMon(cursor)) { zone = Actions; actionFocus = 0; h.redraw(); }
}

// ---- drawing (GUI thread) ------------------------------------------------------------------
void MenuParty::paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    host = &h;
    if (inLook() && evPage.up()) paintEvLook(p, c, h, keep);
    else if (inLook() && currencyPage.up()) paintCurrencyLook(p, c, h, keep);
    else if (inLook()) paintLook(p, c, h, keep);
    else paintToday(p, c, h, keep);
}

// ---- touch (GUI thread) --------------------------------------------------------------------
// the Give list follows the finger (MenuScroll: docs/MENUS.md "Scrolling")
void MenuParty::press(MenuHost& h, QPointF at)
{
    targets.press(at);
    if (evScrolls() && evView.contains(at)) evScroll.press(at, NowMs(h));
    if (modal == GivePick && giveScroll.press(at, lastHits.giveArea, giveMore.grip(lastHits.giveBar))) h.redraw();
    letGoAffixes(true);
    onAffixes = lastHits.affixCard.contains(at);
    if (paperScrolls() && paperView.contains(at)) paperScroll.press(at, NowMs(h));
    if (pick == PickIsDone) { onResult = monUse && monUse->pressResult(at); if (onResult) h.redraw(); return; }
    if (modal == NoModal && !pageUp() && !onAffixes) cards.press(at, AffixLines::NowMs());
}

void MenuParty::drag(MenuHost& h, QPointF from, QPointF to)
{
    targets.drag(to);
    if (evScrolls() && evScroll.drag(to, NowMs(h))) { targets.lost(); h.redraw(); return; }
    if (paperScrolls() && paperScroll.drag(to, NowMs(h))) { letGoAffixes(true); targets.lost(); h.redraw(); return; }   // (nor is an affix under it asked for)
    if (giveScroll.drag(to)) { targets.lost(); h.redraw(); }   // (the list follows the finger: no tap)
    // (moved: a drag onto another card, not a hold)
    if (!cardHeld && QLineF(from, to).length() > lastHits.panel.height() * 0.03) cards.release(true, AffixLines::NowMs());
}

void MenuParty::lost(MenuHost& h)
{
    targets.lost();
    giveScroll.letGo();
    evScroll.letGo();
    paperScroll.letGo();
    letGoAffixes(true);
    h.redraw();
}

void MenuParty::wheel(MenuHost& h, int steps)
{
    if (evScrolls()) evScroll.wheel(steps);
    else if (paperScrolls()) paperScroll.wheel(steps);
    else if (modal == GivePick) giveScroll.wheel(steps);
    else return;
    h.redraw();
}

bool MenuParty::scrollStick(MenuHost& h, float y)
{
    const bool gives = inLook() && modal == GivePick && giveScroll.maxTop() > 0;
    if (!evScrolls() && !paperScrolls() && !gives) return false;
    if (gives ? giveScroll.stick(y, NowMs(h)) : (evScrolls() ? evScroll : paperScroll).stick(y, NowMs(h))) h.redraw();
    return true;
}

void MenuParty::tick(MenuHost& h)
{
    // a finger that has stayed on a card: that Pokemon's affixes, until it is let go
    if (cardHeld || modal != NoModal || pageUp() || !cards.heldLong(AffixLines::NowMs()) || !validMon(cards.pressedOn())) return;
    cardHeld = true;
    cursor = cards.pressedOn();
    h.redraw();
}

void MenuParty::lift(MenuHost& h, QPointF from, QPointF to)
{
    tookResult = false;
    host = &h;
    const Tap tapped = inLook() ? tappedInLook(from, to) : tappedToday(from, to);
    const bool scrolled = paperScrolls() && paperScroll.lift(to, NowMs(h));
    if (letGoAffixes(false) || scrolled) { h.redraw(); return; }   // (held for its affixes, or the paper pulled: no tap)
    // (the affix card is no button, and hides those under it. onAffixes: it may be gone by now)
    if (std::exchange(onAffixes, false) || lastHits.affixCard.contains(to)) return;
    if (giveScroll.lift(to)) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    if (evScrolls() && evScroll.lift(to, NowMs(h))) { h.redraw(); return; }
    if (evPage.up())
    {
        // (the look's cross leaves the menus, as on every page of it; its arrow and today's button lead back)
        if (tapped.name == "party.close" && statsLook) { h.close(); return; }
        const QString key = statsLook ? (tapped.name.startsWith(EvPageLook::Target) ? tapped.name.mid(int(qstrlen(EvPageLook::Target))) : QString()) : evPage.keyAt(from, to);
        if (tapped.name == "party.close" || tapped.name == "party.back") leaveStats(h);
        else if (!key.isEmpty()) sendEvs(h, evPage.press(key));
        h.redraw();
        return;
    }
    if (currencyPage.up())
    {
        const QString target = CurrencyPageLook::Target;
        if (tapped.name == "party.close") { h.close(); return; }
        if (tapped.name == "party.back") leaveCurrency(h);
        else if (tapped.name.startsWith(target))
        {
            const bool calm = pressedCalmly();
            pressedNow();   // (a tap counts as an A does: quick taps use nothing more)
            sendCurrency(h, currencyPage.press(tapped.name.mid(target.size()), calm, selected() ? monName(*selected()) : QString()));
        }
        h.redraw();
        return;
    }
    tap(h, tapped);
}

std::vector<std::pair<QString, QRectF>> MenuParty::todaysTargets() const
{
    std::vector<std::pair<QString, QRectF>> at;
    if (modal != NoModal)
    {
        for (const auto& [key, r] : lastHits.modal) at.emplace_back(modal == SwapAsk ? "party.ask." + key : key == "cancel" ? QString("party.give.back") : "party.give." + key, r);
        return at;
    }
    for (const auto& [i, r] : lastHits.cards) at.emplace_back(QString("party.mon.%1").arg(i), r);
    for (const auto& [key, r] : lastHits.actions) at.emplace_back("party.do." + key, r);
    at.emplace_back("party.close", lastHits.close);
    return at;
}

MenuParty::Tap MenuParty::tappedToday(QPointF from, QPointF to) const
{
    QString first, last;
    for (const auto& [name, r] : todaysTargets())
    {
        if (r.contains(from) && r.contains(to)) return {name, {}};
        if (r.contains(from) && name.startsWith("party.mon.")) first = name;
        if (r.contains(to) && name.startsWith("party.mon.")) last = name;
    }
    if (!first.isEmpty() && !last.isEmpty()) return {first, last};
    const QRectF& all = modal != NoModal ? lastHits.modalBox : lastHits.panel;
    return {!all.isEmpty() && !all.contains(from) && !all.contains(to) ? Beside : QString(), {}};
}

MenuParty::Tap MenuParty::tappedInLook(QPointF from, QPointF to)
{
    const QString first = targets.at(from), last = targets.at(to), tapped = targets.lift(to);
    if (first.isEmpty() && last.isEmpty()) return {Beside, {}};
    if (first != last && first.startsWith("party.mon.") && last.startsWith("party.mon.")) return {first, last};
    return {tapped, {}};
}

// A tap, by its name, whichever look it was on
void MenuParty::tap(MenuHost& h, const Tap& t)
{
    const auto after = [](const QString& name, const char* start) { return name.startsWith(start) ? name.mid(int(qstrlen(start))) : QString(); };
    if (modal != NoModal)
    {
        const QString given = after(t.name, "party.give."), answer = after(t.name, "party.ask.");
        if (t.name == Beside) { modal = NoModal; h.redraw(); }
        else if (given == "back") modalTap(h, "cancel");
        else if (!given.isEmpty() && given[0].isDigit()) modalTap(h, given);
        else if (answer == "yes" || answer == "no") modalTap(h, answer);
        return;
    }
    if (pick == PickIsDone) { backToBag(h); return; }
    if (!messageSticky) message.clear();
    const auto cardAt = [&](const QString& name) { const QString slot = after(name, "party.mon."); return slot.isEmpty() ? -1 : slot.toInt(); };
    const int from = cardAt(t.name), onto = cardAt(t.onto);
    if (onto >= 0)   // a drag from one card onto another = Switch (the phone's long-press drag)
    {
        if (data.mode == PickNone && moving < 0 && sharing < 0 && validMon(from) && validMon(onto)) h.answer(CmdPartySwap, u32(from), u32(onto));
        return;
    }
    if (from >= 0)
    {
        if (moving >= 0 || sharing >= 0) { cursor = from; chooseTarget(h, from); return; }
        // (a MonUse: a tap only selects, its button carries it out)
        if (data.mode != PickNone && !monUse && cursor == from) { choose(h, from); return; }
        cursor = from;
        zone = Cards;
        h.redraw();
        return;
    }
    if (const QString key = after(t.name, "party.do."); !key.isEmpty()) { perform(h, key); return; }
    if (t.name == "party.back") { goBack(h); return; }
    if (t.name == "party.close" && inLook()) { h.close(); return; }   // (as the Bag's cross)
    if (t.name == "party.close" || t.name == Beside) h.answer(CmdPartyBack);
}

// The new look's arrow: a step back, as B
void MenuParty::goBack(MenuHost& h)
{
    if (moving >= 0 || sharing >= 0) moving = sharing = -1;
    else if (itemMenu) { itemMenu = false; actionFocus = 0; }
    else if (zone == Actions) zone = Cards;
    else { h.answer(CmdPartyBack); return; }
    h.redraw();
}

// Back from the Stats page: to the party, or to the summary it was opened from (StatsTrip.h)
void MenuParty::leaveStats(MenuHost& h)
{
    StatsTrip& trip = h.statsTrip();
    if (trip.there())
    {
        trip.goBack();
        sent = "summary";
        h.answer(CmdPartyLeave, u32(trip.slot()), u32(CodeSummary));
    }
    else evPage.close();
    h.redraw();
}

bool MenuParty::key(MenuHost& h, int qtKey, const QString&)
{
    tookResult = false;
    host = &h;
    if (qtKey == Qt::Key_Escape)
    {
        if (evPage.up()) leaveStats(h);
        else if (currencyPage.up()) leaveCurrency(h);
        else if (modal != NoModal) { modal = NoModal; h.redraw(); }
        else if (moving >= 0 || sharing >= 0) { moving = sharing = -1; h.redraw(); }
        else backToBag(h);
        return true;
    }
    return false;
}

bool MenuParty::numberKey(MenuHost& h, int digit)
{
    if (digit < 1 || digit > int(data.mons.size()) || modal != NoModal || pageUp()) return false;
    cursor = digit - 1;
    h.redraw();
    return true;
}

void MenuParty::refused(int why)
{
    lastRefusal = why;
    if (host) host->statsTrip().refused();
    if (evPage.up()) { evPage.refused(why); return; }
    if (currencyPage.up()) { currencyPage.refused(why); return; }
    endPick();
    zone = Cards;
    messageSticky = false;
    message = why == WhyPartyMail ? QString("Mail is handled on the game's own screen: choose \"Game screen\".")
              : why == WhyPartyRule ? QString("That can't be done.")
              : why == WhyPartyNoItem ? QString("That item isn't in the Bag any more.")
              : why == WhyPartySlot ? QString("There's no Pokémon there.")
              : QString("The game didn't take that (reason %1).").arg(why);
    if (monUse) message += " Nothing was used.";
}

// ---- control port --------------------------------------------------------------------------
QJsonObject MenuParty::state() const
{
    const PartyDb& db = Db();
    QJsonArray mons, acts, bag, modalRects;
    for (int i = 0; i < int(data.mons.size()); i++)
    {
        const Mon& m = data.mons[i];
        QJsonObject o{{"slot", i}, {"species", m.species}, {"name", monName(m)}, {"level", m.level}, {"hp", m.hp},
                      {"max_hp", m.maxHp}, {"item", m.item}, {"egg", m.egg}, {"status", statusName(m.status)},
                      {"rarity", m.rarity}, {"tag", tagFor(i)}};
        if (monUse)
        {
            const QJsonObject said = monUse->monJson(i);
            for (auto it = said.begin(); it != said.end(); ++it) o[it.key()] = it.value();
        }
        QJsonArray sk, mv;
        for (int code : fieldCodes(m)) sk.append(SkillForCode(code)->key);
        for (int k = 0; k < 4; k++) mv.append(m.moves[k]);
        o["skills"] = sk;
        o["moves"] = mv;
        for (const auto& [index, r] : lastHits.cards) if (index == i) o["rect"] = RectJson(r);
        mons.append(o);
    }
    for (const Action& a : actions())
    {
        QJsonObject o{{"key", a.key}, {"label", a.label}, {"enabled", a.enabled}};
        for (const auto& [key, r] : lastHits.actions) if (key == a.key) o["rect"] = RectJson(r);
        acts.append(o);
    }
    for (const BagItem& b : data.bag) bag.append(QJsonObject{{"item", b.item}, {"name", ItemNamed(b.item)}, {"count", b.count}});
    for (const auto& [key, r] : lastHits.modal) modalRects.append(QJsonObject{{"key", key}, {"rect", RectJson(r)}});
    QJsonArray checks;
    for (int i = 0; i < 11; i++) checks.append(data.checks[i]);
    static const char* modes[] = {"", "give", "use", "teach", "evolve"};
    QJsonObject result;   // a MonUse's result card, while it shows
    if (pick == PickIsDone && monUse) { result = monUse->resultJson(); result["ok_rect"] = RectJson(lastHits.usedOk); }
    return QJsonObject{{"mode", monUse ? monUse->key() : QString(modes[std::clamp(data.mode, 0, 4)])}, {"item", data.item}, {"item_count", data.itemCount}, {"mons", mons}, {"cursor", cursor},
                       {"zone", zone == Actions ? "actions" : "cards"}, {"actions", acts}, {"action_focus", actionFocus},
                       {"moving", moving}, {"sharing", sharing},
                       {"modal", modal == GivePick ? "give" : modal == SwapAsk ? "swap" : ""}, {"modal_rects", modalRects},
                       {"bag", bag}, {"message", message}, {"strip", stripText()}, {"results", int(data.results)},
                       {"last_result", lastResult}, {"last_line", lastLine}, {"last_refusal", lastRefusal},
                       {"pick_done", pick == PickIsDone}, {"use_result", result}, {"confirm_yes", confirmYes}, {"calm", pressedCalmly()}, {"share_ok", (data.allows & AllowsShare) != 0}, {"ev_page", evPage.up() ? evPage.json() : QJsonObject()}, {"currency_page", currencyPage.up() ? currencyPage.json() : QJsonObject()}, {"ev_scroll", evScroll.json()}, {"ev_view", RectJson(evView)}, {"ev_more", evMore.state()},
                       {"paper_scroll", paperScroll.json()}, {"paper_view", RectJson(paperView)}, {"paper_more", paperMore.state()}, {"checks", checks},
                       {"panel", RectJson(lastHits.panel)}, {"close", RectJson(lastHits.close)},
                       {"texts", int(db.text.size())}, {"player", data.player},
                       {"fly_from", flyFrom}, {"fly_to", flyTo}, {"sent", sent}, {"party_tier", data.tier.json()},
                       {"tier_rect", RectJson(lastHits.tier)}, {"affix_card", affixCardJson()},
                       {"look", inLook()}, {"give_focus", giveFocus}, {"give_moving", giveScroll.moving()}, {"give_scroller", giveScroll.json()}, {"give_more", giveMore.state()}, {"give_bar", RectJson(lastHits.giveBar)}, {"held", targets.pressed()}, {"back", RectJson(inLook() ? targets.rect("party.back") : QRectF())},
                       {"affix_help", anyAffixes() ? AffixLines::HelpFor(affixKey, "a Pokémon", "affixes").full() : QString()}};
}

// menu_act: {"act": "select", "slot": n}, {"act": "action", "key": "summary" | "switch" | "take" |
// "give" | "game" | a field move's key}, {"act": "switch", "from": a, "to": b}, {"act": "give",
// "slot": n, "item": id, "swap": bool}, {"act": "take", "slot": n}, {"act": "share", "from": a, "to":
// b}, {"act": "pick", "slot": n} (a pick from the Bag), {"act": "back"}, {"act": "party_screen", "on": bool}
QString MenuParty::act(MenuHost& h, const QJsonObject& a)
{
    tookResult = false;
    host = &h;
    const QString what = a["act"].toString();
    if (what == "party_screen") { g_partyWanted = a["on"].toBool(true); return {}; }
    if (what == "townmap_screen") { TownMap::SetWanted(a["on"].toBool(true)); return {}; }   // (Fly: ours or the game's town map)
    if (what == "back")
    {
        if (evPage.up()) leaveStats(h);
        else if (currencyPage.up()) leaveCurrency(h);
        else h.answer(CmdPartyBack);
        return {};
    }
    if (what == "select")
    {
        const int s = a["slot"].toInt(-1);
        if (!validMon(s)) return "no Pokemon in that slot";
        cursor = s;
        h.redraw();
        return {};
    }
    if (what == "action")
    {
        if (a.contains("slot")) { if (!validMon(a["slot"].toInt())) return "no Pokemon in that slot"; cursor = a["slot"].toInt(); }
        const QString key = a["key"].toString();
        for (const Action& x : actions())
            if (x.key == key) { if (!x.enabled) return "not usable: " + x.label; perform(h, key); return {}; }
        return "this Pokemon has no action " + key;
    }
    if (what == "switch") { h.answer(CmdPartySwap, u32(a["from"].toInt()), u32(a["to"].toInt())); return {}; }
    if (what == "take") { h.answer(CmdPartyTake, u32(a["slot"].toInt())); return {}; }
    if (what == "give") { cursor = a["slot"].toInt(); give(h, a["item"].toInt(), a["swap"].toBool()); return {}; }
    if (what == "share") { h.answer(CmdPartyShare, u32(a["from"].toInt()), u32(a["to"].toInt())); return {}; }
    if (what == "pick") { if (data.mode == PickNone) return "not a pick from the Bag"; choose(h, a["slot"].toInt()); return {}; }
    if (what == "answer")   // the swap question: {"act": "answer", "yes": bool}
    {
        if (modal != SwapAsk) return "no question up";
        modal = NoModal;
        if (a["yes"].toBool()) give(h, askItem, true);
        else message.clear();
        return {};
    }
    if (what == "fly")   // Fly to a row without our Town Map (tests): {"act": "fly", "slot": n, "row": r}
    {
        if (!validMon(a["slot"].toInt(-1))) return "no Pokemon in that slot";
        h.answer(CmdPartyFly, u32(a["slot"].toInt()), u32(a["row"].toInt()));
        return {};
    }
    if (what == "dismiss") { if (pick == PickIsDone) backToBag(h); message.clear(); return {}; }
    return "unknown act (select, action, switch, give, take, share, pick, answer, dismiss, fly, back, close, party_screen, townmap_screen)";
}

QString MenuParty::monName(const Mon& m) const
{
    if (m.egg) return "Egg";
    if (!m.nickname.isEmpty()) return m.nickname;
    return Or(GameData::SpeciesName(m.species), QString("#%1").arg(m.species));
}

QString MenuParty::statusName(u32 st)
{
    if (st & 7) return "SLP";
    if (st & 0x88) return "PSN";
    if (st & 0x10) return "BRN";
    if (st & 0x20) return "FRZ";
    if (st & 0x40) return "PAR";
    return {};
}

bool MenuParty::holdable(int item) const
{
    const ItemFacts& f = Db().fact(item);
    return GameBag::CanGive(item) && f.pocket != GameBag::PocketTMs && f.pocket != GameBag::PocketKey;
}

// the field moves the game lists for a Pokemon, in its move order
std::vector<int> MenuParty::fieldCodes(const Mon& m) const
{
    std::vector<int> out;
    for (int k = 0; k < 4; k++)
        if (const Skill* s = SkillForMove(m.moves[k]))
            if ((m.skills >> (s->code - SkillFirst)) & 1 && std::find(out.begin(), out.end(), s->code) == out.end()) out.push_back(s->code);
    return out;
}

bool MenuParty::canLearnTm(const Mon& m, int item) const
{
    const PartyDb& db = Db();
    const int bit = item >= 328 && item <= 419 ? item - 328 : item >= 618 && item <= 620 ? 92 + item - 618 : item >= 420 && item <= 425 ? 95 + item - 420 : -1;
    if (bit < 0 || m.species <= 0 || m.species >= int(db.tmCompat.size())) return false;
    return (db.tmCompat[m.species][bit >> 3] >> (bit & 7)) & 1;
}

bool MenuParty::evolvesWith(const Mon& m, int item) const
{
    const PartyDb& db = Db();
    if (m.species <= 0 || m.species >= int(db.evolutions.size())) return false;
    for (const auto& e : db.evolutions[m.species])
        if ((e[0] == 8 || e[0] == 17 || e[0] == 18) && e[1] == item && e[2] != 0) return true;
    return false;
}

// a pick's tag for a card (the game's ABLE / NOT ABLE / LEARNED, system text 178 149-151)
QString MenuParty::tagFor(int i) const
{
    if (!validMon(i) || data.mode == PickNone || data.mode == PickGive) return {};
    const Mon& m = data.mons[i];
    if (data.mode == PickTeach)
    {
        const int mv = tmMove(data.item);
        if (m.egg) return "NOT ABLE";
        for (int k = 0; k < 4; k++) if (m.moves[k] == mv && mv) return "LEARNED";
        return canLearnTm(m, data.item) ? "ABLE" : "NOT ABLE";
    }
    if (monUse) return monUse->able(i) ? "ABLE" : "NOT ABLE";
    if (data.mode == PickEvolve) return !m.egg && evolvesWith(m, data.item) ? "ABLE" : "NOT ABLE";
    return {};
}

// ---- what the game offers for the Pokemon picked (its sub-menu: SUMMARY, field moves, SWITCH, ITEM)
std::vector<MenuParty::Action> MenuParty::actions(bool behind) const
{
    std::vector<Action> out;
    const Mon* m = selected();
    const Theme& t = host ? host->theme() : themeFallback();
    if (monUse == &currency && m && currencyHere())
    {
        out.push_back({"currency", QString("Choose %1").arg(monName(*m)), "", t.accent(AccentBag), !m->egg});
        return out;
    }
    if (monUse && m)
    {
        out.push_back({"use_item", QString("Use it on %1").arg(monName(*m)), "", t.accent(AccentBag), monUse->able(cursor) && pressedCalmly()});
        return out;
    }
    if (data.mode != PickNone || !m || (!behind && (moving >= 0 || sharing >= 0))) return out;
    if (itemMenu)
    {
        out.push_back({"give", m->item ? "Give another item" : "Give an item", "Held item", t.accent(AccentTrainer), !m->egg});
        if (m->item) out.push_back({"take", "Take " + ItemNamed(m->item), "Held item", t.accent(AccentTrainer), true});
        out.push_back({"item_back", "Back", "", QColor(), true});
        return out;
    }
    // Summary | Moves (the Moves page, MovesPage.h: changing moves any time)
    // Stats (its EVs: EvPage.h) | Dress up (the dressing room, MenuDressing.h: a ROM with outfits) | Switch
    // (| Currency: its currency screen, where the new look draws it)
    const int first = currencyHere() ? 3 : 2;
    out.push_back({"summary", "Summary", "", t.accent(AccentPokemon), true, 0, first});
    out.push_back({"moves", "Moves", "", t.accent(AccentPokemon), !m->egg, 1, first});
    if (currencyHere()) out.push_back({"currency", "Currency", "", t.accent(AccentPokemon), !m->egg, 2, first});
    const int second = dressUp ? 3 : 2;
    out.push_back({"stats", "Stats", "", t.accent(AccentPokemon), EvPage::WhyNot(m->egg, true).isEmpty(), 0, second});
    if (dressUp) out.push_back({"dress", "Dress up", "", t.accent(AccentPokemon), true, 1, second});   // (an Egg: it says why not)
    out.push_back({"switch", "Switch", "", QColor(), data.mons.size() > 1, second - 1, second});
    const std::vector<int> codes = m->egg ? std::vector<int>() : fieldCodes(*m);
    if (!m->egg)   // the field moves, two in a row (an odd last one has its row to itself)
    {
        for (size_t i = 0; i < codes.size(); i++)
        {
            const Skill* s = SkillForCode(codes[i]);
            const bool alone = i % 2 == 0 && i + 1 == codes.size();
            out.push_back({s->key, GameData::MoveNamed(s->move), "Field moves", t.accent(AccentBag), true, alone ? -1 : int(i % 2), 2});   // (the mock-up: blue)
        }
    }
    const bool share = inLook() && !codes.empty();   // (the new look's column has no room for all the sections one under another)
    if (!m->egg) out.push_back({"item", m->item ? "Held item · " + ItemNamed(m->item) : "Held item · Give", "Held item", t.accent(AccentTrainer), true, share ? 0 : -1, share ? 2 : 1});
    out.push_back({"game", "Game screen", "Other", QColor(), true, share ? 1 : -1, share ? 2 : 1});
    return out;
}

int MenuParty::stepAction(const std::vector<Action>& acts, int i, int dx, int dy) const
{
    const int n = int(acts.size());
    const int col = std::max(0, acts[i].col);
    if (dx > 0 && acts[i].col >= 0 && col < acts[i].cols - 1 && i + 1 < n) return i + 1;
    if (dx < 0 && col > 0) return i - 1;
    if (dy > 0) { const int j = acts[i].col >= 0 ? i + (acts[i].cols - col) : i + 1; return std::min(n - 1, j); }   // (the next row's first)
    if (dy < 0)
    {
        int j = i - col - 1;   // (the row above's last; then its first)
        if (j >= 0 && acts[j].col > 0) j -= acts[j].col;
        return std::max(0, j);
    }
    return i;
}

void MenuParty::stepCursor(const MenuPad& p)
{
    const int n = int(data.mons.size());
    if (n == 0) return;
    int i = cursor;
    if (p.dx > 0 && i % 2 == 0 && i + 1 < n) i++;
    if (p.dx < 0 && i % 2 == 1) i--;
    if (p.dy > 0 && i + 2 < n) i += 2;
    if (p.dy < 0 && i - 2 >= 0) i -= 2;
    cursor = i;
}

void MenuParty::perform(MenuHost& h, const QString& key)
{
    const Mon* m = selected();
    if (!m) return;
    message.clear();
    messageSticky = false;
    if (key == "use_item") { useItem(h); return; }
    if (key == "currency") { openCurrency(h, data.mode == PickMonUse ? data.item : 0); return; }
    sent = key;
    if (key == "summary") { h.answer(CmdPartyLeave, u32(cursor), u32(CodeSummary)); return; }   // (our summary card draws itself over the game's)
    if (key == "moves")   // the Moves page over this one (MovesPage.h); the party shows again when it closes
    {
        if (!m->egg && MenuReader::ram(data.party)) h.openMovesPage(MovesRom::PartyRecord(data.party, cursor), cursor);
        h.redraw();
        return;
    }
    if (key == "stats") { if (EvPage::WhyNot(m->egg, true).isEmpty()) openStats(); h.redraw(); return; }
    if (key == "dress")
    {
        message = Dressing::Open(h, data.party, cursor, m->egg, GameRam::PlayerStateOf(data.gameData));
        h.redraw();
        return;
    }
    if (key == "switch") { moving = cursor; zone = Cards; h.redraw(); return; }
    if (key == "item") { itemMenu = true; actionFocus = 0; h.redraw(); return; }
    if (key == "item_back") { itemMenu = false; actionFocus = 0; h.redraw(); return; }
    if (key == "take") { h.answer(CmdPartyTake, u32(cursor)); return; }
    if (key == "give") { modal = GivePick; giveFocus = 0; giveScroll.reset(); giveMore.opened(); h.redraw(); return; }
    if (key == "game") { h.showGameScreen(); h.answer(CmdPartyLeave, 0, u32(CodeGame)); return; }
    for (const Skill& s : Skills)
        if (key == s.key)
        {
            if (s.code == ShareMilk || s.code == ShareSoft) { sharing = cursor; zone = Cards; message = Db().expand(17, {}); messageSticky = true; h.redraw(); return; }
            const int line = data.checks[s.code - SkillFirst];
            if (line) { message = Db().expand(line, {GameData::MoveNamed(s.move)}); h.redraw(); return; }
            if (s.code == 15)
            {
                // Fly: our Town Map in its fly mode over this screen (uncovered() sends the place
                // chosen); without it the game's own town map (its cursor on the touch screen)
                TownMap::SetMode(TownMap::Fly);
                if (TownMap::Usable() && h.openOver(TownMap::ScreenId)) { flyFrom = cursor; return; }
                TownMap::SetMode(TownMap::Browse);
                h.showGameScreen();
            }
            h.answer(CmdPartyLeave, u32(cursor), u32(s.code));
            return;
        }
}

// Our Town Map closed over this screen: a Fly place chosen there goes to the game (its own Fly
// event follows: party_screen.h "Fly"); none (B) = back on the party as it was
void MenuParty::uncovered(MenuHost& h)
{
    host = &h;
    letGoAffixes(true);
    const int slot = flyFrom;
    flyFrom = -1;
    TownMap::FlyChoice choice;
    const bool chosen = TownMap::TakeFlyChoice(choice);
    if (slot < 0 || !chosen) { h.redraw(); return; }
    if (!validMon(slot) || choice.row < 0) return;
    flyTo = QString::fromStdString(choice.name);
    sent = "fly";
    h.answer(CmdPartyFly, u32(slot), u32(choice.row));
}

void MenuParty::chooseTarget(MenuHost& h, int target)
{
    if (!validMon(target)) return;
    if (moving >= 0)
    {
        const int from = moving;
        moving = -1;
        if (from != target) h.answer(CmdPartySwap, u32(from), u32(target));
        return;
    }
    if (sharing >= 0)
    {
        const int from = sharing;
        sharing = -1;
        messageSticky = false;
        message.clear();
        h.answer(CmdPartyShare, u32(from), u32(target));
    }
}

void MenuParty::give(MenuHost& h, int item, bool swap)
{
    if (!validMon(cursor)) return;
    askItem = item;
    message.clear();
    if (data.mode == PickGive) h.answer(CmdPartyPick, u32(cursor), swap ? 1u : 0u);
    else h.answer(CmdPartyGive, u32(cursor), u32(item), swap ? 1u : 0u);
    modal = NoModal;
}

void MenuParty::choose(MenuHost& h, int slot)
{
    if (!validMon(slot)) return;
    cursor = slot;
    message.clear();
    if (data.mode == PickGive) { give(h, data.item, false); return; }
    if (monUse == &currency && currencyHere() && !data.mons[slot].egg) { openCurrency(h, data.item); return; }
    if (monUse)   // on to its button, or why not
    {
        if (monUse->able(slot)) { zone = Actions; actionFocus = 0; }
        else message = monUse->says(slot);
        h.redraw();
        return;
    }
    // Use / Teach / an evolution item: the game's party screen carries it out (its HP bar, its
    // questions, an evolution), shown on the touch screen meanwhile; then the Bag comes back
    h.showGameScreen();
    h.answer(CmdPartyPick, u32(slot));
}

// A MonUse on the picked Pokemon: worked out here, written by the game, which takes the item with
// it (takeResult shows what came of it), or carried out by the game's own party screen, shown on
// the touch screen as in choose() (an EXP candy: the levels, the moves, an evolution). Not able, or the engine still loading: only the reason
// is said; nothing is sent, so nothing is taken.
void MenuParty::useItem(MenuHost& h)
{
    if (const auto send = monUse->use(cursor, monName(data.mons[cursor]), message))
    {
        sent = monUse->key();
        if (send->leaves) h.showGameScreen();
        else pick = PickIsSent;
        h.answer(send->cmd, send->a, send->b, send->c);
    }
    h.redraw();
}

bool MenuParty::currencyHere() const { return look && !TouchControls::PhoneLayout(); }

void MenuParty::openCurrency(MenuHost& h, int item)
{
    if (selected() && selected()->egg)   // (a dim button is still pressed)
    {
        message = "An Egg can't take it.";
        h.redraw();
        return;
    }
    pressedNow();
    currencyPage.open(cursor, item);
    message.clear();
    h.redraw();
}

// Back from the currency screen: to the Bag when a currency item was picked there, else to the party
void MenuParty::leaveCurrency(MenuHost& h)
{
    if (currencyPage.back()) { h.redraw(); return; }
    currencyPage.close();
    zone = Cards;
    if (data.mode == PickMonUse) backToBag(h);
    else h.redraw();
}

// Its press: the game writes, and the screen stays up; the party's cursor follows the one shown
void MenuParty::sendCurrency(MenuHost& h, const std::optional<MonUse::Command>& send)
{
    if (currencyPage.up()) cursor = currencyPage.shows();
    if (!send) return;
    sent = "currency";
    h.answer(send->cmd, send->a, send->b, send->c);
}

// The Stats page's press: the game writes the EVs, and the page stays up (opened() keeps it)
void MenuParty::sendEvs(MenuHost& h, const std::optional<MonUse::Command>& send)
{
    if (!send) return;
    sent = "stats";
    h.answer(send->cmd, send->a, send->b, send->c);
}

// A pick is over (or given up): the Bag comes back, and nothing of this pick shows on the next
void MenuParty::backToBag(MenuHost& h)
{
    endPick();
    tookResult = messageSticky = false;
    message.clear();
    h.answer(CmdPartyBack);
}

void MenuParty::modalTap(MenuHost& h, const QString& key)
{
    if (modal == GivePick)
    {
        if (key == "cancel") { modal = NoModal; h.redraw(); return; }
        const int i = key.toInt();
        if (i >= 0 && i < int(data.bag.size()))
        {
            if (giveFocus == i) give(h, data.bag[i].item, false);
            else giveFocus = i;
        }
        h.redraw();
        return;
    }
    if (modal == SwapAsk)
    {
        modal = NoModal;
        if (key == "yes") give(h, askItem, true);
        else message.clear();
        h.redraw();
    }
}

void MenuParty::clampGive()
{
    giveScroll.show(giveFocus / GiveCols);   // (the view moves only when the focus would leave it)
}

void MenuParty::takeResult(int result, int line, int item, int slot, int slot2, int amount)
{
    const PartyDb& db = Db();
    tookResult = true;
    lastResult = result;
    lastLine = line;
    const QString who = validMon(slot) ? monName(data.mons[slot]) : QString();
    messageSticky = false;
    if (result == PResultAsk)   // "already holding X: switch the two items?"
    {
        message = db.expand(line, {who, ItemNamed(item)});
        modal = SwapAsk;
        confirmYes = true;
        return;
    }
    if (result == PResultDone)
    {
        if (sent == "switch" || moving >= 0) message.clear();
        if (sent == "currency" && currencyPage.up()) currencyPage.used();
        if (pick == PickIsSent && monUse && validMon(slot))
        {
            monUse->used(slot);
            pick = PickIsDone;
        }
        zone = Cards;
        return;
    }
    if (result != PResultMessage) return;
    if (line == 45) message = db.expand(line, {who, QString::number(amount)});
    else if (line == 65) message = db.expand(line, {who, ItemNamed(item), ItemNamed(askItem)});
    else if (line == 171) { const Skill* s = SkillForCode(amount); message = db.expand(line, {s ? GameData::MoveNamed(s->move) : QString()}); }
    else message = db.expand(line, {who, ItemNamed(item)});
    if (data.mode == PickGive && (line == 92 || line == 65)) { pick = PickIsDone; messageSticky = true; }
    if (line == 92 || line == 65 || line == 63) itemMenu = false;
    (void)slot2;
}

// ---- the affixes ---------------------------------------------------------------------------
// The Pokemon under the cursor's affixes in numbers, over the right column, while their key is held
// (AffixLines.h) or a finger stays on its card
bool MenuParty::anyAffixes() const
{
    return !data.tier.affixesOff && std::any_of(data.mons.begin(), data.mons.end(), [](const Mon& m) { return hasAffixes(m); });
}

bool MenuParty::showsAffixes() const
{
    const Mon* m = selected();
    return m && hasAffixes(*m) && !data.tier.affixesOff && modal == NoModal && pick != PickIsDone && (affixKey.held || cardHeld);
}

// The touch on a card or on the result card's affixes is over; true: it was a hold, so no tap
bool MenuParty::letGoAffixes(bool lost)
{
    const qint64 now = AffixLines::NowMs();
    cards.release(lost, now);
    if (onResult && monUse) monUse->releaseResult(lost);
    const bool held = cardHeld || onResult;
    cardHeld = onResult = false;
    return held;
}

QJsonObject MenuParty::affixCardJson() const
{
    const Mon* m = selected();
    if (lastHits.affixCard.isEmpty() || !m) return {};
    QJsonArray lines;
    for (const AffixLines::Line& l : affixLines.of(m->record))
    {
        QJsonObject o = AffixLines::Json(l.shown(true));
        if (lines.size() < int(lastHits.affixPlaces.size())) o["rect"] = RectJson(lastHits.affixPlaces[size_t(lines.size())]);
        lines.append(o);
    }
    return {{"slot", cursor}, {"rect", RectJson(lastHits.affixCard)}, {"lines", lines}};
}

// ---- drawing helpers -----------------------------------------------------------------------
QString MenuParty::hintText() const
{
    if (data.mode != PickNone) return data.player.isEmpty() ? QString("from the Bag · A choose · B back") : "from the Bag · A choose · B back";
    if (moving >= 0) return "A: swap here · B: cancel";
    return (data.player.isEmpty() ? QString() : data.player + " · ") + "A choose · B back · Select: switch · L R: summary";
}

QString MenuParty::stripText() const
{
    const PartyDb& db = Db();
    if (!message.isEmpty()) return message;
    if (moving >= 0) return db.expand(LineMoveWhere, {}).isEmpty() ? QString("Move to where?") : db.expand(LineMoveWhere, {});
    if (data.mode == PickGive) return db.expand(LineGiveWhich, {});
    if (data.mode == PickTeach) return db.expand(LineTeachWhich, {});
    if (data.mode == PickUse || data.mode == PickEvolve || monUse) return db.expand(LineUseWhich, {});
    const Mon* m = selected();
    if (zone == Actions && m) return db.expand(LineDoWhat, {monName(*m)});
    return db.expand(LineChoose, {});
}

// ---- the new look (MenuPartyLook.h) ---------------------------------------------------------
PartyCard MenuParty::cardOf(int i) const
{
    PartyCard card;
    if (!validMon(i)) return card;
    const Mon& m = data.mons[i];
    card.there = true;
    card.egg = m.egg;
    card.name = monName(m);
    card.picture = GameData::MonIcon(m.egg ? 0 : m.species);
    const QString tag = tagFor(i);
    card.tag = moving == i ? PartyCard::Tag::Moving : tag == "ABLE" ? PartyCard::Tag::Able : tag == "LEARNED" ? PartyCard::Tag::Learned : tag == "NOT ABLE" ? PartyCard::Tag::NotAble : PartyCard::Tag::None;
    card.faded = (!m.egg && m.hp == 0) || card.tag == PartyCard::Tag::NotAble || card.tag == PartyCard::Tag::Moving;
    if (m.egg) return card;
    card.status = m.hp == 0 ? QString("FNT") : statusName(m.status);
    card.gender = m.gender;
    card.level = m.level;
    card.hp = m.hp;
    card.maxHp = m.maxHp;
    DuoSpeciesFacts sp;
    if (duo_data_species(u16(m.species), &sp))
        for (int k = 0; k < (sp.types[0] == sp.types[1] ? 1 : 2); k++) card.types[k] = GameData::TypeIcon(sp.types[k]);
    if (m.item) { card.item = ItemNamed(m.item); card.itemPicture = GameData::ItemIcon(m.item); }
    if (m.rarity > 0 || !data.tier.affixesOff) card.rarity = m.rarity;
    if (monUse)
    {
        const MonUse::OnCard on = monUse->onCard(i);
        card.gain = on.gain;
        card.rarityBelow = on.rarity >= 0;
    }
    return card;
}

PartyView::Tier MenuParty::tierNow() const
{
    const PartyTierView::Now& n = data.tier;
    PartyView::Tier t;
    t.known = n.known && !n.affixesOff;
    t.partners = n.partner > n.own;
    t.tier = n.tier;
    t.next = n.next;
    t.words = n.tier > 0 ? n.word.toUpper() + " PARTY" : QString("NO TIER");
    t.count = QString("%1 / %2 ").arg(n.reach).arg(n.minCount);
    t.nextWord = n.nextWord;
    return t;
}

PartyView::Held MenuParty::heldNow() const
{
    PartyView::Held held;
    held.picture = GameData::ItemIcon(data.item);
    held.name = ItemNamed(data.item);
    held.second = QString("×%1 in the Bag").arg(data.itemCount);
    held.words = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, data.item).simplified();
    const int move = data.mode == PickTeach ? tmMove(data.item) : 0;
    DuoMoveFacts m;
    if (!move || !duo_data_move(u16(move), &m)) return held;
    const auto number = [](int n) { return n ? QString::number(n) : QString("--"); };
    held.move = true;
    held.second = GameData::MoveNamed(move);
    held.type = GameData::TypeIcon(m.kind);
    held.facts = QString("Power %1  Accuracy %2  PP %3").arg(number(m.power), number(m.accuracy)).arg(m.pp);
    held.words = GameData::Text(DUO_TEXT_MOVE_DESCRIPTION, move).simplified();
    return held;
}

std::vector<PartyView::Button> MenuParty::buttons() const
{
    std::vector<PartyView::Button> out;
    const Mon* m = selected();
    const bool off = moving >= 0 || sharing >= 0;
    const std::vector<Action> acts = actions(true);
    for (int i = 0; i < int(acts.size()); i++)
    {
        const Action& a = acts[i];
        const bool picked = zone == Actions && i == actionFocus && modal == NoModal && !off;
        PartyView::Button b{"party.do." + a.key, a.label.toUpper(), a.section, QImage(), a.enabled ? picked ? UiState::Picked : UiState::Plain : picked ? UiState::LockedPicked : UiState::Locked, a.col, a.cols};
        if (a.key == "item")   // (its section says what it is)
        {
            b.words = m->item ? ItemNamed(m->item).toUpper() : QString("GIVE AN ITEM");
            if (m->item) b.icon = GameData::ItemIcon(m->item);
        }
        out.push_back(b);
    }
    return out;
}

MonPaper MenuParty::affixPaper(const Mon& m) const
{
    MonPaper paper{PaperPart::Who(monName(m), AffixScreens::TierName(m.rarity))};
    const std::vector<AffixLines::Line>& lines = affixLines.of(m.record);
    for (size_t i = 0; i < lines.size(); i++)
    {
        const AffixLines::Shown& shown = lines[i].shown(true);
        PaperPart part = PaperPart::Affix(shown.name, lines[i].prefix ? PaperPart::Tone::Prefix : PaperPart::Tone::Suffix);
        part.subtitle = shown.subtitle;
        part.text = shown.text;
        part.split = shown.split;
        part.affix = int(i);
        paper.push_back(part);
    }
    return paper;
}

QString MenuParty::said() const
{
    if (pick == PickIsDone && monUse) return monUse->headline();
    if (modal == SwapAsk) return Db().expand(LineChoose, {});   // (the question has its own box)
    if (modal == GivePick) return "Choose an item to give.";
    if (message.isEmpty() && itemMenu && zone == Actions && moving < 0 && sharing < 0 && data.mode == PickNone) return "Do what with the item?";
    return stripText();
}

// (nothing is named that does nothing now)
std::vector<UiPrompt> MenuParty::prompts() const
{
    using namespace UiButton;
    if (pick == PickIsDone) return {{{A}, "OK"}};
    if (modal == SwapAsk) return {};   // (the question and its YES / NO stand where they would)
    if (modal == NoModal && moving >= 0) return {{{A}, "SWAP HERE"}, {{B}, "CANCEL"}};
    if (modal == NoModal && sharing >= 0) return {{{A}, "CHOOSE"}, {{B}, "CANCEL"}};
    if (modal != NoModal || zone == Actions || data.mode != PickNone) return {{{A}, "CHOOSE"}, {{B}, "BACK"}};
    std::vector<UiPrompt> tips{{{A}, "CHOOSE"}};
    if (data.mons.size() > 1) tips.push_back({{Select}, "SWITCH"});
    tips.push_back({{L, R}, "SUMMARY"});
    tips.push_back({{B}, "BACK"});
    return tips;
}

void MenuParty::paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    affixKey = h.affixKey();
    if (monUse) monUse->setAffixKey(affixKey);
    UiPage page(p, c.room(UiPage::Low), *look, data.rosa, targets, keep);
    const Mon* m = selected();
    const bool done = pick == PickIsDone && monUse;
    PartyView v;
    v.tier = tierNow();
    for (int i = 0; i < int(v.cards.size()); i++) v.cards[i] = cardOf(i);
    v.picked = cursor;
    v.head = data.mode == PickNone;
    if (v.head && m) v.ability = GameData::AbilityName(m->ability);
    if (!v.head) v.held = heldNow();
    v.buttons = buttons();
    v.off = moving >= 0 || sharing >= 0;
    v.said = said();
    v.finger = affixKey.phone;
    v.whole = done || showsAffixes();
    if (done) v.paper = monUse->outcome();
    else if (v.whole) v.paper = affixPaper(*m);
    else if (monUse && m) v.paper = monUse->target(cursor, monName(*m));

    // how to see the affixes, or on the result their numbers: a button, or in words where no button does it
    const bool ofResult = done && std::any_of(v.paper.begin(), v.paper.end(), [](const PaperPart& part) { return part.affix >= 0; });
    const bool help = done ? ofResult : anyAffixes();
    const auto hint = [&](int a) { return h.controlHint(a); };
    std::vector<UiPrompt> ask;
    if (help && !affixKey.phone) ask.push_back({{KeyBindings::Buttons + HK_AffixNumbers}, done ? "HOLD FOR NUMBERS" : "HOLD FOR AFFIXES"});
    const UiPrompts asking(hint, ask);
    if (help && asking.empty()) v.help = done ? AffixLines::HelpFor(affixKey, "an affix").full() : AffixLines::HelpFor(affixKey, "a Pokémon", "affixes").full();

    if (modal == GivePick)
    {
        PartyView::Give& g = v.give;
        g.open = true;
        g.title = m ? QString("Give to %1").arg(monName(*m)) : QString("Give");
        g.all = (int(data.bag.size()) + GiveCols - 1) / GiveCols;
        giveScroll.layout(PartyLook::GiveStep * page.unit(), PartyLook::GiveRows, g.all);
        giveScroll.step();
        g.top = giveScroll.top();
        g.pushed = giveScroll.offsetPx() / (PartyLook::GiveStep * page.unit());
        for (int i = g.top * GiveCols; i < int(data.bag.size()) && i < (g.top + giveScroll.drawCount()) * GiveCols; i++)
        {
            if (i == giveFocus) g.picked = int(g.items.size());
            g.items.push_back({QString("party.give.%1").arg(i), QString("×%1").arg(data.bag[i].count), GameData::ItemIcon(data.bag[i].item)});
        }
        if (giveFocus >= 0 && giveFocus < int(data.bag.size()))
        {
            g.name = ItemNamed(data.bag[giveFocus].item);
            g.words = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, data.bag[giveFocus].item).simplified();
        }
    }
    if (modal == SwapAsk)
    {
        v.ask.kind = BagAsk::Kind::YesNo;
        v.ask.name = "party.ask";
        v.ask.words = message;
        v.ask.answers = {{"party.ask.yes", "YES"}, {"party.ask.no", "NO"}};
        v.ask.picked = confirmYes ? 0 : 1;
    }
    const PartyLook::LongPaper paper = PartyLook::LongPaperOf(page, *look, v);
    if (keep)
    {
        if (const int of = !v.whole ? int(NoPaper) : done ? int(ResultPaper) : cursor; std::exchange(paperOf, of) != of) { paperScroll.reset(); paperMore.opened(); }
        paperScroll.layout(page.unit(), paper.all, paper.view.height());
        paperScroll.step(NowMs(h));
        paperView = paper.all ? page.toWindow(paper.view) : QRectF();
    }
    v.paperAt = std::min<qreal>(paperScroll.at(), std::max(0, paper.all - paper.view.height()));
    const bool fits = PartyLook::Paint(p, page, *look, data.rosa, v, UiPrompts(hint, prompts()), asking);
    if (paper.all) paperMore.paint(page, paper.view, {qreal(paper.all), qreal(paper.view.height()), v.paperAt}, NowMs(h), keep);
    if (v.give.open) giveMore.paint(page, PartyLook::GivePlaces(page, v.give.all).scroll, {qreal(v.give.all), qreal(PartyLook::GiveRows), giveScroll.at()}, NowMs(h), keep);
    if (!keep) return;
    keepPlaces(page, v);
    if (monUse && !v.whole) monUse->placeTarget(cursor, fits, c.screen.size().toSize());
}

void MenuParty::paintEvLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    using namespace UiButton;
    UiPage page(p, c.room(UiPage::Low), *statsLook, data.rosa, targets, keep);
    const Mon* m = selected();
    EvPageView v = evPage.view(m ? monName(*m) : QString(), Db().rom, Db().romLen);
    v.phone = c.phone;
    std::vector<UiPrompt> tips;
    if (evPage.changes()) tips = {{{Left, Right}, "LESS, MORE"}, {{L}, "NONE"}, {{R}, "MAX"}};
    tips.push_back({{B}, "BACK"});
    QRectF view;
    if (c.phone) view = EvPageLook::PaintPhone(p, page, *statsLook, data.rosa, v, evScroll, evMore, NowMs(h), keep);
    else EvPageLook::Paint(page, *statsLook, data.rosa, v, UiPrompts([&](int a) { return h.controlHint(a); }, tips));
    if (!keep) return;
    evView = view;
    evPage.drew(targets);
    lastHits = {};
    lastHits.close = targets.rect("party.close");
    lastHits.panel = targets.rect("party.window");
}

void MenuParty::paintCurrencyLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    using namespace UiButton;
    UiPage page(p, c.room(UiPage::Low), *look, data.rosa, targets, keep);
    const Mon* m = selected();
    const CurrencyPageView v = currencyPage.view(m ? monName(*m) : QString(), h.affixKey().held, Db().rom, Db().romLen);
    const std::vector<UiPrompt> tips{{{A}, "USE"}, {{L, R}, "POKÉMON"}, {{B}, "BACK"}};
    CurrencyPageLook::Paint(page, v, UiPrompts([&](int a) { return h.controlHint(a); }, tips));
    if (!keep) return;
    paperView = QRectF();
    currencyPage.drew(targets);
    lastHits = {};
    lastHits.close = targets.rect("party.close");
    lastHits.panel = targets.rect("party.window");
}

// What the rest of the page asks of the last paint, from the look's targets
void MenuParty::keepPlaces(const UiPage& page, const PartyView& v)
{
    Hits hits;
    hits.panel = page.toWindow(BagShapes::Frame(page).window);
    hits.close = targets.rect("party.close");
    hits.tier = v.tier.known ? page.toWindow(PartyLook::TierAt(page)) : QRectF();
    std::vector<QRectF> cardPlaces(data.mons.size());
    for (int i = 0; i < int(data.mons.size()); i++)
        if (const QRectF r = targets.rect(QString("party.mon.%1").arg(i)); !r.isEmpty())
        {
            hits.cards.push_back({i, r});
            if (hasAffixes(data.mons[i]) && !data.tier.affixesOff) cardPlaces[i] = r;
        }
    cards.setPlaces(std::move(cardPlaces));
    for (const PartyView::Button& b : v.buttons)
        if (const QRectF r = targets.rect(b.target); !r.isEmpty()) hits.actions.push_back({b.target.mid(int(qstrlen("party.do."))), r});
    if (v.give.open)
    {
        hits.modalBox = targets.rect("party.give.window");
        const PartyLook::GivePlaces places(page, v.give.all);
        hits.giveArea = page.toWindow(places.list);
        if (!places.barFelt.isEmpty()) hits.giveBar = page.toWindow(places.barFelt);
        for (const PartyView::Give::Item& item : v.give.items)
            if (const QRectF r = targets.rect(item.target); !r.isEmpty()) hits.modal.push_back({item.target.mid(int(qstrlen("party.give."))), r});
        hits.modal.push_back({"cancel", targets.rect("party.give.back")});
    }
    if (v.ask)
    {
        hits.modalBox = targets.rect("party.ask.say");
        for (const char* answer : {"yes", "no"}) hits.modal.push_back({answer, targets.rect(QString("party.ask.") + answer)});
    }
    std::vector<std::pair<int, QRectF>> affixes;
    for (const PaperPart& part : v.paper)
        if (part.affix >= 0) affixes.push_back({part.affix, targets.rect(QString("party.affix.%1").arg(part.affix))});
    if (pick == PickIsDone && monUse)
    {
        hits.usedOk = hits.close;   // (the look has no button for it: any tap)
        monUse->placeAffixes(affixes, PartyLook::Fits(page, *look, monUse->outcome(true), v.finger));
    }
    else if (v.whole)
    {
        hits.affixCard = targets.rect("party.paper");
        for (const auto& [i, r] : affixes) hits.affixPlaces.push_back(r);
    }
    lastHits = hits;
}
}  // namespace PartyScreen

using PartyScreen::MenuParty;
DUO_MENU_SCREEN(ScreenParty, "party", MenuParty);
