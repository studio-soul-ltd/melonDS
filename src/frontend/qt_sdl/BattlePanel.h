/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS).

    A modern battle panel drawn over the top screen during Pokemon Black 2 battles.
    It reads the battle state from main RAM and drives the game's own touch-screen
    menu, so all battle logic stays the game's.
      main menu  -> Fight / Bag / Pokemon / Run
      move list  -> the four moves (+ Back)
      target     -> 2x2 grid of the Pokemon on the field
    RAM/touch facts: emulator/battle_layout.json in the Duotone repo.
*/

#ifndef BATTLEPANEL_H
#define BATTLEPANEL_H

#include <QJsonObject>
#include <chrono>
#include <QElapsedTimer>
#include <QDateTime>
#include <deque>
#include <functional>
#include <atomic>
#include <map>
#include <mutex>
#include <string>

#include <QPainter>
#include <QPainterPath>
#include <QTransform>
#include "StatTraining.h"
#include "RouteDex.h"
#include "PlaceBanner.h"
#include "IronCoop.h"
#include "TextUI.h"
#include "TeamPreview.h"
#include "AffixScreens.h"
#include "CaughtScreen.h"
#include "BiancaLesson.h"
#include "NewGameSetup.h"
#include "MenuScreens.h"
#include <QRect>
#include <vector>

namespace PanelStyle
{
// The player's colours on the battle screen (STYLE.md "Player theme"): read from the menus' token
// set (MenuStyle::ForPlayer, MenuScreens.cpp), so a redone palette reaches the battle screen too.
// sex: 0 Nate (and unknown), 1 Rosa (the save's player block +0x21)
struct PlayerTheme
{
    QColor you, light, deep, dark, onYou;   // the player (their Bag icon): accents, a lit button, the panel top line
    QColor sel, selDeep, selRim, selPale;   // the game's steel blue (the selection's Classic colour)
    MenuStyle::Theme menu;                  // the whole token set (MenuStyle::DrawSelection)
};
const PlayerTheme& ThemeFor(int sex);
}

#include "types.h"

class EmuInstance;
namespace melonDS { class NDS; }

class BattlePanel
{
public:
    // tests (control `fx` effect rarity): the tier's sound (Champion, Legendary) with the next frame
    void rarityFxSound(int tier) { rareSoundReq = tier; }
    // The battle Pokemon's sprites (MCSS) as the 3D engine drew the last frame: per sprite slot
    // (MCSS_Init: slot i's texture at 0x24000 + i * 0x4000 of texture VRAM, 14 slots in battle)
    // the screen box of the polygons drawn from it, DS pixels (the widened camera included: x
    // 0..256 spans the shown picture). n = polygons (0 = not drawn).
    struct SpriteBox { int n = 0; float x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
    static constexpr int SpriteSlots = 14;
    static void spriteBoxes(melonDS::NDS* nds, SpriteBox out[SpriteSlots]);
    // Emulator thread, once per frame (before touch input is applied).
    void frame(EmuInstance* inst, melonDS::NDS* nds, const std::string& romDir);
    // Emulator thread: +1 = show the bottom-screen overlay, -1 = hide it, 0 = no change.
    int takeOverlayRequest();

    // Any thread. For the OpenGL view, which caches the panel as a texture.
    bool isVisible();
    bool menuShown();           // a battle menu (Fight/moves/targets) is on the panel
    bool fullOverlay();
    bool selectionScreen();
    bool starterOpening();   // the starter's box opening (Bianca's animation, before the choice): tests
    bool turbo();   // a test battle is starting or being ended: run at full speed, no sound
    // the control port's `turbo` (the event editor skipping the introduction): full speed, no sound
    void setTurbo(bool on) { std::lock_guard<std::mutex> lock(mutex); controlTurbo = on; }
    // "You've beaten Duotone - for now!" (MenuBeaten.cpp, screen 95; tools/debug/beaten_for_now.py):
    // {"show": true} opens it now, {"cheren": true} marks Cheren beaten (his trainer flag) and
    // {"reset": true} clears variable 0x407A so the real trigger runs, {"auto": false} stops it
    QString beatenControl(const QJsonObject& c);
    // Bianca's lesson (BiancaLesson.h, MenuTierDeck.cpp screen 96; tools/debug/bianca_scene.py):
    // {"deck": true} opens the tier deck now, {"reset": true} clears variable 0x407B, {"arm": true}
    // arms the real trigger as if the lesson had started in this run, {"auto": false} stops it,
    // {"champion_any": true} makes any wild battle's appearance play the Champion show (tests)
    QString biancaControl(const QJsonObject& c);
    void setFieldPopups(bool on) { textUI.popups().setOn(on); }   // tests: Settings, Game "Duotone popups" for this run (not saved)
    // tests: the season card (PlaceBanner) for season 0-3 now (-1 closes it); hold = until A
    void forceSeasonCard(int season, bool hold) { std::lock_guard<std::mutex> lock(mutex); placeBanner.requestSeasonCard(season, hold); stateVersion++; }
    bool turboRequested() { std::lock_guard<std::mutex> lock(mutex); return controlTurbo; }
    // the remote control's walking (IronControl "go" / "pace" / "until"): the player on the map,
    // cheap enough to read every frame. zone -1 = not on the map (no player state).
    struct FieldInfo { bool field = false, battle = false, loaded = false, dialogue = false, fading = false; int zone = -1, x = 0, z = 0; };
    FieldInfo fieldInfo(melonDS::NDS* nds);
    // the analog stick / fast forward's movement (IronStick.h): 0 the map, free to walk (with the
    // player state), 1 a menu or anything else, 2 the D-pad as it is (stat training's games)
    struct MoveCtx { int context = 1; melonDS::u32 playerState = 0; };
    MoveCtx moveContext(melonDS::NDS* nds);
    // the on-screen DS controls are hidden and not hit-tested: a choice screen, or a list played
    // by touch (Test battles, the route Pokedex: drag to scroll, tap, Close)
    bool hidesControls();
    // Duotone portrait: where the touch screen overlay is in the window (empty when it isn't up);
    // the panel draws a frame round it, and a tap on its top band closes it
    void setTouchOverlay(const QRectF& r) { std::lock_guard<std::mutex> lock(mutex); if (r != touchOverlay) { touchOverlay = r; stateVersion++; } }
    // a tap nothing else took (not the panel, a control or the DS touch screen): A when a message
    // is waiting, so text moves on wherever the screen is touched
    bool tapAnywhere();   // a choice screen (starter, gift, boy / girl): the phone hides its controls         // stat training / route Pokedex open (played with the DS buttons)
    bool trainingOpen();        // stat training is open: it takes every touch (its own targets)
    void trainingTouch(const std::vector<std::pair<int, QPointF>>& points);   // fingers down
    melonDS::u32 version();     // changes whenever what the panel shows changes
    // The OpenGL view's cost of rebuilding the panel's picture (Screen.cpp drawScreenGL: a new
    // window-sized image cleared, painted, uploaded as a texture) on the emulator thread: summed
    // per part for state `overlay_ms` (card fqe2x193; IRON_PANEL_TIMING=1 also prints averages)
    void noteOverlay(double clearMs, double paintMs, double uploadMs, int w, int h);
    QJsonObject overlayTiming();
    // the field popups' animation ticks (part of version()) and where they paint (device pixels
    // of a w x h picture; empty = unknown): Screen.cpp repaints only that rect while nothing else
    // changed (TextUI::popupTicks)
    melonDS::u32 popupTicks() { return textUI.popupTicks(); }
    QRect popupRect(int w, int h) { return textUI.popupRect(w, h); }
    void noteOverlayPart(double ms, int w, int h);   // a partial rebuild's cost (state overlay_ms.part)

