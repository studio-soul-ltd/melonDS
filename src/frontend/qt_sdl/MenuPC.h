/*
    Duotone: the Pokemon storage PC in the Duotone look (GPL-3.0, same as melonDS). A screen on the
    menu framework (MenuScreens.h, docs/MENUS.md "Pokemon storage"), from the lead's approved
    mock-ups (Design canvas "Duotone PC (Pokemon storage) mockups", 2026-12-03):

      the party (or, opened as Battle Box, the Battle Box's team) on the left, the 6 x 5 box in the
      middle, the picked Pokemon's details and actions always on the right (no pop-up menu);
      one tap picks, a second tap picks it up to move, a drag moves at once, a hold shows details;
      a box space shows a rarity as an outline in the tier's colour + its letter (T / G / C / L) and
      a held item as a small diamond (the tier word and the affixes: the details only);
      box options (jump / rename / wallpaper) are tabs of one window; Search dims what doesn't
      match, across every box, and the jump tiles count the matches per box;
      the PC switches on (a beam opening up) and off (an old TV) at the start and on Close.

    The middle is a grid (MenuPCGrid.h): the game's boxes, or, while the Pocket Dimension's store
    serves the live game, the store's Places in pages of 16 (then the Battle Box, then any game
    box still holding Pokemon), with "Sort" for the box options. The page itself doesn't know
    which it shows. Every answer to the game, and the store steps among them (the game's half
    through the hand, then the store's: MenuPCStore.h), go through PcSteps (MenuPCSteps.h). What
    was read from the game: MenuPCGame.h. Search, on the store, opens the results page (its own
    window: MenuPCResults.h); on the game's boxes it dims what doesn't match. The windows
    (MenuPCWindows.h, MenuPCResults.h): one at a time, over the page or over the results page
    (WindowStack, MenuPCWindowStack.h); this page is the view they act through (PcView).

    The game's side (src/code/menu/pc_screen.h) runs our proc in place of the box app's (overlay
    255) when a PC's "Someone's PC" opens storage; every change is a command it carries out with the
    game's own box / party / Bag functions and the box app's rules. Its data (the mailbox's +0x40
    block for screen 100, PcData):
      +0x00 u8 part (1), +0x01 u8 mode (0 Deposit, 1 Withdraw, 2 Move, 3 Items, 4 Battle Box),
      +0x02 u8 boxes open, +0x03 u8 the Battle Box is locked, +0x04 GameData, +0x08 the party on the
      left (220-byte Pokemon after u32 capacity, u32 count), +0x0C the player's party, +0x10 the
      box save's block 0 (+4 names: 24 x 0x28 bytes, +0x3C4 wallpapers), +0x14 box 0's records
      (30 x 136 bytes), +0x18 the distance between boxes, +0x1C the Bag, +0x20 the Battle Box,
      +0x24 the param, +0x28 serial (a new opening), +0x2C changes (+1 each), +0x30 u8 the box on
      show, +0x31 u8 the last change's kind, +0x32 u16 the item it put in the Bag, +0x34 the
      player's info (+0x1D sex), +0x38 money / badges.

    The page is one class in five files: MenuPC.cpp (reading, places, the windows' view, the
    moves), MenuPCPaint.cpp (today's layout and painting), MenuPCPage.cpp (the new look), MenuPCInput.cpp
    (touch, keys, the pad) and MenuPCPort.cpp (the control port's state and act). This header is theirs alone.
*/
#pragma once

#include "MenuScreens.h"

#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "AffixScreens.h"
#include "GameData.h"
#include "MenuGadgets.h"
#include "MenuIcons.h"
#include "MenuPCDraw.h"
#include "MenuPCFilters.h"
#include "MenuPCGame.h"
#include "MenuPCGrid.h"
#include "MenuPCIsland.h"
#include "MenuPCLook.h"
#include "MenuPCResults.h"
#include "MenuPCWindow.h"
#include "MenuPCWindowStack.h"
#include "MenuPCWindows.h"
#include "MenuPCSteps.h"
#include "MenuPCStore.h"
#include "MenuScroll.h"
#include "NDS.h"
#include "PanelStyle.h"
#include "PokeSprite.h"

