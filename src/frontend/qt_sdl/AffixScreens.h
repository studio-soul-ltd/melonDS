/*
    Duotone: a Pokemon's rarity and affixes outside battle (GPL-3.0, same as melonDS).

    Engine 9 keeps a Pokemon's rarity and affixes in its own 220-byte record (docs/SAVE_BLOCK.md
    "Affixes in the Pokemon's own data"; docs/BATTLE_ENGINE.md "Engine 9" -> "On the summary and
    party screens"). The game itself never shows them, so this draws them over the top screen:

    - the summary screen (the game's "p_sta" screens): a card in the Pokemon's tier colour on the
      left (sprite, tier word, nickname, its full affixed name, nature / where it was caught, the
      level and the level cap) and tabs on the right: Info / Stats / Moves / Affixes (L / R or a tap);
    - the party list (the field's "plist" screen): every Pokemon of the party with its tier word
      and its affixes' names.

    How the screens are found (2026-12-01, from RAM dumps of a test window):
    - summary: its work is a "procsys.c" heap block whose +0x08 points at the summary's set-up
      data (PSTATUS_DATA: +0x00 the Pokemon list, the party = u32 capacity 6, u32 count, then
      220-byte records) and whose u8 +0x18 is the Pokemon shown (Up / Down change it); a
      "p_sta_sub.c" block lives while the screen does;
    - party list: one "plist_plate.c" block per plate: +0x00 its party record (0 = empty plate),
      u8 +0x04 its place. The screen's work is the "procsys.c" block whose +0x164..+0x178 point at
      the six plates (2026-12-01, RAM dumps while the cursor walked 0, 2, 1, 3, 0): u8 +0x30 = the
      cursor's place (0-5; past 5 = a button), u8 +0x08 = 1 while the screen is in touch mode (no
      cursor drawn; the first key press clears it).
    - PC box screen ("Move Pokemon" and the rest of the storage system, 2026-12-01): its proc is a
      "procsys.c" block whose +0x00 points at the set-up data (+0x04 a "box_savedata.c" block,
      +0x08 the party in the save's data: the save's data starts 0x18E00 before it) and whose
      +0x2C points at its "box2_seq.c" work; u8 proc +0x14 = the box shown (L / R, the arrows),
      u8 work +0xA548 = the cursor's cell (0-29 the grid, 30 the box's name). Box n's 30 Pokemon
      are 136-byte records at save +0x400 + 0x1000 n. The grid's cells: 24 DS pixels square,
      icons centred at x 24 + 24 col, y 52 + 24 row (the touch screen).
    The level cap: the save's data is kept whole in RAM, so the party at GameData +0x194 is at
    save offset 0x18E00 and the badges are the u8 at save offset 0x21104 from the same base.

    Only drawn while the window shows the top screen alone (the touch screen hidden): with the
    touch screen up the game's own screens are what the player works with.

    Threads: every call is made with the battle panel's mutex held. update() and pad() run on the
    emulator thread, paint() / press() on the GUI thread.
*/
#ifndef AFFIXSCREENS_H
#define AFFIXSCREENS_H

#include <QColor>
#include <QElapsedTimer>
#include "OverlayClock.h"
#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <functional>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "AffixLines.h"
#include "AffixRead.h"
#include "MovesRom.h"
#include "OutfitDraw.h"
#include "PageScroll.h"
#include "PokeSprite.h"
#include "StatsTrip.h"
#include "SummarySteps.h"
#include "UiPage.h"
#include "UiScroll.h"
#include "types.h"

namespace melonDS { class NDS; }
struct SummaryView;
struct UiPrompt;

class AffixScreens
{
public:
    AffixScreens(const OverlayClock& c, StatsTrip& t) : clock(c), trip(t) {}
    // One affix as battle_data.tsv's A lines give it (src/affixes.json).
    struct Affix { int id = 0; bool prefix = true; QString weight, name, text, subtitle; };