    // GUI thread (or the OpenGL render thread, into a QImage).
    void paint(QPainter& p, int winW, int winH);
    // Tests' screenshots (IronControl `screenshot`): paint into a picture of another size than the
    // window, with the DS top screen at `top` in that picture. Overlays that point at things in
    // the game picture (the co-op partner's name tag) use the top-screen transform; painting a
    // 1024 x 576 picture with the window's transform put the tag off the partner (2026-11-28).
    void paintAs(QPainter& p, int w, int h, const QTransform& top) { paintKeeping(p, w, h, &top, false); }
    // Tests' panel_shot: the overlays painted as a window of w x h would show them (its own layout,
    // the phone's cards), with the real window's tap areas, fades and size kept: before 2026-12-01
    // a panel_shot left its own sizes' tap areas behind (the Bag / Pokemon panels' parts, the HP
    // boxes, the window size the panels' taps are worked out from).
    void paintShot(QPainter& p, int w, int h) { paintKeeping(p, w, h, nullptr, true); }
    // tests: the battle screen's parts as the last paintShot drew them (name, rect in its window
    // units), for overlap checks at sizes other than the window's (control panel_shot answers it)
    QJsonArray shotParts();
    bool click(int x, int y);   // window coordinates; true if the panel used it
    // a button / menu row of an overlay is at (x, y): touches there go to click() before the
    // on-screen DS buttons (the message box doesn't count, so the D-pad still works under it)
    bool wantsPoint(int x, int y);
    // tests (control `panel` without `side: true`): the next Bag / Pokemon action opens the game's
    // own screens, not our panels, as before them (the test tools tap those screens)
    std::atomic<bool> gameScreensOnce{false};
    bool key(int digit);        // 1-4 pick the n-th button of the current mode
    // the pointer click() took: moved / lifted (window coordinates). A move button acts when
    // it's lifted; held down it shows the move's details instead. Grids scroll by dragging.
    void drag(int x, int y);
    void release(int x, int y);
    void wheel(int steps);      // mouse wheel: + = down
    bool typeKey(const QString& text, int qtKey);   // the name screen, the co-op room code
    // a frame capture (IronControl::Capture) finished: "Saved N frames" by the round button
    void noteFrames(bool ok, int frames, const std::string& dir);
    bool namingName(QString& name) { return textUI.namingName(name); }
    bool namingPhoneKeyboard() { return textUI.namingPhoneKeyboard(); }   // the name screen's keyboard key was pressed (Android)
    void namingPhoneKeyboardOff() { textUI.namingPhoneKeyboardOff(); }
    void namingPadTest(melonDS::u32 buttons) { textUI.namingPadTest(buttons); }   // tests (control port naming_pad)
    TextUI::KbInfo namingKeyboard() { return textUI.namingKeyboard(); }
    TextUI::IntroInfo introInfo() { return textUI.introInfo(); }
    void setKeyboardTop(int y) { textUI.setKeyboardTop(y); }
    // Emulator thread, after frame() and before the keys reach the DS: while the panel is up it
    // takes the D-pad (move the highlight), A (press it) and B (Back) out of `mask` (active low).
    void gamepad(melonDS::NDS* nds, melonDS::u32& mask);
    void watchMenuKey(melonDS::u32 mask);   // X to the game on the map: the field menu's band hidden at once
    void toggleTraining();      // GUI thread (T key): open / close the stat training overlay
    void toggleRouteDex();      // GUI thread (P key): open / close the route Pokedex
    void forgetPlace(const std::string& name);   // tests (control route_dex forget): never visited
    void openTownMap(bool fly = false);   // our Town Map over the map (MenuTownMap.cpp; fly = choosing where to fly); again closes it
    // any thread: into the dev room (enter) or back out (feature menu "Dev room", control dev_room)
#ifdef IRON_RELEASE
    void devRoom(bool) {}   // the player build has no dev rooms
#else
    void devRoom(bool enter) { coop.requestDevRoom(enter); }
#endif
    void jumpTo(const std::vector<melonDS::u16>& words) { coop.requestJump(words); }   // the event editor's "Jump here"
    void toggleMenu();          // GUI thread (M key): the X menu on the map (the fold), the round button's menu in battle
    void toggleTestBattles();   // GUI thread (B key): the "Test battles" list
    // Emulator thread: true once after "Touch screen" was picked in the feature menu
    bool takeTouchScreenToggle();
    // Emulator thread: true once when the touch screen should close by itself (an event, such
    // as saving, a menu or a conversation, has just ended and the player can move again)
    bool takeTouchScreenClose();


private:
    enum Mode { Hidden, Actions, Moves, Targets };
    struct Move { melonDS::u16 id = 0; melonDS::u8 pp = 0, maxPP = 0; bool locked = false; };   // locked: can't be picked this turn (co-op picker)
    struct Mon { bool valid = false; melonDS::u16 species = 0, hp = 0, maxHP = 0; melonDS::u8 level = 0, status = 0; melonDS::u16 nick[11] = {};
                 melonDS::u8 types[2] = {0xFF, 0xFF}; melonDS::u8 stages[7] = {6, 6, 6, 6, 6, 6, 6};   // battle types; Atk Def SpA SpD Spe Acc Eva, 6 = no change
                 melonDS::u8 id = 0xFF, rarity = 0;
                 melonDS::u32 ptr = 0; };   // ptr: its BattleMon (direct battle controls)   // its ID in the battle (BattleMon +0x19); Engine 9: 1 Trained .. 4 Legendary
    // Engine 7: one of our moves against one Pokemon on the field, from the engine (panel slot
    // order as State::targets). flags: 1 damage known, 2 the move reaches it, 4 the lowest roll
    // KOs, 8 the highest does, 16 fixed damage, 32 effectiveness known (eff4: x4 units, 16 = x4,
    // 0 = immune), 64 against its substitute (min / max % of the substitute's HP), 128 the lowest
    // roll breaks the substitute, 256 the highest does, 512 a status move its substitute stops,
    // 1024 a Mimikyu's Disguise takes the hit
    struct EngineCell { melonDS::s8 eff4 = -1; melonDS::u16 flags = 0; melonDS::u16 minPct10 = 0, maxPct10 = 0; };
    static constexpr melonDS::u16 CellSub = 64, CellBreaks = 128, CellCanBreak = 256, CellBlocked = 512, CellDisguise = 1024;
    static QString engineTag(const EngineCell& c);   // the words for a cell: "x2 31-37%", "breaks sub", "blocked" ...
    struct State
    {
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
        bool canShift = false;              // a triple's left / right Pokemon: the move list has Shift (to the centre)
        bool canMega = false;               // the move list has Mega: the engine runs the battle, the chooser holds its own
                                            // Mega Stone, isn't Mega yet, and no Mega Evolution was used this battle
        bool megaOn = false;                // Mega picked: it goes to the engine with the next move
        bool showMessage = false;           // the game's message box is up
        bool ballOut = false;               // a thrown Poke Ball is on the field (ballMessage): its OBJs shown
        bool engineEnding = false;          // a battle on the engine is in its closing (relay state Ending): the game waits for A / a touch
        bool battleLoaded = false;          // battle code loaded (also before the menu exists)
        int messageLen = 0;
        melonDS::u16 message[256];          // current battle message (game text units)
        int messagePrinted = -1;            // how much of it the game's printer has printed (the text speed); -1 all
        // each side's party balls (0 ours, 1 the foes'), party order: 0 no Pokemon, 1 able,
        // 2 fainted, 0x10 | status (1 PAR .. 5 PSN) able with a status condition
        melonDS::u8 balls[2][6] = {};
        // the Bag / Pokemon panels (wide battle screen): our party in the game's party order (the
        // order its party screen shows), and the battle's bag by the panel's categories (0 Poke
        // Balls, 1 HP / PP, 2 Status, 3 Battle Items) in the game's own order (the bag's)
        struct Card { bool valid = false, out = false; Mon m; };
        Card party[6];
        bool partyKnown = false, bagKnown = false;
        struct BagEntry { melonDS::u16 item = 0, count = 0; };
        BagEntry bag[4][60];
        melonDS::u8 bagCount[4] = {};
        int cursor = -1;                    // highlighted button: 0-5, CursorBack, -1 none
        bool field = false;                 // on a map outside battle: show the menu button
        bool subMenu = false;               // the game's Bag / Pokemon screen is up: draw nothing
        bool coopPick = false;              // not our battle: the co-op partner's, we pick our Pokemon's move
        bool vs = false;                    // Engine 5: a VS battle against the co-op partner (no Bag)
        bool waitingPartner = false;        // Engine 5: our game waits for the other player's (shown as the message)
        // Engine 7: the engine's numbers for this choice (battles on the engine; applyEngine)
        bool engine = false;
        EngineCell cells[4][6];             // move slot x panel target slot
        char fieldAll[96], fieldOurs[96], fieldTheirs[96];   // the field strip (UTF-8): weather / field, our side, theirs
        // direct battle controls (docs/BATTLE_PANEL_DIRECT.md): the game's question for this
        // Pokemon, from src/code/ai/direct.cpp's IRONDIRC mailbox; the panel answers it
        bool direct = false;
        bool canSwitch = true, canRun = true, struggle = false, canBall = false, bagReady = false;
        // Back on a later Pokemon's Fight / Bag / Pokemon / Run (a double / triple): the previous
        // Pokemon's choice taken back (direct.cpp's canBack, read with direct controls on or off:
        // the game's own Run button is Back there); pokeIdx = the game's procPokeIdx (-1 unknown)
        bool canBack = false;
        int pokeIdx = -1;
        int canBag = 1;                     // 0 no (Sky Drop...), 1 the panel's bag, 2 the game's own bag screen
        melonDS::u8 partyFlags[6] = {};     // battle order: bit 0 alive, 1 on the field, 2 called in this turn
        bool replace = false;               // a replacement (a faint, U-turn...): the Pokemon panel picks who comes in
        int replCount = 0, replPicked = 0;  // positions needing someone, picked so far
        struct DirBag { melonDS::u16 item = 0, count = 0; melonDS::u8 pocket = 0, use = 0, targets = 0; };
        DirBag dbag[64];                    // the game's battle bag with its verdicts (use bits, party members it helps)
        int dbagCount = 0;
        int etherMember = -1;               // an Ether's Pokemon: the move list picks the move it restores
    };
    // Engine 5: the partner's VS challenge on the field (Accept / Decline: a card at the top)
    QRect vsAcceptRect, vsDeclineRect;
    bool vsPromptShown = false;
    QString vsPromptText;
    QString sharedPartner;                  // the other player's name (cached for the battle's messages)
    void paintVsPrompt(QPainter& p, int winW, int winH);
    static constexpr int CursorBack = 6, CursorShift = 7, CursorMega = 8;   // (Mega: left of Shift / Back on the move list)
    static constexpr int Targets6 = 6;      // panel target slots (see State::targets)
    static constexpr int FoeCentre = 4, AllyCentre = 5;
    struct Step { int kind; melonDS::u32 handler, sub; int x, y; int timer; int tries = 0; };   // tap: handler / sub = the screen it was made on
    struct MoveInfo { std::string name; int type = 0; std::string target, category, desc; int power = 0, accuracy = 0, pp = 0, priority = 0; };