// the PC page's own names (only its five files include this header)
namespace PcScreen
{
using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace MenuGadgets;
using namespace PcPage;   // Mon, the game's side, the grids, the steps (MenuPCGame.h, MenuPCGrid.h, MenuPCSteps.h)

// the game's side (pc_screen.h): its commands, refusals and results are IronMailbox::Menu's (IRONMENU_reader.h)
using PcStore::PlaceParty;
constexpr qint64 HoldMs = 450, OnMs = 560, OffMs = 760;

inline u16 R16(const u8* p) { return u16(p[0] | p[1] << 8); }

inline QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

// Hit ids (lift / the controller's focus)
enum : int { HitCell = 0, HitParty = 100, HitAction = 200, HitPrev = 300, HitNext = 301, HitSearch = 302, HitOptions = 303,
             HitClose = 304, HitName = 305, HitIsle = 306, HitBack = 307, HitOv = 1000, HitIsland = 100000 };
// the open window's ids (HitOv + its own; a results page's rows reach past 1000) and the island's
static_assert(HitOv == LookAt::Ids);
inline bool IsWindowHit(int id) { return id >= HitOv && id < HitIsland; }
enum Action : int { ActMove = 0, ActItem, ActMark, ActRelease, ActDetails, ActGame, ActCount };
inline constexpr const char* ActionNames[ActCount] = {"Move", "Item", "Marking", "Release", "Details", "Game's PC"};
// the windows' numbers for the control port (state's "overlay", act "overlay"; the tests name them)
enum Overlay : int { OvNone = 0, OvDetails, OvRelease, OvItem, OvMarks, OvOptions, OvSearch, OvSwap, OvSort, OvResults, OvMoveTo };

class MenuPC : public Menu, public PcView
{
public:
    MenuPC() { clock.start(); }

    // ---- reading -------------------------------------------------------------------------------
    bool read(const MenuReader& r) override;
    void readBag(const MenuReader& r);
    void opened() override {}
    void forgetGame() override { serial = NoOpening; }   // (a save state brings back an old number: the next PC may have the last one's)
    void tick(MenuHost& host) override;
    // what the page does about a step's end (PcSteps::Done)
    void stepEnded(const PcSteps::Done& d);
    bool keepWhileWaiting() const override { return !leaving; }
    void hidden() override { island.stop(); }   // (a battle, the title, the game closed the PC: no island drawing unseen)
    bool animating() override;

    // ---- places ------------------------------------------------------------------------------------
    static bool isParty(int place) { return PcStore::isParty(place); }
    // the middle: the store's pages while it serves the live game, else the game's boxes (MenuPCGrid.h)
    PcGrid& grid() { return storeGrid.serving() ? static_cast<PcGrid&>(storeGrid) : boxGrid; }
    const PcGrid& grid() const override { return storeGrid.serving() ? static_cast<const PcGrid&>(storeGrid) : boxGrid; }
    const Mon* monAt(int key) const override;
    int placeOfHit(int hit) const;
    // a command on a Pokemon; refused: the line for "it went through" goes (review R2)
    void sendOn(u16 cmd, int key, u32 a1 = 0, u32 a2 = 0);

    // ---- search ------------------------------------------------------------------------------------
    int matchesIn(int b) const { int n = 0; for (const Mon& m : game.boxes[b]) n += filters.matches(m) ? 1 : 0; return n; }
    // Search (Y, the button): the grid's own way (PcGrid::search): the store's results page, or
    // the filters over the game's boxes (they dim what doesn't match)
    void openSearch();

