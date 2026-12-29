/*
    Duotone: the menu screens' framework (GPL-3.0, same as melonDS). docs/MENUS.md.

    Duotone draws the game's menus in its own look. The game's side (src/code/menu, IronMenu.dll)
    publishes each screen the game opens in the mailbox IRONMENU and carries out what the player
    picks here with the game's own code; this file finds that mailbox, attaches (or declines: the
    game's own screen then shows, untouched), routes the player's input to the screen, draws the
    shared page frame in the Duotone look and the player's colour, and writes the answers back.
    Each screen is one file (MenuXMenu.cpp, later MenuBag.cpp, MenuShop.cpp ...) registered with
    DUO_MENU_SCREEN; it reads its data, draws, takes input and answers through MenuHost.

    The mailbox: its layout, screen ids and every screen's commands come from its Mailbox
    description in the Duotone repo (src/mailboxes/IRONMENU.json -> IRONMENU_reader.h, namespace
    IronMailbox::Menu; docs/MAILBOXES.md): +0x00 "IRONMENU", version, self (the live copy = its own
    address), frames, screen, state, ask (game: a new stamp per question), attach (emu: = ask, ~ask
    declined), answer (emu: = ask, written last), done (game: = answer, ~answer refused), cmd, why,
    args[3], askFrames, answers, +0x40 the screen's data (MenuData: one layout per screen).

    The interface (Menu, MenuHost, MenuReader, MenuPad) is what a Menu implements and what the
    Menus hand it (Refactor 6b N1: it was AppScreen / AppHost / AppReader / AppPad, a name the
    shell's own App screen interface takes; the shell's title, loading, Settings, co-op, round
    menu ... screens still use it until they move onto that: docs/MENUS.md "App screens in the
    shell").

    Threads: every call is made with the battle panel's mutex held. update() and pad() run on the
    emulator thread (they read / write the DS's RAM), paint() / press() / drag() / lift() /
    typeKey() on the GUI thread (answers made there are queued and written by the next update()).
*/
#ifndef MENUSCREENS_H
#define MENUSCREENS_H

#include <cmath>
#include <functional>
#include <QTransform>
#include <atomic>
#include <QLinearGradient>
#include <QPainterPath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <QColor>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>

#include "types.h"
#include "AffixLines.h"
#include "IRONMENU_reader.h"
#include "MenuPad.h"
#include "MenuSlide.h"
#include "StatsTrip.h"
#include "UiRoom.h"

namespace melonDS { class NDS; }
class Menu;
namespace KeyBindings { struct Hint; }
class AppShellHost;
class RouteDex;
class PocketKeeper;
class CartLease;
struct DuoRomLease;