    // requests from the GUI (handled on the emulator thread)
    enum { ReqMove = 0, ReqTarget = 10, ReqAction = 20, ReqBack = 30, ReqShift = 40, ReqMega = 50 };

    void load(const std::string& path);
    bool locate(melonDS::NDS* nds);
    // direct battle controls (docs/BATTLE_PANEL_DIRECT.md): the game's mailbox (IRONDIRC,
    // src/code/ai/direct.cpp), found like IRONBATL (the live copy's frame counter moves); the
    // panel's own screens for this question (directMode), the answer waiting to be written
    // (emulator thread, after handle()); the Bag / Pokemon panels answer through it too
    melonDS::u32 dirMb = 0, dirMbFrames = 0;
    int dirMbStill = 0, dirMbScan = 0;
    std::vector<std::pair<melonDS::u32, melonDS::u32>> dirMbCands;
    bool directOn = true;                // the setting (Duotone.DirectBattle; IRON_NO_DIRECT=1 off)
    melonDS::u32 directAsk = 0, directSent = 0;
    Mode directMode = Actions;
    int directSlot = -1;                 // the move picked, while its target is chosen
    int directEtherItem = -1, directEtherMember = -1;   // an Ether: dbag index and party member, while its move is chosen
    struct { bool on = false; int kind = 0, slot = 0, target = 0, move = 0xFF; } directPending;
    // this turn's choices so far (the game's procPokeIdx, our position, Mega sent with it): Back
    // pops the last one and takes its Mega back from the engine (backAction)
    struct SentChoice { int pokeIdx, chooser; bool mega; };
    std::vector<SentChoice> sentThisTurn;
    void noteSent(bool mega);
    void backAction();
    int cursorChooser = -1;              // the chooser the highlight was set up for (Back: the earlier one again)
    melonDS::u32 replAskSeen = 0, replSent = 0;
    std::vector<int> replPicks;          // members picked for this replacement so far
    bool replPending = false, replOpened = false;
    melonDS::u8 directFieldPos[6] = {}, directFieldId[6] = {}; melonDS::u32 directFieldMon[6] = {}; int directFieldCount = 0;
    void readDirectMailbox(melonDS::NDS* nds);
    void directState(melonDS::NDS* nds, State& s);
    void directHandle(int request);
    bool directSide(int id);             // a Bag / Pokemon panel part in direct mode (true = taken)
    void directSend(int kind, int slot, int target, int move = 0xFF);
    int directPos(int panelSlot) const;  // a panel target's battle position (0xFF unknown)
    int directBagIndex(int item) const;  // the game's bag entry for an item (-1 none)
    bool directItemUsable(int item) const;   // the game says it would do something now
    bool directMonOk(int member) const;  // the Pokemon panel: may be picked now (switch / replacement / the item's target)
    void writeDirectAnswer(EmuInstance* inst, melonDS::NDS* nds);
    void readTargets(melonDS::NDS* nds, melonDS::u32 rec0, State& s);
    void readMon(melonDS::NDS* nds, melonDS::u32 recStart, Mon& m) const;
    // Engine 7: the engine's view of this choice (IronEngine::PanelJson), parsed when it changes
    std::string engineJson;
    QJsonObject engineDoc;
    void applyEngine(melonDS::NDS* nds, State& s);
    // Engine 9: rarities and shown affixes (IronEngine::AffixJson, read every few frames): the
    // tier word on the HP boxes and in the send-out messages ("A wild Gifted Lillipup appeared!")
    struct AffixInfo { int rarity = 0; melonDS::u16 species = 0; QString nickname; QStringList affixes; };
    std::map<int, AffixInfo> affixInfo;
    std::string affixJson;
    int affixRefresh = 0;
    void applyAffixes(melonDS::NDS* nds, State& s);
    // Engine 9: a tap on an HP box with a rarity (or L, walking the Pokemon with one) opens its
    // affix pop-up: the tier, and the affixes the player may see (ours all, a foe's once shown)
    std::vector<std::tuple<QRectF, int, bool>> hpBoxRects;   // window pixels, battle ID, ours
    int affixPopup = -1;                 // the battle ID whose pop-up shows (-1 none)
    bool affixPopupOurs = false;
    // on a phone, a pop-up too tall for the room above the HP boxes is a card in the middle of the
    // window (controls hidden; any tap closes it); its rect in window pixels
    bool affixPopupBig = false;
    QRectF affixPopupRect;               // the pop-up as last painted (window pixels; tests)
    QSize paintNow;                      // the size the running paint() lays out (a recording's or a shot's too)
    void holdTick();                     // a move pill held HoldMs: its details (version / paint / drag / release)
    QSize paintWin;                      // the window paint() last drew (the phone pop-up's card)
    melonDS::u32 affixPadLast = 0xFFF;
    // the summary opened with the touch screen overlay up: it slides away (the card is on the top
    // screen; the summary is played with buttons) and comes back when the summary closes
    bool touchOverlayUp = false, affixSummaryWas = false, affixReopenTouch = false;
public:
    static QString TierName(int rarity);             // "Trained" .. "Legendary" ("" = plain)
    static QColor TierColor(int rarity);             // the Duotone palette: Green, Blue, Pink, Amber
private:
    QString engineRanges(int slot) const;           // the move list's line: each target's range
    void allowTargets(State& s) const;
    void allowTargetsTriple(State& s, const std::string& kind) const;
    static int panelColumn(int i);       // a panel target slot's column on the field: 0 left, 1 centre, 2 right
    int tripleChooser(melonDS::NDS* nds, int byte, bool settled, const std::function<bool(melonDS::u32)>& alive);
    void faintSwitch(melonDS::NDS* nds, bool found, const State& s);
    void readNickname(melonDS::NDS* nds, melonDS::u32 recStart, melonDS::u16 out[11]) const;
    QString displayName(melonDS::u16 species, const melonDS::u16* nick) const;
    void handle(int request);
    void queueTap(const int* xy);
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
    void paintBattleWide(QPainter& p, int winW, int winH);
    // one HP box (wide): name, level, tier word, status, HP bar (+ the chosen move's damage range
    // flashing on it), our HP in numbers, stat stage chips; `target` = a target screen's box
    // (taller: effectiveness and range), glow = can be picked
    struct HitInfo { bool shown = false; QString eff, pct; QColor effCol; qreal lo = 0, hi = 0; bool range = false; };
    HitInfo hitInfo(int slot, int target) const;   // move slot x panel target slot: what the panel may show
    void paintWideBox(QPainter& p, const Dock& d, const QRectF& r, int t, bool ours, int mode);
    void paintBalls(QPainter& p, const Dock& d, const QRectF& row, int side);
    QString messageText(bool whole = false) const { return MessageTextOf(state, whole); }   // the battle message as plain text (as printed so far; whole: all of it)
    static QString MessageTextOf(const State& st, bool whole);
    // the wide screen's fades (GUI thread): the message box (0 hidden .. 1 shown, with the text it
    // last showed) and the action buttons (dimmed to 0.25 while a message is up)
    qreal msgAlpha = 0, btnAlpha = 1;
    bool msgFading = false;
    QString msgText;
    QElapsedTimer msgClock;
    std::chrono::steady_clock::time_point msgSeen;
    // A Poke Ball out (2026-12-03, the lead: "the Pokemon on the floor after the throwing animation
    // goes away"): the thrown ball lands and shakes on the foe's platform at the middle of the
    // zoomed picture, right where the message box sits (bottom left, to 584 from the right edge),
    // so while "<player> used the <ball>." or "Gotcha! ..." is up the box moves to the top left
    // (msgTop eases 0 bottom .. 1 top). Ball names = the I lines' battle pocket 1 (Poke Balls).
    qreal msgTop = 0;
    std::vector<QString> ballNames;
    bool ballMessage(const QString& text) const;
    bool flashOn = false;                // a damage range flashes on an HP bar (keep redrawing)
    // --- the Bag / Pokemon panels (2026-12-01, the user's BagCats / BagItems / PartyPanel /
    // PartyPicked): a dark panel slides in from the right over the battle; the player's colour
    // (Nate blue, Rosa pink) for its outline, title, top line, the picked one and the main button.
    // They drive the game's own Bag / Pokemon screens underneath with taps (`drive`), which stay
    // hidden: the game's own rules decide (an item it refuses, a Pokemon that can't come in).
    int sidePanel = 0;                   // 0 none, 1 Bag, 2 Pokemon
    int sideCat = -1, sidePage = 0, sideItem = -1, sideMon = -1, sideCursor = -1;
    int sideUseItem = 0;                 // an item picked that goes on a party member: the Pokemon panel asks which
    qint64 sideOpenMs = 0;
    bool sidePadUsed = false;            // the controller moved on this panel: show its highlight
    bool lastInputPad = false;           // the last battle input was the controller (a press), not a tap: a panel it opens shows its highlight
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
    struct ItemB { QString name, desc; int bits = 0; };   // battle bag pockets: 1 balls, 2 battle items, 4 HP / PP, 8 status
    std::map<int, ItemB> itemB;
    std::map<int, QImage> itemIconCache, monIconCache;
    std::string dataDir;                 // the ROM's folder (item_icons/, icons/)
    struct Drive { int kind = 0, x = 0, y = 0, n = 0, timer = 0, tries = 0; };   // 0 tap, 1 wait n frames, 2 wait for the Bag / party screen, 3 show the game's screen, 4 done
    std::deque<Drive> drive;
    bool driveHidden = false;            // the game's Bag / party screen is being driven underneath (our panel stays)
    void paintSidePanel(QPainter& p, const Dock& d);
    void sideAction(int id);
    void sideOpen(int which);
    void runDrive(EmuInstance* inst, melonDS::NDS* nds, const State& s);
    void sidePad(melonDS::u32 pressed);
    const QImage& itemIcon(int id);
    const QImage& monIcon(int species);
    int lastMoveRow = 0;                 // (wide moves: Left from Mega goes back to this row)
    bool padUsed = false;                // the D-pad moved the highlight on this screen (moves: show its details)
    bool targetsByCircle = false;        // Settings, Game "Targets next to the circle" (Duotone.TargetsByCircle)
    bool actionOff(int i) const   // an action button greyed: a VS battle's Bag; direct controls: the game says no
    { return (state.vs && i == 1) || (i == 3 && state.canBack)   // (Back takes Run's place: the game runs only from the first)
             || (state.direct && ((i == 1 && !state.canBag) || (i == 2 && !state.canSwitch) || (i == 3 && !state.canRun))); }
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
    qint64 ffHintUntil = 0;              // "The room's host decides" shown until (ms)
    qint64 selBumpAt = 0;                // (the animated selection: the last redraw asked for, ms)
    bool hitFF(int x, int y) const;
    void paintFF(QPainter& p, QPointF c, qreal r, qreal k, qreal alpha);
    // --- the level-up card (2026-12-02, the lead: our own panel instead of the game's stats box).
    // Our party's levels and stats are read every battle frame (each party Pokemon's 220-byte
    // record: the stats part, PID-keyed); a level that went up queues one card (from, to, the six
    // stats before / after). The game's own box (the client's level-up step, a BG window at the top
    // right of the top screen) is found by its tiles in that BG's map (lvBoxBg), hidden there
    // (HideRects) and followed: its first page = the gains, a change of its picture = the totals,
    // closed = the card slides away and the next one comes. Exp. Share's and a double's second
    // Pokemon queue cards of their own.
    struct LvUp { melonDS::u16 species = 0; melonDS::u16 nick[11] = {}; int from = 0, to = 0; int before[6] = {}, after[6] = {}; };
    struct LvSeen { int level = 0; int st[6] = {}; };
    std::map<melonDS::u32, LvSeen> lvSeen;   // party record address -> the level / stats last read
    std::map<melonDS::u32, LvSeen> lvRead;   // (the previous frame's reading: two must agree)
    std::deque<LvUp> lvQueue;
    LvUp lvCard;                         // the card shown (or sliding away)
    int lvPage = 0;                      // 0 none, 1 gains, 2 new totals
    bool lvBoxOpen = false;
    int lvBoxBg = -1;                    // the BG the game's box is on (-1 not found)
    melonDS::u32 lvBoxHash = 0;
    int lvBgTiles[4] = {};
    melonDS::u32 lvDbg[4] = {};        // (tests: the top engine's DISPCNT, BG1-3 CNT)               // (tests: tiles in the box's place per BG)
    qreal lvShownT = 0;                  // the card's slide 0 .. 1 (GUI thread)
    QElapsedTimer lvClock;
    void readLevelUps(melonDS::NDS* nds, const State& s);
    void paintLevelUp(QPainter& p, const QRectF& above, qreal k, bool upright);
    const PanelStyle::PlayerTheme& theme() const { return PanelStyle::ThemeFor(playerSex); }
    // tests: every part of the battle screen as painted (name, rect in window pixels)
    std::vector<std::pair<QString, QRectF>> drawnParts, shotPartsKept;
    void drawnPart(const char* name, const QRectF& r) { if (!paintingAs && !r.isEmpty()) drawnParts.push_back({QString(name), r}); }
    QRectF wideTextRect;                 // the text box painted over our HP boxes' side (a message, a held move, the target hint)
    qreal hsShown = 0;                   // the HP boxes' size as painted (eased toward dockWide's)
    QElapsedTimer hsClock;
    int hpBoxSize = 0;                   // Settings, Game "HP box size" (Duotone.HpBoxSize): 0 Auto, 1 Small, 2 Normal, 3 Large, 4 Extra large
    qreal hpScaleWanted() const;         // the setting's scale (Auto: from the screen's physical size)
    qreal touchSlop() const;
    int nearBattleButton(int x, int y) const;   // the battle button a tap means: 0-5 grid / targets, 10 Back, 11 Shift, 12 Mega, -1 none
    bool hitButton(int i, int x, int y) const            // a button's tap area: its shape (wide) or its rect
    { return buttonShapes[i].isEmpty() ? buttonRects[i].contains(x, y) : buttonShapes[i].contains(QPointF(x, y)); }
    bool hitBack(int x, int y) const { return backShape.isEmpty() ? backRect.contains(x, y) : backShape.contains(QPointF(x, y)); }
    bool hitShift(int x, int y) const { return shiftShape.isEmpty() ? shiftRect.contains(x, y) : shiftShape.contains(QPointF(x, y)); }
    bool hitMega(int x, int y) const { return megaShape.isEmpty() ? megaRect.contains(x, y) : megaShape.contains(QPointF(x, y)); }
    void paintFieldStrip(QPainter& p, const Dock& d);   // Engine 7: weather, field, each side's effects
    // a battle together's start: its intro takes ~20 s and a link battle takes no A, so a card in
    // the middle of the screen says it's starting, with a bar, until the first menu
    bool loadingShown = false, loadingDone = false;
    melonDS::u64 loadingStart = 0;
    int loadingStep = -1;                // the bar's drawn position (0-200), to redraw only when it moves
    QString loadingPartner;
    void paintLoading(QPainter& p, const QRectF& area);
    Dock dock(int winW, int winH) const;
    void paintMessage(QPainter& p, const QRect& r, const Dock& d);
    void paintHPBoxes(QPainter& p, const Dock& d);
    void paintAffixPopup(QPainter& p, const Dock& d);   // Engine 9: the HP box's affix pop-up
    void paintMenu(QPainter& p, int winW, int winH);
    void paintBattle(QPainter& p, int winW, int winH);
    void paintMoveInfo(QPainter& p, const QRect& area, int slot, int bh);