    // Once: the game data reader's tables (GameData::Open: names, moves, level caps, icons) and
    // the forms' battle sprite entries.
    void load(const std::string& romDir);
    // Emulator thread, every frame outside battle: which screen is up and the Pokemon on it.
    // `playerState` = the field's player state (RouteDex::playerState; 0 = not known), `capOn` =
    // this save's level cap is on (the new-game settings), `gameCap` = the cap the game publishes
    // (GameFacts::levelCap: 100 = none, 0 = not known: the badges' L line then). true = what shows
    // changed. `affixesOn` = this save has affixes (off: every Pokemon shows plain).
    bool update(melonDS::NDS* nds, bool inBattle, melonDS::u32 playerState, bool capOn, int gameCap = 0, bool affixesOn = true);
    // The window shows the top screen alone (Screen.cpp: no bottom screen in the layout).
    void setTopOnly(bool on, const QRectF& topRect, const QRectF& bottomRect = QRectF()) { topOnly = on; if (area != topRect || bottomArea != bottomRect) drawnArea = QRectF(); area = topRect; bottomArea = bottomRect; }
    // The party list's plates on the touch screen (wherever the window shows it: the overlay, or
    // beside the top screen): each Pokemon with a rarity gets an outline and its tier word in its
    // tier colour. Window pixels; nothing when the touch screen isn't shown.
    void paintPlates(QPainter& p) { paintPlates(p, bottomArea); }
    void paintPlates(QPainter& p, const QRectF& bottom);   // (the recorder: its picture of the touch screen)
    // The PC's box screen: the tier word of the Pokemon the cursor is on, over the game's top
    // screen at `top` (window pixels; the recorder: its top picture). Its grid's marks are drawn
    // by paintPlates (the touch screen).
    void paintBoxTop(QPainter& p) { paintBoxTop(p, area); }
    void paintBoxTop(QPainter& p, const QRectF& top);
    // Emulator thread, when it changes: the affix numbers' key (AppShellHost::affixKey)
    void setAffixKey(const AffixLines::Key& k) { if (k == affixKey) return; affixKey = k; asked.setHeld(k.held); ver++; }
    bool summaryFound() const { return summary.valid; }
    bool covers(int x, int y) const { const QRectF& r = drawnArea.isEmpty() ? area : drawnArea; return r.isEmpty() || r.contains(x, y); }
    // (the game's summary choosing a move to forget, mode 2+: its own screen shows: SummaryExtras.cpp summaryMode)
    bool summaryShown() const { return topOnly && summary.valid && summary.setupBytes[0x0D] < 2; }
    bool partyShown() const { return topOnly && !summary.valid && party.valid; }
    bool shown() const { return summaryShown() || partyShown(); }
    // Emulator thread: the DS buttons (active low, bit 8 R, bit 9 L, bit 11 Y). On the summary L / R
    // switch the tabs and Y flips the Pokemon over (all three taken from the game); everything else
    // stays the game's. Returns the mask.
    melonDS::u32 pad(melonDS::u32 mask);
    melonDS::u32 leavingKey(melonDS::u32 mask);   // ... with the B that leaves the summary in it, until it is gone
    // keepRects false: a picture of another size (screenshot, recorder): tap areas stay the window's
    void paint(QPainter& p, int winW, int winH, bool keepRects = true);
    // A touch / click (window coordinates): the tabs, the Pokemon (flips it). true = taken.
    bool press(int x, int y);
    // The touch let go (x < 0: lost): a press on the Pokemon flips it when it was a tap, a hold
    // (SpriteCredits::HoldMs) showed its credits, which go now. true = it was ours.
    bool release(int x, int y);
    bool creditsUp() const { return creditsShown; }
    // A touch moving (SummaryExtras: hold + drag a move onto another = swap). true = ours.
    bool drag(int x, int y);
    // Emulator thread, every frame: the stick that doesn't walk (AppScreen::scrollStick)
    bool scrollStick(float y);
    // control port: state.affix_screen
    QJsonObject state() const;
    melonDS::u32 version() const { return ver; }
    // The species whose cry the last flip asked for (0 = none); taken once (AppShell plays it
    // through IronMusic::playCry on the emulator thread).
    int takeCry() { int c = cryReq; cryReq = 0; return c; }
    // Flip the summary's Pokemon over (front <-> back): a hop with a card flip at its top.
    void flip();