// ---- the player's colours (STYLE.md "Player theme", build/mockups/player-theme.css) -----------
// From Black 2's own gender-themed Bag screen palettes (a/0/8/7 #16 + #4 Nate, #12 + #1 Rosa):
// highlights, focus, titles and the primary button follow the player. Everything else is the
// Duotone palette (PanelStyle::Duo) or Black and White's neutrals below.
namespace MenuStyle
{
// Every colour a menu screen uses comes from these named tokens, set in ONE place
// (MenuStyle::ForPlayer in MenuScreens.cpp). The palette is being redone to follow the game's own
// X-menu colours per player (Nate / Rosa) with per-screen accents from each X-menu icon's colour
// (STYLE.md "Player theme", build/mockups/player-theme.css): change ForPlayer, never a screen.
enum Accent : int
{
    AccentPokemon = 0, AccentPokedex, AccentBag, AccentTrainer, AccentSave, AccentOptions, AccentRetire,
    AccentDuotone,   // our own rows (Route Pokedex, Stat training, Co-op, Settings)
    AccentCount
};
struct Theme
{
    QColor surface;      // the page's fill (panels; a faint speckle over it: Panel())
    QColor surfaceBand;  // a band / sunken panel inside a page (the party strip, the Bag's details)
    QColor surfaceRaised;// cards / flat buttons inside a panel; a tile's middle tone
    QColor surfaceHigh;  // a tile's top tone (Tile(): surfaceHigh -> surfaceRaised -> surfaceBand)
    QColor frame;        // panel / card outlines, dividers
    QColor edge;         // the dark edge round a tile / button (darker than surface)
    QColor frameTop[3];  // the line along a panel's top (start, middle, end)
    QColor focus[2];     // the controller's focus ring (gradient start, end)
    QColor selection;    // "selected" borders / glows
    QColor title;        // page titles
    QColor text, textDim;
    QColor onAccent;     // text on a solid accent / primary fill
    QColor primary;      // the primary button's fill
    QColor accents[AccentCount];   // per screen / X-menu entry (the icon's bright colour)
    QColor accentDark[AccentCount], accentPale[AccentCount];   // its dark outline / its pale (selected) tone
    // the game's selection (the same for both players): a steel-blue tile, a light-blue rim, pale icons
    QColor selectionDeep, selectionRim, selectionPale;
    // the player (their Bag icon): you, its light / dark tones, the solid fill under white text
    QColor you, youText, youLight, youDark;
    bool rosa = false;
    const QColor& accent(int a) const { return accents[a >= 0 && a < AccentCount ? a : AccentDuotone]; }
    // Every field above, appended to a kept picture's key (MenuPictures.h; MenuScreens.cpp
    // PictureKey): a field added here goes into addKey too, or a picture can come back stale
    void addKey(std::vector<qreal>& key) const;
};
Theme ForPlayer(bool rosa);
// A page's theme (2026-12-03, the lead: "for Rosa's menus you aren't using the colours of her menu
// items"): Rosa's highlights, selection, focus, titles, top line and primary button take the
// colours of the X-menu item that opened the page (her Pokedex pink on the Pokedex, her Bag coral
// on the Bag, the Pokemon orange on the party ...), derived from its icon the way the player's are
// from the Bag icon (you = bright, dark = its outline tone, light = its selected tone, primary =
// half way bright -> dark). Nate keeps his (his blue = the game's steel-blue selection);
// IRON_MENU_PAGE_COLOURS=all (tests / mock-ups) does it for Nate too. AccentDuotone = unchanged.
Theme ForPage(const Theme& base, int accent);
// The same from any three colours (Duotone's own row and pages: OwnColours)
Theme WithYou(const Theme& base, const QColor& bright, const QColor& dark, const QColor& pale);
// Duotone's own row (Route Pokedex, Stat training, Co-op, Settings): its colours. Palette 0 = the
// current ones (the Duo tokens; pages unchanged); 1-4 = colour directions for the lead to pick from
// (developer mock-ups: IRON_MENU_PALETTE=a|b|c|d, control menu_act palette); then the pages
// (route Pokedex, Settings, Stat training, Co-op) take the row's colour too.
struct OwnTone { QColor bright, dark, pale; };
int OwnPalette();
void SetOwnPalette(int palette);
OwnTone OwnColours(int which, bool rosa);
// The X menu's Debug corner's red (MenuDebugCorner.h; the lead's pick, 2026-12-21: "Black / Red !
// in a rounded square, the style of the icons"): its icon, the icon tile's border, its menu's
// title. Its one colour of its own, as each of Duotone's own row has its bright one; the same for
// both players and every palette
OwnTone DebugTone();
bool CurrentRosa();          // the player shown in the menus now (for pages outside MenuScreens)
void SetCurrentRosa(bool rosa);
bool SettingsPage();         // the Options page was opened from Duotone's Settings row
void SetSettingsPage(bool on);
// The selection (2026-12-02, the lead's approved look, build/mockups/STYLE.md "Player theme"): a
// rim whose gradient travels round the edge (a conic gradient: you, light, white, light, you,
// dark, you; one turn every 2.4 s of real time, so fast forward never speeds it up) and a soft
// glow behind; Settings, Video "Animated selection" off = the same rim standing still; "Selection
// colour" Classic = the game's steel blue for both players instead of the player's own colours.
struct SelectionLook
{
    bool animated = true, classic = false;
};
SelectionLook& Selection();
void DrawSelection(QPainter& p, const QPainterPath& path, qreal rim, const Theme& t, bool glow = true);
// the selected tile's fill (top -> bottom): the player's colour over charcoal, or the steel blue
QLinearGradient SelectionFill(const QRectF& r, const Theme& t);
// Black and White's neutrals (the X menu's crisp white / greys) and the game's red
const QColor White(251, 251, 251), Grey(203, 203, 203), Grey2(154, 154, 154), Danger(239, 66, 66);

// The 1024 x 576 canvas (desk / a phone held sideways; STYLE.md "Canvas") in window pixels:
// k = min(w / 1024, h / 576); right / bottom things are placed from the right / bottom edge.
// A phone uses a 1280 x 576 canvas whose pages keep a 64-unit gutter on the left and 16 on the
// right / top / bottom (panel 64..1264 x 16..560): on a phone those gutters lie OUTSIDE `safe` (the window
// less the camera cutout and the rounded corners: TouchControls::ContentArea), so a page's panel
// fills the safe rect and nothing it holds sits under the cutout or in a corner's curve
// (2026-12-03, the lead's phone: the X menu's pages ran into the right corner, an empty band by the
// cutout). Content placed from the area's edges itself (a list on the right) uses `safe`.
struct Canvas
{
    qreal k = 1;          // window pixels per canvas unit
    QRectF area;          // the design's frame: the window (desk; smaller and centred with a menu size < 1),
                          // a phone: `safe` plus the design's gutters (64 units left, 16 right / top / bottom)
    QRectF window;        // the whole window (less a phone's cutout), whatever the menu size
    QRectF safe;          // where buttons and text may go: a phone = ContentArea; the desk = area
    QRectF screen;        // the whole window, cutout and corners included (full-bleed backgrounds)
    qreal size = 1;       // the desk's menu size (MenuSize(): 1 = fill the window; phones always 1)
    bool phone = false;
    // a page in the new look: all of the window, or a phone's `safe`, there on as few rows as `low` (UiPage)
    UiRoom room(int low = PixelCanvas::High) const { return phone ? UiRoom::Phone(safe, low) : UiRoom(window); }
    // this paint is a video's (AppAudience in AppScreen.h): leave out what is the player's alone
    // (the C-Gear's room and address rows); set by MenuScreens::paint
    bool viewers = false;
    qreal u(qreal v) const { return v * k; }
    // a rect `w` x `h` units, `right` / `top` units from the area's right / top edge (a phone: the
    // safe rect's: clear of the cutout and the corners)
    QRectF fromRight(qreal right, qreal top, qreal w, qreal h) const;
    // the units of height past the 576-unit design (a phone wider than 1280:576 is scaled by its
    // width, a desktop window taller than 16:9 by its width too): pages put it into their lists /
    // grids and keep their bottom row on the area's bottom (2026-12-03, the lead's phone)
    qreal extraH() const { return qMax<qreal>(0, area.height() / k - 576); }
    // the top of a page's 576-unit design: the area's top when there's extra height, else centred
    qreal top576() const { return area.center().y() - u(288 + extraH() / 2); }
    // Every field above, appended to a kept picture's key (as Theme::addKey): a field added here
    // goes into addKey too
    void addKey(std::vector<qreal>& key) const;
};
Canvas MakeCanvas(int winW, int winH, bool phone);
// The desk's menu size (2026-12-03, the lead: "a bit too big for desktop"): 0.5 .. 1 of the window,
// pages centred as cards with the map round them; 0.8 by default (the lead, 2026-12-03); IRON_MENU_SCALE overrides
qreal MenuSize();
// the X menu's own size on the desk (0.9 by default; IRON_MENU_XSCALE)
qreal XMenuSize();
// The X menu's canvas: its list stays on the window's right edge; with a menu size < 1 it is
// shorter and centred at XMenuSize() (the default) or full height (IRON_MENU_XMENU=full)
Canvas XMenuCanvas(const Canvas& c);

// The pixel font at `px` canvas units (PanelStyle::SetGameFont, sized by the canvas). A phone
// (2026-12-03, the lead: "all UIs need their font a little bigger"): every size x PhoneTextScale,
// and never under PhoneTextMin window pixels (the phone's logical pixels: 12 = Android's smallest
// comfortable text); IRON_PHONE_TEXT_SCALE / IRON_PHONE_TEXT_MIN override them (tuning).
void Font(QPainter& p, const Canvas& c, qreal px);
// the font's size in window pixels for `px` canvas units (the same rule: for a screen that sets
// its font itself, and for fitting text)
int FontPx(const Canvas& c, qreal px);
qreal PhoneTextScale();
qreal PhoneTextMin();
// Text in a rect (canvas units already turned into window pixels)
void Text(QPainter& p, const QRectF& r, int flags, const QString& s, const QColor& colour);
// The page frame (STYLE.md "Panel"): Panel fill, 2-unit Line border, radius 20, a 4-unit line along
// the top in the player's colours (deep -> you -> light), and a soft shadow towards the map
void Panel(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t);
// The field behind a full page, dimmed (rgba 10, 12, 18, 0.55): the whole window, c.screen
void Dim(QPainter& p, const Canvas& c, qreal amount = 0.55);
// `r` alone in the same dark (a panel's part greyed out behind a card over it)
void Shade(QPainter& p, const QRectF& r, qreal amount);
// What the controller / keyboard is on: a 4-unit outline 4 units outside `r` in the player's colours
void Focus(QPainter& p, const Canvas& c, const QRectF& r, qreal radius, const Theme& t);
// A tile in Black and White's monochrome feel (dark grey, crisp light-grey rim) with an accent
// badge; `selected` = the player-colour border + glow. Disabled: Line rim, Dim text.
void Tile(QPainter& p, const Canvas& c, const QRectF& r, qreal radius, const Theme& t, bool enabled = true, bool selected = false);
// A small square badge in `accent` (the screen's colour of meaning), radius 12
// With `dark` (the icon's outline colour, STYLE.md "X menu tiles"): a dark fill with the bright
// line, `pale` when its tile is selected.
void Badge(QPainter& p, const Canvas& c, const QRectF& r, const QColor& accent, const QColor& dark = QColor(),
           bool selected = false, const QColor& pale = QColor());
// A flat button (Card fill, Line border; the hint / Close row)
void Flat(QPainter& p, const Canvas& c, const QRectF& r, qreal radius, const Theme& t, bool pressed = false);
// The message strip at the bottom of a panel (the game's own text)
void Strip(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, const QString& text);
}