    // ---- the view the windows act through (PcView, MenuPCWindow.h) ---------------------------------
    const Mon* picked() const override { return monAt(selected); }
    int pickedKey() const override { return selected; }
    void pick(int key) override { selected = key; }
    void command(u16 cmd, u32 a1, u32 a2, const QString& done) override { doneLine = done; sendOn(cmd, selected, a1, a2); }
    void give(int it, bool swap, const QString& done) override;
    // To party: the party's end (MenuPCSteps: as it is when the step is sent); with a full party it
    // is picked up, and the party Pokemon tapped next swaps with it (the page's own move)
    void toParty(int key) override;
    void moveToPlace(int key, int place) override { moveTo(key, PcStore::seatKey(place, 0)); }
    void placeAt(int key, PlaceSpot spot) override;
    void tradeSpots(int a, PlaceSpot atA, int b, PlaceSpot atB) override { storeGrid.trade(steps, a, atA, b, atB, message); }
    void rememberSpots(const std::vector<SpotOf>& spots) override { storeGrid.rememberSpots(steps, spots); }
    void clearTile(int key, QPoint tile, const QString& what) override { storeGrid.clearTile(steps, key, tile, what, message); }
    void stopClearing(QPoint tile) override { storeGrid.stopClearing(steps, tile); }
    void factory(const PcStore::FactoryOrder& order) override { storeGrid.factory(steps, order, message); }
    void fitTipSeen(bool never) override { storeGrid.fitTipSeen(steps, never); }
    const std::vector<int>& newMoves(int key) const override { return storeGrid.newMoves(key); }
    void levelUpsSeen(int key) override { storeGrid.seen(steps, key); }
    bool openNewMoves(int key, int move) override;
    bool cratesHere() const override { return byKey && storeGrid.islandOpen(); }
    const std::vector<std::pair<int, int>>& bagForCrates() const override { return game.forCrates; }
    void bagMoves(const std::vector<BagMove>& moves) override { steps.bag(moves); }
    std::vector<int> onTheirWay() const override { return steps.onTheirWay(); }
    void goToPage(int n) override { grid().goTo(steps, n); }
    void setOrder(PcStore::Order o) override { storeGrid.setOrder(steps, o); }
    // a box's name: two commands of four characters each (0xFFFF past its end; pc_screen.h), shown
    // at once (the next read brings the game's)
    void renameBox(int box, const QString& name) override;
    void setWallpaper(int box, int wallpaper) override;
    void say(const QString& m) override { message = m; }
    const AffixLines::Key& affixKey() const override { return affixKeyNow; }
    void openWindow(Win w) override;
    bool canOpen(Win w) const override { return w != Win::Release || actionEnabled(ActRelease); }
    QString toPartyLabel() const override { return game.mode == ModeBattleBox ? "To Battle Box" : "To party"; }
    void closeWindow() override { windows.close(); }
    void closeToFresh() override { windows.closeToFresh(); }

    // the window a control-port number names (nullptr: none), and the open one's number
    PcWindow* numbered(int n) const;
    int overlayNumber() const;

    // ---- layout ------------------------------------------------------------------------------------
    struct Layout
    {
        Frame f;
        QRectF leftPanel, mid, right, header, prev, next, name, search, options, isle, grid;   // (isle: the Island button, with the island open)
        QRectF party[6], cells[Slots], actions[ActCount], details;
        QRectF dialog;
        int cellCount = Slots;
    };
    Layout layout(const Canvas& c) const;
    // a window's full dialog, centred in the area the page covers (the list page: its frame; the
    // island: its controls' area, PcIsland::ControlsArea, as it is full-screen since 4b-3)
    static QRectF DialogIn(const Canvas& c, const QRectF& page);

    // ---- painting ----------------------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override;
    // the new look (MenuPCPage.cpp: what it shows; its painting: MenuPCLook.h), or null: today's, always with
    // the store
    const RomArt* look(MenuHost& host) const;
    void paintLook(QPainter& p, const Canvas& c, const RomArt& art, MenuHost& host, bool keep);
    // today's look (MenuPCPaint.cpp)
    void paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep);

    // the island over the whole window (MenuPCIsland.h), its windows over it; ...Screen: with its
    // way in and out (a white flash)
    void paintIslandScreen(QPainter& p, const Canvas& c, const Theme& t, bool keep, qint64 now);
    void paintIsland(QPainter& p, const Canvas& c, const Theme& t, bool keep);
    // the open window over `page` (dimmed), its dialog `dialog` (DialogIn)
    void paintWindows(QPainter& p, const Canvas& c, const Theme& t, const QRectF& page, const QRectF& dialog, bool keep);

    void paintPage(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, bool keep);
    void paintPill(QPainter& p, const Canvas& c, const QRectF& r, const PcGrid::Pill& pill, bool keep);

    QRectF rectOf(const Layout& L, int place) const;

    // a seat past a Place's capacity (its page goes on to a multiple of 16): greyed
    void paintPastCapacity(QPainter& p, const Canvas& c, const QRectF& r);

    // one place: a box space or a party row
    void paintSlot(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int place, bool row, int hit);

    bool actionEnabled(int a) const;

    // the right-hand column's head: the picked Pokemon at a glance
    void paintDetailsShort(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Mon* m);