    // Shared with the battle panel (its foe affix pop-up): the affix whose shown name is `name`
    // ("the Flying Veteran" matches "the %type% Veteran"); null when none.
    static std::optional<Affix> affixByName(const QString& name);
    static std::optional<Affix> affixOf(int id);   // none = an id the tables don't have
    static constexpr int Mews = 50;                // the affix that teaches a move (src/affixes.json "mew": ids never change)
    static QString NameOf(int id);                 // as the tables name it ("": they don't have it)
    // The tier word and colour Engine 9 uses everywhere (battle HP boxes, send-out messages):
    // 1 Trained = Duo Green, 2 Gifted = Duo Blue, 3 Champion = Duo Pink, 4 Legendary = Duo Amber.
    static QString TierName(int rarity);
    // An affix's name or text with its "%type%" said: the Veteran's type (-1 = none: "?")
    static QString WithType(QString words, int veteranType);
    static QColor TierColor(int rarity);

private:
    // One Pokemon read from its record (party form, 220 bytes, or box form, 136).
    struct Mon
    {
        bool valid = false, egg = false, nicknamed = false, boxForm = false, shiny = false;
        melonDS::u32 pid = 0, exp = 0, banked = 0;
        int species = 0, form = 0, item = 0, ability = 0, nature = 0, gender = 0;   // gender 0 male, 1 female, 2 none
        int level = 0, hp = 0, metPlace = 0, metLevel = 0, tid = 0, sid = 0;
        int moves[4] = {}, pp[4] = {}, ppUps[4] = {};
        int evs[6] = {}, ivs[6] = {}, stats[6] = {};   // order HP, Atk, Def, Spe, SpA, SpD (the game's)
        QString nickname, ot;
        // the Trainer Memo and the rest of the game's summary (SummaryExtras.cpp): block D's dates
        // (year - 2000, month, day; 0 = none), the Egg's place, OT's gender, the fateful-encounter
        // flag (B +0x18 bit 0), markings (A +0x0E, bits 0-5 = circle, triangle, square, heart,
        // star, diamond), Pokerus (D +0x1A: strain << 4 | days), ribbons (bits set in A +0x1C,
        // B +0x14, C +0x18), the ball (D +0x1B)
        int metDate[3] = {}, eggDate[3] = {}, eggPlace = 0, markings = 0, pokerus = 0, ribbons = 0, ball = 0;
        bool otFemale = false, fateful = false;
        int rarity = 0, veteranType = -1;
        std::vector<int> prefixes, suffixes;
        DuoMon record{};                // all of it as read, for the engine's questions (AffixRead.h, AffixStats.h)
    };
    // list / pos / count: the set-up data's Pokemon list and the place shown (SummaryExtras: the
    // party strip); setup = the set-up data (PSTATUS_DATA), its first bytes kept for tests (mode)
    struct Summary { bool valid = false; melonDS::u32 work = 0, block = 0, record = 0; Mon mon;
                     melonDS::u32 setup = 0, list = 0; int pos = 0, count = 0; std::vector<int> strip;   // strip: species per place (-1 an Egg)
                     std::array<melonDS::u8, 0x30> setupBytes{}; };
    // cursor: the place the game's party cursor is on (0-5), -1 = none shown (touch mode, or on a
    // button); work = the party screen's work (a procsys.c block, see the top), 0 = not found
    struct Party { bool valid = false; std::vector<melonDS::u32> plates; std::vector<Mon> mons; std::vector<int> places;
                   melonDS::u32 work = 0; int cursor = -1; };

