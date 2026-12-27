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
#include "MenuScreens.h"
#include "MovesRom.h"

#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QLineF>
#include <utility>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>

#include "AffixRead.h"
#include "AffixScreens.h"
#include "CandyPick.h"
#include "CurrencyPick.h"
#include "GameBag.h"
#include "DsRam.h"
#include "EvPage.h"
#include "ExpPick.h"
#include "GameData.h"
#include "MenuAffixes.h"
#include "MenuIcons.h"
#include "MenuScroll.h"
#include "NDS.h"
#include "NDSCart.h"
#include "OutfitDraw.h"
#include "PanelStyle.h"
#include "PartyTierView.h"
#include "PokeSprite.h"
#include "MenuDressing.h"
#include "MenuTownMap.h"
#include "NewGameSetup.h"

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
using GameBag::ItemFacts;
using GameBag::PocketOffset;
using GameBag::PocketSlots;
const u32 TMTable = 0x2090C84;   // ARM9: u16 move per TM01-92, HM01-06, TM93-95

// the screen is turned off (the game's party opens from our X menu; our Bag's Use / Give / Teach use
// the game's): a test window's switch, and menu_act {"act": "party_screen", "on": false}
bool g_partyWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_PARTY");

u16 R16(const u8* p) { return u16(p[0] | p[1] << 8); }

// What doesn't change while a ROM runs: the party's own text, TM compatibility, evolutions (the
// ROM in memory; the items' data: GameBag::Items, every screen's). Names and pictures come from the game data reader (GameData.h).
struct PartyDb
{
    const u8* rom = nullptr;
    std::vector<std::array<u8, 13>> tmCompat;
    std::vector<std::vector<std::array<u16, 3>>> evolutions;   // per species: (method, param, target)
    std::vector<std::vector<u16>> text;                        // system text 178, as units (expand fills its codes)

    void loadRom(const u8* r, u32 len)
    {
        GameBag::Items().loadRom(r, len);   // (first: another screen may have let go of them, this ROM's or not)
        if (r == rom) return;
        rom = r;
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

    // A line of the party's text with its words filled in (0xF000 code count params: a word by
    // number; 0xBE.. = the box scrolls / a new page; 0xFFFE a new line)
    QString expand(int line, const QStringList& words) const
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

    static const ItemFacts& fact(int item) { return GameBag::Items().fact(item); }
};

PartyDb& Db()
{
    static PartyDb db;
    return db;
}

// names from the game data reader, with a stand-in when the tables don't have one
QString Or(const QString& s, const QString& fallback) { return s.isEmpty() ? fallback : s; }
QString ItemNamed(int item) { return Or(GameData::ItemName(item), QString("Item %1").arg(item)); }

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }

QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}
}  // namespace

// The X menu and the Bag ask: is the party screen ours? (MenuXMenu.cpp, MenuBag.cpp)
bool MenuPartyWanted() { return g_partyWanted; }
void MenuPartySetWanted(bool on) { g_partyWanted = on; }

class MenuParty : public Menu
{
public:
    void cartGoes() override
    {
        Db().loadRom(nullptr, 0);
        outfits.setRom(nullptr, 0);
    }

    // ---- reading (emulator thread) -------------------------------------------------------------
    bool read(const MenuReader& r) override
    {
        const u32 party = r.d32(PartyData::OffParty);
        if (!g_partyWanted || !MenuReader::ram(party)) return false;
        PartyDb& db = Db();
        if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr)
        {
            db.loadRom(cart->GetROM(), cart->GetROMLength());
            outfits.setRom(cart->GetROM(), cart->GetROMLength());
            dressUp = outfits.props() > 0;
            TownMap::NoteRom(cart->GetROM(), cart->GetROMLength());   // (Fly: can our Town Map be drawn from this ROM?)
        }
        if (GameBag::Items().empty()) return false;   // (not our ROM's layout: the game's screen)
        if (tmMoves.empty()) for (int i = 0; i < 101; i++) tmMoves.push_back(r.rd16(TMTable + 2 * i));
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
        if (monUse || evPage.up())
        {
            const std::vector<u8> records = GameRam::PartyRecordsAt(r.nds, party);
            const u32 gameData = r.d32(PartyData::OffGameData);
            const bool affixesOn = !(NewGameSetup::CurrentSettings(r.nds, GameRam::PlayerStateOf(gameData)) & NewGameSetup::NoAffixes);
            const MonUse::Source source{r.nds, gameData, r.d32(PartyData::OffTrainerCard), d.item, r.levelCap, affixesOn, got, records};
            if (monUse) monUse->read(source);
            evPage.read(source, d.allows & AllowsEvs);
        }
        // the bag's holdable items (for Give)
        if (u32 bag = r.d32(PartyData::OffBag); MenuReader::ram(bag))
        {
            std::vector<u8> raw(BagBytes);
            r.read(bag, raw.data(), int(raw.size()));
            for (int p : {0, 1, 3})
                for (int i = 0; i < PocketSlots[p]; i++)
                {
                    const u8* e = &raw[PocketOffset[p] + 4 * i];
                    const int item = R16(e), count = R16(e + 2);
                    if (item == 0 || count == 0 || !holdable(item)) continue;
                    d.bag.push_back({item, count});
                }
        }
        if (u32 pi = r.d32(PartyData::OffPlayerInfo); MenuReader::ram(pi)) d.player = r.name(pi);
        // the party tier and the count to the next (the engine's rule: PartyTierView.h)
        tierView.update(r.nds, GameRam::PlayerStateOf(r.d32(PartyData::OffGameData)));
        d.tier = tierView.now();
        data = d;
        framesSinceA++;
        if (wasCalm != pressedCalmly()) { wasCalm = !wasCalm; if (host) host->redraw(); }   // (the "Use it on" button lights up again)
        cursor = std::clamp(cursor, 0, std::max(0, int(data.mons.size()) - 1));
        // the last command's result, once
        if (!resultsKnown) { resultsKnown = true; lastResults = d.results; }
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

    void opened() override
    {
        letGoAffixes(true);   // (the party closed under a finger: that touch is no hold here)
        // The game asks again after carrying out an answer (Give from the X menu or a pick from
        // the Bag), so the host calls opened() again once that answer's result is in (taken while
        // it waited): keep what it brought (the "already holding ... switch?" question with its
        // Yes / No, the game's line) instead of wiping it. Only until the player's next input
        // (pad / lift / key / act clear tookResult). Before, the question showed for a frame.
        if (tookResult) { tookResult = false; return; }
        tookResult = false;
        endPick();
        evPage.close();
        zone = Cards;
        modal = NoModal;
        moving = -1;
        sharing = -1;
        actionFocus = 0;
        flyFrom = -1;
        if (data.mode != PickNone) message.clear();
    }