// ---- Duotone's own pages, by AppShell::menuActivate's numbers (MenuHost::openDuotonePage) -----
// 0-9 are the round menu's items (RoundMenu.h: AppShell checks they agree); past them the pages
// only the menus open
namespace ShellPage
{
constexpr int StatTraining = 0, RouteDex = 1, TouchScreen = 2, Settings = 3, Coop = 4, DevRoom = 5, TestBattles = 6,
              DebugReport = 7, BattleLog = 8, CaptureFrames = 9;
constexpr int Credits = 100;   // Options -> More -> Credits (screen 51, MenuCredits.cpp)
constexpr int SendBug = 101;   // the Debug corner's Send a bug report (MenuDebugCorner.h)
constexpr int Account = 102;   // the X menu's button to the account pages (after AppShellHost::accountFor)
}

// ---- what a screen can ask of the framework -------------------------------------------------
class MenuHost
{
public:
    virtual ~MenuHost() = default;
    // answer the game (queued; written by the emulator thread): cmd + args (MenuCommand)
    virtual void answer(melonDS::u16 cmd, melonDS::u32 a0 = 0, melonDS::u32 a1 = 0, melonDS::u32 a2 = 0) = 0;
    // the screen closes and the game goes back to the map (its own close)
    virtual void close() = 0;
    // the game's own screen comes up for this answer (the touch screen is shown meanwhile)
    virtual void showGameScreen() = 0;
    // one of Duotone's own pages after the menu has closed (ShellPage's numbers)
    virtual void openDuotonePage(int page) = 0;
    virtual const MenuStyle::Theme& theme() const = 0;
    virtual bool phone() const = 0;
    virtual const std::string& dataDir() const = 0;   // <ROM dir> (build/): icons/, item_icons/, battle_data.tsv
    virtual void redraw() = 0;   // something the screen shows changed
    // the shell the menus are in (AppScreen.h): the keyboard that slides up. None before AppShell has said so
    virtual AppShellHost* shell() { return nullptr; }
    virtual bool isUp(const Menu& page) const { (void)page; return false; }   // this page shows now, no other over it (UiKeySheet::open's `still`)
    KeyBindings::Hint controlHint(int action);   // what to press for an action: the shell's answer
    // from the summary to the Stats page and back (StatsTrip.h)
    virtual StatsTrip& statsTrip() = 0;
    // the route Pokedex's data (zones, wild tables, seen areas: RouteDex.h), for our own pages
    virtual RouteDex* routeDex() { return nullptr; }
    virtual Menu* screenOf(melonDS::u16 id) = 0;   // this window's own screen of that number, up or not (made on first use); null: not ours
    // write bytes into the DS's RAM (queued; the emulator thread writes them before the next
    // answer goes out): a buffer the game's side made for this (the card's signature)
    virtual void writeRam(melonDS::u32 addr, const std::vector<melonDS::u8>& bytes) = 0;
    // The Pocket Dimension's store, for the PC page's Store mode (MenuPC.cpp "Store mode";
    // PocketKeeper::pcHead / pcView / pcChange): whether to show it and whether it changed
    // ({serving, writable, revision}), what it holds (empty: no store), and one change (its
    // answer: {ok, error?, id?, mon?}). Emulator thread only: a screen's read() and tick().
    virtual QJsonObject storeHead() { return {}; }
    virtual QJsonObject storeView() { return {}; }
    virtual QJsonObject storeChange(const QJsonObject& change) { (void)change; return {{"ok", false}, {"error", "no store"}}; }
    // The Pocket Key's first use at a PC: the island opened for good (PocketKeeper::openIsland);
    // false = not (it is open already, or no store). Emulator thread only.
    virtual bool openStoreIsland() { return false; }
    // What covers tile `tile` of the island's land and who can clear it (PocketKeeper::obstacle:
    // duo_pocket_obstacle's JSON; empty: nothing there, or no store). Emulator thread only.
    virtual QJsonObject storeObstacle(QPoint tile) { (void)tile; return {}; }
    // What the island's factory shows (PocketKeeper::factory: duo_pocket_factory's JSON; empty:
    // no island). Emulator thread only.
    virtual QJsonObject storeFactory() { return {}; }
    // The player's Materials (PocketKeeper::materials: duo_pocket_materials's JSON, {materials,
    // most}; empty: no store), for the Bag's Materials tab. Emulator thread only.
    virtual QJsonObject storeMaterials() { return {}; }
    // The island's "While you were away" card (PocketKeeper::away / awaySeen: duo_pocket_away's
    // JSON, empty: no island; the player looking at the island now, so the counts start again).
    // Emulator thread only.
    virtual QJsonObject storeAway() { return {}; }
    virtual void storeAwaySeen() {}
    // Who fits an island task (PocketKeeper::recommend / fitTip: duo_pocket_recommend's JSON for
    // `asked`, empty: no store; whether the "isn't a good fit" heads-up is due: each showing is a
    // store change, PcView::fitTipSeen). Emulator thread only.
    virtual QJsonObject storeRecommend(const QJsonObject& asked) { (void)asked; return {}; }
    virtual bool storeFitTip() { return false; }
    // Where the island's carriers are now (PocketKeeper::walks: duo_pocket_island_walks's JSON;
    // empty: no store). Emulator thread only.
    virtual QByteArray storeWalks() { return {}; }
    // How many times the island's clock has run (PocketKeeper::clockStep: the walks are asked
    // again when it moves on). Emulator thread only.
    virtual int storeClockStep() { return 0; }
    // The island's layout of the store (PocketKeeper::pcIsland: empty when there's none) and a
    // share of the lease on the cart's ROM (CartLease.h: the island's models and pictures are read
    // from it, never after the cart goes; drop it with duo_rom_lease_drop; null when there's no
    // cart), for the PC page's island view. Emulator thread only, as storeHead.
    virtual QByteArray storeIsland() { return {}; }
    virtual DuoRomLease* cartLease() { return nullptr; }
    // This window's store itself, for what asks it who is there (the dressing room: whose props come
    // back; null: none). Emulator thread only, as storeHead.
    virtual const PocketKeeper* pocket() const { return nullptr; }
    // this window's save file and slot (SaveSelect's numbering), "" / 1 when unknown
    virtual std::string savePath() const = 0;
    virtual int saveSlot() const = 0;
    // what the Save screen says about a save that waits (SaveNews::OnSaveScreen): for the Pocket Dimension
    // while the game saves ("Trying again…", "Waiting for room in a box"), or the last one for its file;
    // line "" = nothing
    struct SaveNote
    {
        QString line, detail;
        bool reason = false;   // detail says why, in words that aren't ours
        bool file = false;     // the last save isn't in its file yet: what the game does now goes on
        bool operator==(const SaveNote& o) const { return line == o.line && detail == o.detail && reason == o.reason && file == o.file; }
        bool operator!=(const SaveNote& o) const { return !(*this == o); }
    };
    virtual SaveNote saveNote() const { return {}; }
    // the game's save as the ring of lights at the player's feet shows it (the game draws the ring
    // itself: Duotone's src/code/field/save_lights.cpp; IronObjects reads its numbers): known =
    // the game reports it (an older ROM doesn't); progress 0..1, never back while it runs, 1 once
    // saved
    struct SaveLights
    {
        bool known = false;
        qreal progress = 0;
        bool operator==(const SaveLights& o) const { return known == o.known && progress == o.progress; }
        bool operator!=(const SaveLights& o) const { return !(*this == o); }
    };
    virtual SaveLights saveLights() const { return {}; }
    // The affixes' grades and numbers: is their key held now, and which one is it (AffixLines.h)
    virtual const AffixLines::Key& affixKey() const = 0;
    // One of our own pages OVER the screen that is up (the Town Map over the Bag, the route
    // Pokedex over the Town Map): it gets every button and touch; when it closes (its
    // host.close()) the screen under it shows again as it was. The game notices nothing: a
    // question it waits on stays unanswered meanwhile. false = it can't open (no such screen,
    // nothing of ours up). May be called from a screen's read().
    virtual bool openOver(melonDS::u16 id) { (void)id; return false; }
    // a tap on the game's own touch screen (DS pixels), for a screen that stands in for it (the C-Gear)
    virtual void tapGame(int x, int y) { (void)x; (void)y; }
    // The Moves page (MovesPage.h, an App screen of the shell's) over this screen for the party
    // record at `record`, its place `slot` (our party screen's "Moves")
    virtual void openMovesPage(melonDS::u32 record, int slot) { (void)record; (void)slot; }
    // The same for a Pokemon in the Pocket Dimension's store (its member id), its cursor on the
    // move `pick` (the island card's new move from work: the "!", POCKET_DIMENSION.md Q19d)
    virtual void openStoredMoves(melonDS::u32 member, int pick) { (void)member; (void)pick; }
    // The moves a Pokemon (its record: 136 or 220 bytes) came to by levelling up from `fromLevel`
    // and doesn't know, lowest level first (MovesRom::newMoves; empty without the ROM's files).
    // Any thread holding the shell's lock.
    virtual std::vector<int> newMoves(const melonDS::u8* record, size_t len, int fromLevel)
    {
        (void)record; (void)len; (void)fromLevel;
        return {};
    }
    // The X menu beside the player (docs/MENUS.md "The X menu beside the player"): how far the X
    // menu's list has slid in (0 out .. 1 in, eased in real time: it slides in when the X menu
    // comes up, out when it closes or Save is chosen; the X menu draws itself at that place)
    virtual qreal listSlide() const { return 1; }
    // the X menu tells where its list is when fully in (window pixels) and the window's usable left
    // edge (a phone's cutout): the camera pans so the player stands in the middle of the space left
    virtual void setListRect(const QRectF& r, qreal areaLeft) { (void)r; (void)areaLeft; }
    // the player's head on the window (the co-op name tag's mapping: DS (127.5, 72.5) through the top
    // screen's place in the window, moved with the camera's pan) and window pixels per DS pixel;
    // false = the top screen isn't shown
    virtual bool playerHead(QPointF& at, qreal& dsPx) const { (void)at; (void)dsPx; return false; }
    // the place above is settled enough to draw something on the player (the Save bubble): the
    // camera's pan has been back at rest for a few frames (the game's picture follows a written pan
    // 2-3 frames late: a bubble drawn meanwhile slid against the player, the lead's "flash",
    // 2026-12-03) and the player's place is known (or the fallback has been waited for)
    virtual bool playerSteady() const { return true; }
};