    static constexpr melonDS::u32 BoxRecord = 136;   // a Pokemon in a box, and the first part of one in the party
    void scan(melonDS::NDS* nds);
    bool readMon(melonDS::NDS* nds, melonDS::u32 at, bool boxForm, Mon& out) const;
    bool fill(DuoMon d, bool boxForm, Mon& out) const;
    bool readShown(melonDS::NDS* nds, melonDS::u32 work, melonDS::u32& record, Mon& out) const;
    QString speciesName(int sp) const;
    QString affixName(const Mon& m, int id) const;
    QString fullName(const Mon& m) const;
    struct Cap { int level = 0; bool reached = false; QString until; };   // level 0: none, or not known yet
    Cap capOf(const Mon& m) const;
    QString capLine(const Mon& m, bool& capped) const;
    static QImage icon(int species);   // GameData's icons (one cache for every screen)
    static QImage typeIcon(int t);
    // The tabs, by the numbers tests and the state know: 0 Info, 1 Stats, 2 Moves, 3 Affixes. The new look has the
    // stats on Info
    enum Tab { TabInfo, TabStats, TabMoves, TabAffixes };
    int tabNow() const;
    void stepTab(int by);
    void paintSummary(QPainter& p, qreal winW, qreal winH, bool keepRects);
    void paintSummaryOverlays(QPainter& p, qreal winW, qreal winH);   // the type label, the credits
    void paintParty(QPainter& p, qreal winW, qreal winH);
    void paintBoxGrid(QPainter& p, const QRectF& bottom);
    void paintPhoneButtons(QPainter& p, const QRectF& strip);
    // the card's Pokemon: its battle sprite (PokeSprite) playing its idle loop, flipping on a press
    void paintSprite(QPainter& p, const QRectF& area, qreal s, const Mon& m, bool keepRects);
    void spriteFor(melonDS::NDS* nds, const Mon& m);   // (re)render when the Pokemon shown or its outfit changes (emulator thread)
    long long spriteStep() const;   // the idle clock in 1/60 s
    qreal flipProgress() const;     // 0..1 while flipping, -1 not

    bool loaded = false, topOnly = false;
    QRectF area;           // the top screen in the window (paint() fits the screens into it)
    QRectF bottomArea;     // the touch screen in the window (empty: not shown)
    QRectF drawnArea;      // where paint() last drew the summary / party card (window; its taps)

    // what's found in RAM (scan(): every 15 frames while nothing is up)
    std::vector<melonDS::u32> procsys, staSub, plates, boxSeq;
    int scanWait = 0;
    // The shown Pokemon's record not readable while its screen lives (the game stepping to the next
    // one): frames in a row so far; the card holds its last picture for up to ReadMissHold (update).
    int readMiss = 0;
    bool summaryHeld = false;
    static const int ReadMissHold = 20;
    // gaps in the summary's card between two frames that show it (state flashes / flash_frames)
    bool wasShown = false;
    qint64 updFrames = 0, gapFrom = -1;
    int flashes = 0, flashFrames = 0;
    Summary summary;
    Party party;
    // The PC's box screen (see the top): proc = its procsys block, work = its box2_seq.c block,
    // base = the save's data in RAM (the boxes at +0x400, 0x1000 apart); box = the box shown,
    // cursor = the cell the cursor is on (0-29; 30+ = the box's name, the party tray, buttons);
    // rarity per cell; quiet = frames the marks stay hidden after the box changes (the grid slides)
    struct Box { bool valid = false; melonDS::u32 proc = 0, work = 0, base = 0; int box = -1, cursor = -1, quiet = 0;
                 std::array<int, 30> rarity{}; Mon shown; };
    Box pcBox;
    int badges = -1;
    bool capOn = true, affixesOn = true;
    int gameCap = 0;   // the game's own cap (update's `gameCap`)
    int tab = -1;          // -1 = the Pokemon's default (Affixes when it has some, else Info)
    melonDS::u32 lastMask = 0xFFF, ownMask = 0xFFF;   // the buttons last frame: with those pressed for a finger, the player's own
    QRectF tabRects[4];
    melonDS::u32 ver = 0;

