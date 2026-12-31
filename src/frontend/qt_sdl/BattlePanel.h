/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS).

    A modern battle panel drawn over the top screen during Pokemon Black 2 battles.
    It reads the battle state from main RAM and drives the game's own touch-screen
    menu, so all battle logic stays the game's.
      main menu  -> Fight / Bag / Pokemon / Run
      move list  -> the four moves (+ Back)
      target     -> 2x2 grid of the Pokemon on the field
    RAM/touch facts: emulator/battle_layout.json in the Duotone repo.

    Its own class since Refactor 6b (card bw2l5rzc; design
    docs/handover/2026-12-08-refactor-6b-design.md section 6): the code is in BattleRead.cpp
    (reading the battle from RAM, its taps on the game), BattlePanel.cpp and BattlePanel*.cpp (drawing,
    taps, the Bag / Pokemon panels, direct controls: a file each) and BattleApp.cpp (it as an App screen, AppScreen.h:
    entry 7 of the shell's list); BattlePanel.h / .cpp were BattleScreen.h / .cpp until Refactor
    6b's branch 3 (Q6). The App shell (AppShell, AppShell.h) holds one and calls its
    frame steps in today's places: read() without its lock, store() / runGame() with it; every
    input and paint comes through the list's walks. Everything runs under the shell's lock but
    read(), so the battle panel never locks anything itself.

    What it needs from the shell it asks through AppShellHost (AppScreen.h): a redraw, the
    window's bottom screen, the game's facts. Each paint tells it how it is laid out
    (beginPaint); the emulator's instance comes with the shell's first frame (attach).
    The rest the shell asks of it are the public methods below (its settings, the emulator's
    fast forward, the control port's keys, its frame steps).
*/

#ifndef BATTLEPANEL_H
#define BATTLEPANEL_H

#include <algorithm>
#include <QJsonObject>
#include <QJsonArray>
#include <chrono>
#include <cstring>
#include <deque>
#include <functional>
#include <array>
#include <atomic>
#include <map>
#include <set>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include <QPainter>
#include <QPainterPath>
#include <QRect>
#include <QStringList>
#include "AffixLines.h"
#include "AffixStage.h"
#include "BiancaLesson.h"
#include "LevelUpCard.h"
#include "BattleCaught.h"
#include "BattleDraw.h"
#include "BattleLayers.h"
#include "BattlePanelBoxesLook.h"
#include "DirectMailbox.h"
#include "PanelStyle.h"
#include "GameFacts.h"
#include "IronEngine.h"   // (IronEngine::RunRefusesItems)
#include "AppScreen.h"   // (AppPicture)
#include "BattleSide.h"

#include "types.h"

class EmuInstance;
class MenuHost;
class UiPage;
struct UiRoom;
namespace melonDS { class NDS; }
namespace BattleSideLook { struct Card; }

class BattlePanel : public AppScreen
{
public:
    // host: the shell (a redraw, the window's bottom screen, the game's facts); menus: the
    // level-up card's MenuHost (Duotone's menu screens: their canvas, their style); sides: the
    // side panels from outside (BattleSide.h), the first that wants the panel wins
    BattlePanel(AppShellHost& host, MenuHost& menus, std::vector<BattleSide*> sides);
    void attach(EmuInstance* emu) { inst = emu; }   // the shell's first frame: the emulator's instance
    BattlePanel(const BattlePanel&) = delete;
    BattlePanel& operator=(const BattlePanel&) = delete;

public:
    // What the affixes' effects need to know of the frame just read (emulator thread, after read())
    const AffixStage::Frame& stageFrame() const { return stageNext; }
    void testAct(const AffixStage::Act& act) { testActs.push_back(act); }   // (control port affix_act)
    // Champion and Legendary come out with a sound
    void playEntrance(melonDS::NDS* nds, int tier);
    // The battle Pokemon's sprites (MCSS) as the 3D engine drew the last frame: per sprite slot
    // (MCSS_Init: slot i's texture at 0x24000 + i * 0x4000 of texture VRAM, 14 slots in battle)
    // the screen box of the polygons drawn from it, DS pixels (the widened camera included: x
    // 0..256 spans the shown picture). n = polygons (0 = not drawn).
    struct SpriteBox { int n = 0; float x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
    static constexpr int SpriteSlots = 14;
    static void spriteBoxes(melonDS::NDS* nds, SpriteBox out[SpriteSlots]);
    // tests (control `panel` without `side: true`): the next Bag / Pokemon action opens the game's
    // own screens, not our panels, as before them (the test tools tap those screens)
    std::atomic<bool> gameScreensOnce{false};
    // tests: the battle screen's parts as the last paintShot drew them (name, rect in its window
    // units), for overlap checks at sizes other than the window's (control panel_shot answers it)
    QJsonArray shotParts();
public:
    static QString TierName(int rarity);             // "Trained" .. "Legendary" ("" = plain)
    static QColor TierColor(int rarity);             // the Duotone palette: Green, Blue, Pink, Amber
    // tests (control ability_tab {show, hold}; the shell takes its lock first)
    void setAbilityTab(qreal show, int hold) { abShow = show; if (hold >= 0) abHold = hold; host.redraw(); }

    // --- the App screen (AppScreen.h; entry 7 of the shell's list, AppShell::screens): BattleApp.cpp.
    // In battle it is always there (over the game's own Bag / Pokemon screen it draws nothing but
    // still answers a tap: A through a message); before the battle's menu exists, while its
    // intro's message (or, sideways, an ability tab) is up (GameScene::BattleIntro)
    const char* name() const override { return "battle_panel"; }
    bool visible() const override;
    // every paint (also one the battle isn't in): how it is laid out (size, what it is), last
    // paint's tap areas and parts forgotten
    void beginPaint(const AppView& v) override;
    void paint(QPainter& p, const AppView& v) override;
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool wantsPoint(QPoint at) const override;
    bool tapAnywhere() override;
    bool hover(QPoint at) override;          // the mouse over a move, or (the new look) a Pokemon's bars: the details
    void hoverEnds() override;
    bool numberKey(int digit) override;   // in battle: 1-9 / Backspace on the battle panel
    // in battle L walks the affix pop-ups, a tap's A press, the battle's own buttons (the Bag /
    // Pokemon panel's, the cursor, A / B); never takes all (asked while hidden: it forgets the
    // last battle's choices)
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    melonDS::u32 keepsButtons() const override;
    bool hidesControls(const AppView& v) const override;
    bool animating() override;
    void saveHits() override;
    void restoreHits() override;
    // the battle's message scene: in battle, or its intro's message up (a tap nothing took is the
    // battle's: tapAnywhere; false = the map's text box is asked)
    bool holdsTaps() const;
    // a tap nothing took is the battle's before the text box's: its message scene, or the engine's
    // closing's last wait (TextBoxScreen::tapAnywhere)
    bool tapsFirst() const { return holdsTaps() || (state.engineEnding && !overlayVisible); }
    // the window's DS top screen (AppShell::setTopScreen): a press on a sprite is mapped through it
    void setTopScreen(const QTransform& t, bool shown) { topScreen = t; topScreenShown = shown; }

    // What the shell asks of it beyond the interface (the shell's lock is held for all of them)
    void controlState(QJsonObject& o, melonDS::NDS* nds);   // the battle's keys in the control port's "state"
    void partsToWindow();                    // after painting at battleOff: those areas -> window pixels
    // the game's own Bag / Pokemon screen (or the fainted one's) is up in battle, not driven by our
    // panel: nothing of ours is drawn over it (GameScene::BattleGameScreen and paint() both ask this)
    bool gameScreenUp() const { return overlayVisible || faintShown || (state.subMenu && !driveHidden); }
    bool versus() const { return state.vs; }   // a battle against the co-op partner
    // The new look's battle screen has its top left corner free: no Bag or party beside it, no HP box's details open,
    // no "who comes in?", no thrown ball's text (the bug button and a run's badge stand there: BattleBugButton.h,
    // RunCard.h). Not by lookShown: a paint of the window clears that first, and asks who is visible before the battle
    // has painted
    bool cornerFree() const { return looksNew() && !driveHidden && !sideUp() && !gameScreenUp() && affixPopup < 0 && !state.replace && !(msgTop > 0 && msgAlpha > 0); }
    bool cornerTaken() const { return looksNew() && !cornerFree(); }   // ... or has something of its own there
    // ... and how far it goes: the foes' HP boxes' left edge, in the picture being painted (the new look)
    qreal foesLeft() const { return foesFrom; }
    // The one answer to "does an outside side panel show here" (BattleSide.h): true = this panel
    // shows `side` in the wide battle (paint() draws the side panel exactly then: in battle,
    // sideways, the game's own screen not up); false = its owner shows it its own way (the Moves
    // screen: its card). runGame opens / closes the panel by the same test, so nothing goes undrawn.
    bool showsSide(const BattleSide& side) const { return sidePanel == Side::Outside && sideFrom == &side && sideFits(); }
    // a press on a battle sprite while choosing (sideways): its credits' hold starts (true = taken).
    bool pressSprite(int x, int y);

private:
    bool keyBattle(int digit);               // numberKey(): a number key in battle
    bool looksNew() const;                  // the battle is drawn in the new look in a window like the last one painted
    bool walksAffixes() const { return host.game().inBattle && (lookShown || !affixInfo.empty()) && !state.subMenu && !overlayVisible; }
    void padAffixWalk(melonDS::u32& mask);   // buttons(): L walks the affix pop-ups
    void padTapA(melonDS::u32& mask);        // buttons(): a tap's A press for the game
    void battleButtons(melonDS::u32 pressed, melonDS::u32& mask);   // buttons()'s last piece: the battle's buttons
    bool introShown() const;                 // the intro's message, or (sideways) an ability tab, is up
    bool pressSidePanel(int x, int y);       // a press while the Bag / Pokemon panel is open (always taken)
    bool pressHpBox(int x, int y);           // a press on an HP box that opens its details at once (true = taken)
    bool pressBattle(int x, int y);          // the battle's own taps, last of its press
    QTransform topScreen;                    // DS top-screen pixels -> window (setTopScreen)
    bool topScreenShown = true;
    // what a Recording / Shot paint must not change (saveHits / restoreHits)
    struct Kept
    {
        QRect buttons[6], back, shift, mega;
        QPainterPath shapes[6], backS, shiftS, megaS;
        QPoint off;
        std::vector<std::tuple<QRectF, int, bool>> hp;
        std::vector<QRectF> affixPlaces;
        bool popupBig = false, upright = false, sliding = false, fading = false;
        QRectF popup;
        qreal msgA = 0, btnA = 1;
        std::vector<std::pair<QString, QRectF>> parts;
        QSize win;
    } kept;

public:
    // --- the battle as read (read(): one frame's snapshot, AppShell::frame hands it on)
    // Two answers and a question: GiveUp "give up?" (Run in a facility battle), Yes and No;
    // UseNext "use the next Pokemon?" (ours fainted in a wild single), the next one or Run
    enum Mode { Hidden, Actions, Moves, Targets, GiveUp, UseNext };
    static const char* ModeName(Mode m);   // the control port's state.panel, the flight recorder
    struct Move { melonDS::u16 id = 0; melonDS::u8 pp = 0, maxPP = 0; bool locked = false; };   // locked: can't be picked this turn (co-op picker)
    struct Mon { bool valid = false; melonDS::u16 species = 0, hp = 0, maxHP = 0; melonDS::u8 level = 0, status = 0; melonDS::u16 nick[11] = {};
                 melonDS::u8 types[2] = {0xFF, 0xFF}; melonDS::u8 stages[7] = {6, 6, 6, 6, 6, 6, 6};   // battle types; Atk Def SpA SpD Spe Acc Eva, 6 = no change
                 melonDS::u8 id = 0xFF, rarity = 0;   // its ID in the battle (BattleMon +0x19); Engine 9: 1 Trained .. 4 Legendary
                 bool synced = false;   // level sync: above its player's level cap, battling at the cap (the HP box's "Synced" mark)
                 melonDS::u32 ptr = 0;   // its BattleMon (direct battle controls)
                 // the new look's boxes and details (applyOwn): 0 male, 1 female, 2 none; its level before the sync (0: it battles at its own);
                 // percent of the way to its next level
                 melonDS::u8 gender = 2, real = 0, exp = 0, form = 0;
                 bool shiny = false;
                 bool caught = false; };   // a wild one whose species our Pokedex had as caught when it came in
    // Engine 7: one of our moves against one Pokemon on the field, from the engine (panel slot
    // order as State::targets). flags: 1 damage known, 2 the move reaches it, 4 the lowest roll
    // KOs, 8 the highest does, 16 fixed damage, 32 effectiveness known (eff4: x4 units, 16 = x4,
    // 0 = immune), 64 against its substitute (min / max % of the substitute's HP), 128 the lowest
    // roll breaks the substitute, 256 the highest does, 512 a status move its substitute stops,
    // 1024 a Mimikyu's Disguise takes the hit
    struct EngineCell { melonDS::s8 eff4 = -1; melonDS::u16 flags = 0; melonDS::u16 minPct10 = 0, maxPct10 = 0; };
    static constexpr melonDS::u16 CellSub = 64, CellBreaks = 128, CellCanBreak = 256, CellBlocked = 512, CellDisguise = 1024;
    static QString engineTag(const EngineCell& c);   // the words for a cell: "x2 31-37%", "breaks sub", "blocked" ...
    static QString subWords(const EngineCell& c);    // its part about a substitute: "31-37% of sub", "breaks sub"; none: nothing
    struct State
    {
        // A frame's snapshot begun: zeros, the padding too, so states compare with memcmp (differs), then the
        // two members that start as something else. A new member starts as 0, or is put back here too.
        // (Not from the defaults below: cursor, which read() always sets, and Mon's and EngineCell's own,
        // which a whole new Mon or cell takes and nothing reads before its valid / flags are set)
        void clear()
        {
            std::memset(static_cast<void*>(this), 0, sizeof(*this));
            messagePrinted = -1;   // the whole message, unless the game's printer says how much
            etherMember = -1;      // no Ether's list: only the direct controls set it, and they can be off
        }
        // move `slot` of the list can be picked now: there, and refused by neither the game nor the engine
        // (the one rule for the highlight, a tap and a key, with the direct controls on or off)
        bool canUse(int slot) const { return mode == Moves && slot >= 0 && slot < 4 && moves[slot].id && !moves[slot].locked; }
        bool inBattle = false;
        Mode mode = Hidden;
        melonDS::u32 screen = 0, sub = 0;   // active battle-UI handler and its sub-state
        int chooser = 0;                    // our field position choosing (0 left, 1 right; triple 2 centre)
        melonDS::u16 species = 0, hp = 0, maxHP = 0;
        melonDS::u16 nick[11];              // nickname of the choosing Pokemon (0 = none)
        Move moves[4];
        // on the field, panel order: foe left, foe right, ally left, ally right (as the screen
        // shows them), then a triple battle's middle ones: foe centre, ally centre
        Mon targets[6];
        bool allowed[6];                    // targets the chosen move can go to
        bool triple = false;                // a triple battle: three per side (Targets6 slots)
        bool noTargets = false;             // one place a side in use (a fainted Pokemon still counts: a double stays one):
                                            // no target screen follows a move
        bool canShift = false;              // a triple's left / right Pokemon: the move list has Shift (to the centre)
        bool canMega = false;               // the move list has Mega: the engine runs the battle, the chooser holds its own
                                            // Mega Stone, isn't Mega yet, and no Mega Evolution was used this battle
        bool megaTaken = false;             // a battle together's one Mega is the partner's: no button (IronEngine::MegaTaken)
        melonDS::u16 megaStone = 0;         // the stone it holds then (an item)
        bool megaOn = false;                // Mega picked: it goes to the engine with the next move
        bool showMessage = false;           // the game's message box is up
        bool ballOut = false;               // a thrown Poke Ball is on the field (ballMessage): its OBJs shown
        bool engineEnding = false;          // a battle on the engine is in its closing (relay state Ending): the game waits for A / a touch
        bool battleLoaded = false;          // battle code loaded (also before the menu exists)
        int messageLen = 0;
        melonDS::u16 message[256];          // current battle message (game text units)
        int messagePrinted = -1;            // how much of it the game's printer has printed (the text speed); -1 all
        // each side's party balls (0 ours, 1 the foes'), party order: 0 no Pokemon, 1 able,
        // 2 fainted or an Egg (neither can battle), 0x10 | status (1 PAR .. 5 PSN) able with a status condition
        melonDS::u8 balls[2][6] = {};
        // the Bag / Pokemon panels (wide battle screen): our party in the game's party order (the
        // order its party screen shows), and the battle's bag by the panel's categories (0 Poke
        // Balls, 1 HP / PP, 2 Status, 3 Battle Items) in the game's own order (the bag's)
        struct Card
        {
            bool valid = false, out = false, egg = false;
            Mon m;   // (an Egg's stays empty: its species is a secret)
            // it could be sent in, by its own state (the direct controls ask the game too: directMonOk)
            bool able() const { return valid && !egg && !out && m.hp > 0; }
        };
        Card party[6];
        bool partyKnown = false, bagKnown = false;
        struct BagEntry { melonDS::u16 item = 0, count = 0; };
        BagEntry bag[4][60];
        melonDS::u8 bagCount[4] = {};
        int cursor = -1;                    // highlighted button: 0-5, CursorBack, -1 none
        bool subMenu = false;               // the game's Bag / Pokemon screen is up: draw nothing
        bool vs = false;                    // Engine 5: a VS battle against the co-op partner (no Bag)
        bool waitingPartner = false;        // Engine 5: our game waits for the other player's (shown as the message)
        // Engine 7: the engine's numbers for this choice (battles on the engine; applyEngine)
        bool engine = false;
        EngineCell cells[4][6];             // move slot x panel target slot
        char fieldAll[96], fieldOurs[96], fieldTheirs[96];   // the field strip (UTF-8): weather / field, our side, theirs
        // direct battle controls (docs/BATTLE_PANEL_DIRECT.md): the game's question for this
        // Pokemon, from src/code/ai/direct.cpp's IRONDIRC mailbox; the panel answers it
        bool direct = false;
        bool canSwitch = false, canRun = false, struggle = false, canBall = false, bagReady = false;
        melonDS::u8 ballFoes = 0;           // with the bag: bit p = the foe at battle position p may take a ball
        // Back on a later Pokemon's Fight / Bag / Pokemon / Run (a double / triple): the previous
        // Pokemon's choice taken back (direct.cpp's canBack, read with direct controls on or off:
        // the game's own Run button is Back there); pokeIdx = the game's procPokeIdx, read on the
        // action menu only: 0 = the turn's first Pokemon, or not read (a move sent from the move list is
        // noted with that 0, and Back takes its Mega Evolution back by the note: never -1)
        bool canBack = false;
        int pokeIdx = 0;
        bool runAsks = false;               // Run gives the battle up (a facility: Battle Subway, World Tournament): asked first (Mode GiveUp)
        int canBag = 0;                     // 0 no (Sky Drop...), 1 the panel's bag, 2 the game's own bag screen
        melonDS::u8 partyFlags[6] = {};     // battle order: bit 0 alive, 1 on the field, 2 called in this turn
        bool replace = false;               // a replacement (a faint, U-turn...): the Pokemon panel picks who comes in
        int replCount = 0, replPicked = 0;  // positions needing someone, picked so far
        struct DirBag { melonDS::u16 item = 0, count = 0; melonDS::u8 pocket = 0, use = 0, targets = 0; };
        DirBag dbag[64];                    // the game's battle bag with its verdicts (use bits, party members it helps)
        int dbagCount = 0;
        int etherMember = -1;               // an Ether's Pokemon: the move list picks the move it restores
        // a dungeon run's No Medicine (IronEngine::RunRefusesItems, the engine's host decides):
        // only Poke Balls may be used; with the game's canBall no, the whole Bag button greys
        // (read with the direct controls' question, which then lists the bag for canBall)
        bool runRefusesItems = false;
    };
    static constexpr int Targets6 = 6;      // panel target slots (see State::targets)
    static constexpr int FoeCentre = 4, AllyCentre = 5;
    static constexpr bool isFoe(int slot) { return slot == 0 || slot == 1 || slot == FoeCentre; }

    // ---- its frame, in the shell's order (AppShell::frame calls them; BattleRead.cpp) ----
    void readMailboxes(melonDS::NDS* nds);        // emulator thread, NO lock: the battle code's mailboxes
    State read(melonDS::NDS* nds);                // emulator thread, NO lock: this frame's snapshot
    void forgetGame() { ram = Ram(); dirc.forgetAnswers(); }   // emulator thread: another game is in memory (AppShell::forgetGame)
    // emulator thread, NO lock: shared battles, the engine, effects, sprites. opening = the battle's
    // white opening is on (CoopWait::step: its card says the wait then, not the message box).
    // Returns "Waiting for <partner>..." while our game waits for the other's in a shared battle
    // (the opening included), empty otherwise
    QString readShared(melonDS::NDS* nds, State& s, bool opening);
    void storeSprites(const State& s);            // lock held: the sprites read, the hold's card
    bool differs(const State& s) const;           // lock held: the read differs from the snapshot (redraw)
    void recordEvents(const State& s, int id) const;   // lock held: the flight recorder's battle lines
    void runToEnd(const State& s);                // lock held: "End test battle" runs / taps through
    bool hintExpired();                           // lock held: the >> hint's time is up (redraw)
    void store(const State& s);                   // lock held: the snapshot becomes the GUI's
    bool levelUpFrame(melonDS::NDS* nds, const State& s);   // lock held: the level-up card (after the text overlay)
    void keepFromGame(melonDS::u32& mask, bool& touching) { levelUp.keepFromGame(mask, touching); }   // lock held: a page nobody has seen yet
    void runGame(EmuInstance* inst, melonDS::NDS* nds, const State& s);   // lock held: the game's screens, requests, taps
    // the emulator's fast forward as the battle screen's >> shows it (on, x the normal speed with 0
    // = Max; locked: a co-op guest's, the room's host decides). true = changed (redraw)
    bool setFastForward(bool on, int speed) { const bool c = on != ffOn || speed != ffSpeed; ffOn = on; ffSpeed = speed; return c; }
    bool setFastForwardLocked(bool locked) { const bool c = locked != ffLocked; ffLocked = locked; return c; }
    // whether this game's Pokedex has a species as caught (RouteDex, set by the shell). Emulator thread, no lock
    std::function<bool(melonDS::NDS* nds, int species)> caughtInDex;
    void setPartnerName(const QString& name) { sharedPartner = name; }   // co-op: the other player's (the battle's messages)
    // co-op: the partner's Pokemon whose move offer is up in a battle together (coop protocol 20;
    // empty = none): the wait line says "<partner> is choosing a move for <name>"
    void setPartnerLearning(const QString& name) { sharedLearning = name; }
    // the partner is in a tutorial (coop protocol 21): what it teaches ("how picking works"; empty none)
    void setPartnerLesson(const QString& topic) { sharedLesson = topic; }

    // --- its settings (Settings page, Game; the shell reads them from the config and sets them)
    void setDirect(bool on) { directOn = on; }                          // direct battle controls (Duotone.DirectBattle)
    bool direct() const { return directOn; }
    void setHpBoxSize(int size) { hpBoxSize = std::clamp(size, 0, 4); }  // 0 Auto .. 4 Extra large (Duotone.HpBoxSize)
    int hpBoxSizeSetting() const { return hpBoxSize; }
    void setTargetsByCircle(bool on) { targetsByCircle = on; }          // Duotone.TargetsByCircle
    bool targetsNextToCircle() const { return targetsByCircle; }
    void holdAbilityTabs(bool on) { abHold = on; }                      // tests (IRON_ABILITY_HOLD=1): tabs stay until the battle ends
    qreal hpScaleWanted() const;         // the HP boxes' scale the setting asks for (Auto: from the screen's physical size)

    // --- what the shell asks
    const PanelStyle::PlayerTheme& theme() const { return PanelStyle::ThemeFor(playerSex); }
    bool rosa() const { return playerSex == 1; }   // the battle's player is Rosa (the save's player block)
    bool menuUp() const { return host.game().inBattle && state.mode != Hidden && !overlayVisible && !faintShown; }   // the battle's menu shows (Fight / moves / targets)
    bool gameSubMenu() const { return state.subMenu; }   // the game's own Bag / Pokemon screen is up (driven or not)
    // upright in battle: where the battle panel starts (TouchControls::BattleTop); -1 sideways or
    // over the game's own Bag / Pokemon screen (the round button and the quick bar sit by it)
    qreal panelTop(const AppView& v) const;
    bool actionMenuUp() const { return state.mode == Actions && state.sub == 4; }   // the first Pokemon's action menu
    bool foeFainted(int species) const;   // a foe on the field (left, right, centre) of this species has 0 HP
    void hoverTick();                    // the mouse has rested on a Pokemon's bars, or been off them, long enough
    void holdTick();                     // a button held HoldMs: its details (version / paint / drag / release)
    void setMovesAtOnce(bool on) { movesAtOnce = on; }   // tests: AppShell::testKey
    void noteTap() { lastInputPad = false; }   // a tap: a Bag / Pokemon panel it opens shows no highlight until a press
    ChampionDemo& championDemo() { return champDemo; }   // Bianca's lesson: the Champion Purrloin of her demo (BiancaLesson.h)
    void reportLine(int id) const;       // a debug report's line: which Pokemon it thinks is choosing, where it found it
    // the control port's battle keys that sat in the shell's state: the sprite credits' (the battle
    // sprites a hold can credit, window rects through the top screen; the hold; its card), the HP
    // boxes' tap areas and the open affix pop-up, a VS battle
    void creditsState(QJsonObject& sc) const;

private:
    QString sharedPartner;                  // the other player's name (cached for the battle's messages)
    QString sharedLearning;                 // the partner's Pokemon choosing a move (setPartnerLearning; empty none)
    QString sharedLesson;                   // what the partner's tutorial teaches (setPartnerLesson; empty none)
    static constexpr int CursorBack = 6, CursorShift = 7, CursorMega = 8;   // (Mega: left of Shift / Back on the move list)
    struct Step { int kind; melonDS::u32 handler, sub; int x, y; int timer; int tries = 0; };   // tap: handler / sub = the screen it was made on
    struct MoveInfo { std::string name; int type = 0; std::string target, category, desc; int power = 0, accuracy = 0, pp = 0, priority = 0; };
    static std::optional<MoveInfo> moveOf(int id);   // from the game data reader (GameData::Move); none = unknown id

    // requests from the GUI (handled on the emulator thread)
    enum { ReqMove = 0, ReqTarget = 10, ReqAction = 20, ReqBack = 30, ReqShift = 40, ReqMega = 50, ReqAnswer = 60 };   // ReqAnswer: a question's two answers (GiveUp, UseNext), + 0 / + 1
    // The move list: the move whose details show (held, else the highlight once something put it
    // there: the D-pad, the mouse over it, a first tap); -1 none
    int describedMove() const;
    void describeMove(int slot, bool picked);   // the highlight goes there, its details show; picked: movePicked
    void pickMove(int slot);             // a press on a move: used, or first described where no target screen follows
    int requestFor(int button) const;   // the screen's button i (Actions, Moves, Targets, a question's answers) as a request

    bool locate(melonDS::NDS* nds);
    bool chooserOk(melonDS::NDS* nds, melonDS::u32 slot) const;
    melonDS::u32 findScreen(melonDS::NDS* nds);
    melonDS::u32 ourFirstRecord(melonDS::NDS* nds) const;
    // direct battle controls (docs/BATTLE_PANEL_DIRECT.md): the game's mailbox (IRONDIRC,
    // src/code/ai/direct.cpp: DirectMailbox.h, its answers written on the emulator thread after
    // handle()); the panel's own screens for this question (directMode); the Bag / Pokemon panels
    // answer through it too
    DirectMailbox dirc;
    bool directOn = true;                // the setting (Duotone.DirectBattle; IRON_NO_DIRECT=1 off)
    Mode directMode = Actions;
    int directSlot = -1;                 // the move picked, while its target is chosen
    int directEtherItem = -1, directEtherMember = -1;   // an Ether: dbag index and party member, while its move is chosen
    int directBallItem = -1;             // a Poke Ball: dbag index, while the foe it goes to is chosen (two foes)
    static bool Asks(Mode m) { return m == GiveUp || m == UseNext; }   // a question with two answers (BattlePanelDraw.h AnswersTo)
    QString question() const;            // its words
    QString giveUpQuestion;              // GiveUp's (askGiveUp)
    void askGiveUp();                    // Run in a facility battle: the question, on our own screen
    // this turn's choices so far (the game's procPokeIdx, our position, Mega sent with it): Back
    // pops the last one and takes its Mega back from the engine (backAction)
    struct SentChoice { int pokeIdx, chooser; bool mega; };
    std::vector<SentChoice> sentThisTurn;
    void noteSent(bool mega);
    void backAction();
    int cursorChooser = -1;              // the chooser the highlight was set up for (Back: the earlier one again)
    bool replOpened = false;             // this replacement's Pokemon panel was opened
    void directState(melonDS::NDS* nds, State& s);
    void closeLastSide();
    void directHandle(int request);
    bool directSide(int id);             // a Bag / Pokemon panel part in direct mode (true = taken)
    void directSend(int kind, int slot, int target, int move = 0xFF);
    int directPos(int panelSlot) const;  // a panel target's battle position (0xFF unknown)
    int directBagIndex(int item) const;  // the game's bag entry for an item (-1 none)
    bool directItemUsable(int item) const;   // the game says it would do something now
    bool directMonOk(int member) const;  // the Pokemon panel: may be picked now (switch / replacement / the item's target)
    void readTargets(melonDS::NDS* nds, melonDS::u32 rec0, State& s);
    void readMon(melonDS::NDS* nds, melonDS::u32 recStart, Mon& m) const;
    // Engine 7: the engine's view of this choice (IronEngine::PanelJson), parsed when it changes
    std::string engineJson;
    // foes caught this battle while the other fought on (bit = game battle position): the
    // game's IRONDIRC caughtFoes, as last read (the mailbox can be lost sight of in a long turn:
    // DirectMailbox::find)
    melonDS::u8 caughtPlaces = 0;
    QJsonObject engineDoc;
    void applyEngine(melonDS::NDS* nds, State& s);
    // Engine 9: rarities and shown affixes (IronEngine::AffixJson, read every few frames): the
    // tier word on the HP boxes and in the send-out messages ("A wild Gifted Lillipup appeared!")
    struct AffixInfo { int rarity = 0; melonDS::u16 species = 0; QString nickname; std::vector<AffixLines::Line> affixes; std::vector<int> auras; };
    std::map<int, AffixInfo> affixInfo;
    std::string affixJson;
    int affixRefresh = 0;
    void applyAffixes(melonDS::NDS* nds, State& s);
    // Level sync (Duotone docs/PARTY_TIER.md "Built: branch 4"): the IDs whose HP box shows the
    // "Synced" mark (IronEngine::SyncedJson, read with the affixes), and the mark itself
    std::set<int> syncedIds;
    std::string syncedJson;
    int syncedRefresh = 0;
    void applySynced(melonDS::NDS* nds, State& s);
    void applyOwn(melonDS::NDS* nds, State& s);
    static constexpr melonDS::u32 FieldExp = 8, FieldForm = 0x141;   // in a BattleMon: its EXP as the battle goes, its form
    struct OwnRecord { melonDS::u16 species = 0; melonDS::u8 gender = 2, level = 0; bool shiny = false; CaughtBefore caught; };
    std::map<int, OwnRecord> ownRecords;   // by its ID in the battle
    static const QString SyncedWord;   // the mark's word (a BattleDraw::Chip)
    // Engine 9: a tap on an HP box with a rarity (or L, walking the Pokemon with one) opens its
    // affix pop-up: the tier, and the affixes the player may see (ours all, a foe's once shown)
    std::vector<std::tuple<QRectF, int, bool>> hpBoxRects;   // window pixels, battle ID, ours
    int affixPopup = -1;                 // the battle ID whose pop-up shows (-1 none)
    bool affixPopupOurs = false;
    void openAffixPopup(int id);         // -1: closes it. What a tap or L opens stays; so does what the mouse opened, asked for again
    // The new look: the mouse resting on a Pokemon's bars opens its details, and leaving them closes those.
    // Only the bars count, never the details themselves, and what a tap or L opened is left alone.
    static constexpr int HoverOpenMs = 300, HoverCloseMs = 200;
    struct BarsHover { QPoint at; bool here = false; int id = -1; qint64 since = 0; bool waiting = false; };   // here: the mouse is over the battle, at `at`; id: whose bars (-1 nobody's); waiting: too short yet
    BarsHover barsHover;
    bool detailsHovered = false;         // the mouse alone keeps the details open
    void hoverBars(int id);
    int barsAt(QPoint at) const;
    // the numbers of the affixes in it (AffixLines.h): only of a player's own (the engine gives no others)
    AffixLines::Asked affixAsked;        // (its places: window pixels; none for one with no numbers to see)
    bool affixNumbers(int affix) const;
    // on a phone, a pop-up too tall for the room above the HP boxes is a card in the middle of the
    // window (controls hidden; any tap closes it); its rect in window pixels
    bool affixPopupBig = false;
    QRectF affixPopupRect;               // the pop-up as last painted (window pixels; tests)
    melonDS::u32 affixPadLast = 0xFFF;
    QString engineRanges(int slot) const;           // the move list's line: each target's range
    using Reached = std::array<bool, Targets6>;     // by panel target slot
    Reached reachedBy(const State& s, melonDS::u16 move) const;   // whom that move can go to
    Reached reachedInTriple(const State& s, const std::string& kind) const;
    bool usedOnOnlyFoe(melonDS::u16 move, int foe) const;   // single battles: a tap on the foe's box uses that move
    int targetOf(int id) const;                     // a battle ID's target slot (-1: none)
    void allowTargets(State& s) const;              // s.allowed: the chosen move's, or the ball's
    std::vector<int> fieldOrder(bool ours) const;   // one side's target slots, left to right on the field
    std::vector<int> foesThenOurs() const;
    static int panelColumn(int i);       // a panel target slot's column on the field: 0 left, 1 centre, 2 right
    int tripleChooser(melonDS::NDS* nds, int byte, bool settled, const std::function<bool(melonDS::u32)>& alive);
    void faintSwitch(melonDS::NDS* nds, bool found, const State& s);
    QString shownName(melonDS::NDS* nds, melonDS::u32 recStart) const;
    void readNickname(melonDS::NDS* nds, melonDS::u32 recStart, melonDS::u16 out[11]) const;
    QString displayName(melonDS::u16 species, const melonDS::u16* nick) const;
    // An affix card's name: the engine's nickname (raw units, as the message matching wants it) through
    // GameData::Name, else the species' name
    QString affixWho(const AffixInfo& a) const;
    void handle(int request);
    void queueTap(const int* xy);
    void openGameScreen(int action);     // the game's own button (TapAction): the window shows its touch screen until it closes
    void showGameScreen();               // the window goes to the game's touch screen once a screen of its own is up there
    void queueWait(melonDS::u32 handler, melonDS::u32 sub);
    void runScript(EmuInstance* inst, melonDS::NDS* nds);
    bool hideGameUI(melonDS::NDS* nds, bool inBattle, bool ballOut = false);   // returns: game's message layer on
    void readMessage(melonDS::NDS* nds, melonDS::u32 rec0, State& s);
    void readMessageBuffer(melonDS::NDS* nds, State& s);
    void readPrinter(melonDS::NDS* nds, State& s, melonDS::u32 strbuf);   // the text speed: how far the game printed it
    // the battle UI's layout (in the safe area): HP row (foes left, ours right), the description
    // strip, the 2x2 buttons; messages take the strip + buttons' place
    // wide (sideways: every PC window, a phone held sideways): the user's battle screen
    // (2026-12-01, mock-ups V3Menu / V3Message / V3Moves / V3Held / V3TargetsBoxes / V3TargetsArc,
    // laid out on a 1024 x 576 canvas): k = window units per canvas pixel (min of width / 1024 and
    // height / 576); things on the right / bottom are placed from the window's right / bottom edge,
    // so a wider window (a phone at 2:1) only moves the two sides apart. paintBattleWide.
    struct Dock
    {
        qreal s = 1; int unit = 1; QRect hp, desc, grid, msg; int gap = 0;
        bool wide = false;
        qreal k = 1, W = 0, H = 0;
        QRectF foeHp, ourHp;   // (wide: each side's row of HP boxes, for the affix pop-up)
        // the HP boxes' size (Settings, Game "HP box size"; Auto = Large on a phone): their
        // canvas sizes x hs, shrunk per moment so nothing overlaps (dockWide)
        qreal hs = 1;
        Dock scaled() const { Dock e = *this; e.k = k * hs; return e; }   // (an HP box's own drawing units)
        QRectF lt(qreal x, qreal y, qreal w, qreal h) const { return QRectF(x * k, y * k, w * k, h * k); }
        QRectF lb(qreal x, qreal y, qreal w, qreal h) const { return QRectF(x * k, H - (576 - y) * k, w * k, h * k); }
        QRectF rt(qreal x, qreal y, qreal w, qreal h) const { return QRectF(W - (1024 - x) * k, y * k, w * k, h * k); }
        QRectF rb(qreal x, qreal y, qreal w, qreal h) const { return QRectF(W - (1024 - x) * k, H - (576 - y) * k, w * k, h * k); }
    };
    Dock dockWide(int winW, int winH) const;
    static QRectF uprightArea(int winW, int winH);      // an upright window's battle area: under the DS's view
    static Dock dockUprightSide(const QSizeF& area);    // ... and the Bag / Pokemon panel in it
    void paintBattleWide(QPainter& p, int winW, int winH);
    // --- the same screen in Black 2's own look (UiLook; BattlePanelLook.cpp): it draws the parts of BattlePanel*Look.h
    // from the same state, and fills the same tap areas and drawn parts, so every input works as it does above
    void paintLook(QPainter& p, const RomArt& art, const Dock& d);
    static UiRoom lookRoom(const QRectF& window, bool phone);   // where it may draw: all the window
    // How far a phone's clear area is from each edge of the window, in the design's pixels. clear: that area's size; it starts at 0, 0
    static QMargins lookMargins(const UiPage& page, const QRectF& window, const QSizeF& clear);
    struct LookPen;                      // what one paint of it draws with, and where everything stands
    void lookSide(LookPen& pen, bool ours);      // its HP boxes, its party's balls
    BattleBoxesLook::Box lookBox(int target, bool ours);
    void lookField(LookPen& pen);
    void lookWords(LookPen& pen);        // the text box: a message, a question, the held move
    void lookHeldMove(LookPen& pen, int held);
    void lookCommand(LookPen& pen);      // FIGHT!, the strips, Run or Back
    void lookMoves(LookPen& pen);
    void lookAnswers(LookPen& pen);      // a question's two answers
    void lookTargets(LookPen& pen);
    void lookBack(LookPen& pen);         // Back's sign, in Run's place
    void lookFast(LookPen& pen);         // fast forward, and why it can't be used
    void lookSidePanel(QPainter& p, UiPage& page, const RomArt& art, const QMargins& in);   // the Bag, the party (BattlePanelLookPanels.cpp)
    void lookItems(const BattleSideLook::Card& card);
    void lookParty(const BattleSideLook::Card& card);
    std::vector<std::pair<QRectF, int>> lookSideParts(const UiPage& page, const QMargins& in) const;   // sideParts, in the design's pixels
    std::vector<std::pair<QRectF, int>> lookSideHits(const RomArt& art, const QRectF& window, const QSizeF& clear) const;   // ... in the window's units, for any window
    qreal lookDensity = 1;               // the window's screen pixels to a unit when it was last painted (the grid stands by them)
    bool lookDetails(LookPen& pen);      // of the box that was tapped: whether they're drawn
    void followWords();                  // is something newer than the open details asked for in the text box's place (wordsNewer)?
    int wordsMove = -1;                  // what that place was last asked for: the move described, the page
    Mode wordsMode = Hidden;
    bool wordsNewer = false;
    bool ballPicked() const { return directBallItem >= 0 && directBallItem < state.dbagCount; }   // a target for a Poke Ball
    bool onBoxes() const { return state.mode == Targets && (!targetsByCircle || state.triple); }  // the targets are the HP boxes
    // A tap on its HP box opens its details: in the new look every Pokemon's, else those of one with a rarity
    bool hasDetails(int id) const { const auto a = affixInfo.find(id); return lookShown || (a != affixInfo.end() && a->second.rarity > 0); }
    int chooserSlot() const              // the Pokemon choosing now
    { return ram.tagLayout ? ram.tagSelf : (state.triple && state.chooser == 2) ? AllyCentre : 2 + (state.chooser & 1); }
    int slotOf(melonDS::u16 move) const; // its row in the move list, -1 none
    bool onPhone = false;                // this paint is a phone's (AppView::phone)
    qreal foesFrom = 0;                  // (foesLeft)
    bool lookShown = false;              // the window shows the new look: every HP box opens its details, any tap closes them
    // one HP box (wide): name, level, tier word, status, HP bar (+ the chosen move's damage range
    // flashing on it), our HP in numbers, stat stage chips; `target` = a target screen's box
    // (taller: effectiveness and range), glow = can be picked
    struct HitInfo { bool shown = false; QString eff, pct; QColor effCol; qreal lo = 0, hi = 0; bool range = false; int times4 = -1; };
    HitInfo hitInfo(int slot, int target) const;   // move slot x panel target slot: what the panel may show
    HitInfo lookHit(int slot, int target) const;   // ... in the new look
    void paintWideBox(QPainter& p, const Dock& d, const QRectF& r, int t, bool ours, int mode);
    void paintBalls(QPainter& p, const Dock& d, const QRectF& row, int side);
    QString messageText(bool whole = false) const { return MessageTextOf(state, whole); }   // the battle message as plain text (as printed so far; whole: all of it)
    static QString MessageTextOf(const State& st, bool whole);
    // the wide screen's fades (GUI thread): the message box (0 hidden .. 1 shown, with the text it
    // last showed) and the action buttons (dimmed to 0.25 while a message is up)
    qreal msgAlpha = 0, btnAlpha = 1;
    bool msgFading = false;
    QString msgText, msgWhole;   // as printed so far, and all of it
    // their ramps on the overlay clock (OverlayClock::Ramp; msgTop's too) and when a message was last seen (ms)
    OverlayClock::Ramp msgFade, btnFade{1}, topSlide;
    qint64 msgSeen = 0;
    // A Poke Ball out (2026-12-03, the lead: "the Pokemon on the floor after the throwing animation
    // goes away"): the thrown ball lands and shakes on the foe's platform at the middle of the
    // zoomed picture, right where the message box sits (bottom left, to 584 from the right edge),
    // so while "<player> used the <ball>." or "Gotcha! ..." is up the box moves to the top left
    // (msgTop eases 0 bottom .. 1 top). Ball names = the I lines' battle pocket 1 (Poke Balls).
    qreal msgTop = 0;
    bool ballMessage(const QString& text) const;
    bool flashOn = false;                // a damage range flashes on an HP bar (keep redrawing)
    // --- the Bag / Pokemon panels (2026-12-01, the user's BagCats / BagItems / PartyPanel /
    // PartyPicked): a dark panel slides in from the right over the battle; the player's colour
    // (Nate blue, Rosa pink) for its outline, title, top line, the picked one and the main button.
    // They drive the game's own Bag / Pokemon screens underneath with taps (`drive`), which stay
    // hidden: the game's own rules decide (an item it refuses, a Pokemon that can't come in).
    // Which panel is up. Outside = one from `sides` (BattleSide.h: `sideFrom` draws and answers it;
    // runGame opens it). The numbers are state's side_panel.open (tests read them).
    enum class Side { None = 0, Bag = 1, Mon = 2, Outside = 3 };
    Side sidePanel = Side::None;
    BattleSide* sideFrom = nullptr;      // the Outside panel's content (else none)
    bool sideByItself = false;           // it opened by itself (sideCameUp), not by the player: guarded (MessageTaps.h)
    bool sideUp() const { return sidePanel != Side::None; }
    int sideCat = -1, sidePage = 0, sideItem = -1, sideMon = -1, sideCursor = -1;
    int sideUseItem = 0;                 // an item picked that goes on a party member: the Pokemon panel asks which
    int sideLastCat = -1, sideLastItem = 0;   // the last item Use was pressed on (its category, item id): the Bag reopens on it
    qint64 sideOpenMs = 0;               // its slide-in's start (overlay clock ms)
    bool sidePadUsed = false;            // the controller moved on this panel: show its highlight
    bool lastInputPad = false;           // the last battle input was the controller (a press), not a tap: a panel it opens shows its highlight, a resting mouse opens nothing by itself
    bool sideSliding = false;
    // Where the panel's parts are: one layout (`sideGeom`) both for drawing and for taps. The tap
    // areas are worked out from the window's size (`sideHits`), never kept from the last paint: a
    // screenshot / recording / panel_shot paint at another size cleared or moved them, and taps
    // made before the window had repainted the new view hit the old one's parts (2026-12-01).
    struct SideGeom
    {
        QRectF panel;
        QRectF cats[4], catClose;                                    // BagCats
        QRectF items[12], desc, use, prev, close, next;              // BagItems (a page of 12)
        QRectF mons[6], box, switchIn, summary, back, monClose;      // PartyPanel / PartyPicked
    };
    SideGeom sideGeom(const Dock& d, qreal slide) const;   // slide = how far right it still is (window px)
    std::vector<std::pair<QRectF, int>> sideParts(const SideGeom& g) const;   // what can be tapped, in reading order, then the panel (-1)
    std::vector<std::pair<QRectF, int>> sideHits() const;   // the same in window pixels, from the window's size (paintWin)
    std::vector<std::pair<QRectF, int>> sideDrawn;   // tests: the parts as the window last drew them at rest (window px; state side_panel.drawn)
    int playerSex = -1;                  // 0 Nate, 1 Rosa (the save's player block +0x21)
    struct Drive { int kind = 0, x = 0, y = 0, n = 0, timer = 0, tries = 0; };   // 0 tap, 1 wait n frames, 2 wait for the Bag / party screen, 3 show the game's screen, 4 done
    std::deque<Drive> drive;
    bool driveHidden = false;            // the game's Bag / party screen is being driven underneath (our panel stays)
    void paintSidePanel(QPainter& p, const Dock& d);
    void sideAction(int id);
    void sideOpen(Side which);           // the player opens it
    void sideCameUp(Side which, BattleSide* from = nullptr);   // it opens by itself: a replacement, an outside one (from: its content)
    void sideStart(Side which, BattleSide* from, bool byItself);   // (what both do)
    bool sideFits() const { return host.game().inBattle && !battleUpright && !gameScreenUp(); }   // (showsSide)
    void sideOutside(const State& s);    // runGame: open / close the outside panels (BattleSide.h)
    void runDrive(EmuInstance* inst, melonDS::NDS* nds, const State& s);
    void sidePad(melonDS::u32 pressed);
    void sideReopenLast();               // sideOpen(Bag): on the last item used, if it is still there
    void sideCursorOn(int id);           // the controller's highlight on a part (by its tap id)
    void sidePickMon(int k);             // the Pokemon panel: k picked, the highlight on Switch in
    void sideUnpickMon();                // nobody picked, the highlight on who was
    int sideCursorId() const;            // the part the highlight is on (its tap id; -1 none; also state side_panel.cursor_id)
    void sidePickHovered();              // the Bag's highlight on an item picks it
    std::vector<std::pair<QRectF, int>> sidePadHits() const;   // the parts the controller walks (tap ids >= 0)
    bool sideUseReady() const;           // the Bag's picked item can be used (its category open, still there)
    int lastMoveRow = 0;                 // (wide moves: Left from Mega goes back to this row)
    bool describeCursor = false;         // the move list describes the highlighted move (describedMove)
    bool movePicked = false;             // ...and the player chose it (a tap, a key, the controller), not only the mouse passing over it
    bool movesAtOnce = false;            // tests (setMovesAtOnce)
    bool targetsByCircle = false;        // Settings, Game "Targets next to the circle" (Duotone.TargetsByCircle)
    bool actionOff(int i) const   // an action button greyed: a VS battle's Bag; direct controls: the game says no
    { return (state.vs && i == 1) || (i == 3 && state.canBack)   // (Back takes Run's place: the game runs only from the first)
             || (state.direct && ((i == 1 && !state.canBag)
                                  || (i == 1 && state.runRefusesItems && state.bagReady && !state.canBall)   // (a run's No Medicine, no ball to throw)
                                  || (i == 2 && !state.canSwitch) || (i == 3 && !state.canRun))); }
    // fingertips (2026-12-01, the user on a phone: "not touch-friendly"): a tap that lands just off
    // a battle button still counts when it's the nearest one within touchSlop() window pixels
    bool directMegaArmed = false;        // direct controls: Mega was on when the move was picked (sent from the target screen)
    // --- fast forward on the battle screen (2026-12-02, the lead: the phone hides its on-screen
    // >> in battle, so battles had no fast-forward control). A small round toggle above Run
    // (sideways) / beside the round button (upright); a tap = EmuInstance::ironFFToggleReq, the
    // same toggle as the on-screen >>, Tab / Space and the controller's R2. Lit in the player's
    // colour when on (the emulator thread's ironFastForward: the room's / a test's turbo too),
    // with the speed under the arrows. A co-op guest can't: the room's host decides (a hint shows).
    QRectF ffRect;                       // the disc as drawn (window pixels; empty = not shown)
    bool ffOn = false, ffLocked = false; // (frame(): emulator thread)
    int ffSpeed = 0;                     // x the normal speed (0 = Max)
    qint64 ffHintUntil = 0;              // "The room's host decides" shown until (overlay clock ms)
    bool hitFF(int x, int y) const;
    bool onFast(int x, int y) const;    // a tap means fast forward (the new look: unless another button is nearer)
    void paintFF(QPainter& p, QPointF c, qreal r, qreal k, qreal alpha);
    // --- the level-up card (LevelUpCard.h): painted in the battle screen above `above` (its bottom
    // left and width) at the battle screen's scale k
    LevelUpCard levelUp;
    void paintLevelUp(QPainter& p, const QRectF& above, qreal k);
    // tests: every part of the battle screen as painted (name, rect in window pixels)
    std::vector<std::pair<QString, QRectF>> drawnParts, shotPartsKept;
    void drawnPart(const char* name, const QRectF& r) { if (picture != AppPicture::Recording && !r.isEmpty()) drawnParts.push_back({QString(name), r}); }
    QRectF wideTextRect;                 // the text box painted over our HP boxes' side (a message, a held move, the target hint)
    qreal hsShown = 0;                   // the HP boxes' size as painted (eased toward dockWide's)
    qreal hsFrom = 0, hsTo = 0;          // its ease: from, to (0 = not painted yet), since hsAt (overlay clock ms)
    qint64 hsAt = 0;
    int hpBoxSize = 0;                   // Settings, Game "HP box size" (Duotone.HpBoxSize): 0 Auto, 1 Small, 2 Normal, 3 Large, 4 Extra large
    qreal touchSlop() const;
    int nearBattleButton(int x, int y) const;   // the battle button a tap means: 0-5 grid / targets, 10 Back, 11 Shift, 12 Mega, FastButton (the new look), BoxButton + target, -1 none
    static constexpr int FastButton = 13, BoxButton = 20;
    // Once a move is picked, a tap on an HP box aims it there and a hold shows that Pokemon's details
    bool boxAims(int target) const;      // that is what this box's taps mean now (else they open its details)
    void aimAtBox(int target);
    bool hitButton(int i, int x, int y) const            // a button's tap area: its shape (wide) or its rect
    { return buttonShapes[i].isEmpty() ? buttonRects[i].contains(x, y) : buttonShapes[i].contains(QPointF(x, y)); }
    bool hitBack(int x, int y) const { return backShape.isEmpty() ? backRect.contains(x, y) : backShape.contains(QPointF(x, y)); }
    bool hitShift(int x, int y) const { return shiftShape.isEmpty() ? shiftRect.contains(x, y) : shiftShape.contains(QPointF(x, y)); }
    bool hitMega(int x, int y) const { return megaShape.isEmpty() ? megaRect.contains(x, y) : megaShape.contains(QPointF(x, y)); }
    void paintFieldStrip(QPainter& p, const Dock& d);   // Engine 7: weather, field, each side's effects
    Dock dock(int winW, int winH) const;
    void paintMessage(QPainter& p, const QRect& r, const Dock& d);
    void paintHPBoxes(QPainter& p, const Dock& d);
    void paintAffixPopup(QPainter& p, const Dock& d);   // Engine 9: the HP box's affix pop-up
    void paintBattle(QPainter& p, int winW, int winH);
    void paintMoveInfo(QPainter& p, const QRect& area, int slot, int bh);

    // a button that acts when lifted and shows its details while held: a move (power, accuracy, ... description),
    // an HP box a move can be aimed at (boxAims)
    int heldButton = -1;                 // nearBattleButton's number (-1 none)
    bool heldShown = false;              // held long enough: its details show, and lifting uses nothing
    std::chrono::steady_clock::time_point heldSince;   // (real time: a hold is a finger's, not an animation)
    int heldMove() const { return heldButton < 4 ? heldButton : -1; }
    void letGo();                        // nothing is held any more
    static constexpr int HoldMs = 380;
    int tapA = 0;                        // frames left of an A press (a tap on the battle screen)
    // a tap made on a battle message (pressTapA): A only while that message is still up, never
    // on the action menu that replaces it (2026-12-03: a tap through a battle's last message
    // landed on the new menu as Fight); onMessage false = A whatever shows (the engine's closing)
    bool tapAOnMessage = false;
    melonDS::u32 tapAMsg = 0;            // the message's hash when tapped (MessageHash)
    void pressTapA(bool onMessage);      // (the mutex held)
    static melonDS::u32 MessageHash(const State& s);
    QPoint battleOff;                    // where the battle UI was painted (safe area offset)
    void paintBattleBackdrop(QPainter& p, const QRectF& r);   // upright battles: the battle area
    bool battleUpright = false;     // the window is upright (portrait): set by paint, read by dock
    State state;                         // snapshot for the GUI
    std::deque<Step> script;             // pending touches (emulator thread)
    std::deque<int> requests;
    int requestHeld = 0;                 // frames requests have waited for the last tap to finish
    QRect buttonRects[6], backRect, shiftRect, megaRect;
    QPainterPath buttonShapes[6], backShape, shiftShape, megaShape;   // wide: the buttons as drawn (window pixels; else empty)
    // the move description scrolls sideways (a ticker) when it doesn't fit: painting thread
    int tickerMove = -1;                 // the move id it's scrolling for (restarts on a change)
    qint64 tickerStart = 0;              // (overlay clock ms)
    bool tickerRunning = false;          // pictureChanges() keeps changing while it scrolls
    melonDS::u16 chosenMove = 0;         // last move picked through the panel (for its targets)
    static std::pair<int, int> typesOf(const Mon& m);   // -1: not known
    int effectiveness(int moveType, const Mon& target) const;   // x4 units: 0, 1 (1/4), 2, 4, 8, 16; -1 unknown
    // Mega Evolution's screen effect (IronFx.h): the field Pokemon's forms last frame (a Mega
    // form appearing = the swap), the one whose stone is reacting (waits for its swap)
    struct FxSeen { melonDS::u32 rec = 0; melonDS::u16 species = 0; melonDS::u8 form = 0; };
    FxSeen fxSeen[4];
    melonDS::u32 fxPending = 0;
    bool fxReacting = false;
    void megaFxWatch(melonDS::NDS* nds, const State& s);
    // the field Pokemon's records as megaFxWatch orders them: [0] ours left (or alone), [1] ours
    // right, [2] foe left, [3] foe right (or alone); singleSide = one a side. false = not here.
    bool fieldRecords(melonDS::NDS* nds, melonDS::u32 field[4], bool singleSide[2]) const;
    // The field's places: up to 3 a side (a triple), each with its Pokemon's record, its side, its rank
    // from the left as we see it (0 left / alone, 1 right in a double, 1 centre / 2 right in a triple),
    // how many places that side has, and the game's own number for it (BattleSprites::Sprite::position).
    struct Stand { melonDS::u32 rec = 0; int side = 0, lr = 0, n = 1, position = 0; };
    static constexpr int Stands = 6;
    int stands(melonDS::NDS* nds, Stand out[Stands]) const;   // how many (0 = not here)
    // What the affixes' effects need to know of this frame (AffixStage.h), but for its time
    AffixStage::Frame stageNext;
    std::vector<AffixStage::Act> testActs;
    void readStage(melonDS::NDS* nds, const State& s);
    // Sprite credits (SpriteCredits.h; the lead, 2026-12-02): hold a battle sprite while choosing
    // and a card says who made it (front for a foe, back for ours). creditSprites = the field
    // Pokemon's sprites this frame (DS pixels of the top screen: spriteBoxes), each with what it
    // shows; spriteHold = the touch held on one (the card shows after SpriteCredits::HoldMs).
    struct CreditSprite { QRectF ds; int species = 0, form = 0; bool shiny = false, ours = false; };
    std::vector<CreditSprite> creditSprites;
    void readCreditSprites(melonDS::NDS* nds, const State& s, std::vector<CreditSprite>& out);
    struct SpriteHold { bool on = false, shown = false; std::chrono::steady_clock::time_point at; CreditSprite who; };   // (at: real time, a hold)
    SpriteHold spriteHold;
    // Bianca's lesson: the Champion Purrloin of her demo (BiancaLesson.h)
    ChampionDemo champDemo;
    void champDemoFrame(melonDS::NDS* nds, State& s);
    bool megaUsed = false;               // our side Mega Evolved this battle (once per battle)
    bool megaOn = false;                 // the Mega button is on (sent with the next move picked)
    // --- the ability tabs (2026-12-03, the lead: the game's own "X's Ability" pop-up replaced).
    // The game draws its pop-up on the top screen's BG2 (ours: map rows 14-17, slid in by BG2HOFS
    // 144 -> 0) and BG3 (the foe's: rows 6-9, BG3HOFS 368 -> 0; found 2026-12-03 in a test window,
    // control gpu2d's scroll / used). BG3 has other uses too: BattleLayers.h. On the engine both layers
    // are hidden, a move's background excepted, and ours is drawn: shown while the game's tab is on
    // screen. Which Pokemon:
    // the IDs of the 0x57 AbilityPopupIn commands in the queues the emulator hands the game
    // (IronEngine::TakeAbilityPopups), taken in order per side as the game's tabs come up.
    struct AbilityTab { int side = 0; QString who, ability; qint64 inMs = 0, outMs = 0; qreal lift = 0; };   // lift: ours, its top in canvas units above the bottom edge (only rises while up)
    std::vector<AbilityTab> abilityTabs;   // shown or sliding (mutex)
    std::deque<unsigned char> popupQueue;  // 0x57 IDs not shown yet
    bool gameTabUp[2] = {};                // the game's tab on screen last frame (0 ours, 1 the foe's)
    void watchAbilityTabs(melonDS::NDS* nds, const State& s);
    BattleLayers::FoeLayer foeLayer = BattleLayers::FoeLayer::Empty;   // what the game has on BG3 this frame
    bool foeLayerHidden = false;           // ... and whether it is kept from the screen
    void paintAbilityTabs(QPainter& p, const Dock& d, qreal foeTop, qreal ourBottom);
    bool wideAnim = false;                 // an ability tab is moving: keep redrawing
    // Tests (control ability_tab {show, hold}): abShow >= 0 = every tab drawn that far in (0..1:
    // stills of the slide), abHold = tabs stay until the battle ends (also IRON_ABILITY_HOLD=1)
    qreal abShow = -1;
    bool abHold = false;
    bool abilityTabsOn = false;            // this battle's tabs are ours (an engine battle): the game's layers hidden

    std::vector<CreditSprite> creditSpritesNext;  // (readShared -> storeSprites)

    // --- Finding the battle in RAM (Refactor 6b, design risk 2). frame()'s read of the battle runs on
    // the emulator thread WITHOUT the shell's lock (read(): AppShell::frame before it locks), and
    // these are what it keeps between frames. Nothing on the GUI thread may touch them: they're one
    // struct so a use from there stands out (`ram.`).
    struct Ram
    {
        bool found = false;              // this frame's read found the battle's menu (locate)
        melonDS::u32 slot = 0;               // address of the UI handler pointer
        // Our first Pokemon's record (its species field; ourFirstRecord). With a PokeCon it is the one in
        // front and only says "our Pokemon are there" (locate): it isn't the start of our records, which
        // can lie before it. Only a battle without a PokeCon counts records from it.
        melonDS::u32 rec0 = 0;
        melonDS::u32 ourActive[3] = {};      // our Pokemon on the field by chooser position (record starts):
                                             // 0 left, 1 right, 2 centre (a triple)
        bool tripleBattle = false;           // three Pokemon per side (readTargets)
        melonDS::u32 ourParty = 0;           // PokeCon's BattleParty of ours (0 = unknown)
        bool singleBattle = false;
        bool tagLayout = false;              // a tag / link battle: tagSelf = our own target slot, the other ally slot the partner's
        int tagSelf = 2;
        bool subMenuUp = false;              // emulator thread: see frame()
        int faintStable = 0;                 // frames the battle message hasn't changed
        melonDS::u32 faintMsgHash = 0;
        // The battle code's mailbox ("IRONBATL" version 2, src/code/ai/battle_mailbox.cpp: PokeCon +0xC,
        // our client +0x10, frames +0x14, style +0x18): the PokeCon and our own trainer's client slot,
        // exact in any battle on the game's own code (four trainers in a tag battle); the RAM guesses
        // below are the fallback
        melonDS::u32 btlMb = 0, btlMbFrames = 0;
        int btlMbStill = 0, btlMbScan = 0;
        std::vector<std::pair<melonDS::u32, melonDS::u32>> btlMbCandidates;
        melonDS::u32 mbPokeCon = 0;
        bool engineMons = false;   // a battle on the engine: field Pokemon from the relay's clients' PokeCon (readEngineMons)
        int mbMyClient = 0, mbStyle = 1;
        melonDS::u32 frontRec0 = 0;          // rec0 when frontTable was found
        melonDS::u32 frontTable = 0;         // pointers to the active Pokemon (ours, foe's at +0x30)
        melonDS::u32 messageBuffer = 0;      // the message STRBUF itself (battle intro)
        int bufferScanDelay = 0;
        melonDS::u32 msgPrinter = 0;         // the game's printer task printing the battle message (its cursor = how far)
        int msgPrinterScans = 0;             // RAM scans left to find it for this message
        melonDS::u32 msgPrinterText = 0;     // (the message it was looked for: a hash)
        melonDS::u32 stalePrinter = 0, stalePrinterCur = 0;   // the last message's printer task + its cursor then (not the next one's)
        melonDS::u32 introBuffer = 0;        // the send-out's STRBUF (capacity 0x400: "A wild X appeared!", "Go! X!")
        melonDS::u32 messageHolder = 0;      // battle view field pointing at the message STRBUF
        int scanCooldown = 0;
    } ram;
    int overlayWait = 0;                 // frames waited for that screen to open
    melonDS::u32 overlayScreen = 0;      // handler of the Bag / Pokemon screen the panel opened
    bool overlayVisible = false;         // the window currently shows the bottom screen for it
    int overlayShowWait = 0;
    struct BottomWatch
    {
        static constexpr int Samples = 256 * 192 / 4;
        melonDS::u32 snap[Samples], last[Samples];
        bool haveSnap = false, ok = false;
        int changed = 0, stillFrames = 0;   // % changed from the snapshot; frames without change
        // frames in a row with only a little change (< QuietPct: the party screen's Pokemon icons
        // and the bag's cursor frame never stop moving, a page sliding / fading in changes most of
        // the screen each frame); lastPct = the last frame's change
        static constexpr int QuietPct = 8;
        int quietFrames = 0, lastPct = 0;
        void reset() { haveSnap = false; changed = 0; stillFrames = 0; quietFrames = 0; lastPct = 0; }
        void sample(melonDS::NDS* nds);
        bool up() const { return ok && changed >= 25 && stillFrames >= 8; }
    } pressWatch, faintWatch, driveWatch;   // (driveWatch: the Bag / Pokemon panels' taps on the game's screen)
    bool faintShown = false;             // switched to the bottom screen for a fainted Pokemon
    void readEngineMons(melonDS::NDS* nds);
    void readBattleMailbox(melonDS::NDS* nds);
    melonDS::u32 mailboxFront(melonDS::NDS* nds, int client, int k) const;
    bool overlayShownByPanel = false;
    // controller highlight (emulator thread)
    int cursor = -1;
    Mode cursorMode = Hidden;
    // last move / target picked by each of our battle positions (chooser 0/1), so the
    // highlight starts there next turn; cleared when the Pokemon there changes or the battle ends
    int lastMove[4] = {-1, -1, -1, -1}, lastTarget[4] = {-1, -1, -1, -1};
    melonDS::u16 lastSpecies[4] = {};
    bool cursorUsable(int i) const;
    void moveCursor(int dx, int dy);

    AppShellHost& host;
    MenuHost& menus;                     // (the level-up card's)
    const std::vector<BattleSide*> sides;   // the side panels from outside (BattleSide.h), in order
    EmuInstance* inst = nullptr;         // (attach: set by the shell's first frame)
    // how the running paint is laid out (beginPaint): what it is (the window; a recording
    // keeps the window's tap areas; a test's panel_shot is laid out as another window), the
    // window's size as last painted (a recording's size doesn't count), this paint's own size
    AppPicture picture = AppPicture::Window;
    QSize paintWin, paintNow;
};

#endif