    // a move button held down: its details (power, accuracy, ... description) are shown
    int movePress = -1;                  // button pressed (-1 none)
    bool moveInfoShown = false;
    std::chrono::steady_clock::time_point movePressAt;
    static constexpr int HoldMs = 380;
    int tapA = 0;                        // frames left of an A press (a tap on the battle screen)
    // a tap made on a battle message (pressTapA): A only while that message is still up, never
    // on the action menu that replaces it (2026-12-03: a tap through a battle's last message
    // landed on the new menu as Fight); onMessage false = A whatever shows (the engine's closing)
    bool tapAOnMessage = false;
    melonDS::u32 tapAMsg = 0;            // the message's hash when tapped (MessageHash)
    void pressTapA(bool onMessage);      // (the mutex held)
    int sinceMessage = 1 << 20;          // emulated frames since a battle message was up (panel hidden)
    std::chrono::steady_clock::time_point msgTapAt;   // the last tap taken as A on a message
    // a tap on the action menu this soon after a message, while tapping through messages (the
    // last message tap < TapStreakMs ago): meant for the message, not for Fight
    static constexpr int TapAfterMessageFrames = 12;   // (~0.2 s)
    static constexpr int TapStreakMs = 700;
    static melonDS::u32 MessageHash(const State& s);
    QPoint battleOff;                    // where the battle UI was painted (safe area offset)