    // the battle sprite on the card (PokeSprite.h): both sides' loops for the Pokemon shown
    PokeSprite sprites;
    PokeSprite::Anim front, back;          // with what it wears on
    OutfitDraw outfits;
    std::optional<DuoOutfit> worn;         // what the Pokemon shown wears (Wardrobe.h)
    std::tuple<int, int, bool, bool, bool> spriteKey{-1, -1, false, false, false};
    bool spriteOk = false;
    bool showBack = false;                 // the side shown (a flip ends on the other one)
    OverlayClock::Timer clock;             // the idle loops and the flip (OverlayClock.h)
    QElapsedTimer holdClock;               // real time: the holds below (a finger's or Y's, not an animation)
    qint64 animStart = 0, flipStart = -1;  // clock ms; flipStart -1 = not flipping
    int shownStep = -1;                    // (version() moves on when the frame shown changes)
    int cryReq = 0;
    QRectF spriteRect;                     // the sprite's tap area (window coordinates)
    // the sprite's credits (SpriteCredits.h): a touch held on it since holdStart (holdClock ms, -1 none)
    // or Y since yDownAt; shown with the side shown then (creditsBack); rosa = the player's colours
    qint64 holdStart = -1, yDownAt = -1;
    bool creditsShown = false, creditsBack = false, creditsFromY = false, rosa = false, swallowB = false;
    void showCredits();
    void hideCredits();
    // The phone layout (Android / IRON_PHONE_LAYOUT): the summary takes the whole window less the
    // cutout (the on-screen controls are hidden meanwhile: AppShell::hidesControls) with a column
    // of its own buttons on the right: previous / next Pokemon (the game's Up / Down) and Back (B);
    // the party card keeps clear of the controls (TouchControls::SafeArea).
public:
    static bool Phone();
    bool phoneSummary() const { return Phone() && summaryShown(); }
    bool onTheWay() const { return trip.moves(); }   // to the Stats page, or back from it (StatsTrip.h)
    // The summary card's "Change moves": the Moves page (MovesPage.h) for the record at `record`,
    // party place `slot` (AppShell sets it: its Moves page's ask())
    std::function<void(melonDS::u32, int)> movesPage;
    // For the new look: what to press for an action (AppShellHost::controlHint), and the moves a Pokemon can learn
    // now, newest first (the Moves page's list: MovesRom::learnable)
    std::function<KeyBindings::Hint(int action)> controlHint;
    std::function<std::vector<MoveRow>(int species, int form, int level)> learnable;
    // What the new look's Summary says of a Pokemon that is in no list yet (the caught page's Details), every tab but the
    // affixes, which that page fills in by viewAffixes (their words can be its own)
    SummaryView viewOf(const DuoMon& record, int moveFocus) const;
    static void viewAffixes(SummaryView& v, const std::vector<AffixLines::Line>& lines, const AffixLines::Asked& asked);
private:
    QRectF phoneButtons[3];                // Up, Down, B (window coordinates; empty = not painted)
    SummarySteps steps;                    // what a finger asked for last: another Pokemon, or back (pad() presses the game's keys for it)