// The C-Gear's page (MenuCGear.cpp, screen 90) is not a question of the game's: it stands in for
// the touch screen on the map while the game's C-Gear is what the bottom screen shows.
// Emulator thread: is it (no event running, the C-Gear up)?
bool MenuCGearAvailable(melonDS::NDS* nds, melonDS::u32 playerState);
// "You've beaten Duotone - for now!" (MenuBeaten.cpp, screen 95, a local screen): the player state
// it reads the save's facts from (StoryPages::frame sets it every frame on the map)
void MenuBeatenSetPlayerState(melonDS::u32 playerState);
// The gadget screens (C-Gear, Pal Pad, Xtransceiver, Medal Box; MenuGadgets.cpp): ours wanted?
// Off (IRON_NO_MENU_GADGETS=1, menu_act gadgets off) = the game's own screens.
bool MenuGadgetsWanted();
void MenuGadgetsSetWanted(bool on);

// RAM access for a screen's read() (emulator thread)
class MenuReader
{
public:
    MenuReader(melonDS::NDS* nds, const melonDS::u8* data, int levelCap = 0) : nds(nds), levelCap(levelCap), data(data) {}
    melonDS::u8 d8(int off) const { return data[off]; }                 // the mailbox's data block (+0x40)
    melonDS::u16 d16(int off) const { return data[off] | data[off + 1] << 8; }
    melonDS::u32 d32(int off) const { return data[off] | data[off + 1] << 8 | data[off + 2] << 16 | melonDS::u32(data[off + 3]) << 24; }
    melonDS::u8 rd8(melonDS::u32 addr) const;
    melonDS::u16 rd16(melonDS::u32 addr) const;
    melonDS::u32 rd32(melonDS::u32 addr) const;
    void read(melonDS::u32 addr, void* out, int len) const;
    // a name in RAM (up to `max` <= 20 text units, 0 / 0xFFFF-ended) as GameData::Name draws it
    QString name(melonDS::u32 addr, int max = 8) const;
    static bool ram(melonDS::u32 addr) { return addr >= 0x02000000 && addr < 0x02400000; }
    melonDS::NDS* nds;
    // true = the game asks for this screen (the mailbox's question, data block = this screen's);
    // false = one of our own pages (openLocal / openOver: the data block is someone else's).
    // A screen that is both (the Town Map: over the Bag, alone, and asked on Y) tells them apart.
    bool asked = false;
    int levelCap;   // the level cap the game says (MenuScreens::setLevelCap; 100 = none, 0 = not said yet)
private:
    const melonDS::u8* data;
};