    // feature menu: a round button bottom-right of the overworld screen
    bool menuOpen = false, touchToggleReq = false, touchCloseReq = false;
    bool eventSeen = false;              // a field event ran since the touch screen last closed
    bool shopTalk = false;               // a shop's talk: our shop page up, latched until the clerk's script ends (TextUI::setShopTalk)
    bool fieldEventNow = true;           // a field event runs now (or not on the map): IronStick's context
    int eventIdleFrames = 0;
    // video settings overlay (feature menu): renderer, internal resolution, polygon splitting,
    // VSync (PC); changes apply at once through MainWindow::onUpdateVideoSettings
    // "Test battles" (feature menu, or the B key): a wild battle against each Gen 6 Pokemon with
    // sprites of ours (650-721 in src/narc/a/0/0/4) and each form ("F" lines of battle_data.tsv),
    // ticked off and sent to the bottom once battled both ways (Fight and As mine); ticks in <ROM dir>/test_battles.txt
    bool testOpen = false;
    int testCursor = 0, testFirst = 0;   // testFirst: unused (kept for the control port's reset)
    QRect testClose;
    QPoint routeDexOff;
    QRectF touchOverlay;            // the touch screen in portrait (setTouchOverlay)
    QRectF touchOverlayBand() const;   // its top band (tap: close)
    void paintTouchFrame(QPainter& p);             // where the route Pokedex is painted (its touches are shifted by it)
    // problem chips per row (tap or Left/Right + A toggles; column 0 = fight), saved as words
    static constexpr int TestProblems = 8;
    static const char* const TestProblemNames[TestProblems];   // shown
    static const char* const TestProblemWords[TestProblems];   // in test_battles.txt
    int testCol = 0;
    // the rows painted last (GUI thread): where each one's fight button and chips are, for taps;
    // the list scrolls in pixels (drag, wheel; the D-pad keeps its row in view)
    struct TestRowRects { int index = -1; QRect name, mine; QRect chips[2 * TestProblems]; };   // chips: front, then back
    // columns of a row for the D-pad: 0 Fight, 1 As mine, 2.. the problem chips
    static constexpr int TestCols = TestProblems + 2;
    std::vector<TestRowRects> testDrawn;
    QRect testBody;                 // the list's area (rows are clipped to it)
    qreal testScroll = 0, testMaxScroll = 0, testPitch = 1;
    int testShownCursor = -1;       // the cursor last scrolled into view
    // a touch on the list: decided when lifted (a tap acts, a drag scrolls)
    struct TestPress
    {
        bool on = false, dragged = false, stoppedFling = false, bar = false;   // bar: on the slider
        std::chrono::steady_clock::time_point at;                            // when it went down (a hold: >= 450 ms)
        QPoint start;
        qreal startScroll = 0;
        std::vector<std::pair<std::chrono::steady_clock::time_point, qreal>> samples;   // the finger's recent y
    } testPress;
    qreal testFlingV = 0;                                   // a flick's roll, scroll pixels a second
    std::chrono::steady_clock::time_point testFlingAt;
    void stepTestFling();
    QRect testBar;                  // the slider's track (right of the rows)
    qreal testThumbH = 1;
    void testScrollToBar(int y);
    void reopenTestList();
    void testTap(int x, int y, bool held = false);
    // one button per Pokemon (user, 2026-11-26): a press starts the test it still needs (Fight
    // first, then As mine), a hold fights it again; with both done a press asks which (testChoose)
    void testAct(int index, bool held);
    int testChoose = -1;            // the Pokemon the "which test?" chooser is open for (-1: none)
    int testChooseSel = 0;          // its highlighted button: 0 Fight, 1 As mine
    QRect testChooseFight, testChooseMine, testChooseBox;
    int testView = 0;               // 0 Battle (Fight, As mine), 1 Problems (the chips)
    // the last test (the header's Again button) and the list coming back after a test battle
    int testLastSpecies = -1, testLastForm = 0;
    bool testLastMine = false;
    bool testFightingMine = false;   // the test battle on now is "As mine" (its back is on the screen)
    QRect testAgain;
    int testReopenIn = 0;
    QRect testTabs[2];
    // in a test battle: the problem chips and End test at the top left (paintTestQuick)
    QRect testQuickChips[TestProblems], testQuickEnd;
    void paintTestQuick(QPainter& p, const QRectF& safe);
    // upright: the problems panel is a drawer from the top edge, opened / closed by its knob
    bool testDrawerOpen = false, testDrawerMoving = false;
    QElapsedTimer testDrawerClock;
    QRect testDrawerKnob;
    void paintBattleBackdrop(QPainter& p, const QRectF& r);   // upright battles: the battle area
    bool battleUpright = false;     // the window is upright (portrait): set by paint, read by dock
    qreal battleRegionTop = -1;     // upright battle: where the battle panel starts (else -1)
    void paintTestNotch(QPainter& p, const QRectF& full);   // upright test battles: the problems notch
    // a Pokemon or one of its forms (form > 0: test_battles.txt says "<species>/<form>"); done = a
    // battle against it has happened (it sorts to the bottom of the list); still = which sides are
    // still pictures with idle motion ("P" lines of battle_data.tsv: 1 front, 2 back, 3 both)
    // front / back: its Fight test (front sprite) / As mine test (back sprite) has been battled;
    // done = both (only then is it ticked off and sent to the bottom; one of them = cyan)
    struct TestMon { int species = 0; int form = 0; bool done = false, front = false, back = false; unsigned problems = 0; std::string label; int still = 0; };
    std::map<std::pair<int, int>, int> testStills;
    std::vector<TestMon> testMons;
    std::vector<TestMon> testForms;      // forms with sprites of ours ("F" lines in battle_data.tsv)
    int testFightingForm = 0;
    std::string testDir, testFile;
    int testFighting = 0;                // species of the test battle asked for (0 none)
    bool testSeenBattle = false, testWon = false;
    void loadTestMons();
    void sortTestMons();
    void saveTestMons();
    // mine: the tested Pokemon is our lead (its back sprite) against a wild Caterpie
    void startTestBattle(int i, bool mine = false);
    // test battles go fast: from the request until the battle's menu is ready (testTurbo), and
    // while "End test battle" runs from it and presses through the messages (testEnding), the
    // emulator runs flat out with the sound off (turbo(), read by EmuThread every frame)
    bool testTurbo = false, testEnding = false;
    int testTurboFrames = 0;
    void endTestBattle();
    // "As mine": the request waits for the next frame on the map (our real lead is copied from
    // RAM first: the game writes the battle's party back over ours, so it's put back afterwards)
    melonDS::u16 testMineReq = 0;
    bool testLeadSaved = false;
    int testLeadRestoreIn = 0;
    melonDS::u8 testLead[220] = {};
    melonDS::u32 testPartyCount = 0, testPartyPids[6] = {};   // to recognise our party's copies
    void paintTestBattles(QPainter& p, int winW, int winH);
    bool settingsOpen = false;
    int settingsCursor = 0;
    QRect settingsRows[8], settingsClose;
    // Settings → Video: the "Battle effects" row (after VSync on the PC; Android has no VSync row)
#ifdef __ANDROID__
    static constexpr int FxRow = 4;
#else
    static constexpr int FxRow = 5;
#endif
    static constexpr int SettingsTabs = 5;
    int settingsTab = 0;            // 0 Audio, 1 Video, 2 Game, 3 Controls, 4 More
#ifdef IRON_RELEASE
    static constexpr int MoreRows = 3;   // More: Debug report, Save battle log, Credits
#else
    static constexpr int MoreRows = 6;   // + Test battles, Dev room, Capture frames (developers)
#endif
    QRect settingsTabs[SettingsTabs];
    EmuInstance* inst = nullptr;
    int settingRowCount() const;
    void changeSetting(int row, int dir);   // dir -1 / +1 (toggles flip either way)
    void paintSettings(QPainter& p, int winW, int winH);
    // (MenuBattleLog, Engine 11: the last engine battles saved on their own: battle-N.json, `make replay`)
    static constexpr int MenuItems = 10, MenuDevRoom = 5, MenuTestBattles = 6, MenuDebugReport = 7, MenuBattleLog = 8, MenuCapture = 9;
    // the dev rooms (src/events/dev_room.py ROOMS, src/code/coop/devroom.cpp DevZones): in one of
    // them the menu says "Leave dev room"
    static bool isDevRoomZone(int zone) { return zone == 4 || zone == 215 || (zone >= 217 && zone <= 219); }
    QRect menuButtonRect, menuItemRects[MenuItems];
    // The menu on a phone (PhoneLayout(): Android, or IRON_PHONE_LAYOUT on a PC), 2026-11-28: the
    // PC's column of rows ran off the top of a phone's screen (9 rows of 0.085 h above the button,
    // the first ones off the top) and over the controls column, so there it's a centred card
    // (PhoneCard) of big tiles with a Close button; the on-screen controls are hidden while it's
    // open (hidesControls). A touch is decided when lifted (a tap acts, a drag scrolls the tiles
    // when they don't fit, a flick rolls on); the controller walks the tiles (D-pad, A picks,
    // B closes). Painted by paintMenuPhone.
    void paintMenuPhone(QPainter& p, int winW, int winH);
    void menuActivate(int i);            // what a menu item does (both layouts; mutex held)
    void openXMenu();                    // the game's X menu (ours over it) from the round button / M (mutex held)
    int xPressFrames = 0;                // openXMenu(): frames the DS X is still held (gamepad)
    void menuTap(int x, int y);          // a phone menu tap, lifted (mutex held)
    void setMenuOpen(bool open);         // opens / closes it (resets the phone page's scroll, cursor)
    int menuFirst() const;               // the first item shown (in battle only the last ones)
    int menuItem(int k) const;           // the k-th item shown (-1 past the end; IRON_RELEASE hides dev items)
    int menuCount() const;               // how many are shown
    static bool menuDevItem(int i);      // a developer's item (hidden in the player build)
    void stepMenuFling();
    int menuCursor = 0;                  // phone page: the item the controller is on
    int menuCols = 3;                    // phone page: tiles across (the D-pad's grid)
    QRect menuCard, menuBody, menuCloseRect;
    TestPress menuPress;                 // a touch on the phone page (as the test list's)
    qreal menuScroll = 0, menuMaxScroll = 0, menuFlingV = 0, menuPitch = 1;
    std::chrono::steady_clock::time_point menuFlingAt;
    // debug report (F11, the feature menu; in battle the round button has only this item, since a
    // phone has no F11): saved with what the panel reads, then "Report saved" by the button
    void saveReport(const char* why);    // (mutex held)
    void saveBattleLog();
    qint64 reportNoteUntil = 0;          // ms since epoch; 0 = no note
    bool reportNoteOk = false;
    QString reportNoteText;              // what the note says
    void captureFrames();                // F10 / "Capture frames": IronControl::Capture (mutex held)