    // ---- doing things ------------------------------------------------------------------------------
    void tapPlace(MenuHost& host, int place);
    void moveTo(int from, int to) override;
    void action(MenuHost& host, int a);
    // the grid's page n (wrapping): L / R, the wheel, the arrows, a jump
    void goTo(MenuHost& host, int n);
    // the pill / Options / START: the grid's own window (the box options, or Sort); `jump` = the
    // box options open on Jump (the pill)
    void openOptions(bool jump);
    // The island (the Pocket Key: docs/POCKET_DIMENSION.md "Plan: piece 4b-3") or the page: the
    // island shown (over the whole window), it taking the input (no window over it), and the one
    // way to go to each. The page opens on its list and its Island button shows the island (Leave
    // comes back); opened by the Pocket Key, it opens on the island (Leave closes the PC, the
    // list's Close comes back to the island)
    bool onIsland() const { return storeGrid.islandOpen() && islandShown; }
    // the PC switching on, or the island coming in (its flash): no input yet (what was painted
    // last isn't what shows)
    bool comingIn() const
    {
        const qint64 now = clock.elapsed();
        return (onAt >= 0 && now - onAt < OnMs) || (onIsland() && islandFlashing(now));
    }
    // the island's flash in, OnMs from when it was shown
    bool islandFlashing(qint64 now) const { return islandAt >= 0 && now - islandAt < OnMs; }
    bool islandInput() const { return onIsland() && !windows.any(); }
    bool isPlace() const override { return onIsland(); }   // (a page over the island keeps it behind)
    void showList();
    void showIsland();
    // what the island's input asked (PcIsland::Asked)
    void islandAsked(MenuHost& host, PcIsland::Asked a);
    // what the island shows over it (its title, Leave's label, the lines)
    PcIsland::Chrome islandChrome() const;
    // The page's Close / B / Escape: opened by the Pocket Key, back to the island, else the PC closes
    void back(MenuHost& host);
    // Close: never while the hand holds the only copy of a Pokemon, and only once every step has
    // ended (a give-back may still be queued: the next opening clears the hand; review R1)
    void close(MenuHost& host);

    // ---- input -------------------------------------------------------------------------------------
    // Both looks give what can be tapped the same numbers (Hit...): today's its rects (hits), the new one its
    // targets. places(): all of them as painted last; windowPlaces(): the open window's, under its own ids
    bool newPainted() const { return !targets.rect("pc.page").isEmpty(); }
    static int idOf(const QString& target);   // -1: nothing to tap
    std::vector<std::pair<int, QRectF>> places() const;
    WinRects windowPlaces() const;
    int hitAt(QPointF pt) const;
    void tap(MenuHost& host, int hit);        // a button of the page (not a Pokemon's place)
    void stepBack(MenuHost& host);            // B, and the new look's arrow back
    void press(MenuHost& host, QPointF at) override;
    void drag(MenuHost& host, QPointF from, QPointF to) override;
    void lift(MenuHost& host, QPointF from, QPointF to) override;
    void lost(MenuHost& host) override;
    void wheel(MenuHost& host, int notches) override;
    bool scrollStick(MenuHost& host, float y) override;   // the new look's
    bool typing() const override { return windows.typing() && !sheetUp(); }   // Search's name, a box's new name
    bool key(MenuHost& host, int qtKey, const QString& text) override;

    // the controller: the focus walks the rects on screen (MenuGadgets::Navigate)
    void pad(MenuHost& host, const MenuPad& pd) override;

    void refused(int why) override;

