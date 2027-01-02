/*
    Duotone: the party, its page's class (GPL-3.0, same as melonDS). One class with its data, input and
    state in MenuParty.cpp (what the page is and does: its head), today's look in MenuPartyPaint.cpp and the new
    one in MenuPartyLook.cpp (which one: UiLook.h). paint() is the one way into a look. This header is these files' alone.
*/
#pragma once

#include "MenuScreens.h"

#include <QElapsedTimer>
#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "AffixRead.h"
#include "CandyPick.h"
#include "CurrencyPage.h"
#include "CurrencyPick.h"
#include "EvPage.h"
#include "ExpPick.h"
#include "GameBag.h"
#include "GameData.h"
#include "MenuAffixes.h"
#include "MenuPartyLook.h"
#include "MenuScroll.h"
#include "OutfitDraw.h"
#include "PanelStyle.h"
#include "PartyTierView.h"
#include "UiPrompts.h"

// the party page's own names (only its files include this header)
namespace PartyScreen
{
using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using GameBag::ItemFacts;

// What doesn't change while a ROM runs: the party's own text, TM compatibility, evolutions (the
// ROM in memory; the items' data: GameBag::Items, every screen's). Names and pictures come from the game data reader (GameData.h).
struct PartyDb
{
    const u8* rom = nullptr;
    u32 romLen = 0;
    std::vector<std::array<u8, 13>> tmCompat;
    std::vector<std::vector<std::array<u16, 3>>> evolutions;   // per species: (method, param, target)
    std::vector<std::vector<u16>> text;                        // system text 178, as units (expand fills its codes)

    void loadRom(const u8* r, u32 len);

    // A line of the party's text with its words filled in (0xF000 code count params: a word by
    // number; 0xBE.. = the box scrolls / a new page; 0xFFFE a new line)
    QString expand(int line, const QStringList& words) const;

    static const ItemFacts& fact(int item) { return GameBag::Items().fact(item); }
};
PartyDb& Db();

// names from the game data reader, with a stand-in when the tables don't have one
inline QString Or(const QString& s, const QString& fallback) { return s.isEmpty() ? fallback : s; }
inline QString ItemNamed(int item) { return Or(GameData::ItemName(item), QString("Item %1").arg(item)); }

class MenuParty : public Menu
{
public:
    void cartGoes() override;

    // ---- reading (emulator thread) -------------------------------------------------------------
    bool read(const MenuReader& r) override;
    void askedFor(MenuHost& h) override;
    void opened() override;
    // (closed by something else than its own buttons while a result showed: the next opening is a new one)
    void hidden() override { tookResult = false; }
    bool keepWhileWaiting() const override { return host && host->statsTrip().returning(); }   // (the Stats page, until the summary shows)

    // ---- the buttons (emulator thread) ---------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override;

    // ---- drawing (GUI thread) ------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override;
    // ---- today's look (MenuPartyPaint.cpp) ----------------------------------------
    void paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep);

    // ---- touch (GUI thread) --------------------------------------------------------------------
    void press(MenuHost& h, QPointF at) override;
    void drag(MenuHost& h, QPointF from, QPointF to) override;
    void wheel(MenuHost& h, int steps) override;
    bool scrollStick(MenuHost& h, float y) override;
    bool animating() override { return (look && paperScroll.moving()) || (modal == GivePick && giveScroll.moving()) || (statsLook && evPage.up()) || (look && currencyPage.up()); }
    void tick(MenuHost& h) override;
    void lost(MenuHost& h) override;
    void lift(MenuHost& h, QPointF from, QPointF to) override;
    bool key(MenuHost& h, int qtKey, const QString&) override;
    bool numberKey(MenuHost& h, int digit) override;
    void refused(int why) override;