    std::mutex mutex;
    State state;                         // snapshot for the GUI
    std::deque<Step> script;             // pending touches (emulator thread)
    std::deque<int> requests;
    int requestHeld = 0;                 // frames requests have waited for the last tap to finish
    QRect buttonRects[6], backRect, shiftRect, megaRect;
    QPainterPath buttonShapes[6], backShape, shiftShape, megaShape;   // wide: the buttons as drawn (window pixels; else empty)

    bool loaded = false;
    std::string fontDir;                 // Duotone assets/ (the pixel font)
    std::string typeIconDir;             // build/type_icons: the game's type / category icons (make build)
    std::map<std::string, QImage> typeIcons;   // painting thread: loaded on first use
    const QImage& typeIcon(const std::string& name);
    // the move description scrolls sideways (a ticker) when it doesn't fit: painting thread
    int tickerMove = -1;                 // the move id it's scrolling for (restarts on a change)
    std::chrono::steady_clock::time_point tickerStart;
    bool tickerRunning = false;          // version() keeps changing while it scrolls
    melonDS::u16 chosenMove = 0;         // last move picked through the panel (for its targets)
    std::map<int, std::pair<int, int>> speciesTypes;   // battle_data.tsv Y lines
    std::vector<std::vector<int>> typeChart;           // C lines: [attacking][defending], 0/2/4/8 (x4 = x1)
    int effectiveness(int moveType, const Mon& target) const;   // x4 units: 0, 1 (1/4), 2, 4, 8, 16; -1 unknown
    std::map<int, MoveInfo> moveInfo;
    std::map<int, std::pair<int, int>> megaStones;   // Mega Stone item -> (species, Mega form) (G lines)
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
    // The rarity flashes (IronFx::StartRarity, shaders/rarity_flash.glsl; docs/BATTLE_ENGINE.md
    // "Rarity flashes"): a Pokemon newly on the field (its record new at that place) waits until
    // a send-out message names it ("A wild Gifted Lillipup appeared!", "Cheren sent out ...",
    // "Go! ..."), then its tier's flash starts when its sprite is first drawn (spriteBoxes;
    // at most RareSendWait frames later) and follows the sprite, a wild one at once (it's on screen already),
    // Champion and Legendary with their sound.
    void rarityFxWatch(melonDS::NDS* nds, const State& s);
    struct RareSeen { melonDS::u32 rec = 0; int age = 0; bool pending = false; };
    // the field places the flashes watch: up to 3 a side (a triple), each with its side and its
    // rank from the left as we see it (0 left / alone, 1 right in a double, 1 centre / 2 right in a
    // triple); n = how many places that side has
    struct RarePlace { melonDS::u32 rec = 0; int side = 0, lr = 0, n = 1; };
    static constexpr int RarePlaces = 6;
    int rarePlaces(melonDS::NDS* nds, RarePlace out[RarePlaces]) const;   // how many (0 = not here)
    RareSeen rareSeen[RarePlaces];
    struct RareDue { int frames = 0, tier = 0, side = 0, slot = 0, lr = 0, n = 1; bool single = true, ours = false, wild = false; int since = 0; };
    std::vector<RareDue> rareDue;
    struct RareTrack { int id = 0, sprite = 0; };   // an effect playing on a sprite slot
    std::vector<RareTrack> rareTrack;
    int rareClock = 0;                   // frames (rarityFxWatch calls) in this battle
    bool rareSlotOn[SpriteSlots] = {};   // each sprite slot drawn last frame
    int rareSlotBorn[SpriteSlots] = {};  // when it was first drawn (rareClock)
    bool rareWasLoaded = false;
    std::atomic<int> rareSoundReq{0};    // a tier's sound for the next frame (the control port's `fx`)
    void rarityFxPlaySound(melonDS::NDS* nds, int tier);
    // Sprite credits (SpriteCredits.h; the lead, 2026-12-02): hold a battle sprite while choosing
    // and a card says who made it (front for a foe, back for ours). creditSprites = the field
    // Pokemon's sprites this frame (DS pixels of the top screen: spriteBoxes), each with what it
    // shows; spriteHold = the touch held on one (the card shows after SpriteCredits::HoldMs).
    struct CreditSprite { QRectF ds; int species = 0, form = 0; bool shiny = false, ours = false; };
    std::vector<CreditSprite> creditSprites;
    void readCreditSprites(melonDS::NDS* nds, const State& s, std::vector<CreditSprite>& out);
    struct SpriteHold { bool on = false, shown = false; std::chrono::steady_clock::time_point at; CreditSprite who; };
    SpriteHold spriteHold;
    bool creditsOpen = false;            // Settings, More -> Credits: the page (SpriteCredits::PaintPage)
    // "You've beaten Duotone - for now!" (screen 95): once per save after Cheren (BattlePanel.cpp beatenForNow)
    void beatenForNow(melonDS::NDS* nds);
    // Bianca's lesson: the Champion Purrloin of her demo (BiancaLesson.h) and the tier deck after it
    ChampionDemo champDemo;
    void champDemoFrame(melonDS::NDS* nds, State& s);
    void biancaDeck(melonDS::NDS* nds);
    struct BiancaDeck
    {
        bool autoOn = true, armed = false;
        bool wantShow = false, wantReset = false;
        int idle = 0, lesson = -1, var = -1, opened = 0;   // story vars 16547 (her lesson: 1 = done) and 0x407B (shown)
        QString last = "none";
    } deck;
    struct Beaten
    {
        bool autoOn = true;              // the real trigger (off: tests / IRON_NO_BEATEN=1)
        bool wantShow = false, wantCheren = false, wantReset = false;   // control requests (emulator thread does them)
        int idle = 0;                    // frames the field has been free with the screen due
        bool cheren = false;             // his trainer flag (0x5F0 + 156 / + 764) is set
        int var = -1;                    // story variable 0x407A as last read (-1: not read)
        int opened = 0;                  // times it opened in this run
        QString last = "none";
    } beaten;
    int creditsWant = 0;                 // (frames left) the Credits & licences page (menu screen 51) waits for the game's menu to close
    qreal creditsScroll = 0, creditsMax = 0;
    struct { bool on = false; qreal y0 = 0, scroll0 = 0; } creditsPress;
    QRect creditsBack;                   // the page's Back button (window)
    qreal creditsPitch = 100;            // a wheel step / the D-pad's speed (from the page's height)
    bool rosaSave = false;               // the save's player is Rosa (the credit cards' colours)
    std::string creditsRomDir;           // (battle_data.tsv's folder, for the page's data)
    bool megaUsed = false;               // our side Mega Evolved this battle (once per battle)
    bool megaOn = false;                 // the Mega button is on (sent with the next move picked)
    std::map<int, std::string> speciesNames;
    std::map<int, QString> abilityNames;   // K lines (battle_data.tsv): the ability tabs' names
    // --- the ability tabs (2026-12-03, the lead: the game's own "X's Ability" pop-up replaced).
    // The game draws its pop-up on the top screen's BG2 (ours: map rows 14-17, slid in by BG2HOFS
    // 144 -> 0) and BG3 (the foe's: rows 6-9, BG3HOFS 368 -> 0), nothing else on those layers in a
    // battle (found 2026-12-03 in a test window, control gpu2d's scroll / used). On the engine both
    // layers are hidden and ours is drawn: shown while the game's tab is on screen. Which Pokemon:
    // the IDs of the 0x57 AbilityPopupIn commands in the queues the emulator hands the game
    // (IronEngine::TakeAbilityPopups), taken in order per side as the game's tabs come up.
    struct AbilityTab { int side = 0; QString who, ability; qint64 inMs = 0, outMs = 0; qreal lift = 0; };   // lift: ours, its top in canvas units above the bottom edge (only rises while up)
    std::vector<AbilityTab> abilityTabs;   // shown or sliding (mutex)
    std::deque<unsigned char> popupQueue;  // 0x57 IDs not shown yet
    bool gameTabUp[2] = {};                // the game's tab on screen last frame (0 ours, 1 the foe's)
    void watchAbilityTabs(melonDS::NDS* nds, const State& s);
    void paintAbilityTabs(QPainter& p, const Dock& d, qreal hs, qreal ourBottom);
    bool wideAnim = false;                 // an ability tab is moving: keep redrawing
    // Tests (control ability_tab {show, hold}): abShow >= 0 = every tab drawn that far in (0..1:
    // stills of the slide), abHold = tabs stay until the battle ends (also IRON_ABILITY_HOLD=1)
    qreal abShow = -1;
    bool abHold = false;
public:
    void setAbilityTab(qreal show, int hold) { std::lock_guard<std::mutex> lock(mutex); abShow = show; if (hold >= 0) abHold = hold; stateVersion++; }
private:
    bool abilityTabsOn = false;            // this battle's tabs are ours (an engine battle): the game's layers hidden