    // ---- SummaryExtras.cpp: what the game's summary has and the card lacked (2026-12-02) ------
    // Moves: details of the focused move, reordering (the game's swap: two moves trade places
    // with their PP and PP Ups); Info: the Trainer Memo (met place / level / date, OT, the
    // characteristic), markings (toggled), Pokerus, ribbons; the card: a party strip.
    // Modes (the game's own way: A on its moves page): moveMode = the D-pad walks the moves,
    // grab >= 0 = a move picked up, A on another swaps them; markMode = Left / Right walk the six
    // markings, A toggles one. B leaves a mode (the game never sees it); outside a mode Up / Down
    // stay the game's (the previous / next Pokemon) and B closes the summary as always.
    struct Edit { int kind = 0; int a = 0, b = 0; melonDS::u32 pid = 0; };   // kind 1 swap moves a, b; 2 toggle marking a
    std::vector<Edit> edits;               // queued on the GUI thread, written by update() (emulator thread)
    std::vector<melonDS::u32> keyQueue;    // DS keys pressed one after another
    int moveFocus = 0, grab = -1, markFocus = 0;
    bool moveMode = false, markMode = false;
    QRectF moveRects[4], markRects[6], stripRects[6], swapButton, detailRect, cardRect;   // (window; empty = not painted)
    // The new look's CHANGE by the EVs: the Stats page, and back here (StatsTrip.h)
    StatsTrip& trip;
    QRectF evsButton;                      // (window; empty = not painted)
    bool ownParty = false;                 // the list is the player's own party
    bool standing = false;                 // the game's summary is gone: its last picture, until the Stats page shows
    qreal placeKept = 0;                   // how far down the page was
    bool noteIsWhy = false;                // the note says why the Stats page doesn't open
    bool hasEvsButton() const;
    QString whyNoStats() const;            // empty: it opens
    void toStats();
    QRectF changeButton;   // "Change moves": the Moves page (movesPage) for a party Pokemon (window; empty = not painted)
    // a touch on the summary: where / when it went down, what it was on (1 move, 2 the card, 3 a marking, 4 the EVs' CHANGE), a
    // drag (a move held and moved)
    struct Touch { bool on = false; QPointF at; qint64 ms = 0; int kind = 0, index = -1, over = -1; bool dragging = false; };   // (ms: holdClock)
    Touch touch;
    QString note; qint64 noteAt = -1;      // a line after a write ("Swapped …"), shown ~2.5 s
    int writes = 0, writeFails = 0;        // (tests) records rewritten, writes that found nothing
    // the ROM's own words (system text 380 characteristics, 109 / 110 / 111 / 112 places), read
    // from the ROM the emulator runs (PokeSprite::romFile); empty until a ROM is there
    std::vector<QString> memoText, placeText[4];
    const melonDS::u8* textRom = nullptr;
    void loadRomText();
    QString placeName(int id) const;
    QString characteristic(const Mon& m) const;
    QString metLine(const Mon& m) const;
    QString dateText(const int d[3]) const;
    bool extrasOn() const;                 // the summary is the game's ordinary one (not choosing a move to forget)
    int summaryMode() const;               // the set-up data's mode (0 = the ordinary summary)
    int firstMove(int from, int dir) const;   // the first known move from `from` going `dir` (wraps)
    void applyEdits(melonDS::NDS* nds);
    bool rewrite(melonDS::NDS* nds, const Edit& e);
    void queueSwap(int a, int b);
    void queueMark(int k);
    void stepTo(int place);                // the strip, a swipe, the signs: the party's place `place`
    void padExtras(melonDS::u32 down, melonDS::u32& mask);
    bool pressExtras(int x, int y);
    bool releaseExtras(int x, int y);
    void paintMovesTab(QPainter& p, QPointF origin, qreal s, qreal px, qreal pw, qreal y, const Mon& m, bool keepRects);
    void paintInfoTab(QPainter& p, QPointF origin, qreal s, qreal px, qreal pw, qreal y, const Mon& m, bool keepRects);
    void paintStrip(QPainter& p, QPointF origin, qreal s, const Mon& m, bool keepRects);
    void stateExtras(QJsonObject& s) const;