    // ---- control port --------------------------------------------------------------------------
    QJsonObject state() const override;
    QString act(MenuHost& h, const QJsonObject& a) override;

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
        bool rosa = false;
        int itemCount = 0;   // of the pick's item, in the Bag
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
        QRectF giveBar;                      // the new look's, on a computer
        QRectF affixCard;                    // over what is under it: a touch on it is its own
        std::vector<QRectF> affixPlaces;     // ... each affix on it
        std::vector<std::pair<int, QRectF>> cards;
        std::vector<std::pair<QString, QRectF>> actions, modal;
    };
    struct Layout;   // (MenuPartyPaint.cpp)
    Layout layout(const Canvas& c) const;

    // ---- facts ---------------------------------------------------------------------------------
    bool validMon(int i) const { return i >= 0 && i < int(data.mons.size()) && data.mons[i].valid; }
    const Mon* selected() const { return validMon(cursor) ? &data.mons[cursor] : nullptr; }
    QString monName(const Mon& m) const;
    static QString statusName(u32 st);
    bool holdable(int item) const;
    std::vector<int> fieldCodes(const Mon& m) const;
    int tmMove(int item) const { const int i = GameBag::TmIndex(item); return i >= 0 && i < int(tmMoves.size()) ? tmMoves[i] : 0; }
    bool canLearnTm(const Mon& m, int item) const;
    bool evolvesWith(const Mon& m, int item) const;
    QString tagFor(int i) const;

    // ---- what is tapped, by name: the one thing the two looks tell the rest of the page ----------------
    // "party.mon.<slot>", "party.do.<action>", "party.close", "party.back"; while the page asks "party.give.<n>",
    // ".back", "party.ask.yes", ".no"; or Beside: nothing of the page's (of the question's, while there is one).
    // onto: the card a finger went to from the card `name`
    struct Tap { QString name, onto; };
    static inline const QString Beside = "beside";
    // (the Stats page is a screen of its own: each has its switch)
    bool evScrolls() const { return statsLook && evPage.up() && evScroll.scrolls(); }
    bool paperScrolls() const { return look && !pageUp() && paperScroll.scrolls(); }
    bool pageUp() const { return evPage.up() || currencyPage.up(); }   // (a page of its own over the cards)
    bool currencyHere() const;                 // the currency screen is drawn here (CurrencyPage.h)
    bool inLook() const { return evPage.up() ? statsLook != nullptr : look != nullptr; }
    std::vector<std::pair<QString, QRectF>> todaysTargets() const;
    Tap tappedToday(QPointF from, QPointF to) const;
    Tap tappedInLook(QPointF from, QPointF to);
    void tap(MenuHost& h, const Tap& t);
    void goBack(MenuHost& h);
    void openStats();                          // the picked Pokemon's
    void leaveStats(MenuHost& h);

    // ---- the new look (MenuPartyLook.h) ---------------------------------------------------------
    void paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    void paintEvLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    void paintCurrencyLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    void openCurrency(MenuHost& h, int item);
    void pressedNow() { lastA.restart(); framesSinceA = 0; }   // (what pressedCalmly counts from)
    void leaveCurrency(MenuHost& h);
    void sendCurrency(MenuHost& h, const std::optional<MonUse::Command>& send);
    PartyCard cardOf(int i) const;
    PartyView::Tier tierNow() const;
    PartyView::Held heldNow() const;
    std::vector<PartyView::Button> buttons() const;
    MonPaper affixPaper(const Mon& m) const;
    QString said() const;
    std::vector<UiPrompt> prompts() const;
    void keepPlaces(const UiPage& page, const PartyView& v);

    // ---- what the game offers for the Pokemon picked (its sub-menu: SUMMARY, field moves, SWITCH, ITEM)
    // behind: also while a place for it is being picked, when none of them does anything (the new look shows them)
    std::vector<Action> actions(bool behind = false) const;
    static const Theme& themeFallback() { static const Theme th = MenuStyle::ForPlayer(false); return th; }
    int actionCol(int i) const { const auto acts = actions(); return i >= 0 && i < int(acts.size()) ? std::max(0, acts[i].col) : 0; }
    int stepAction(const std::vector<Action>& acts, int i, int dx, int dy) const;
    void stepCursor(const MenuPad& p);
    void perform(MenuHost& h, const QString& key);
    void uncovered(MenuHost& h) override;
    void chooseTarget(MenuHost& h, int target);
    void give(MenuHost& h, int item, bool swap);
    void choose(MenuHost& h, int slot);
    void useItem(MenuHost& h);
    void endPick() { pick = PickIsOpen; }
    void sendEvs(MenuHost& h, const std::optional<MonUse::Command>& send);
    // A MonUse's button takes an A only half a second after the last one, and is dim until
    // then: A pressed over and over from the Bag never runs through a pick. Half a second both in
    // real time (fast forward doesn't shorten it) and in frames (nor does a slow computer).
    bool pressedCalmly() const { return (!monUse && !currencyPage.up()) || !lastA.isValid() || (lastA.elapsed() >= 500 && framesSinceA >= 30); }
    void backToBag(MenuHost& h);
    void modalTap(MenuHost& h, const QString& key);
    void clampGive();
    void takeResult(int result, int line, int item, int slot, int slot2, int amount);
    void paintEvPage(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, bool keep);

    // ---- the affixes ---------------------------------------------------------------------------
    bool anyAffixes() const;
    static bool hasAffixes(const Mon& m) { return m.valid && !m.egg && (m.record.prefix_count || m.record.suffix_count); }
    bool showsAffixes() const;
    bool letGoAffixes(bool lost);
    void paintAffixes(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, const Mon& m, Hits& hits);
    QJsonObject affixCardJson() const;

    // ---- drawing helpers -----------------------------------------------------------------------
    QString hintText() const;
    QString stripText() const;
    void paintPanelBox(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal radius) const;
    void paintTypes(QPainter& p, const Canvas& c, QPointF at, qreal h, int species) const;
    void typeBadge(QPainter& p, const Canvas& c, const QRectF& r, int type) const;
    void paintHpBar(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int hp, int maxHp, int ghost = 0) const;
    void paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int i) const;
    void paintTier(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r);
    void chip(QPainter& p, const Canvas& c, const QRectF& r, const QString& s, const QColor& col) const;
    void paintHead(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Mon& m) const;
    void paintPickItem(QPainter& p, const Canvas& c, const Theme& t, const Layout& L) const;
    void paintButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, const QColor& accent, bool enabled,
                     bool focused, bool centre = false) const;
    void paintGivePick(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits) const;
    void paintSwapAsk(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits) const;
    void paintUsed(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits, bool keep) const;

    MenuHost* host = nullptr;
    const RomArt* look = nullptr;   // the new look's parts, or none: today's look
    const RomArt* statsLook = nullptr;   // ... the Stats page's
    UiTargets targets;              // what can be tapped on either
    Data data;
    CurrencyPick currency;
    CurrencyPage currencyPage;                 // one party Pokemon and every currency item, over the cards while up
    CandyPick candy;
    ExpPick expCandy;
    PageScroll evScroll;                       // ... on a phone in the new look: how far down it is, and the sign for that
    UiScroll evMore;
    PageScroll paperScroll;                    // the same for a phone's paper that is longer than the page (a result, or affixes in numbers)
    UiScroll paperMore;
    QRectF paperView;
    int paperOf = NoPaper;                     // whose it is, as last painted: another one begins at its top
    enum { NoPaper = -1, ResultPaper = 6 };    // ... or the Pokemon's place
    QRectF evView;                             // what scrolls, as last painted
    bool fromSummary = false;                  // asked for by the summary's CHANGE: opened() leaves the Stats page up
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
    UiScroll giveMore;               // on a phone: the sign that it scrolls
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
}  // namespace PartyScreen