    // ---- the control port --------------------------------------------------------------------------
    QJsonObject state() const override;
    QRectF placeOf(int hit) const;            // empty: it isn't on screen
    // menu_act: {"act": "tap", "id": hit id} (as a tap, through the same code), {"act": "move", "from", "to"},
    // {"act": "release" | "take", "place"}, {"act": "give", "place", "item", "swap"}, {"act": "mark", "place", "marks"},
    // {"act": "rename", "box", "name"}, {"act": "wallpaper", "box", "wallpaper"}, {"act": "box", "to"},
    // {"act": "search", "text", "tier", "type"}, {"act": "close" | "back" | "game"}; tests only:
    // {"act": "bag_command", "way": "add" | "sub", "item", "count"} (the game's Crate Terminal rules alone);
    // Store mode (places are keys: MenuPCStore.h; state's "store"): {"act": "page", "to"},
    // {"act": "order", "order": "arrival" | "dex" | "level" | "type" | "name"}, {"act": "results"}
    // (Search's results page), {"act": "result", "key", "do"}, {"act": "move_to", "place"}
    QString act(MenuHost& host, const QJsonObject& a) override;

private:
    // ---- the new look (MenuPCPage.cpp) ----
    void tickLook(MenuHost& host);            // once a frame: which look is on, the picked one's picture
    PcLook::View view(MenuHost& host, bool keep, const UiPage& page);
    PcLook::Facts factsOf(const Mon* m) const;
    QString asks(const Mon* sel, const Mon* moving) const;   // the page's line while it has nothing else to say
    UiPrompts prompts(MenuHost& host, const PcLook::View& v) const;
    void typeHere(MenuHost& host);            // the keyboard that slides up, where the player has no other
    bool sheetUp() const;
    UiTargets targets;                        // as last painted; empty with today's look
    std::vector<QString> offered;             // their names
    bool duo = false;                         // the new look is on: asked once a frame
    AppShellHost* shell = nullptr;
    const PcWindow* talkedOver = nullptr;     // the window that was open at the last tick,
    QString saidBefore;                       // and what the page's message was when it opened
    melonDS::NDS* nds = nullptr;              // (tick() only, right after read())
    PokeSprite sprites;
    const u8* spriteRom = nullptr;
    std::array<int, 5> spriteOf{};            // species, form, female, shiny, egg
    QImage sprite;

    PcGame game;                    // what was read from the game (MenuPCGame.h)
    GameBoxGrid boxGrid{game};      // the middle: the game's boxes, or
    StoreGrid storeGrid{game};      // the store's pages while it serves (MenuPCGrid.h)
    PcSteps steps;                  // every answer to the game, and the store steps (MenuPCSteps.h)
    std::vector<std::pair<int, int>> bagItems;
    static constexpr u32 NoOpening = 0xFFFFFFFF;
    u32 bag = 0, playerInfo = 0, serial = NoOpening, lastChanges = 0;
    QString playerName, message, doneLine;
    // the Moves page for a stored Pokemon, asked by openNewMoves and opened by the next tick (it
    // needs the host); member 0: none
    struct MovesWanted { u32 member = 0; int move = 0; } movesWanted;
    bool dirty = true, redrawWanted = false;
    size_t seen = 0;   // the game's part of what is shown, as it was last read (a hash)
    int refresh = 0;
    int selected = -1, held = -1, focus = HitCell;
    AffixLines::Key affixKeyNow;    // the host's, as at the last painting
    int lastGiven = 0;              // the item last given (the swap question's, WhyPcHolding)
    PcFilters filters;              // Search's (MenuPCFilters.h)
    // the windows (MenuPCWindows.h, MenuPCResults.h; their numbers: numbered()) and the one open
    DetailsWindow details{*this};
    ReleaseWindow release{*this};
    ItemWindow item{*this, bagItems};
    MarksWindow marks{*this};
    OptionsWindow options{*this, game, boxGrid, filters};
    SearchWindow search{*this, filters};
    SwapItemWindow swapItem{*this};
    SortWindow sort{*this, storeGrid};
    ResultsWindow results{*this, storeGrid, filters};
    MoveToWindow moveToWin{*this, storeGrid};
    const std::pair<Overlay, PcWindow*> windowNumbers[OvMoveTo] = {
        {OvDetails, &details}, {OvRelease, &release}, {OvItem, &item},   {OvMarks, &marks},     {OvOptions, &options},
        {OvSearch, &search},   {OvSwap, &swapItem},   {OvSort, &sort},   {OvResults, &results}, {OvMoveTo, &moveToWin}};
    WindowStack windows;
    PcIsland island{*this};         // the island view (MenuPCIsland.h)
    bool islandShown = false;       // the island shown (in place of the page; onIsland())
    bool byKey = false;             // this opening is the Pocket Key's (it opens on the island)
    qint64 islandAt = -1;           // when the island was last shown (its fade in)
    bool padShown = false, pressOn = false, dragging = false, leaving = false;
    bool closeWanted = false;       // Close pressed while a step ran: the switch-off waits for it
    QPointF dragAt;
    qint64 pressMs = 0, onAt = -1, offAt = -1;
    QString lastTap;       // (tests: what the last lift met)
    QSize keptSize;        // the window's size (logical) at the last painting that kept its places (act's repaint)
    QElapsedTimer clock;
    std::vector<std::pair<int, QRectF>> hits;
    QRectF pillName, pillCount;    // where the header's name and count were painted (empty: a name alone)
    Canvas lastCanvas;
    Layout kept;
};
}  // namespace PcScreen