// ---- one screen ------------------------------------------------------------------------------
class Menu
{
public:
    virtual ~Menu() = default;
    // Emulator thread, every frame while the game shows this screen: read the mailbox's data and
    // RAM. false = this screen can't be drawn as it is (a variant we don't know): the framework
    // declines and the game's own screen shows.
    virtual bool read(const MenuReader& r) = 0;
    // The screen comes up (a new question attached): reset what needs resetting (the focus stays
    // where the player left it within a session)
    virtual void opened() {}
    // Emulator thread: the game asks for this screen (a new question), before its first read()
    virtual void askedFor(MenuHost& host) { (void)host; }
    // Emulator thread, every frame while the screen is up, after read(): things that need the host
    // without the player doing anything (a redraw when what it shows changed, a tap for the game)
    virtual void tick(MenuHost& host) { (void)host; }
    // Emulator thread: the buttons of one frame (only while shown)
    virtual void pad(MenuHost& host, const MenuPad& pad) = 0;
    // GUI thread: draw. `keep` false = a picture of another size (a screenshot): don't keep rects.
    virtual void paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool keep) = 0;
    // GUI thread: a touch, decided when lifted (lift() gets where it was pressed and lifted)
    virtual void press(MenuHost& host, QPointF at) { (void)host; (void)at; }
    virtual void lift(MenuHost& host, QPointF from, QPointF to) = 0;
    // the touch ended without a lift for this screen (the system took it, an answer is on its way,
    // the screen isn't up any more): let go of what press() took hold of
    virtual void lost(MenuHost& host) { (void)host; }
    // GUI thread: the touch moves (a list dragged along), the mouse wheel turns (+ = further down)
    virtual void drag(MenuHost& host, QPointF from, QPointF to) { (void)host; (void)from; (void)to; }
    virtual void wheel(MenuHost& host, int steps) { (void)host; (void)steps; }
    // GUI thread: something still moves by itself (a flicked list): keep redrawing. Anything on a
    // screen that changes over time must say so here (or bump the screen's version): nothing
    // redraws the window on a timer, so whatever doesn't stays frozen (the animated selection's
    // rim repaints only its own rect: AppShell::pictureChanges; IRON_NO_PANEL_PARTS=1 to check)
    virtual bool animating() { return false; }
    virtual bool typing() const { return false; }   // the keyboard writes text here now (AppScreen::typing)
    // GUI thread: a PC key the DS buttons don't cover (Esc, typed text); true = taken
    virtual bool key(MenuHost& host, int qtKey, const QString& text) { (void)host; (void)qtKey; (void)text; return false; }
    // GUI thread: the number shortcut 1-9 (0 = Backspace); true = taken. Never read digits as a
    // shortcut in key(): only this one is kept from a key the player mapped to a DS button
    virtual bool numberKey(MenuHost& host, int digit) { (void)host; (void)digit; return false; }
    // The game refused an answer (why = MenuRefusal)
    virtual void refused(int why) { (void)why; }
    // A page opened over this screen (MenuHost::openOver) was closed: this screen shows again. It
    // may answer the game from here (the party's Fly reads the Town Map's choice)
    virtual void uncovered(MenuHost& host) { (void)host; }
    // The screen stopped being drawn (the game closed it, a battle or the title came, our page was
    // closed): let go of what only drawing needs (the PC's island). It may be shown again later, and
    // told more than once.
    virtual void hidden() {}
    // The game changed (a boot, a reset, a save state: AppShell::forgetGame): let go of what belongs to
    // the one before (the dressing room's Undo). Either thread, the shell's lock held.
    virtual void forgetGame() {}
    // The cart is about to go (ejected, another ROM, a reset): let go of every pointer into its ROM. Another
    // one may lie at the same address. The shell's lock held.
    virtual void cartGoes() {}
    // Emulator thread, every frame while shown: the analog stick (-1 .. 1, y down; 0, 0 at rest or
    // without one). true = this screen uses it itself, and it isn't turned into the D-pad.
    virtual bool stick(MenuHost& host, float x, float y) { (void)host; (void)x; (void)y; return false; }
    // ... and the stick that doesn't walk: -1 up .. 1 down, 0 at rest (AppScreen::scrollStick). true = this
    // screen scrolls with it; say so at rest too
    virtual bool scrollStick(MenuHost& host, float y) { (void)host; (void)y; return false; }
    // control port: state.menus.screen (entries, focus, rects in window pixels ...) and menu_act
    virtual QJsonObject state() const = 0;
    virtual QString act(MenuHost& host, const QJsonObject& args) = 0;
    // Stay drawn (and read every frame) after an answer that the game carries out with its own
    // code, until the game asks again (Save: its own save runs while ours shows the progress).
    // Input still reaches the screen; it can't answer meanwhile.
    virtual bool keepWhileWaiting() const { return false; }
    // Emulator thread: how much lower the map should stand while this screen is up, as a share of the
    // screen's height (Save in the new look: its card needs the room over the player's head)
    virtual float mapDrop() const { return 0; }
    // A place, not a page: while it shows, a cover opened in front of it (the Moves page over the
    // PC's island) keeps it drawn behind (AppScreen::showsUnderCovers). Painted then with
    // keep = false (no tap areas: the cover has the input)
    virtual bool isPlace() const { return false; }
};