    melonDS::u32 slot = 0;               // address of the UI handler pointer
    melonDS::u32 rec0 = 0;               // our first battle Pokemon record (species field)
    melonDS::u32 ourActive[3] = {};      // our Pokemon on the field by chooser position (record starts):
                                         // 0 left, 1 right, 2 centre (a triple)
    bool tripleBattle = false;           // three Pokemon per side (readTargets)
    int overlayWait = 0;                 // frames waited for that screen to open
    melonDS::u32 overlayScreen = 0;      // handler of the Bag / Pokemon screen the panel opened
    melonDS::u32 ourParty = 0;           // PokeCon's BattleParty of ours (0 = unknown)
    bool singleBattle = false;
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
    bool tagLayout = false;              // a tag / link battle: tagSelf = our own target slot, the other ally slot the partner's
    int tagSelf = 2;
    bool subMenuUp = false;              // emulator thread: see frame()
    int faintStable = 0;                 // frames the battle message hasn't changed
    melonDS::u32 faintMsgHash = 0;
    // The battle code's mailbox ("IRONBATL", src/code/ai/vgc_ai.cpp): the PokeCon and our own
    // trainer's client slot, exact in any battle (four trainers in a tag or link battle, and on
    // either game of a link battle); the RAM guesses below are the fallback
    melonDS::u32 btlMb = 0, btlMbFrames = 0;
    int btlMbStill = 0, btlMbScan = 0;
    std::vector<std::pair<melonDS::u32, melonDS::u32>> btlMbCandidates;
    melonDS::u32 mbPokeCon = 0;
    bool engineMons = false;   // a battle on the engine: field Pokemon from the relay's clients' PokeCon (readEngineMons)
    void readEngineMons(melonDS::NDS* nds);
    int mbMyClient = 0, mbStyle = 1;
    void readBattleMailbox(melonDS::NDS* nds);
    melonDS::u32 mailboxFront(melonDS::NDS* nds, int client, int k) const;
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
    melonDS::u32 stateVersion = 1;
    bool overlayShownByPanel = false;
    bool pselBottom = false;             // showing the bottom screen for Bianca's starter scene
    bool pselWide = false;               // ... stretched to 16:9
    // the title screen: the window shows its bottom screen (Black Kyurem, 3D) stretched to 16:9,
    // with the logo (assets/logos) top right and "PRESS START" drawn over it
    bool titleBottom = false;
    bool titleScreen(melonDS::NDS* nds) const;
public:
    bool screenLocked() { std::lock_guard<std::mutex> lock(mutex); return titleBottom; }   // the title screen: no screen switching
    // the window's screen layout: DS top-screen pixels -> window coordinates (GUI thread)
    // Engine 9: the window shows the top screen alone (the summary / party affix screens draw only then)
    // `on` = the top screen shows with no touch screen overlay over it (`overlay` = one is up), at `top`
    // (window pixels)
    // Engine 9: the party plates' tier words over a picture of the touch screen at `r` (the recorder)
    void paintBottomAs(QPainter& p, const QRectF& r) { std::lock_guard<std::mutex> lock(mutex); if (!state.inBattle) affixScreens.paintPlates(p, r); }
    void setTopOnly(bool on, bool overlay, const QRectF& top, const QRectF& bottom)
    {
        std::lock_guard<std::mutex> lock(mutex);
        const bool was = affixScreens.shown();
        affixScreens.setTopOnly(on, top, bottom);
        touchOverlayUp = overlay;
        if (was != affixScreens.shown()) stateVersion++;
    }
    void setTopScreen(const QTransform& t, bool shown) { std::lock_guard<std::mutex> lock(mutex); topScreen = t; topScreenShown = shown; menus.setTopScreen(t, shown); stateVersion++; }
    // the shape (width / height, 0 = not shown) each DS screen is shown at in the window, from the
    // screen layout; written into the game's IRONVIEW mailbox so its 3D cameras match
    // (src/code/field/widescreen.cpp)
    void setScreenAspects(float top, float bottom) { std::lock_guard<std::mutex> lock(mutex); topAspectShown = top; bottomAspectShown = bottom; }
    // tests only (the control port): the party to `level` (StatTraining::boostParty)
    int testBoostParty(melonDS::NDS* nds, int level, int lead = 0) { std::lock_guard<std::mutex> lock(mutex); return training.boostParty(nds, level, lead, [this](int sp, int lv) { return affixScreens.levelExp(sp, lv); }); }
    // the event editor's debug mode: "Reached step n" banner at the top of the game; a click on it
    // is counted (controlState banner_clicks / banner_event) and the editor opens that event
    void showBanner(const QString& title, const QString& sub, const QString& event)
    { std::lock_guard<std::mutex> lock(mutex); bannerTitle = title; bannerSub = sub; bannerEvent = event; bannerClock.start(); stateVersion++; }
private:
    void paintTitle(QPainter& p, int winW, int winH);
    QImage titleLogo, titleLogoScaled;   // painting thread
    // quick start: a save's game is continued straight away (frame / gamepad / paintQuickStart)
    bool quickChecked = false, quickStart = false;
    bool skipTitle = true;          // Settings page, Game: straight into the game (else L + R at boot)
    bool skipIntro = false;         // IRON_SKIP_INTRO=1: Select at boot, a new game skips the introduction
    int quickFrames = 0, quickOnMap = 0;
    QImage quickLogo;
    QString bannerTitle, bannerSub, bannerEvent, bannerClickedEvent;   // the editor's banner (showBanner)
    QElapsedTimer bannerClock;   // invalid = no banner
    QRect bannerRect;            // where it was painted (clicks)
    int bannerClicks = 0;
    void paintEditorBanner(QPainter& p, int winW, int winH);
    QElapsedTimer quickFadeClock;   // the cover fading out after the quick start (invalid = not fading)
    void paintQuickStart(QPainter& p, int winW, int winH);
    bool titleLogoTried = false;
    int overlayRequest = 0;   // +1 bottom screen, +2 bottom screen at 16:9, -1 back