    // ---- the buttons (emulator thread) ---------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override
    {
        host = &h;
        const bool calm = pressedCalmly();
        if (p.a) { lastA.restart(); framesSinceA = 0; }
        if (p.any()) tookResult = false;
        if (evPage.up())
        {
            if (p.start || p.x) { h.close(); return; }
            if (p.b) evPage.close();
            else sendEvs(h, evPage.pad(p));
            if (p.any()) h.redraw();
            return;
        }
        if (!message.isEmpty() && p.any() && modal == NoModal && !messageSticky) { message.clear(); h.redraw(); if (p.a || p.b) return; }
        if (modal == GivePick)
        {
            const int n = int(data.bag.size());
            if (p.b || n == 0) { modal = NoModal; h.redraw(); return; }
            if ((p.dx || p.dy) && !giveScroll.visible(giveFocus / GiveCols))   // (a drag left it out of view: the nearest row in view)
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
            if (p.any()) backToBag(h);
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
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        host = &h;
        const Theme& t = h.theme();
        const Layout L = layout(c);
        Hits hits;
        affixKey = h.affixKey();
        if (monUse) monUse->setAffixKey(affixKey);
        p.setRenderHint(QPainter::Antialiasing);
        MenuStyle::Dim(p, c);
        MenuStyle::Panel(p, c, L.panel, t);

        if (evPage.up()) { paintEvPage(p, c, t, L, keep); return; }

        // header: the title in the Pokemon accent (the X menu's icon), the hints
        Font(p, c, 24);
        Text(p, L.title, Qt::AlignLeft | Qt::AlignVCenter, "Pokémon", t.accent(AccentPokemon));
        paintTier(p, c, t, QRectF(L.title.left() + p.fontMetrics().horizontalAdvance("Pokémon") + c.u(18), L.title.top(), c.u(220), L.title.height()));
        Font(p, c, 12);
        // (with affixes in the party: how to see them, under the other hints, which move up a little:
        // a controller's button is higher than the words)
        const bool affixes = anyAffixes();
        const QRectF half(L.title.left(), L.title.top(), L.title.width(), L.title.height() / 2);
        if (!c.phone) Text(p, affixes ? half.translated(0, -c.u(4)) : L.title, Qt::AlignRight | Qt::AlignVCenter, hintText(), t.textDim);
        if (affixes) MenuAffixes::Help(p, c, c.phone ? L.title : half.translated(0, half.height()), t, true, affixKey, "a Pokémon", "affixes");

        // the six cards
        for (int i = 0; i < int(data.mons.size()); i++)
        {
            const QRectF r = L.card(i);
            hits.cards.push_back({i, r});
            paintCard(p, c, t, r, i);
        }

        // the right column: the head + the actions (or the pick's item)
        const Mon* m = selected();
        if (data.mode != PickNone) paintPickItem(p, c, t, L);
        else if (m) paintHead(p, c, t, L.head, *m);
        const std::vector<Action> acts = actions();
        qreal y = L.actionsTop;
        if (monUse && m)   // (under the item: the Pokemon picked, then its one button)
        {
            const QRectF r = L.monUseTarget();
            monUse->paintTarget({p, c, t}, r, cursor, monName(*m));
            y = r.bottom() + c.u(8);
        }
        QString section;
        for (size_t i = 0; i < acts.size(); i++)
        {
            const Action& a = acts[i];
            if (!a.section.isEmpty() && a.section != section)
            {
                section = a.section;
                Font(p, c, 10);
                const QRectF lr(L.rightX, y, L.rightW, c.u(18));
                Text(p, lr, Qt::AlignLeft | Qt::AlignVCenter, section.toUpper(), t.textDim);
                p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(1.5))));
                p.drawLine(QPointF(lr.left() + c.u(96), lr.center().y()), QPointF(lr.right(), lr.center().y()));
                y += c.u(22);
            }
            QRectF r;
            if (a.col >= 0)
            {
                const qreal w = (L.rightW - c.u(8) * (a.cols - 1)) / a.cols;
                r = QRectF(L.rightX + a.col * (w + c.u(8)), y, w, c.u(c.phone ? 48 : 40));
            }
            else r = QRectF(L.rightX, y, L.rightW, c.u(c.phone ? 48 : 40));
            if (a.col < 0 || a.col == a.cols - 1) y += r.height() + c.u(8);
            hits.actions.push_back({a.key, r});
            paintButton(p, c, t, r, a.label, a.accent, a.enabled, zone == Actions && int(i) == actionFocus && modal == NoModal);
        }

        // the bottom row: the message, Close
        MenuStyle::Strip(p, c, L.strip, t, stripText());
        paintButton(p, c, t, L.close, c.phone ? "✕" : "Close", QColor(), true, false, true);
        hits.close = L.close;
        hits.panel = L.panel;
        hits.tier = tierRect;

        if (showsAffixes()) paintAffixes(p, c, t, L, *m, hits);   // (over all of it: it can be wide)
        if (modal == GivePick) paintGivePick(p, c, t, L, hits);
        if (modal == SwapAsk) paintSwapAsk(p, c, t, L, hits);
        if (pick == PickIsDone && monUse) paintUsed(p, c, t, L, hits, keep);
        if (!keep) return;
        lastHits = hits;
        std::vector<QRectF> places(data.mons.size());
        for (const auto& [i, r] : hits.cards)
            if (hasAffixes(data.mons[i]) && !data.tier.affixesOff) places[i] = r;
        cards.setPlaces(std::move(places));
    }

    // ---- touch (GUI thread) --------------------------------------------------------------------
    // the Give list follows the finger (MenuScroll: docs/MENUS.md "Scrolling")
    void press(MenuHost& h, QPointF at) override
    {
        if (modal == GivePick && giveScroll.press(at, lastHits.giveArea)) h.redraw();
        letGoAffixes(true);
        onAffixes = lastHits.affixCard.contains(at);
        if (pick == PickIsDone) { onResult = monUse && monUse->pressResult(at); if (onResult) h.redraw(); return; }
        if (modal == NoModal && !evPage.up() && !onAffixes) cards.press(at, AffixLines::NowMs());
    }
    void drag(MenuHost& h, QPointF from, QPointF to) override
    {
        if (giveScroll.drag(to)) h.redraw();
        // (moved: a drag onto another card, not a hold)
        if (!cardHeld && QLineF(from, to).length() > lastHits.panel.height() * 0.03) cards.release(true, AffixLines::NowMs());
    }
    void wheel(MenuHost& h, int steps) override { if (modal == GivePick) { giveScroll.wheel(steps); h.redraw(); } }
    bool animating() override { return modal == GivePick && giveScroll.moving(); }

    void tick(MenuHost& h) override
    {
        // a finger that has stayed on a card: that Pokemon's affixes, until it is let go
        if (cardHeld || modal != NoModal || evPage.up() || !cards.heldLong(AffixLines::NowMs()) || !validMon(cards.pressedOn())) return;
        cardHeld = true;
        cursor = cards.pressedOn();
        h.redraw();
    }
    void lost(MenuHost& h) override { letGoAffixes(true); giveScroll.letGo(); h.redraw(); }

    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        tookResult = false;
        host = &h;
        if (letGoAffixes(false)) { h.redraw(); return; }   // (held for its affixes: no tap)
        // (the affix card is no button, and hides those under it. onAffixes: it may be gone by now)
        if (std::exchange(onAffixes, false) || lastHits.affixCard.contains(to)) return;
        if (giveScroll.lift(to)) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
        const Hits& H = lastHits;
        auto same = [&](const QRectF& r) { return r.contains(from) && r.contains(to); };
        if (evPage.up())
        {
            if (same(H.close)) evPage.close();
            else if (const QString key = evPage.keyAt(from, to); !key.isEmpty()) sendEvs(h, evPage.press(key));
            h.redraw();
            return;
        }
        if (modal != NoModal)
        {
            for (const auto& [key, r] : H.modal)
                if (same(r)) { modalTap(h, key); return; }
            if (!H.modalBox.contains(from) && !H.modalBox.contains(to)) { modal = NoModal; h.redraw(); }
            return;
        }
        if (pick == PickIsDone) { backToBag(h); return; }
        if (!messageSticky) message.clear();
        // a drag from one card onto another = Switch (the phone's long-press drag)
        int fromCard = -1, toCard = -1;
        for (const auto& [i, r] : H.cards) { if (r.contains(from)) fromCard = i; if (r.contains(to)) toCard = i; }
        if (data.mode == PickNone && fromCard >= 0 && toCard >= 0 && fromCard != toCard && moving < 0 && sharing < 0)
        {
            if (validMon(fromCard) && validMon(toCard)) h.answer(CmdPartySwap, u32(fromCard), u32(toCard));
            return;
        }
        if (fromCard >= 0 && fromCard == toCard)
        {
            if (moving >= 0 || sharing >= 0) { cursor = fromCard; chooseTarget(h, fromCard); return; }
            // (a MonUse: a tap only selects, its button carries it out)
            if (data.mode != PickNone && !monUse && cursor == fromCard) { choose(h, fromCard); return; }
            cursor = fromCard;
            zone = Cards;
            h.redraw();
            return;
        }
        for (const auto& [key, r] : H.actions)
            if (same(r)) { perform(h, key); return; }
        if (same(H.close)) { h.answer(CmdPartyBack); return; }
        if (!H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to)) h.answer(CmdPartyBack);
    }

    bool key(MenuHost& h, int qtKey, const QString&) override
    {
        tookResult = false;
        host = &h;
        if (qtKey == Qt::Key_Escape)
        {
            if (evPage.up()) { evPage.close(); h.redraw(); }
            else if (modal != NoModal) { modal = NoModal; h.redraw(); }
            else if (moving >= 0 || sharing >= 0) { moving = sharing = -1; h.redraw(); }
            else backToBag(h);
            return true;
        }
        return false;
    }

    bool numberKey(MenuHost& h, int digit) override
    {
        if (digit < 1 || digit > int(data.mons.size()) || modal != NoModal || evPage.up()) return false;
        cursor = digit - 1;
        h.redraw();
        return true;
    }

    void refused(int why) override
    {
        lastRefusal = why;
        if (evPage.up()) { evPage.refused(why); return; }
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
    QJsonObject state() const override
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
        return QJsonObject{{"mode", monUse ? monUse->key() : QString(modes[std::clamp(data.mode, 0, 4)])}, {"item", data.item}, {"mons", mons}, {"cursor", cursor},
                           {"zone", zone == Actions ? "actions" : "cards"}, {"actions", acts}, {"action_focus", actionFocus},
                           {"moving", moving}, {"sharing", sharing},
                           {"modal", modal == GivePick ? "give" : modal == SwapAsk ? "swap" : ""}, {"modal_rects", modalRects}, {"give_scroller", giveScroll.json()},
                           {"bag", bag}, {"message", message}, {"strip", stripText()}, {"results", int(data.results)},
                           {"last_result", lastResult}, {"last_line", lastLine}, {"last_refusal", lastRefusal},
                           {"pick_done", pick == PickIsDone}, {"use_result", result}, {"confirm_yes", confirmYes}, {"share_ok", (data.allows & AllowsShare) != 0}, {"ev_page", evPage.up() ? evPage.json() : QJsonObject()}, {"checks", checks},
                           {"panel", RectJson(lastHits.panel)}, {"close", RectJson(lastHits.close)},
                           {"texts", int(db.text.size())}, {"player", data.player},
                           {"fly_from", flyFrom}, {"fly_to", flyTo}, {"sent", sent}, {"party_tier", data.tier.json()},
                           {"tier_rect", RectJson(lastHits.tier)}, {"affix_card", affixCardJson()},
                           {"affix_help", anyAffixes() ? AffixLines::HelpFor(affixKey, "a Pokémon", "affixes").full() : QString()}};
    }

    // menu_act: {"act": "select", "slot": n}, {"act": "action", "key": "summary" | "switch" | "take" |
    // "give" | "game" | a field move's key}, {"act": "switch", "from": a, "to": b}, {"act": "give",
    // "slot": n, "item": id, "swap": bool}, {"act": "take", "slot": n}, {"act": "share", "from": a, "to":
    // b}, {"act": "pick", "slot": n} (a pick from the Bag), {"act": "back"}, {"act": "party_screen", "on": bool}
    QString act(MenuHost& h, const QJsonObject& a) override
    {
        tookResult = false;
        host = &h;
        const QString what = a["act"].toString();
        if (what == "party_screen") { g_partyWanted = a["on"].toBool(true); return {}; }
        if (what == "townmap_screen") { TownMap::SetWanted(a["on"].toBool(true)); return {}; }   // (Fly: ours or the game's town map)
        if (what == "back")
        {
            if (evPage.up()) { evPage.close(); h.redraw(); }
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

private:
    struct Mon
    {
        bool valid = false, egg = false;
        u32 pid = 0, status = 0;
        int species = 0, form = 0, item = 0, ability = 0, level = 0, hp = 0, maxHp = 0, gender = 0, rarity = 0;
        int moves[4] = {};
        u16 skills = 0;   // the game's field moves (bit code - 11)
        QString nickname;
        DuoMon record{};   // all of it as read (AffixRead.h)
    };
    struct BagItem { int item, count; };
    struct Data
    {
        std::vector<Mon> mons;
        std::vector<BagItem> bag;
        u32 gameData = 0;
        u32 party = 0;   // the party's address (u32 capacity, u32 count, 220-byte records): the Moves screen's record
        int mode = 0, item = 0, allows = 0;   // (allows: PartyAllows)
        u8 checks[11] = {};
        u32 results = 0;
        QString player;
        PartyTierView::Now tier;   // the party tier (the header's chip and count)
    };
    enum Zone { Cards, Actions };
    enum Modal { NoModal, GivePick, SwapAsk };
    enum { GiveCols = 6, GiveRows = 4 };
    // col / cols: its place in a row of `cols` buttons (0 the left one; -1 = a whole row)
    struct Action { QString key, label, section; QColor accent; bool enabled = true; int col = -1, cols = 1; };
    struct Hits
    {
        QRectF close, panel, modalBox, giveArea, tier, usedOk;
        QRectF affixCard;                    // over what is under it: a touch on it is its own
        std::vector<QRectF> affixPlaces;     // ... each affix on it
        std::vector<std::pair<int, QRectF>> cards;
        std::vector<std::pair<QString, QRectF>> actions, modal;
    };

    // The page on the 1024 x 576 canvas (a phone: 1280 x 576), from the mock-up
    struct Layout
    {
        const Canvas* c;
        qreal ox, oy;
        bool phone;
        QRectF panel, title, head, strip, close;
        qreal rightX, rightW, actionsTop;
        qreal E = 0;   // units of height past the 576 design: the cards' rows get it
        QRectF at(qreal x, qreal y, qreal w, qreal h) const { return QRectF(ox + c->u(x), oy + c->u(y), c->u(w), c->u(h)); }
        QRectF card(int i) const
        {
            const int col = i % 2, row = i / 2;
            const qreal g = E / 3;   // (a third to each row: half taller cards, half more gap)
            return phone ? at(84 + 392 * col, 92 + (132 + g) * row + g / 4, 380, 122 + g / 2) : at(42 + 308 * col, 82 + (136 + g) * row + g / 4, 296, 124 + g / 2);
        }
        QRectF pickItem() const { return QRectF(rightX, head.top(), rightW, c->u(160)); }   // a pick's item, above everything else on the right
        // a MonUse's pick: the Pokemon picked, under the item, over its one button
        QRectF monUseTarget() const
        {
            const qreal top = pickItem().bottom() + c->u(8);
            return QRectF(rightX, top, rightW, strip.top() - top - c->u(phone ? 64 : 56));
        }
    };
    Layout layout(const Canvas& c) const
    {
        Layout L;
        L.c = &c;
        L.phone = c.phone;
        L.ox = c.area.center().x() - c.u(c.phone ? 640 : 512);
        L.oy = c.top576();
        const qreal E = L.E = c.extraH();
        if (c.phone)
        {
            L.panel = L.at(64, 16, 1200, 544 + E);
            L.title = L.at(84, 34, 1080, 40);
            L.close = L.at(1186, 28, 56, 56);
            L.head = L.at(880, 92, 362, 104);
            L.rightX = L.ox + c.u(880);
            L.rightW = c.u(362);
            L.actionsTop = L.oy + c.u(206);
            L.strip = L.at(84, 494 + E, 772, 48);
        }
        else
        {
            L.panel = L.at(18, 18, 988, 540 + E);
            L.title = L.at(41, 34, 941, 40);
            L.close = L.at(862, 490 + E, 124, 46);
            L.head = L.at(662, 82, 324, 102);
            L.rightX = L.ox + c.u(662);
            L.rightW = c.u(324);
            L.actionsTop = L.oy + c.u(194);
            L.strip = L.at(42, 490 + E, 604, 46);
        }
        return L;
    }

    // ---- facts ---------------------------------------------------------------------------------
    bool validMon(int i) const { return i >= 0 && i < int(data.mons.size()) && data.mons[i].valid; }
    const Mon* selected() const { return validMon(cursor) ? &data.mons[cursor] : nullptr; }
    QString monName(const Mon& m) const
    {
        if (m.egg) return "Egg";
        if (!m.nickname.isEmpty()) return m.nickname;
        return Or(GameData::SpeciesName(m.species), QString("#%1").arg(m.species));
    }
    static QString statusName(u32 st)
    {
        if (st & 7) return "SLP";
        if (st & 0x88) return "PSN";
        if (st & 0x10) return "BRN";
        if (st & 0x20) return "FRZ";
        if (st & 0x40) return "PAR";
        return {};
    }
    bool holdable(int item) const
    {
        const ItemFacts& f = Db().fact(item);
        return GameBag::CanGive(item) && f.pocket != GameBag::PocketTMs && f.pocket != GameBag::PocketKey;
    }
    // the field moves the game lists for a Pokemon, in its move order
    std::vector<int> fieldCodes(const Mon& m) const
    {
        std::vector<int> out;
        for (int k = 0; k < 4; k++)
            if (const Skill* s = SkillForMove(m.moves[k]))
                if ((m.skills >> (s->code - SkillFirst)) & 1 && std::find(out.begin(), out.end(), s->code) == out.end()) out.push_back(s->code);
        return out;
    }
    int tmIndex(int item) const
    {
        if (item >= 328 && item <= 419) return item - 328;
        if (item >= 420 && item <= 425) return 92 + item - 420;
        if (item >= 618 && item <= 620) return 98 + item - 618;
        return -1;
    }
    int tmMove(int item) const { const int i = tmIndex(item); return i >= 0 && i < int(tmMoves.size()) ? tmMoves[i] : 0; }
    bool canLearnTm(const Mon& m, int item) const
    {
        const PartyDb& db = Db();
        const int bit = item >= 328 && item <= 419 ? item - 328 : item >= 618 && item <= 620 ? 92 + item - 618 : item >= 420 && item <= 425 ? 95 + item - 420 : -1;
        if (bit < 0 || m.species <= 0 || m.species >= int(db.tmCompat.size())) return false;
        return (db.tmCompat[m.species][bit >> 3] >> (bit & 7)) & 1;
    }
    bool evolvesWith(const Mon& m, int item) const
    {
        const PartyDb& db = Db();
        if (m.species <= 0 || m.species >= int(db.evolutions.size())) return false;
        for (const auto& e : db.evolutions[m.species])
            if ((e[0] == 8 || e[0] == 17 || e[0] == 18) && e[1] == item && e[2] != 0) return true;
        return false;
    }
    // a pick's tag for a card (the game's ABLE / NOT ABLE / LEARNED, system text 178 149-151)
    QString tagFor(int i) const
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
    std::vector<Action> actions() const
    {
        std::vector<Action> out;
        const Mon* m = selected();
        const Theme& t = host ? host->theme() : themeFallback();
        if (monUse && m)
        {
            out.push_back({"use_item", QString("Use it on %1").arg(monName(*m)), "", t.accent(AccentBag), monUse->able(cursor) && pressedCalmly()});
            return out;
        }
        if (data.mode != PickNone || !m || moving >= 0 || sharing >= 0) return out;
        if (itemMenu)
        {
            out.push_back({"give", m->item ? "Give another item" : "Give an item", "Held item", t.accent(AccentTrainer), !m->egg});
            if (m->item) out.push_back({"take", "Take " + ItemNamed(m->item), "Held item", t.accent(AccentTrainer), true});
            out.push_back({"item_back", "Back", "", QColor(), true});
            return out;
        }
        // Summary | Moves (the Moves page, MovesPage.h: changing moves any time)
        // Stats (its EVs: EvPage.h) | Dress up (the dressing room, MenuDressing.h: a ROM with outfits) | Switch
        out.push_back({"summary", "Summary", "", t.accent(AccentPokemon), true, 0, 2});
        out.push_back({"moves", "Moves", "", t.accent(AccentPokemon), !m->egg, 1, 2});
        const int second = dressUp ? 3 : 2;
        out.push_back({"stats", "Stats", "", t.accent(AccentPokemon), !m->egg, 0, second});
        if (dressUp) out.push_back({"dress", "Dress up", "", t.accent(AccentPokemon), true, 1, second});   // (an Egg: it says why not)
        out.push_back({"switch", "Switch", "", QColor(), data.mons.size() > 1, second - 1, second});
        if (!m->egg)   // the field moves, two in a row (an odd last one has its row to itself)
        {
            const std::vector<int> codes = fieldCodes(*m);
            for (size_t i = 0; i < codes.size(); i++)
            {
                const Skill* s = SkillForCode(codes[i]);
                const bool alone = i % 2 == 0 && i + 1 == codes.size();
                out.push_back({s->key, GameData::MoveNamed(s->move), "Field moves", t.accent(AccentBag), true, alone ? -1 : int(i % 2), 2});   // (the mock-up: blue)
            }
        }
        if (!m->egg) out.push_back({"item", m->item ? "Held item · " + ItemNamed(m->item) : "Held item · Give", "Held item", t.accent(AccentTrainer), true});
        out.push_back({"game", "Game screen", "Other", QColor(), true});
        return out;
    }
    static const Theme& themeFallback() { static const Theme th = MenuStyle::ForPlayer(false); return th; }
    int actionCol(int i) const { const auto acts = actions(); return i >= 0 && i < int(acts.size()) ? std::max(0, acts[i].col) : 0; }
    int stepAction(const std::vector<Action>& acts, int i, int dx, int dy) const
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

    void stepCursor(const MenuPad& p)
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

    void perform(MenuHost& h, const QString& key)
    {
        const Mon* m = selected();
        if (!m) return;
        message.clear();
        messageSticky = false;
        if (key == "use_item") { useItem(h); return; }
        sent = key;
        if (key == "summary") { h.answer(CmdPartyLeave, u32(cursor), u32(CodeSummary)); return; }   // (our summary card draws itself over the game's)
        if (key == "moves")   // the Moves page over this one (MovesPage.h); the party shows again when it closes
        {
            if (!m->egg && MenuReader::ram(data.party)) h.openMovesPage(MovesRom::PartyRecord(data.party, cursor), cursor);
            h.redraw();
            return;
        }
        if (key == "stats") { if (!m->egg) evPage.open(cursor); h.redraw(); return; }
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
        if (key == "give") { modal = GivePick; giveFocus = 0; giveScroll.reset(); h.redraw(); return; }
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
    void uncovered(MenuHost& h) override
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
    void chooseTarget(MenuHost& h, int target)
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
    void give(MenuHost& h, int item, bool swap)
    {
        if (!validMon(cursor)) return;
        askItem = item;
        message.clear();
        if (data.mode == PickGive) h.answer(CmdPartyPick, u32(cursor), swap ? 1u : 0u);
        else h.answer(CmdPartyGive, u32(cursor), u32(item), swap ? 1u : 0u);
        modal = NoModal;
    }
    void choose(MenuHost& h, int slot)
    {
        if (!validMon(slot)) return;
        cursor = slot;
        message.clear();
        if (data.mode == PickGive) { give(h, data.item, false); return; }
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
    void useItem(MenuHost& h)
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
    void endPick() { pick = PickIsOpen; }
    // The Stats page's press: the game writes the EVs, and the page stays up (opened() keeps it)
    void sendEvs(MenuHost& h, const std::optional<MonUse::Command>& send)
    {
        if (!send) return;
        sent = "stats";
        h.answer(send->cmd, send->a, send->b, send->c);
    }
    // A MonUse's button takes an A only half a second after the last one, and is dim until
    // then: A pressed over and over from the Bag never runs through a pick. Half a second both in
    // real time (fast forward doesn't shorten it) and in frames (nor does a slow computer).
    bool pressedCalmly() const { return !monUse || !lastA.isValid() || (lastA.elapsed() >= 500 && framesSinceA >= 30); }
    // A pick is over (or given up): the Bag comes back, and nothing of this pick shows on the next
    void backToBag(MenuHost& h)
    {
        endPick();
        tookResult = messageSticky = false;
        message.clear();
        h.answer(CmdPartyBack);
    }
    void modalTap(MenuHost& h, const QString& key)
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
    void clampGive()
    {
        giveScroll.show(giveFocus / GiveCols);   // (the view moves only when the focus would leave it)
    }

    void takeResult(int result, int line, int item, int slot, int slot2, int amount)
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

    void paintEvPage(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, bool keep)
    {
        Font(p, c, 24);
        Text(p, L.title, Qt::AlignLeft | Qt::AlignVCenter, "Stats", t.accent(AccentPokemon));
        Font(p, c, 12);
        if (!c.phone) Text(p, L.title, Qt::AlignRight | Qt::AlignVCenter, "◀ ▶ less, more · L 0 · R max · B back", t.textDim);
        const Mon* m = selected();
        const qreal top = L.head.top();
        evPage.paint({p, c, t}, QRectF(L.strip.left(), top, L.rightX + L.rightW - L.strip.left(), L.strip.top() - c.u(8) - top), m ? monName(*m) : QString(), keep);
        MenuStyle::Strip(p, c, L.strip, t, evPage.says());
        paintButton(p, c, t, L.close, c.phone ? "✕" : "Back", QColor(), true, false, true);
        if (!keep) return;
        lastHits = {};
        lastHits.close = L.close;
        lastHits.panel = L.panel;
    }

    // ---- the affixes ---------------------------------------------------------------------------
    // The Pokemon under the cursor's affixes in numbers, over the right column, while their key is held
    // (AffixLines.h) or a finger stays on its card
    bool anyAffixes() const
    {
        return !data.tier.affixesOff && std::any_of(data.mons.begin(), data.mons.end(), [](const Mon& m) { return hasAffixes(m); });
    }
    static bool hasAffixes(const Mon& m) { return m.valid && !m.egg && (m.record.prefix_count || m.record.suffix_count); }
    bool showsAffixes() const
    {
        const Mon* m = selected();
        return m && hasAffixes(*m) && !data.tier.affixesOff && modal == NoModal && pick != PickIsDone && (affixKey.held || cardHeld);
    }
    // The touch on a card or on the result card's affixes is over; true: it was a hold, so no tap
    bool letGoAffixes(bool lost)
    {
        const qint64 now = AffixLines::NowMs();
        cards.release(lost, now);
        if (onResult && monUse) monUse->releaseResult(lost);
        const bool held = cardHeld || onResult;
        cardHeld = onResult = false;
        return held;
    }
    void paintAffixes(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, const Mon& m, Hits& hits)
    {
        QRectF& affixCard = hits.affixCard;
        const std::vector<AffixLines::Line>& lines = affixLines.of(m.record);
        affixCard = QRectF(L.rightX, L.head.top(), L.rightW, (c.phone ? L.strip.bottom() : L.close.top() - c.u(8)) - L.head.top());
        const auto inside = [&] { return affixCard.adjusted(c.u(14), c.u(12), -c.u(14), -c.u(12)); };
        const auto words = [&] { return inside().adjusted(0, c.u(32), 0, 0); };
        // (too much to say for the column: over the party too, as far as it takes)
        while (!MenuAffixes::FitsIn(p, c, words(), lines) && affixCard.left() > L.strip.left()) affixCard.setLeft(std::max(L.strip.left(), affixCard.left() - c.u(60)));
        MenuStyle::Panel(p, c, affixCard, t);
        const QRectF in = inside();
        Font(p, c, 17);
        Text(p, QRectF(in.left(), in.top(), in.width() - c.u(104), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter,
             p.fontMetrics().elidedText(monName(m), Qt::ElideRight, int(in.width() - c.u(104))), t.text);
        chip(p, c, QRectF(in.right() - c.u(98), in.top() + c.u(1), c.u(98), c.u(22)), AffixScreens::TierName(m.rarity).toUpper(), AffixScreens::TierColor(m.rarity));
        hits.affixPlaces = MenuAffixes::Paint(p, c, t, words(), lines, [](int) { return true; });
    }
    QJsonObject affixCardJson() const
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
    QString hintText() const
    {
        if (data.mode != PickNone) return data.player.isEmpty() ? QString("from the Bag · A choose · B back") : "from the Bag · A choose · B back";
        if (moving >= 0) return "A: swap here · B: cancel";
        return (data.player.isEmpty() ? QString() : data.player + " · ") + "A choose · B back · Select: switch · L R: summary";
    }
    QString stripText() const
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

    void paintPanelBox(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal radius) const
    {
        QPainterPath path;
        path.addRoundedRect(r, radius, radius);
        p.fillPath(path, t.surfaceBand);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    void paintTypes(QPainter& p, const Canvas& c, QPointF at, qreal h, int species) const
    {
        DuoSpeciesFacts sp;
        if (!duo_data_species(u16(species), &sp)) return;
        const int a = sp.types[0], b = sp.types[1];
        for (int k = 0; k < (a == b ? 1 : 2); k++)
        {
            const int type = k ? b : a;
            const QImage ic = GameData::TypeIcon(type);
            const qreal w = ic.isNull() ? h * 3.4 : h * ic.width() / std::max(1, ic.height());
            typeBadge(p, c, QRectF(at.x(), at.y(), w, h), type);
            at.rx() += w + c.u(6);
        }
    }
    // the game's type icon, or (none exported) a pill in the type's colour with its name
    void typeBadge(QPainter& p, const Canvas& c, const QRectF& r, int type) const
    {
        const QImage ic = GameData::TypeIcon(type);
        if (!ic.isNull()) { MenuIcons::Draw(p, r, ic); return; }
        static const QColor TypeColors[18] = {
            QColor(0x9F, 0xA1, 0x9F), QColor(0xFF, 0x80, 0x00), QColor(0x81, 0xB9, 0xEF), QColor(0x91, 0x41, 0xCB),
            QColor(0x91, 0x51, 0x21), QColor(0xAF, 0xA9, 0x81), QColor(0x91, 0xA1, 0x19), QColor(0x70, 0x41, 0x70),
            QColor(0x60, 0xA1, 0xB8), QColor(0xE6, 0x28, 0x29), QColor(0x29, 0x80, 0xEF), QColor(0x3F, 0xA1, 0x29),
            QColor(0xFA, 0xC0, 0x00), QColor(0xEF, 0x41, 0x79), QColor(0x3D, 0xCE, 0xF3), QColor(0x50, 0x60, 0xE1),
            QColor(0x62, 0x4D, 0x4E), QColor(0xEF, 0x70, 0xEF)};
        static const char* Names[18] = {"Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
                                        "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy"};
        const int t = std::clamp(type, 0, 17);
        QPainterPath path;
        path.addRoundedRect(r, c.u(5), c.u(5));
        p.fillPath(path, TypeColors[t]);
        Font(p, c, r.height() / c.k * 0.55);
        Text(p, r, Qt::AlignCenter, Or(GameData::TypeName(type), Names[t]).toUpper(), MenuStyle::White);
    }
    void paintHpBar(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int hp, int maxHp, int ghost = 0) const
    {
        QPainterPath track;
        track.addRoundedRect(r, r.height() / 2, r.height() / 2);
        p.fillPath(track, t.surfaceBand);
        if (maxHp <= 0) return;
        const qreal f = std::clamp(qreal(hp) / maxHp, 0.0, 1.0), g = std::clamp(qreal(hp + ghost) / maxHp, 0.0, 1.0);
        const QColor col = f > 0.5 ? Duo::Green : f > 0.2 ? Duo::Amber : MenuStyle::Danger;
        if (g > f)
        {
            QPainterPath gp;
            gp.addRoundedRect(QRectF(r.left(), r.top(), r.width() * g, r.height()), r.height() / 2, r.height() / 2);
            QColor gc = col;
            gc.setAlphaF(0.35);
            p.fillPath(gp, gc);
        }
        if (f <= 0) return;
        QPainterPath bar;
        bar.addRoundedRect(QRectF(r.left(), r.top(), std::max(r.height(), r.width() * f), r.height()), r.height() / 2, r.height() / 2);
        p.fillPath(bar, col);
    }
    void paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int i) const
    {
        const Mon& m = data.mons[i];
        const bool sel = i == cursor && modal == NoModal && (zone == Cards || data.mode != PickNone || moving >= 0 || sharing >= 0);
        const bool focusOn = i == cursor;
        const QString tag = tagFor(i);
        p.save();
        const bool faded = (m.valid && !m.egg && m.hp == 0) || tag == "NOT ABLE" || (moving >= 0 && i == moving);
        if (faded && !sel) p.setOpacity(0.6);
        const qreal rad = c.u(18);
        QPainterPath path;
        path.addRoundedRect(r, rad, rad);
        if (focusOn) p.fillPath(path, MenuStyle::SelectionFill(r, t));
        else
        {
            QLinearGradient g(r.topLeft(), r.bottomLeft());   // (a tile's tones: high -> raised)
            g.setColorAt(0, t.surfaceHigh);
            g.setColorAt(0.5, t.surfaceRaised);
            g.setColorAt(1, t.surfaceRaised);
            p.fillPath(path, g);
        }
        if (moving >= 0 && i != moving)   // the others are where it can go (dashed)
        {
            QPen pen(t.frame, std::max<qreal>(1, c.u(2)), Qt::DashLine);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        else if (!focusOn)
        {
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        if (focusOn) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, sel);
        if (!m.valid) { p.restore(); return; }
        const qreal k = r.width() / c.u(296);   // (the phone's cards are wider)
        // the icon in a round badge
        const QRectF badge(r.left() + c.u(10), r.top() + c.u(8), c.u(54), c.u(54));
        p.setPen(Qt::NoPen);
        p.setBrush(t.surfaceBand);
        p.drawEllipse(badge);
        MenuIcons::Draw(p, badge.adjusted(-c.u(6), -c.u(8), c.u(6), c.u(4)), GameData::MonIcon(m.egg ? 0 : m.species));
        // name, gender, Lv, status
        const qreal tx = badge.right() + c.u(12);
        Font(p, c, 17);
        const QString name = monName(m);
        Text(p, QRectF(tx, r.top() + c.u(10), r.width() * 0.5, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, name, t.text);
        const qreal nw = p.fontMetrics().horizontalAdvance(name);
        if (!m.egg && m.gender < 2)
        {
            Font(p, c, 15);
            Text(p, QRectF(tx + nw + c.u(6), r.top() + c.u(10), c.u(20), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, m.gender ? "♀" : "♂", m.gender ? Duo::Pink : Duo::Blue);
        }
        Font(p, c, 11);
        if (!m.egg)
        {
            Text(p, QRectF(tx, r.top() + c.u(36), c.u(60), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, QString("Lv %1").arg(m.level), t.textDim);
            const QString st = m.hp == 0 ? QString("FAINTED") : statusName(m.status);
            if (!st.isEmpty() && !monUse) chip(p, c, QRectF(tx + c.u(54), r.top() + c.u(35), c.u(62), c.u(20)), st, m.hp == 0 ? t.textDim : MenuStyle::Danger);
        }
        // top right: the pick's tag, else the tier; under it the held item
        const QRectF tagBox(r.right() - c.u(112), r.top() + c.u(12), c.u(98), c.u(22));
        if (!tag.isEmpty()) chip(p, c, tagBox, tag, tag == "ABLE" ? Duo::Green : tag == "LEARNED" ? Duo::Amber : t.textDim);
        else if (m.rarity > 0 && !m.egg) chip(p, c, tagBox, AffixScreens::TierName(m.rarity).toUpper(), AffixScreens::TierColor(m.rarity));
        if (monUse) monUse->paintOnCard({p, c, t}, r, i);
        else if (!m.egg)
        {
            Font(p, c, 11);
            const QRectF itemBox(r.left() + r.width() * 0.5, r.top() + c.u(36), r.width() * 0.5 - c.u(14), c.u(18));
            if (m.item)
            {
                Text(p, itemBox, Qt::AlignRight | Qt::AlignVCenter, ItemNamed(m.item), t.text);
                const qreal iw = p.fontMetrics().horizontalAdvance(ItemNamed(m.item));
                MenuIcons::Draw(p, QRectF(itemBox.right() - iw - c.u(24), itemBox.top() - c.u(1), c.u(20), c.u(20)), GameData::ItemIcon(m.item));
            }
            else Text(p, itemBox, Qt::AlignRight | Qt::AlignVCenter, "no item", t.textDim);
            // the HP bar (a potion's gain as a ghost), the types, the numbers
            int ghost = 0;
            if (data.mode == PickUse && m.hp > 0 && m.hp < m.maxHp) ghost = 0;   // (the game decides the amount)
            paintHpBar(p, c, t, QRectF(r.left() + c.u(14), r.top() + c.u(64), r.width() - c.u(28), c.u(8)), m.hp, m.maxHp, ghost);
            paintTypes(p, c, QPointF(r.left() + c.u(14), r.top() + c.u(80)), c.u(20) * std::min<qreal>(1.2, k), m.species);
            Font(p, c, 14);
            Text(p, QRectF(r.left(), r.top() + c.u(78), r.width() - c.u(14), c.u(24)), Qt::AlignRight | Qt::AlignVCenter, QString("%1/%2").arg(m.hp).arg(m.maxHp), t.text);
        }
        else
        {
            Font(p, c, 11);
            Text(p, QRectF(tx, r.top() + c.u(38), r.width() - tx + r.left() - c.u(14), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, "It won't hatch for a while.", t.textDim);
        }
        if (moving == i)
        {
            Font(p, c, 10);
            chip(p, c, QRectF(r.left() + c.u(14), r.bottom() - c.u(26), c.u(72), c.u(18)), "MOVING", t.you);
        }
        p.restore();
    }
    // The party tier in the header (docs/PARTY_TIER.md Q8): the tier word in its colour, under it
    // the count to the next ("2 / 3 Champion", the next tier's word in its colour). Nothing with
    // affixes off or before the party is read. All from the engine (PartyTierView.h).
    void paintTier(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r)
    {
        tierRect = QRectF();
        const PartyTierView::Now& n = data.tier;
        if (!n.known || n.affixesOff) return;
        const QString word = n.tier > 0 ? QString("%1 party").arg(n.word) : QString("No tier");
        Font(p, c, 11);
        const qreal cw = p.fontMetrics().horizontalAdvance(word.toUpper()) + c.u(18);
        const QRectF top(r.left(), r.top() + c.u(1), cw, c.u(19));
        chip(p, c, top, word.toUpper(), n.tier > 0 ? AffixScreens::TierColor(n.tier) : t.textDim);
        const QRectF under(r.left() + c.u(2), top.bottom() + c.u(2), r.width(), c.u(16));
        Font(p, c, 11);
        if (n.next < 0)
            Text(p, under, Qt::AlignLeft | Qt::AlignVCenter, "the highest tier", t.textDim);
        else
        {
            // "2 / 3 Champion": how many of the party reach the next tier, of how many must
            const QString count = QString("%1 / %2 ").arg(n.reach).arg(n.minCount);
            Text(p, under, Qt::AlignLeft | Qt::AlignVCenter, count, t.textDim);
            const qreal x = under.left() + p.fontMetrics().horizontalAdvance(count);
            Text(p, QRectF(x, under.top(), under.right() - x, under.height()), Qt::AlignLeft | Qt::AlignVCenter, n.nextWord, AffixScreens::TierColor(n.next));
        }
        // (a partner's higher tier: it counts, the count is the party's own)
        if (n.partner > n.own)
        {
            Font(p, c, 10);
            Text(p, QRectF(top.right() + c.u(8), top.top(), c.u(120), top.height()), Qt::AlignLeft | Qt::AlignVCenter, "from your partner", t.textDim);
        }
        tierRect = QRectF(r.left(), r.top(), std::max(cw, c.u(110)), r.height());
    }
    void chip(QPainter& p, const Canvas& c, const QRectF& r, const QString& s, const QColor& col) const
    {
        QPainterPath path;
        path.addRoundedRect(r, r.height() / 2, r.height() / 2);
        QColor fill = col;
        fill.setAlphaF(0.18);
        p.fillPath(path, fill);
        Font(p, c, std::max<qreal>(8, r.height() / c.k * 0.55));
        Text(p, r, Qt::AlignCenter, s, col);
    }
    void paintHead(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Mon& m) const
    {
        paintPanelBox(p, c, t, r, c.u(16));
        const QRectF pic(r.left() + c.u(12), r.top() + c.u(12), r.height() - c.u(24), r.height() - c.u(24));
        p.setPen(Qt::NoPen);
        p.setBrush(t.surface);
        p.drawRoundedRect(pic, c.u(12), c.u(12));   // (inside the sunken head box: the page's own tone)
        MenuIcons::Draw(p, pic.adjusted(c.u(2), 0, -c.u(2), 0), GameData::MonIcon(m.egg ? 0 : m.species));
        const qreal x = pic.right() + c.u(14), w = r.right() - x - c.u(12);
        Font(p, c, 17);
        Text(p, QRectF(x, r.top() + c.u(10), w, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, m.egg ? QString("Egg") : QString("%1  Lv %2").arg(monName(m)).arg(m.level), t.text);
        if (m.egg) return;
        paintTypes(p, c, QPointF(x, r.top() + c.u(40)), c.u(20), m.species);
        Font(p, c, 11);
        const QString ab = GameData::AbilityName(m.ability);
        Text(p, QRectF(x, r.top() + c.u(66), w, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
             m.item ? QString("%1 · %2").arg(ab, ItemNamed(m.item)) : ab, t.textDim);
    }
    void paintPickItem(QPainter& p, const Canvas& c, const Theme& t, const Layout& L) const
    {
        const QRectF r = L.pickItem();
        paintPanelBox(p, c, t, r, c.u(16));
        const qreal pad = c.u(14);
        static const char* titles[] = {"", "GIVE", "USE", "TEACH", "USE", "USE"};
        Font(p, c, 10);
        Text(p, QRectF(r.left() + pad, r.top() + c.u(8), r.width() - 2 * pad, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, titles[std::clamp(data.mode, 0, 5)], t.textDim);
        const int mv = data.mode == PickTeach ? tmMove(data.item) : 0;
        DuoMoveFacts m;
        if (mv && duo_data_move(u16(mv), &m))
        {
            typeBadge(p, c, QRectF(r.left() + pad, r.top() + c.u(34), c.u(64), c.u(22)), m.kind);
            Font(p, c, 16);
            Text(p, QRectF(r.left() + pad + c.u(70), r.top() + c.u(30), r.width() - 2 * pad - c.u(70), c.u(32)), Qt::AlignLeft | Qt::AlignVCenter,
                 QString("%1 %2").arg(ItemNamed(data.item), GameData::MoveNamed(mv)), t.text);
            Font(p, c, 10);
            const QString nums = QString("Power %1 · Accuracy %2 · PP %3").arg(m.power ? QString::number(m.power) : QString("—"),
                                                                            m.accuracy ? QString::number(m.accuracy) : QString("—")).arg(m.pp);
            Text(p, QRectF(r.left() + pad, r.top() + c.u(66), r.width() - 2 * pad, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, nums, t.textDim);
            Text(p, QRectF(r.left() + pad, r.top() + c.u(86), r.width() - 2 * pad, r.height() - c.u(92)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, GameData::Text(DUO_TEXT_MOVE_DESCRIPTION, mv), t.textDim);
            return;
        }
        const QRectF pic(r.left() + pad, r.top() + c.u(30), c.u(44), c.u(44));
        MenuIcons::Draw(p, pic, GameData::ItemIcon(data.item));
        Font(p, c, 16);
        Text(p, QRectF(pic.right() + c.u(10), r.top() + c.u(34), r.width() - pic.width() - 3 * pad, c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, ItemNamed(data.item), t.text);
        Font(p, c, 10);
        const QString desc = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, data.item);
        if (!desc.isEmpty())
            Text(p, QRectF(r.left() + pad, pic.bottom() + c.u(8), r.width() - 2 * pad, r.bottom() - pic.bottom() - c.u(14)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, desc, t.textDim);
    }
    // a button in the Duotone look: tinted by its accent (none = neutral), the selection when focused
    void paintButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, const QColor& accent, bool enabled,
                     bool focused, bool centre = false) const
    {
        p.save();
        const qreal rad = c.u(12);
        QPainterPath path;
        path.addRoundedRect(r, rad, rad);
        if (!enabled) p.setOpacity(0.45);
        if (focused) p.fillPath(path, MenuStyle::SelectionFill(r, t));
        else
        {
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            const QColor base = accent.isValid() ? Mix(t.surfaceRaised, accent, 0.38) : t.surfaceRaised;
            g.setColorAt(0, base.lighter(112));
            g.setColorAt(1, base);
            p.fillPath(path, g);
            p.setPen(QPen(accent.isValid() ? accent : t.frame, std::max<qreal>(1, c.u(accent.isValid() ? 3 : 2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        if (focused) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
        Font(p, c, centre ? 16 : 15);
        Text(p, centre ? r : r.adjusted(c.u(16), 0, -c.u(10), 0), (centre ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter,
             p.fontMetrics().elidedText(label, Qt::ElideRight, int(r.width() - c.u(26))), t.text);
        p.restore();
    }
    void paintGivePick(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits) const
    {
        Layout M = L;
        M.oy += c.u(L.E / 2);   // (the box in the middle of a taller page)
        MenuStyle::Shade(p, L.panel.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), 0.5);
        const qreal cx = c.phone ? 640 : 512;
        const QRectF box = M.at(cx - 300, 70, 600, 440);
        hits.modalBox = box;
        MenuStyle::Panel(p, c, box, t);
        Font(p, c, 16);
        const Mon* m = selected();
        Text(p, M.at(cx - 280, 84, 560, 30), Qt::AlignLeft | Qt::AlignVCenter, m ? QString("Give to %1").arg(monName(*m)) : QString("Give"), t.accent(AccentPokemon));
        if (data.bag.empty())
        {
            Font(p, c, 14);
            Text(p, M.at(cx - 280, 200, 560, 40), Qt::AlignCenter, "Nothing in the Bag can be held.", t.textDim);
        }
        const QRectF area = M.at(cx - 280, 124, 94 * GiveCols - 8, 82 * GiveRows - 8);
        hits.giveArea = area;
        giveScroll.layout(c.u(82), GiveRows, (int(data.bag.size()) + GiveCols - 1) / GiveCols);
        giveScroll.step();
        const int first = giveScroll.top() * GiveCols;
        p.save();
        p.setClipRect(area.adjusted(-c.u(4), -c.u(4), c.u(4), c.u(4)));
        for (int i = first; i < int(data.bag.size()) && i < first + GiveCols * giveScroll.drawCount(); i++)
        {
            const int col = (i - first) % GiveCols, row = (i - first) / GiveCols;
            const QRectF r = M.at(cx - 280 + 94 * col, 124 + 82 * row, 86, 74).translated(0, -giveScroll.offsetPx());
            hits.modal.push_back({QString::number(i), r.intersected(area)});
            const bool foc = i == giveFocus;
            QPainterPath path;
            path.addRoundedRect(r, c.u(12), c.u(12));
            p.fillPath(path, foc ? MenuStyle::SelectionFill(r, t) : QBrush(t.surfaceRaised));
            if (foc) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
            else { p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2)))); p.drawPath(path); }
            MenuIcons::Draw(p, QRectF(r.left(), r.top() + c.u(6), r.width(), r.height() * 0.48), GameData::ItemIcon(data.bag[i].item));
            Font(p, c, 9);
            Text(p, r.adjusted(0, c.u(4), -c.u(6), 0), Qt::AlignRight | Qt::AlignTop, QString("×%1").arg(data.bag[i].count), t.textDim);
            const QRectF nb(r.left() + c.u(3), r.bottom() - r.height() * 0.36, r.width() - c.u(6), r.height() * 0.32);
            Text(p, nb, Qt::AlignCenter | Qt::TextWordWrap, p.fontMetrics().elidedText(ItemNamed(data.bag[i].item), Qt::ElideRight, int(nb.width() * 1.9)), t.text);
        }
        p.restore();
        if (giveFocus >= 0 && giveFocus < int(data.bag.size()))
        {
            Font(p, c, 11);
            Text(p, M.at(cx - 280, 452, 400, 44), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, data.bag[giveFocus].item), t.textDim);
        }
        const QRectF cancel = M.at(cx + 150, 452, 130, 44);
        hits.modal.push_back({"cancel", cancel});
        paintButton(p, c, t, cancel, "Back", QColor(), true, false, true);
    }
    void paintSwapAsk(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits) const
    {
        Layout M = L;
        M.oy += c.u(L.E / 2);   // (the box in the middle of a taller page)
        MenuStyle::Shade(p, L.panel.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), 0.5);
        const qreal cx = c.phone ? 640 : 512;
        const QRectF box = M.at(cx - 230, 170, 460, 220);
        hits.modalBox = box;
        MenuStyle::Panel(p, c, box, t);
        Font(p, c, 15);
        Text(p, M.at(cx - 206, 186, 412, 110), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, message, t.text);
        const QRectF yes = M.at(cx - 206, 318, 196, 48), no = M.at(cx + 10, 318, 196, 48);
        hits.modal.push_back({"yes", yes});
        hits.modal.push_back({"no", no});
        paintButton(p, c, t, yes, "Yes", QColor(), true, confirmYes, true);
        paintButton(p, c, t, no, "No", QColor(), true, !confirmYes, true);
    }

    void paintUsed(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits, bool keep) const
    {
        Layout M = L;
        M.oy += c.u(L.E / 2);   // (the box in the middle of a taller page)
        MenuStyle::Shade(p, L.panel.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), 0.6);
        const qreal cx = c.phone ? 664 : 512;
        hits.usedOk = monUse->paintResult({p, c, t}, monUse->resultBox(c, M.at(cx - 380, 64, 760, 448), L.panel), keep);
    }

    MenuHost* host = nullptr;
    Data data;
    CurrencyPick currency;
    CandyPick candy;
    ExpPick expCandy;
    EvPage evPage;                             // the picked Pokemon's Stats page, over the cards while it is up
    MonUse* monUse = nullptr;                  // the pick's item in mode PickMonUse: one of the three above; else none
    // A pick carried out here (a Give, a MonUse): open, sent to the game, done (its line or
    // the result card shows until any button)
    enum { PickIsOpen, PickIsSent, PickIsDone } pick = PickIsOpen;
    QElapsedTimer lastA;                       // (pressedCalmly)
    int framesSinceA = 0;                      // ...
    bool wasCalm = true;                       // ... as last drawn
    OutfitDraw outfits;       // (emulator thread: whether this ROM has outfits at all)
    bool dressUp = false;     // ... it does: "Dress up"
    PartyTierView tierView;   // (emulator thread: read() asks the engine when the party changes)
    QRectF tierRect;          // the header's tier block, as last drawn (the control port's tier_rect)
    std::vector<int> tmMoves;
    int cursor = 0, actionFocus = 0, moving = -1, sharing = -1, giveFocus = 0, askItem = 0;
    mutable MenuScroll giveScroll;   // the Give list's scroll (rows; moved by the const paint)
    int flyFrom = -1;   // Fly: the Pokemon using it while our Town Map is open over this screen
    QString flyTo;      // ... and the place last sent to the game (state "fly_to")
    Zone zone = Cards;
    Modal modal = NoModal;
    bool itemMenu = false, confirmYes = true, messageSticky = false;
    QString message, sent;
    bool resultsKnown = false;
    bool tookResult = false;   // a result came in since the player's last input (opened() keeps it)
    u32 lastResults = 0;
    int lastResult = 0, lastLine = 0, lastRefusal = 0;
    Hits lastHits;
    // the affixes (paintAffixes): their key now; a finger on a Pokemon's card (cardHeld: long enough,
    // its affixes are up) or on the result card's affixes
    AffixLines::Key affixKey;
    AffixLines::Asked cards;   // (its places: the cards of the Pokemon with affixes)
    bool cardHeld = false, onResult = false;
    bool onAffixes = false;    // the touch went down on the affix card
    mutable AffixRead::Kept affixLines;
};

DUO_MENU_SCREEN(ScreenParty, "party", MenuParty);