// Each screen file registers itself: DUO_MENU_SCREEN(1, "xmenu", MenuXMenu)
struct MenuScreenInfo
{
    melonDS::u16 id;
    const char* name;
    Menu* (*make)();
};
std::vector<MenuScreenInfo>& MenuRegistry();
struct MenuRegistrar
{
    MenuRegistrar(melonDS::u16 id, const char* name, Menu* (*make)()) { MenuRegistry().push_back({id, name, make}); }
};
#define DUO_MENU_SCREEN(ID, NAME, CLASS) \
    static MenuRegistrar s_menuRegistrar_##CLASS(ID, NAME, []() -> Menu* { return new CLASS; })

// ---- the framework ---------------------------------------------------------------------------
class MenuScreens : public MenuHost
{
public:
    explicit MenuScreens(StatsTrip& trip);
    ~MenuScreens() override;

    // <ROM dir> (build/): icons, the font
    void load(const std::string& romDir);
    // Emulator thread, every frame. field = on the map (no battle); playerState = the zone
    // mailbox's player state (GameData + 0x114; its +0x20 is the player's info: +0x1D sex, 1 =
    // Rosa), 0 unknown. true = what shows changed.
    bool update(melonDS::NDS* nds, bool field, melonDS::u32 playerState);
    bool shown() const { return screen && (phase == Shown || (phase == Waiting && screen->keepWhileWaiting())); }
    bool placeShown() const { return shown() && screen->isPlace(); }   // the screen up is a place (Menu::isPlace)
    bool busy() const { return screen && phase != Hidden; }   // shown, or carrying out an answer (the field popups wait)
    // The DS X press on the map shouldn't open the touch screen: our X menu will show instead
    bool wantsX() const { return enabled && box != 0; }
    // Emulator thread: the DS buttons (active low); every button is the screen's while shown
    void pad(melonDS::u32 mask);
    // Emulator thread, before pad(): the analog stick (Menu::stick); true = the screen up takes it
    bool stick(float x, float y);
    bool scrollStick(float y);
    // every screen made so far is told (Menu::forgetGame, Menu::cartGoes)
    void forgetGame();
    void cartGoes();
    // GUI thread. viewers = a video's paint (Canvas::viewers)
    void paint(QPainter& p, int winW, int winH, bool keepRects, bool viewers);
    void press(int x, int y);
    void drag(int x, int y);
    void wheel(int steps);
    bool animating() { return (shown() && screen->animating()) || slide.moving() || drop.moving(); }
    // One of our OWN pages (no screen of the game behind it, no mailbox: the route Pokedex, 40):
    // shown over the map like any screen (every button and touch is its own, so the player stands
    // still) until it closes itself (host.close()), closeLocal() or the map goes (a battle).
    // false = something of ours is up already / no such screen.
    bool openLocal(melonDS::u16 id);
    void closeLocal();
    bool localShown() const { return local && shown(); }
    void setRouteDex(RouteDex* d) { dex = d; }
    // Emulator thread, each frame before update(): this window's store (null: none)
    void setPocket(PocketKeeper* k) { keeper = k; }
    // Emulator thread, each frame before update(): this window's cart lease (null: none)
    void setCart(CartLease* c) { cart = c; }
    void lift(int x, int y);
    bool typeKey(const QString& text, int qtKey);
    const void* page() const { return screen; }   // the one up (AppScreen::keyPage)
    bool numberKey(int digit);
    bool typing() const;
    // What AppShell does for us (taken once each): +1 show the touch screen (the game's own
    // screen is up), -1 hide it again; a Duotone page to open (-1 none)
    int takeTouchWant() { int w = touchWant; touchWant = 0; return w; }
    int takeDuotonePage() { int p = pendingPage; if (closedFrames < 2) return -1; pendingPage = -1; return p; }
    melonDS::u32 version() const { return ver; }
    // control port: state.menus, menu_act {"act": ..., ...} (the screen's own, or "close" /
    // "detach"), menu_screens {"on": bool} (this window's setting)
    QJsonObject state() const;
    QString act(const QJsonObject& args);
    void setEnabled(bool on) { enabled = on; }
    // The C-Gear's page (a local screen: openLocal) in place of the touch screen: false = not now
    bool openCGear() { return enabled && cgearOffer && openLocal(90); }
    // a tap the screen asked for on the game's touch screen: 1 touch at x, y; 0 release; -1 nothing
    int takeTap(int& x, int& y);
    void tapGame(int x, int y) override { tapX = x; tapY = y; tapFrames = 9; }
    void openMovesPage(melonDS::u32 record, int slot) override { if (movesPage) movesPage(record, slot); }
    std::function<void(melonDS::u32, int)> movesPage;   // AppShell sets it: its Moves page's ask()
    void openStoredMoves(melonDS::u32 member, int pick) override { if (storedMovesPage) storedMovesPage(member, pick); }
    std::function<void(melonDS::u32, int)> storedMovesPage;   // AppShell sets it: its Moves page's askStored()
    std::vector<int> newMoves(const melonDS::u8* record, size_t len, int fromLevel) override
    {
        return movesLearned ? movesLearned(record, len, fromLevel) : std::vector<int>{};
    }
    std::function<std::vector<int>(const melonDS::u8*, size_t, int)> movesLearned;   // AppShell sets it: its MovesRom's newMoves
    bool isEnabled() const { return enabled; }