    StatTraining training;               // EV mini-games (outside battle)
    TeamPreview teamPreview;             // Pick four's team preview (a Leader battle on the engine, before it starts)
    NewGameSetup newGame;                // the new-game setup page (before the professor's introduction)
    MenuScreens menus;                   // Duotone's menu screens (MenuScreens.h, docs/MENUS.md): the X menu first
    int townMapReq = 0;                  // our Town Map was asked for (1 browse, 2 choosing where to fly)
    CaughtScreen caught;                 // after a catch: one screen, the Pokedex entry + the nickname (CaughtScreen.h)
    AffixScreens affixScreens;           // Engine 9: affixes on the summary and party screens (AffixScreens.h)
    melonDS::u16 gameSettings = 0;       // this save's new-game settings (story variable 0x4066; 0 = all on)
    void paintKeeping(QPainter& p, int w, int h, const QTransform* top, bool asWindow);   // paintAs / paintShot
    bool paintingShot = false;           // paintShot (a test's panel_shot): laid out as another window, not this one
    bool paintingAs = false;             // paintAs (a screenshot / the recorder): its layout isn't the window's, keep the tap areas
    RouteDex routeDex;                   // wild Pokemon per area (outside battle)
    PlaceBanner placeBanner;             // the place-name banners over the game's band (PlaceBanner.h)
    bool bannerQuickWas = false;         // a quick start was running (its end = the season card's moment)
    // co-op (docs/COOP.md): the session, the toggle from the menu (GUI -> emulator thread),
    // its settings file (<ROM dir>/coop.txt: "address = host:port", "name = ..."), and the
    // status line shown over the map (built on the emulator thread)
    CoopSession coop;
public:
    bool coopFastForward(bool mine) { return coop.fastForward(mine); }   // emulator thread (CoopSession locks itself)
    // the remote control for tests (IronControl.h): our state as JSON, and room actions (an error
    // message, or empty)
    QJsonObject controlState(melonDS::NDS* nds);
    // control port team_preview_pick: Pick four's picks straight in (an error message, or empty)
    void setHpBoxSize(int v) { std::lock_guard<std::mutex> lock(mutex); hpBoxSize = std::clamp(v, 0, 4); stateVersion++; }   // tests: the setting, for now
    QString teamPreviewPick(const std::vector<int>& picks) { std::lock_guard<std::mutex> lock(mutex); return teamPreview.testPick(picks); }
    // control port new_game_pick: the setup page's switches (and Start) straight in
    QString newGamePick(const QJsonObject& a) { std::lock_guard<std::mutex> lock(mutex); return newGame.testPick(a); }
    // the menu screens: the DS X press opens our X menu, not the touch screen; control port menu_act
    // (only on the map with no event running: then X opens the game's menu; during a talk / a script
    // X keeps toggling the touch screen as before)
    bool menuWantsX() { std::lock_guard<std::mutex> lock(mutex); return menus.wantsX() && state.field && !fieldEventNow; }
    QString menuAct(const QJsonObject& a) { std::lock_guard<std::mutex> lock(mutex); return menus.act(a); }
    QJsonObject menuState() { std::lock_guard<std::mutex> lock(mutex); return menus.state(); }
    QJsonObject caughtState() { std::lock_guard<std::mutex> lock(mutex); return caught.state(); }   // control state.caught
    QString controlCoop(const QJsonObject& c);
    void testWild(melonDS::u16 species, melonDS::u16 level) { coop.requestTestWild(species, level); }   // control port test_wild
    // control port test_wild with list / mine: as the list's Fight / As mine buttons (fast start too)
    void testWildFromList(melonDS::u16 packed, bool mine)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (mine) testMineReq = packed;
        else coop.requestTestWild(packed, 30);
        testFighting = testLastSpecies = packed & 0x7FF;
        testFightingForm = testLastForm = packed >> 11;
        testLastMine = testFightingMine = mine;
        testSeenBattle = testWon = false;
        testTurbo = true;
        testTurboFrames = 0;
    }
    void openSettings(int tab) { std::lock_guard<std::mutex> lock(mutex); settingsOpen = true; settingsTab = std::clamp(tab, 0, SettingsTabs - 1); settingsCursor = 0; stateVersion++; }   // control port settings
    // the touch screen asked for on the map while the game's C-Gear is what it shows: our C-Gear
    // page instead (MenuCGear.cpp). true = ours opened (the touch screen stays down)
    bool cgearInstead() { std::lock_guard<std::mutex> lock(mutex); return !touchOverlayUp && state.field && !fieldEventNow && menus.openCGear(); }
    StatTraining& trainingForTests() { return training; }   // control port stat_training
    void requestTouchToggle() { std::lock_guard<std::mutex> lock(mutex); touchToggleReq = true; }   // control port touch_screen
    void endTestBattleNow() { std::lock_guard<std::mutex> lock(mutex); endTestBattle(); }   // control port end_test
    void openTestBattles(int view = 0)   // control port test_menu
    {
        std::lock_guard<std::mutex> lock(mutex);
        reopenTestList(); testView = view ? 1 : 0;
    }
private:
    bool coopToggleReq = false;          // (unused since rooms: the menu opens the co-op page)
    bool coopAutoJoined = false;         // IRON_COOP_JOIN: joined once at start (make coop-play)
    // The co-op page (feature menu -> Co-op): host a game on this Wi-Fi, games nearby (view 2),
    // join by address (view 3: typing it), create / join a room on the relay (view 1: typing its
    // code), or, in a room, its settings (the host changes them) and Leave room
    enum CoopAction { CoopCreate, CoopJoin, CoopCancel, CoopLeave, CoopClose, CoopWild, CoopRoller, CoopTrainers, CoopFF,
                      CoopKey, CoopDelete, CoopDoJoin, CoopBack,
                      CoopHostLan, CoopNearby, CoopAddress, CoopLanJoin, CoopAddrKey, CoopAddrDelete, CoopAddrNext, CoopAddrPaste, CoopCopyWifi, CoopCopyTail,
                      CoopVs, CoopVsAccept, CoopVsDecline };
    static QString CoopPastedAddress(const QString& clip);   // Paste: an IPv4 address with or without a port, else ""
    void coopPaste(const QString& clip);                      // ... put into the address being typed, or a notice
    struct CoopItem { CoopAction action; QString label, value; bool enabled = true; QChar key; int index = -1; };
    bool coopOpen = false;
    int coopView = 0, coopCursor = 0;
    QString coopCode;                    // the code being typed
    QString coopAddr;                    // view 3: the address being typed ("192.168.1.20", ":port" optional)
    int coopCopied = 0;                  // 1 / 2 = the Wi-Fi / Tailscale address was just copied (the row says so for 2 s)
    qint64 coopCopiedAt = 0;
    std::string coopManualAddr;          // view 1 after view 3: the room code is for this address (not coop.txt's relay)
    std::vector<CoopSession::LanGame> coopGames;   // games nearby, as last listed (refreshed ~4 times a second)
    int coopGamesAge = 0;
    void coopJoinGame(const CoopSession::LanGame& g);
    std::vector<QRect> coopRects;        // where each item was painted (taps)
    std::vector<CoopItem> coopItems();
    void coopActivate(int index, int dir);
    void coopConfig(std::string& address, std::string& name);
    void paintCoopPage(QPainter& p, int winW, int winH);
    std::string coopFile;
    QString coopLine;
    QString coopWaiting;   // in a battle together: the other player we wait for (empty: not waiting)
    int coopWaitDots = 0;  // 0-3, the "..." after it
    QStringList coopToasts;              // chats and waves under the status line
    QString coopTagName;                 // the partner's name over their head, at (dx, dz) tiles from us
    double coopTagDx = 0, coopTagDz = 0;
    bool coopTag = false;
    QTransform topScreen;                // DS top-screen pixels -> window (setTopScreen)
    float topAspectShown = 0, bottomAspectShown = 0;   // setScreenAspects
    melonDS::u32 viewMailbox = 0; int viewScan = 0;     // the game's IRONVIEW mailbox (writeViewMailbox)
    float viewPanNow = 0;                                // the camera pan written there last (+0x24; the co-op name tag follows it)
    int menuPreHide = 0;                                 // frames the band stays hidden after X, before our menu attaches
    bool xWasDown = false;
    bool menuBandSet = false;                            // the game's band / dim under its field menu hidden (our X menu is up)
    int menuBandMode = 0, menuBandGap = 0;              // 1 X menu / Save (band + dim hidden), 2 a page (band hidden, dim kept); frames bridged
    static constexpr melonDS::u32 MenuBandLayers = 0x0200 | 0x0400 | 0x0800 | 0x1000;   // BG1-3 + OBJ: all but the 3D
    void writeViewMailbox(melonDS::NDS* nds);
    bool topScreenShown = true;
    void coopToggle();
    // battles together, as the partner (docs/COOP.md "Phase 5b"): the host's game asks what our
    // Pokemon does; the panel shows its battle screen (moves, then targets) from the question and
    // sends the answer instead of tapping our game
    CoopSession::BattleAsk coopAsk;
    bool coopAskOpen = false;
    int coopAskFrames = 0;               // the host waits ~60 s, then lets the AI choose
    Mode coopPickMode = Moves;
    int coopPickSlot = -1;
    int coopPanelPos[6] = {0, 1, 2, 3, 4, 5};  // panel target index -> battle position
    void coopPickState(State& s);
    void coopHandle(int request);
    void coopSend(int slot, int target);
    void paintCoop(QPainter& p, int winW, int winH);
    TextUI textUI;                       // the game's text windows (outside battle)
    bool controlTurbo = false;           // setTurbo

    // controller highlight (emulator thread)
    int cursor = -1;
    Mode cursorMode = Hidden;
    melonDS::u32 lastPad = 0xFFF;
    // last move / target picked by each of our battle positions (chooser 0/1), so the
    // highlight starts there next turn; cleared when the Pokemon there changes or the battle ends
    int lastMove[4] = {-1, -1, -1, -1}, lastTarget[4] = {-1, -1, -1, -1};
    melonDS::u16 lastSpecies[4] = {};
    bool cursorUsable(int i) const;
    void moveCursor(int dx, int dy);
};

#endif