    // ---- the type icons' names (2026-12-03, SummaryExtras.cpp): the summary shows types as our
    // own type badges (TypeMark: PanelStyle::TypeBadge; else the game's icons, TypeIconSharp); a tap / click on one says the type's name in
    // a small label next to it (TipShowMs, then it fades); a second tap on it or a tap elsewhere
    // hides it. Slots: 0-1 the card's types, 2-3 the Info tab's, 4-7 the Moves tab's rows (as
    // shown). No controller highlight reaches the types (taps / clicks only).
    static const int TypeSlots = 8;
    struct TypeHit { QRectF rect; int type = -1; };
    TypeHit typeDrawn[TypeSlots];          // the icons drawn by this paint (the summary's own coordinates)
    TypeHit typeRects[TypeSlots];          // the same in window coordinates, as last painted on screen (taps)
    int tipSlot = -1, tipType = -1;        // the name shown: its icon's slot and type (-1 none)
    qint64 tipAt = -1;                     // clock ms it was shown
    QRectF tipDrawn, tipRect;              // the label (summary coordinates this paint / window, as last painted)
    const char* tipSide = "";              // where the label went: "right", "below", "left", "above" (state)
    // The text the summary drew this paint (the ink each Text / Label call covers, in the painter's
    // world coordinates): the label is placed where it covers none of it
    // (2026-12-03: above the card's icons it covered the full name's line). inkRects = as last
    // painted on screen, in window units (state: summary.extras.text_rects, the test checks the label against it).
    std::vector<QRectF> inkDrawn, inkRects;
    // The Affixes tab's cards (one per affix: the name and its effect) as drawn this paint / as last
    // painted on screen, in the same units as inkRects (tests: every effect's text inside its card)
    // (affixCardsInkDrawn as inkDrawn, affixCardsInk as inkRects; the taps' places: `asked`)
    std::vector<QRectF> affixCardsDrawn, affixCardsInkDrawn, affixCardsInk;
    // ---- the Affixes tab (SummaryTabsPaint.cpp)
    AffixLines::Key affixKey;              // the numbers' key now
    AffixLines::Asked asked;               // whose numbers show: an affix's place, prefixes first
    mutable AffixRead::Kept affixLines;    // the Pokemon shown
    std::array<AffixRead::Kept, 6> partyLines;   // the party screen's, a place each
    void paintAffixesTab(QPainter& p, QPointF origin, qreal s, const QRectF& r, const Mon& m);
    void paintAffixCard(QPainter& p, QPointF origin, qreal s, const QRectF& r, const AffixLines::Line& line, bool numbers, qreal namePx, qreal textPx);

    int typeHitAt(int x, int y) const;     // the slot whose icon (a little margin round it) is under (x, y), else -1
    void showTip(int slot);
    void hideTip();
    void tickTip();                        // update(): the fade's frames, the end
    qreal tipAlpha() const;                // 0..1 (0 = gone)
    QString typeName(int t) const;
    void paintTypeTip(QPainter& p, qreal s, qreal winW, qreal winH);

    // ---- the new look (SummaryView.cpp fills it, SummaryLook.h paints it; Duotone docs/UI_LOOK_BUILD.md)
    const RomArt* look = nullptr;          // its parts, or none: today's look
    UiTargets targets;                     // what can be tapped on it, as last painted
    std::vector<MoveRow> learns;           // the Moves tab's: what it can learn and doesn't know
    std::array<int, 7> learnsOf{};         // ... of which Pokemon (species, form, level, its moves)
    std::vector<QString> abilityText;      // the ROM's own words for each ability
    void readLook();                       // update(), with the summary up
    void paintLook(QPainter& p, qreal winW, qreal winH, bool keepRects);
    void keepPlaces(const QRectF& window);
    // a phone's page scrolls (SummaryLook::PaintPhone)
    PageScroll scroll;
    UiScroll scrollSign;
    QRectF scrollView;                     // what scrolls, as last painted (window)
    bool flipOnLift = false;               // the finger went down on the figure: a tap turns it, a scroll doesn't
    bool scrolls() const;                  // it is that page, and longer than the screen
    void showPart();                       // to the part the D-pad is on: the markings, the picked move
    bool otherEnd();
    void dropTouch();
    void newPage();
    QPointF felt(QPointF at) const;        // a touch near enough to a small target counts as on it
    SummaryView view(bool buttons) const;
    std::vector<MoveRow> learnsOfMon(const Mon& m) const;   // but for the moves it knows
    void viewColumn(SummaryView& v, const Mon& m) const;
    void viewInfo(SummaryView& v, const Mon& m) const;
    void viewMoves(SummaryView& v, const Mon& m, const std::vector<MoveRow>& learns, int moveFocus) const;
    std::vector<UiPrompt> prompts() const;
    struct Turn { qreal wide = 1, high = 1, up = 0; bool back = false; };   // up: 0 on the ground .. 1
    Turn turnNow() const;                  // the figure's, both looks
    QString noteNow() const;               // the last write's line while it shows
};

#endif