    // MenuHost
    void answer(melonDS::u16 cmd, melonDS::u32 a0, melonDS::u32 a1, melonDS::u32 a2) override;
    // Something for the game to do while the X menu waits that isn't the X menu page's own answer (the gifts: Gifts.h).
    // False: it isn't waiting, or an answer is on its way; nothing was sent. Else `heard` comes once, from update() or from
    // whatever ended the question: true = the game did it, false = it refused, or the question went away unanswered.
    // The X menu stays up unless what the game did leads it on (a save)
    bool xmenuAsks() const;   // it waits, and would take one
    bool errand(melonDS::u16 cmd, melonDS::u32 a0, std::function<void(bool done)> heard);
    void close() override { trip.close(); answer(IronMailbox::Menu::CmdClose, 0, 0, 0); }
    void showGameScreen() override { gameScreenNext = true; }
    void openDuotonePage(int page) override { pendingPage = page; }
    const MenuStyle::Theme& theme() const override { return themeShown; }
    bool phone() const override;
    const std::string& dataDir() const override { return romDir; }
    void redraw() override { ver++; }
    AppShellHost* shell() override { return inShell; }
    bool isUp(const Menu& page) const override { return shown() && screen == &page; }
    void setShell(AppShellHost* s) { inShell = s; }   // (AppShell, once)
    StatsTrip& statsTrip() override { return trip; }
    RouteDex* routeDex() override { return dex; }
    Menu* screenOf(melonDS::u16 id) override { return screenFor(id); }
    QJsonObject storeHead() override;
    QJsonObject storeView() override;
    QJsonObject storeChange(const QJsonObject& change) override;
    bool openStoreIsland() override;
    QJsonObject storeObstacle(QPoint tile) override;
    QJsonObject storeFactory() override;
    QJsonObject storeMaterials() override;
    QJsonObject storeAway() override;
    void storeAwaySeen() override;
    QJsonObject storeRecommend(const QJsonObject& asked) override;
    bool storeFitTip() override;
    QByteArray storeWalks() override;
    int storeClockStep() override;
    QByteArray storeIsland() override;
    DuoRomLease* cartLease() override;
    const PocketKeeper* pocket() const override { return keeper; }
    void writeRam(melonDS::u32 addr, const std::vector<melonDS::u8>& bytes) override { ramWrites.emplace_back(addr, bytes); ver++; }
    std::string savePath() const override { return saveFile; }
    int saveSlot() const override { return saveSlotNow; }
    // AppShell tells us (each frame): this window's save file and slot
    void setSave(const std::string& path, int slot) { if (path != saveFile) saveFile = path; saveSlotNow = slot; }
    // AppShell tells us (each frame): what the Save screen says about a save that waits
    void setSaveNote(const SaveNote& n) { if (n != waitingNote) { waitingNote = n; ver++; } }
    SaveNote saveNote() const override { return waitingNote; }
    // AppShell tells us (each frame): the game's save lights (IronObjects::save)
    void setSaveLights(const SaveLights& s) { if (s != saveLightsNow) { saveLightsNow = s; ver++; } }
    SaveLights saveLights() const override { return saveLightsNow; }
    // AppShell tells us when it changes: the affix numbers' key (AppShellHost::affixKey)
    void setAffixKey(const AffixLines::Key& k) { if (k != affixKeyNow) { affixKeyNow = k; ver++; } }
    const AffixLines::Key& affixKey() const override { return affixKeyNow; }
    // AppShell tells us (each frame): the game's level cap (IronCoop::gameLevelCap), for every read()
    void setLevelCap(int cap) { levelCapNow = cap; }
    bool openOver(melonDS::u16 id) override;
    // The X menu beside the player: the list's slide, the camera pan (AppShell writes fieldPan()
    // into the game's IRONVIEW mailbox +0x24 every frame), the player's head for the Save bubble
    qreal listSlide() const override { return slide.value(); }
    void setListRect(const QRectF& r, qreal areaLeft) override;
    bool playerHead(QPointF& at, qreal& dsPx) const override;
    void setTopScreen(const QTransform& t, bool shown) { topXf = t; topShown = shown; }
    void setAppliedPan(QPointF pan) { appliedPan = pan; }   // what the game was given last (0: an older ROM)
    void setTopAspect(float a) { topAspect = a; }   // the top screen's shown width / height (AppShell)
    bool playerSteady() const override;
    // emulator thread: the picture's shift: across in screen half-widths (- = left), down in half-heights
    QPointF fieldPan() const;
    // our X menu / its Save over the map (the game's dimmed band under its menu buttons is hidden
    // meanwhile: AppShell, NoDim + the top screen's 2D layers), sliding out included
    bool fieldMenuUp() const;
    // a page of ours the X menu opened (Pokemon, Pokedex, Bag, Trainer Card, Options) over the map:
    // the game's white band (the top screen's 2D layers) is hidden too, its dim kept (the lead,
    // 2026-12-03: "keep the greyed-out tint behind all of them"); up while the page waits on the game
    // and through its close (not while the game's own screen is up for it)
    bool fieldPageUp() const;
    // The game's own Save stands at a message of its own for the player (it failed, or the card has another game's save):
    // whatever of ours is in front steps aside
    bool saveNeedsPlayer() const { return saveStopped; }
    // our shop page (screen 20: the clerk's menu or the page), waiting on the game included
    bool shopUp() const { return enabled && screen && screenId == 20 && !local && (phase != Hidden || closeHold > 0); }
    // the X menu's choice on its way to a page of ours (not to the game's own screen: its top screen is the game's)
    bool xmenuWaiting() const { return screen && screenId == 1 && phase == Waiting && !local && !gameScreenNext && !gameScreenUp; }
    bool panEnabled() const { return panOn; }

private:
    MenuSlide slide;                   // the X menu's list: 0 out, 1 in
    MenuSlide drop;                    // how much lower the map stands (Menu::mapDrop)
    float panTarget = 0;               // the pan at full slide (setListRect)
    QPointF appliedPan;                // the pan the game was given last (AppShell::writeViewMailbox)
    float topAspect = 0;               // the top screen's shown aspect (0: unknown)
    // the player's head / feet in DS top-screen pixels (pan left out) projected through the game's
    // current camera each frame (projectPlayer: GFL's 3D system at *0x2141924); valid = a perspective
    // camera on the map. Indoors (Pokemon Centers, houses) the camera isn't over the player.
    bool projOk = false;
    int projMiss = 0;
    melonDS::u32 projKindSeen = 0;    // (control state: the last camera kind read)                  // frames in a row with no perspective camera to read
    float projHeadX = 127.5f, projHeadY = 72.5f, projFeetX = 127.5f, projFeetY = 97.5f;
    // what's drawn (playerHead): eased towards the projection (or the fixed place), so a
    // change of more than a pixel or two never snaps; the frames the pan has been at rest; frames
    // with no place known (the fixed place is used only after a few); the player's feet (RAM, fx32)
    // when the projection was last read (unchanged feet = the last place still holds)
    float shownHeadX = 127.5f, shownHeadY = 72.5f;
    bool saveStopped = false;            // saveNeedsPlayer(), as of update()
    bool shownValid = false;
    int panStill = 0, projUnknown = 0;
    melonDS::u32 projFeetRaw[3] = {0, 0, 0};
    melonDS::u32 shownFeetRaw[3] = {0, 0, 0};   // the feet when the shown place last moved (the lock)
    bool shownFromProj = false, easing = false;
    float projCamDist = 0;            // (control state: the camera target's distance from the feet)
    void easeShown();
    void projectPlayer(melonDS::NDS* nds, melonDS::u32 playerState);
    bool fillProjection(melonDS::NDS* nds, melonDS::u32 playerState);
    bool panOn = true;                 // IRON_MENU_PAN=0 / menu_act pan off: the X menu without the camera pan
    QTransform topXf;                  // DS top-screen pixels -> window (AppShell::setTopScreen)
    bool topShown = false;
    int realW = 0, realH = 0, paintW = 0, paintH = 0;   // the window's size (paints that keep rects) / this paint's
    Menu* xmenu = nullptr;       // the X menu's screen (drawn sliding out after it went: ghostShown)
    void updateSlide();
public:
    bool ghostShown() const;           // the X menu's list still sliding out with nothing (or Save) up
private:
    enum Phase { Hidden, Shown, Waiting };   // Waiting: an answer sent, the game carries it out
    melonDS::u32 findBox(melonDS::NDS* nds);
    bool readBox(melonDS::NDS* nds, melonDS::u8* out);
    void write32(melonDS::NDS* nds, melonDS::u32 off, melonDS::u32 v);
    void write16(melonDS::NDS* nds, melonDS::u32 off, melonDS::u16 v);
    Menu* screenFor(melonDS::u16 id);

    // the buttons, taps and keys are the screen's: no answer on its way, and it isn't only standing there
    bool takesInput() const { return !pending.on && !trip.moves(); }
    // the summary up now was opened from our party screen, which waits for it to end
    StatsTrip::Door summaryDoor(bool field) const;
    void askOverSummary(melonDS::NDS* nds, bool field);

    StatsTrip& trip;
    bool enabled = true;
    melonDS::u32 box = 0;                // the live mailbox (0 = not found)
    int scanWait = 0;
    melonDS::u32 lastFrames = 0, stillFrames = 0;
    melonDS::u8 mb[IronMailbox::Menu::Size] = {};    // the mailbox as last read
    // The game's questions by number, as far as we have answered them (0: none). The game numbers from 1
    // again after a reset, and a save state brings back the numbers of its moment: forgetGame clears all.
    struct Handshake
    {
        melonDS::u32 attached = 0;       // the one our screen is up for
        melonDS::u32 declined = 0;       // left to the game's own screen
        melonDS::u32 sent = 0;           // the one our last answer went to
    } asks;
    Menu* screen = nullptr;        // the screen up (or waiting)
    melonDS::u16 screenId = 0;
    std::vector<std::pair<melonDS::u16, std::unique_ptr<Menu>>> screens;   // made on first use
    Phase phase = Hidden;
    bool local = false;                  // `screen` is one of our own pages (openLocal)
    // pages opened over the screen (openOver): the screens under the one shown, the lowest first
    std::vector<std::pair<Menu*, melonDS::u16>> under;
    void closeOver();
    AppShellHost* inShell = nullptr;
    RouteDex* dex = nullptr;
    PocketKeeper* keeper = nullptr;
    CartLease* cart = nullptr;
    // the screens drawn now (the one up, the ones under it), and hidden() to each of `before`
    // that isn't any more
    std::vector<Menu*> drawnNow() const;
    void tellHidden(const std::vector<Menu*>& before);
    // update()'s frame, before the screens no longer drawn are told
    bool updateScreens(melonDS::NDS* nds, bool field, melonDS::u32 playerState);
    melonDS::NDS* ndsNow = nullptr;      // update()'s NDS while it runs (null otherwise): storeHead / storeView
    // The answer on its way to the game. `heard`: an errand's (errand()), else empty
    struct Pending { bool on = false; melonDS::u16 cmd = 0; melonDS::u32 args[3] = {}; std::function<void(bool)> heard; } pending;
    // The verdict has been seen and the game still waits: the same question may be answered again. The answer AND the
    // verdict go, or the next answer to it would read as heard at once. (Every screen's game side leaves an answer alone
    // while done == ~answer)
    void askAgain(melonDS::NDS* nds);
    void endPending(bool done = false);   // no answer is on its way any more; an errand is told `done`
    bool gameScreenNext = false;         // the answer opens the game's own screen
    bool gameScreenUp = false;           // we showed the touch screen for it
    int touchWant = 0;
    int pendingPage = -1;
    int closedFrames = 0;                // frames since the menu closed (a Duotone page waits for it)
    int closeHold = 0;                   // frames a carried-out close has kept our screen up (the game's close still running)
    static constexpr int CloseHoldMax = 40;
    melonDS::u32 ver = 1;
    MenuStyle::Theme themeNow;
    MenuStyle::Theme themeShown;   // themeNow for the screen shown (MenuStyle::ForPage: its X-menu item's colours)
    void pickTheme(bool forXMenu = false);
    bool rosa = false;
    // the pad: held directions repeat (18 frames, then every 5) when nothing paces them
    MenuPadRepeat padRepeat;          // the buttons of each frame as a MenuPad
    // touch
    Menu* pressed = nullptr;   // the screen the finger went down on
    void dropTouch() { if (Menu* on = std::exchange(pressed, nullptr)) on->lost(*this); }   // (another page came, or its own went)
    QPointF pressAt;
    std::string fontDir, romDir;
    int answersSent = 0, refusals = 0;
    std::vector<std::pair<melonDS::u32, std::vector<melonDS::u8>>> ramWrites;   // writeRam, queued
    // writeRam's bytes into RAM now: each frame, and again just before an answer goes out (a
    // screen's tick() may ask for both in the same frame: the answer relies on the bytes)
    void flushRamWrites(melonDS::NDS* nds);
    std::string saveFile;
    int saveSlotNow = 1;
    SaveNote waitingNote;
    SaveLights saveLightsNow;
    int levelCapNow = 0;
    AffixLines::Key affixKeyNow;
    bool cgearOffer = false;             // the C-Gear's page may stand in for the touch screen now
    std::atomic<int> tapX{0}, tapY{0}, tapFrames{0};
};

#endif
