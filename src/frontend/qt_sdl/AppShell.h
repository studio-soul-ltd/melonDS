/*
    Duotone's App shell for melonDS (GPL-3.0, same as melonDS): AppShell.

    The shell arranges the App screens drawn over the game (docs/GLOSSARY.md "App screen"): it
    holds each screen's object, calls them in order once a frame (frame(), emulator thread),
    paints them into the window's picture and hands them taps and buttons (GUI thread), all under
    one lock (`mutex`). The window's paint on the GUI thread holds it only to record the paint
    (PaintRecord.h), then draws the record without it, so the emulator never waits for a paint
    (Duotone docs/EMULATOR_UI.md "Painting off the lock"). The battle panel itself is its own class (BattlePanel, BattlePanel.h)
    since Refactor 6b; the shell holds one (`battle`). Until Refactor 6b's branch 3 this file was
    BattlePanel.h / .cpp (design docs/handover/2026-12-08-refactor-6b-design.md, Q6).
*/

#ifndef APPSHELL_H
#define APPSHELL_H

#include <QJsonObject>
#include <chrono>
#include <QElapsedTimer>
#include <QDateTime>
#include <deque>
#include <functional>
#include <array>
#include <atomic>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include <QPainter>
#include <QPainterPath>
#include <QTransform>
#include "ButtonHold.h"
#include "StatTraining.h"
#include "RouteDex.h"
#include "PlaceBanner.h"
#include "EffectsStepDown.h"
#include "FieldCutscene.h"
#include "IronObjects.h"
#include "IronWorld.h"
#include "IronCoop.h"
#include "TextUI.h"
#include "TeamPreview.h"
#include "AffixScreens.h"
#include "AffixBanner.h"
#include "BattleBugButton.h"
#include "BattlePicture.h"
#include "DressingRoom.h"
#include "CaughtScreen.h"
#include "BiancaLesson.h"
#include "NewGameSetup.h"
#include "AppSignal.h"
#include "MenuScreens.h"
#include "TitleScreen.h"
#include "LoadingScreen.h"
#include "OpeningScreen.h"
#include "VsPrompt.h"
#include "PocketCard.h"
#include "ReportCover.h"
#include "CameraBar.h"
#include "FpsCounter.h"
#include "RunCard.h"
#include "FollowerCard.h"
#include "MegaCutIn.h"
#include "FollowerCoop.h"
#include "OutfitCoop.h"
#include "FollowerLink.h"
#include "LiveBoards.h"
#include "GiftMailbox.h"
#include "XMenuCall.h"
#include "Gifts.h"
#include "RiftLink.h"
#include "RunLink.h"
#include "CoopWait.h"
#include "LevelUpCard.h"
#include "StoryPages.h"
#include "TestBattles.h"
#include "BattleDraw.h"
#include "DirectMailbox.h"
#include "ReportNote.h"
#include "RoundMenu.h"
#include "SaveNews.h"
#include "SettingsPage.h"
#include "KeyBindingsPage.h"
#include "UiKeySheet.h"
#include "AccountPage.h"
#include "AccountTeamWatch.h"
#include "CoopPage.h"
#include "CoopTag.h"
#include "GameFacts.h"
#include "AppScreen.h"
#include "BattlePanel.h"
#include "Moves.h"
#include "ShellScreens.h"
#include "ShellLock.h"
#include "PaintRecord.h"
#include <QRect>
#include <vector>


#include "types.h"

class EmuInstance;
namespace melonDS { class NDS; }

// The shell is also what its App screens ask things of (AppShellHost, AppScreen.h): private, so
// only the screens it hands itself to (as an AppShellHost&) can call those.
class AppShell : private AppShellHost
{
    // the overlays' clock (OverlayClock.h): first, so every member below may be made with it
    OverlayClock animClock;
public:
    AppShell();
    // the recorder and the emulator's loop switch it (IronControl recordStart / recordStop /
    // recordFrame, EmuThread); it locks itself, so no shell lock
    OverlayClock& overlayClock() { return animClock; }
    // Emulator thread, once per frame (before touch input is applied).
    void frame(EmuInstance* inst, melonDS::NDS* nds, const std::string& romDir);
    // ... instead of frame() while the game is paused: the keys a screen shows something for while held
    void pausedFrame();
    // Emulator thread: the game in memory is another one than before, and the emulator knows it
    // (a save state loaded or undone, EmuInstance). Boots (power-on, any reset) frame() sees itself
    // through AppSignal. Drops what was asked for the game before (the play bits not yet written)
    // and what was under way with it (the run loot's finds and store asks: RunLink::forgetGame).
    void forgetGame();
    // Before the cart goes (EmuInstance::cartGoes): what the screens keep of its ROM is let go of, so
    // that a paint before the next frame, or while paused, reads nothing of it.
    void cartGoes();
    // Emulator thread: +1 = show the bottom-screen overlay, -1 = hide it, 0 = no change.
    int takeOverlayRequest();

    bool menuShown();           // a battle menu (Fight/moves/targets) is on the panel
    bool selectionScreen();
    bool starterOpening();   // the starter's box opening (Bianca's animation, before the choice): tests
    bool turbo();   // a test battle is starting or being ended: run at full speed, no sound
    // the control port's `turbo` (the event editor skipping the introduction): full speed, no sound
    void setTurbo(bool on) { std::lock_guard<ShellMutex> lock(mutex); controlTurbo = on; }
    // "You've beaten Duotone - for now!" (MenuBeaten.cpp, screen 95; StoryPages::beatenControl)
    QString beatenControl(const QJsonObject& c);
    // Bianca's lesson (BiancaLesson.h, MenuTierDeck.cpp screen 96; tools/debug/bianca_scene.py): the
    // tier deck's controls (StoryPages::deckControl), and {"champion_any": true} makes any wild
    // battle's appearance play the Champion show (tests)
    QString biancaControl(const QJsonObject& c);
    void setFieldPopups(bool on) { textUI.popups().setOn(on); }   // tests: Settings, Game "Duotone popups" for this run (not saved)
    // tests: the season card (PlaceBanner) for season 0-3 now (-1 closes it); hold = until A
    void forceSeasonCard(int season, bool hold) { std::lock_guard<ShellMutex> lock(mutex); placeBanner.requestSeasonCard(season, hold); stateVersion++; }
    bool turboRequested() { std::lock_guard<ShellMutex> lock(mutex); return controlTurbo; }
    // the remote control's walking (IronControl "go" / "pace" / "until"): the player on the map,
    // cheap enough to read every frame. zone -1 = not on the map (no player state).
    struct FieldInfo { bool field = false, battle = false, loaded = false, dialogue = false, fading = false; int zone = -1, x = 0, z = 0; };
    FieldInfo fieldInfo(melonDS::NDS* nds);
    // the analog stick / fast forward's movement (IronStick.h): 0 the map, free to walk (with the
    // player state), 1 a menu or anything else, 2 the D-pad as it is (stat training's games)
    struct MoveCtx { int context = 1; melonDS::u32 playerState = 0; };
    MoveCtx moveContext(melonDS::NDS* nds);
    // Emulator thread, each frame before the stick becomes the D-pad: true = a screen of ours takes it
    // as it is (AppScreen::stick). Asked at rest too (0, 0), so it knows when it was let go.
    bool takeStick(float x, float y);
    bool takeScrollStick(float y);   // the same for the stick that doesn't walk (AppScreen::scrollStick)
    // the on-screen DS controls are hidden and not hit-tested: a choice screen, or a list played
    // by touch (Test battles: drag to scroll, tap, Close)
    bool hidesControls();
    // The window's part of whether the on-screen controls show (ScreenPanel: it has them, and the
    // upright touch screen isn't in their place)
    void setTouchControls(bool on) { std::lock_guard<ShellMutex> lock(mutex); if (on != touchControlsOn) stateVersion++; touchControlsOn = on; }
    bool controlsUp();      // the on-screen controls take fingers (shown, or hidden only for a controller: a touch brings them back)
    bool controlsShown();   // ... and are drawn now (no controller in use)
    bool playerIsRosa();    // now, before the first save too
    bool menuKeyX();        // the on-screen X stands in for the round button (RoundMenu::xInstead): drawn like it
    // Duotone portrait: where the touch screen overlay is in the window (empty when it isn't up);
    // the panel draws a frame round it, and a tap on its top band closes it
    void setTouchOverlay(const QRectF& r) { std::lock_guard<ShellMutex> lock(mutex); if (r != touchOverlay) { touchOverlay = r; stateVersion++; } }
    // a tap nothing else took (not the panel, a control or the DS touch screen): A when a message
    // is waiting, so text moves on wherever the screen is touched
    bool tapAnywhere();
    bool messageTapNow() const { return msgTaps.meantForMessage(); }   // tests: a panel would take a tap now as the last message's; the action menu only while tapping through (any thread)
    bool trainingOpen();        // stat training is open: it takes every touch (its own targets)
    void trainingTouch(const std::vector<std::pair<int, QPointF>>& points);   // fingers down
    // The OpenGL view's cost of rebuilding the panel's picture (Screen.cpp drawScreenGL: a new
    // window-sized image cleared, painted, uploaded as a texture) on the emulator thread: summed
    // per part for state `overlay_ms` (card fqe2x193; IRON_PANEL_TIMING=1 also prints averages)
    void noteOverlay(double clearMs, double paintMs, double uploadMs, int w, int h);
    QJsonObject overlayTiming();
    void noteOverlayPart(double ms, int w, int h);   // a partial rebuild's cost (state overlay_ms.part)

    // The window's picture of the panel (the OpenGL view, Screen.cpp) is kept and brought up to
    // date in parts (cards fqe2x193, i6jl46o1). Its version is one tick per part. PartRest is
    // everything without a rect of its own: a change there repaints the whole picture. Two parts
    // move by themselves and repaint only where they were drawn at the last whole paint: the field
    // popups (the item card's rays, fades, the heal note's balls) and what says so as it is drawn
    // (MovingParts.h: the animated selection's running rim, a scrolling page's arrow; an idle battle
    // menu otherwise rebuilt the whole window ~27 times a second).
    // THE RULE: whatever changes over time (an animation, a note that times out) must make itself
    // redrawn: bump stateVersion (frame() / pictureChanges()), a screen's own version, or say so in
    // its animating(). Nothing redraws the whole picture on a timer, so a missing bump shows as a
    // frozen picture (outside the moving parts' rect). IRON_NO_PANEL_PARTS=1 paints the whole picture on
    // every change: the A/B check when something looks frozen.
    enum PicturePart { PartRest, PartPopups, PartMoving, PictureParts };
    using PictureTicks = std::array<melonDS::u32, PictureParts>;
    // Under one lock: the area of the w x h picture that changed since paintPicture last painted
    // it (device pixels): empty = nothing, QRect(0, 0, w, h) = all of it, else the changed parts'
    // rects. A part whose rect isn't known (none recorded, another size) counts as all of it.
    QRect pictureChanges(int w, int h);
    // Paints the window's picture: whole (records where the parts went) or a part of it (the
    // painter already moved to the area; records nothing). Either way the picture is then up to
    // date with what the last pictureChanges() saw.
    void paintPicture(QPainter& p, int winW, int winH, bool part);

    // The window, from the GUI thread (a desktop window without OpenGL, Android's OpenGL view):
    // painted into windowRecord under the lock, which is let go before the record is drawn on
    // `p` (the rasterising, the slow part on a phone, then runs beside the emulator). The
    // emulator thread's own paints (paintPicture, paintAs, paintShot) paint directly: nothing
    // waits on them but the emulator itself.
    void paint(QPainter& p, int winW, int winH);
    // control state shell_lock: the emulator thread's waits for the lock (ShellLock.h) and the
    // window's recorded paints (how many, the time under the lock, the time drawing; sums)
    QJsonObject lockTiming() const;
    // Tests' screenshots (IronControl `screenshot`): paint into a picture of another size than the
    // window, with the DS top screen at `top` in that picture. Overlays that point at things in
    // the game picture (the co-op partner's name tag) use the top-screen transform; painting a
    // 1024 x 576 picture with the window's transform put the tag off the partner (2026-11-28).
    // The recorder paints for Viewers: what is the player's alone is left out (AppAudience).
    // top = none: the picture shows no top screen (the recorder follows the window when it shows
    // the touch screen alone: AppDsLayout::touchAlone), so what sits on the top screen (the
    // partner's name tag) isn't drawn, as in the window.
    void paintAs(QPainter& p, int w, int h, const std::optional<QTransform>& top, AppAudience audience);
    // Tests' panel_shot: the overlays painted as a window of w x h would show them (its own layout,
    // the phone's cards), with the real window's tap areas, fades and size kept: before 2026-12-01
    // a panel_shot left its own sizes' tap areas behind (the Bag / Pokemon panels' parts, the HP
    // boxes, the window size the panels' taps are worked out from).
    // audience: the tests' panel_shot / ui_audit `viewers` (what a video leaves out, AppAudience)
    void paintShot(QPainter& p, int w, int h, AppAudience audience);
    // Tests (control paint_check, tools/debug/paint_lock.py): the window's picture as a w x h
    // window at pixel ratio dpr (WindowDevice.h), all under one lock: painted twice to warm up (so
    // the menus' kept pictures, MenuPictures.h, are made before the three that count), then
    // directly (`direct`), through a PaintRecord (`recorded`, as the window's paint() draws it)
    // and directly again (`again`: an animation running shows as direct and again differing). The
    // selection's rim stands still meanwhile. `steps`: the record's.
    struct PaintCheck { QImage direct, recorded, again; int steps = 0; };
    PaintCheck paintCheck(int w, int h, qreal dpr);
    bool click(int x, int y);   // window coordinates; true if the panel used it
    // a button / menu row of an overlay is at (x, y): touches there go to click() before the
    // on-screen DS buttons (the message box doesn't count, so the D-pad still works under it)
    bool wantsPoint(int x, int y);
    bool key(int digit);        // 1-4 pick the n-th button of the current mode
    // the pointer click() took: moved / lifted (window coordinates). A move button acts when
    // it's lifted; held down it shows the move's details instead. Grids scroll by dragging.
    void drag(int x, int y);
    void release(int x, int y);
    void wheel(int steps);      // mouse wheel: + = down
    void hover(int x, int y);   // the mouse moved, no button down
    void hoverEnds();           // it left the window
    bool typing();              // the keyboard writes text now (a name, a room code, a search)
    bool rawKey(int code, bool repeated);   // a key before its mapping (AppScreen::rawKey); true = taken
    void openPage(int hotkey);              // one of Duotone's pages by its hotkey (HK_RouteDex ...): opens or closes it
    // the name screen, the co-op room code, Esc; repeated: the key is still held. That is only for what took its press,
    // never for a page or a text that came or was uncovered meanwhile; Esc, Enter and Space (not in a text) do one step a press
    bool typeKey(const QString& text, int qtKey, bool repeated = false);
    // a frame capture (IronControl::Capture) finished: "Saved N frames" by the round button
    void noteFrames(bool ok, int frames, const std::string& dir);
    void namingPadTest(melonDS::u32 buttons) { textUI.namingPadTest(buttons); }   // tests (control port naming_pad)
    NameKeyboard::Info namingKeyboard() { return textUI.namingKeyboard(); }
    TextUI::IntroInfo introInfo() { return textUI.introInfo(); }
    // Emulator thread, after frame() and before the keys reach the DS: while the panel is up it
    // takes the D-pad (move the highlight), A (press it) and B (Back) out of `mask` (active low).
    void gamepad(melonDS::NDS* nds, melonDS::u32& mask);
    void watchMenuKey(melonDS::u32 mask);   // X to the game on the map: the field menu's band hidden at once
    // the last word before the game gets the buttons and the finger, whatever pressed them (keys,
    // controller, a tap, the control port): what would turn a page nobody has seen yet stays here
    void keepFromGame(melonDS::u32& mask, bool& touching);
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
    // the battle panel's test hooks (the control port), handed on under the lock
    QJsonArray shotParts() { std::lock_guard<ShellMutex> lock(mutex); return battle.shotParts(); }
    void setAbilityTab(qreal show, int hold) { std::lock_guard<ShellMutex> lock(mutex); battle.setAbilityTab(show, hold); }
    bool testKey(int digit);   // tests: the control port's `panel`: key(), but a move is used by one press
    void setGameScreensOnce(bool on) { battle.gameScreensOnce = on; }   // (an atomic: no lock)

private:
    // declared first: the screens below hold references to them
    StatsTrip statsTrip;                 // from the summary to the Stats page and back: the two below (StatsTrip.h)
    MenuScreens menus{statsTrip};        // Duotone's menu screens (MenuScreens.h, docs/MENUS.md): the X menu first
    // the Moves screen (Moves.h, docs/MOVES_SCREEN.md): move offers and changing moves any time
    // (two App screens in the list, 26b / 26c; while the battle panel shows the wide battle, its
    // side panel draws the battle's offer: BattlePanel::showsSide, the one owner of where)
    AccountTeamWatch teamWatch;          // the team for the account's errands
    Moves moves{*this, [this] { return battle.showsSide(moves.offer); }};
    RiftLink rift;  // the day's Rift (RiftLink.h): the IRONRIFT mailbox, the date, the draw
    LiveBoards liveBoards;  // the gates' live lines (LiveBoards.h): the IRONBORD mailbox
    Gifts gifts;   // from the account service into the save (Gifts.h)
    XMenuCall xMenuCall;   // the X menu, opened for them (XMenuCall.h)
    GiftMailbox giftMailbox;   // the game's side of them (GiftMailbox.h): the IRONGIFT mailbox
    FollowerCoop followerCoop;   // the players' followers between their games (FollowerCoop.h)
    OutfitCoop outfitCoop;       // ... and what their Pokemon wear (OutfitCoop.h)
    BattleOutfits::Choice outfitsShown = BattleOutfits::Choice::Everyones;   // whose are drawn in battle (Options, Game)
    FollowerLink followerFinds;  // what the follower Pokemon finds (FollowerLink.h): the IRONFIND mailbox, the rules
    RunLink runs;   // a dungeon run (RunLink.h): the IRONRUNS mailbox, the roll's draw, the run handed to the engine
    BattlePanel battle{*this, menus, {&moves.offer}};   // the battle panel (BattlePanel.h; the level-up card's MenuHost: menus; its outside side panels, BattleSide.h)
    // Engine 5: the partner's VS challenge on the field (VsPrompt.h: Accept / Decline, a card at the top)
    // (an App screen in the list, AppShell::screens: in front of the Settings page and Test battles,
    // D8 b; the co-op page hides it, its answer goes to the co-op session)
    VsPrompt vsPrompt{*this, [this] { return coopPage.isOpen(); }, [this](bool accept) { coop.answerVs(accept); },
                      [this](const AppView& v, qreal density) { return fpsCounter.foot(v, density); }};
    // the Pocket Dimension's load card (PocketCard.h; an App screen in the list, just behind the
    // Menus): what the store said as the save loaded, before the player moves
    PocketCard pocketCard{*this};
    // a shared battle's white opening: "Waiting for <partner>..." while our game waits there
    // (CoopWait.h; the list's entry 7a, just in front of the BattlePanel: draw only)
    CoopWait coopWait{animClock};
    QSize paintNow;                      // the size the running paint() lays out (a recording's or a shot's too)
    QSize paintWin;                      // the window paint() last drew (the phone pop-up's card)
    // the summary opened with the touch screen overlay up: it slides away (the card is on the top
    // screen; the summary is played with buttons) and comes back when the summary closes
    bool affixSummaryWas = false, affixReopenTouch = false;
private:
    std::string romDataDir;                 // the ROM's folder (item_icons/, icons/)
    qint64 movingBumpAt = 0;             // (what moves by itself: the last redraw asked for, ms)
    melonDS::u32 movingTick = 0;         // its redraws (PartMoving)
    QRect movingRect;                    // where it was at the last whole paint (paintPicture; empty = unknown)
    qreal pictureSlide = 0;   // (tests: how far in the X menu's list is in the window's picture)
    PictureTicks pictureSeen{}, picturePainted{};   // (pictureChanges: the ticks it read last; the window's picture's)

    // the round button and its menu (RoundMenu.h; what an item does: menuActivate)
    // "Test battles" (feature menu, Settings -> More, or the B key): the developers' sprite checklist (TestBattles.h)
    TestBattles tests{*this, battle, roundMenu};   // Test battles' list (TestBattles.h; an App screen in the list; roundMenu: bound only)
    TestQuickBar testQuick{*this, tests, battle, [this] { endTestBattle(); }};   // its in-battle panel (an App screen in the list)
    RoundMenu roundMenu{*this, tests, battle};   // the round button and its menu (RoundMenu.h; an App screen in the list)
    bool touchToggleReq = false, touchCloseReq = false;
    bool eventSeen = false;              // a field event ran since the touch screen last closed
    bool shopTalk = false;               // a shop's talk: our shop page up, latched until the clerk's script ends (TextUI::setShopTalk)
    int eventIdleFrames = 0;
    QRectF touchOverlay;            // the touch screen in portrait (setTouchOverlay; its frame: TouchFrame.h)
    // "End test battle" (the round button's menu, the B key, control end_test): Run, as fast as possible
    void endTestBattle();
    SettingsPage settingsPage{*this};   // the Settings page (SettingsPage.h; its Credits page inside; an App screen in the list)
    bool keyBindingsLinked = false;
    KeyBindingsPage keyBindings{*this};   // Settings, Controls, "Keys and buttons" (KeyBindingsPage.h)
    UiKeySheet keys{*this};              // the new look's keyboard that slides up (UiKeySheet.h)
    EmuInstance* inst = nullptr;
    void pickFastForward(int step);   // our fast forward speed (one of FastForward::Steps), kept in the settings
    void applySetting(int tab, int row, int dir);   // a Settings / Options row changed: dir -1 / +1 (toggles flip either way)
    // the dev rooms (src/events/dev_room.py ROOMS, src/code/coop/devroom.cpp DevZones): in one of
    // them the menu says "Leave dev room"
    static bool isDevRoomZone(int zone) { return zone == 4 || zone == 215 || (zone >= 217 && zone <= 219); }
    void menuActivate(int i);            // what a round-button menu item / Duotone row does (mutex held; closes the menu)
    void openXMenu();                    // the game's X menu (ours over it) from the round button / M (mutex held)
    int xPressFrames = 0;                // openXMenu(): frames the DS X is still held (gamepad)
    // debug report (F11, the feature menu; in battle the round button has only this item, since a
    // phone has no F11): saved with what the panel reads, then "Report saved" by the button
    void saveReport(const char* why);    // (mutex held)
    void sendBugReport();                // the Debug corner's Send a bug report (mutex held)
    void saveBattleLog();
    ReportNote reportNote{*this, roundMenu};    // "Report saved" by the round button (ReportNote.h; an App screen in the list)
    void captureFrames();                // F10 / "Capture frames": IronControl::Capture (mutex held)

    ShellMutex mutex;                    // (ShellLock.h: a std::mutex with a meter on the emulator thread's waits)
    // the window's paint (paint(): GUI thread only), its record kept from paint to paint for its
    // room, and its meter (sums, read by state from the emulator thread)
    PaintRecord windowRecord;
    struct PaintMeter { std::atomic<long long> paints{0}, holdNs{0}, drawNs{0}, steps{0}; } paintMeter;
    void paintWindow(QPainter& p, int winW, int winH);   // paint() without the record (paintPicture: the emulator thread)
    GameFacts facts;                     // what the game is doing, for every screen (stored with `state`)
    // GameFacts' app facts (the season card, training, co-op on, a dev room) from their owners: wherever they may
    // have changed (frame(), gamepad(), a tap dismissing the card)
    void noteScreenFacts();
    static const char* SceneName(GameScene s);   // (control state.scene)

    bool loaded = false;
    uint32_t dataGeneration = 0;         // the reader store last synced into routeDex (duo_data_generation: changes on a hot reload)
    std::string fontDir;                 // Duotone assets/ (the pixel font)
    // the story's once-per-save pages (StoryPages.h): "beaten for now" (95), Bianca's tier deck (96)
    StoryPages story;
    int creditsWant = 0;                 // (frames left) the Credits & licences page (menu screen 51) waits for the game's menu to close
    bool rosaSave = false;               // the save's player is Rosa (the credit cards' colours)
    std::string creditsRomDir;           // (battle_data.tsv's folder, for the page's data)

    melonDS::u32 stateVersion = 1;
    bool fullScreen = false;    // (setFullScreen)
    bool pselBottom = false;             // showing the bottom screen for Bianca's starter scene
    bool pselWide = false;               // ... stretched to 16:9
    // the title screen (TitleScreen.h): the window shows its bottom screen (Black Kyurem, 3D)
    // stretched to 16:9, with the logo (assets/logos) and "PRESS START" drawn over it
    TitleScreen titleScreen{*this};   // (an App screen in the list: AppShell::screens)
public:
    bool screenLocked() { std::lock_guard<ShellMutex> lock(mutex); return titleScreen.up(); }   // the title screen: no screen switching
    // the recorder's picture of the touch screen at `r`: what the visible screens show there
    // (AppScreen::paintTouchPicture, back to front)
    void paintTouchPicture(QPainter& p, const QRectF& r, AppAudience audience);
    // where the window shows the DS screens (Screen.cpp, GUI thread): every screen in the list is
    // told (AppScreen::dsLayout); redrawn when that changed which are visible
    void setDsLayout(const AppDsLayout& l);
    // the layout last set (either thread): the recorder shows the screen the window shows
    AppDsLayout dsLayout() { std::lock_guard<ShellMutex> lock(mutex); return dsShown; }
    // the window's screen layout: DS top-screen pixels -> window coordinates (GUI thread)
    void setTopScreen(const QTransform& t, bool shown) { std::lock_guard<ShellMutex> lock(mutex); topScreen = t; topScreenShown = shown; menus.setTopScreen(t, shown); battle.setTopScreen(t, shown); stateVersion++; }
    // the shape (width / height, 0 = not shown) each DS screen is shown at in the window, from the
    // screen layout; written into the game's IRONVIEW mailbox so its 3D cameras match
    // (src/code/field/widescreen.cpp)
    void setScreenAspects(float top, float bottom) { std::lock_guard<ShellMutex> lock(mutex); topAspectShown = top; bottomAspectShown = bottom; }
    // tests only (the control port): the party to `level` (StatTraining::boostParty)
    int testBoostParty(melonDS::NDS* nds, int level, int lead = 0) { std::lock_guard<ShellMutex> lock(mutex); return training.boostParty(nds, level, lead); }
    // the event editor's debug mode: "Reached step n" banner at the top of the game; a click on it
    // is counted (controlState banner_clicks / banner_event) and the editor opens that event
    void showBanner(const QString& title, const QString& sub, const QString& event)
    { std::lock_guard<ShellMutex> lock(mutex); bannerTitle = title; bannerSub = sub; bannerEvent = event; bannerClock.start(); stateVersion++; }
private:
    // quick start: a save's game is continued straight away under the loading screen (LoadingScreen.h)
    bool quickChecked = false;
    LoadingScreen loadingScreen{*this};   // (two App screens in the list: the cover and its fade)
    LoadingFade loadingFade{loadingScreen};
    OpeningScreen opening{*this, loadingScreen};   // the opening, played on request (OpeningScreen.h)
    bool skipTitle = true;          // Settings page, Game: straight into the game (else L + R at boot)
    bool skipIntro = false;         // IRON_SKIP_INTRO=1: Select at boot, a new game skips the introduction
    QString bannerTitle, bannerSub, bannerEvent, bannerClickedEvent;   // the editor's banner (showBanner)
    QElapsedTimer bannerClock;   // invalid = no banner
    QRect bannerRect;            // where it was painted (clicks)
    int bannerClicks = 0;
    void paintEditorBanner(QPainter& p, int winW, int winH);
    int overlayRequest = 0;   // +1 bottom screen, +2 bottom screen at 16:9, -1 back
    AppDsLayout dsShown;      // setDsLayout

    StatTraining training;               // EV mini-games (outside battle)
    TeamPreview teamPreview{animClock};  // Pick four's team preview (a Leader battle on the engine, before it starts)
    // the save's play bits asked for (the pick-four question answered, Settings' "Show the pick-four
    // tutorial again"), written in frame() on the emulator thread: their one writer
    NewGameSetup::PlayBitWrites playBits;
    bool playBitsKeptLogged = false;     // the flight recorder was told they couldn't be written yet
    void forgetGameLocked();             // (shell lock held) forgetGame's list, for a new boot too: a new part to forget goes here
    void forgetPlayBits();               // (shell lock held) another game: drop the play bits not yet written
    NewGameSetup newGame{*this, opening};       // the new-game setup page (before the professor's introduction), then the prologue
    AppSignal appSignal;                 // tells the game it runs in the app, at power-on and after any reset (AppSignal.h)
    int townMapReq = 0;                  // our Town Map was asked for (1 browse, 2 choosing where to fly)
    CaughtScreen caught{animClock, *this, textUI};   // after a catch: one screen, the Pokedex entry + the nickname (CaughtScreen.h)
    EvolvedOutfits evolvedOutfits;       // what our Pokemon wear after they evolve (DressingRoom.h)
#ifndef IRON_RELEASE
    DressingRoom testRoom;               // the control port's `dressing`; the room's screen will keep its own
#endif
    AffixLines::Key affixKeyNow;         // the affix numbers' key this frame; every screen with affixes is told when it changes
    void readAffixKey();                 // (shell lock held)
    AffixScreens affixScreens{animClock, statsTrip};   // Engine 9: affixes on the summary and party screens (AffixScreens.h)
    void paintLocked(QPainter& p, int winW, int winH);   // paint() with the lock already held
    // One picture other than the window's own, set up for as long as it lives (the lock held
    // throughout: paintAs, paintShot, paintTouchPicture): what the paint is (picture, audience;
    // paintAs then sets the top screen's place); when it ends the previous values come back, with
    // the top screen's place, the window's size, the banner's rect and (hits) every screen's tap
    // areas (AppScreen::saveHits / restoreHits).
    class PictureScope
    {
    public:
        PictureScope(AppShell& shell, AppPicture picture, AppAudience audience, bool hits);
        ~PictureScope();
        PictureScope(const PictureScope&) = delete;
        PictureScope& operator=(const PictureScope&) = delete;
    private:
        AppShell& shell;
        QTransform topScreen;
        bool topShown;
        AppPicture picture;
        AppAudience audience;
        QRect banner;
        QSize win;
        bool hits;
    };
    // what the running paint is: the window; a recording (paintAs: a screenshot / the recorder, its
    // layout isn't the window's, keep the tap areas); a test's panel_shot (paintShot: laid out as
    // another window, not this one)
    AppPicture picture = AppPicture::Window;
    AppAudience audience = AppAudience::Player;   // who the running paint is for (paintAs: the recorder's Viewers)
    // a screen is drawn in the running paint: up, and not left out of it as the player's alone
    bool paintsNow(const AppScreen& s) const { return s.visible() && !(audience == AppAudience::Viewers && s.privateToPlayer()); }
    RouteDex routeDex;                   // wild Pokemon per area (outside battle)
    PlaceBanner placeBanner;             // the place-name banners over the game's band (PlaceBanner.h)
    bool bannerQuickWas = false;         // a quick start was running (its end = the season card's moment)
    // co-op (docs/COOP.md): the session, the toggle from the menu (GUI -> emulator thread),
    // its settings file (<ROM dir>/coop.txt: "address = host:port", "name = ..."), and the
    // status line shown over the map (built on the emulator thread)
    CoopSession coop;
public:
    // emulator thread (CoopSession locks itself)
    std::optional<FastForward::Speed> coopFastForward(const FastForward::Speed& own) { return coop.fastForward(own); }
    // the remote control for tests (IronControl.h): our state as JSON, and room actions (an error
    // message, or empty)
    QJsonObject controlState(melonDS::NDS* nds);
    // control port team_preview_pick: Pick four's picks straight in (an error message, or empty)
    bool affixKeyDown() { std::lock_guard<ShellMutex> lock(mutex); return affixKeyNow.held; }   // tests: as every screen was told last
    void testAffixAct(const AffixStage::Act& act) { std::lock_guard<ShellMutex> lock(mutex); battle.testAct(act); }
    void setHpBoxSize(int v) { std::lock_guard<ShellMutex> lock(mutex); battle.setHpBoxSize(v); stateVersion++; }   // tests: the setting, for now
    QString teamPreviewPick(const std::vector<int>& picks) { std::lock_guard<ShellMutex> lock(mutex); return teamPreview.testPick(picks); }
    // control port new_game_pick: the setup page's switches (and Start) straight in
    QString newGamePick(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); return newGame.testPick(a); }
    // the menu screens: the DS X press opens our X menu, not the touch screen; control port menu_act
    // (only on the map with no event running: then X opens the game's menu; during a talk / a script
    // X keeps toggling the touch screen as before)
    bool menuWantsX() { std::lock_guard<ShellMutex> lock(mutex); return menus.wantsX() && facts.field && !facts.fieldEvent; }
    void setFullScreen(bool on) { std::lock_guard<ShellMutex> lock(mutex); fullScreen = on; stateVersion++; }   // the window fills the screen (the GUI thread, MainWindow::changeEvent)
    void repaint() { std::lock_guard<ShellMutex> lock(mutex); stateVersion++; }   // control port ui_look: the overlays look different now
    QString menuAct(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); return menus.act(a); }
    // the Moves screen (Moves.h): control port moves {"act": ...}
    QString movesAct(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); const QString r = moves.act(a); stateVersion++; return r; }
    // control port opening: play {file} / skip / pick {who} / stop (OpeningScreen::act)
    QString openingAct(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); stateVersion++; return opening.act(a); }
    QJsonObject menuState() { std::lock_guard<ShellMutex> lock(mutex); return menus.state(); }
    // the player's account, for the first window alone (main.cpp; GUI thread, before the game runs)
    void useAccount(std::unique_ptr<Account> account, std::function<void(AccountFlow::Paper)> openPaper)
    {
        std::lock_guard<ShellMutex> lock(mutex);
        accountPage.use(std::move(account), std::move(openPaper), [this](const std::function<void()>& what) {
            std::lock_guard<ShellMutex> held(mutex);
            what();
        });
    }
    // the report service has a report of the player's under this number (ReportOffers; GUI thread)
    void accountReportSent(const QString& id) { std::lock_guard<ShellMutex> lock(mutex); accountPage.reportSent(id); }
    // The page of the player's own report comes up (ReportOffers; GUI thread). A battle with another player runs on behind it: the game's
    // buttons are the page's until reportPageGone()
    bool runsBehindReportPage();
    void reportPageGone();
    // tests (control port vs_prompt): VsPrompt::act
    QString vsPromptAct(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); return vsPrompt.act(a); }
    // tests (control port account): AccountPage::act
    QString accountAct(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); stateVersion++; return accountPage.act(a); }
    // tests (control port camera_bar): CameraBar::act {"act": "battery", "percent", "charging"}
    QString cameraBarAct(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); stateVersion++; return cameraBar.act(a); }
    // the run card (RunCard.h): control port run_card {"act": "open" | "close" | "preview"}
    QString runCardAct(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); stateVersion++; return runCard.act(a); }
    // the "!" in battles (BattleBugButton.h): control port battle_bug {"open": ...}, {"pick": ...}
    QString battleBugAct(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); return battleBug.act(a); }
    // the account's gifts (Gifts.h), for the first window alone (GiftAccount.h; GUI thread, before the game runs)
    void useGifts(Gifts::Service service) { std::lock_guard<ShellMutex> lock(mutex); gifts.use(std::move(service)); accountPage.useGifts(&gifts); }
    // tests (control port gifts, developer builds): Gifts::act
    QString giftsAct(const QJsonObject& a) { std::lock_guard<ShellMutex> lock(mutex); stateVersion++; return gifts.act(a); }
    // tests (control port rift_day, developer builds): the day the Rifts take for today (RiftLink::setTestDay)
    void riftDay(std::optional<melonDS::u32> day) { std::lock_guard<ShellMutex> lock(mutex); rift.setTestDay(day); }
    // tests (control port follower_find, developer builds): the follower runs off now (FollowerLink::comeNow)
    void followerFind(bool only) { std::lock_guard<ShellMutex> lock(mutex); followerFinds.comeNow(only); }
    // tests (control port run_find, developer builds): a find for the run loot (RunLink::addTestFind)
    void runFind(melonDS::u8 kind, melonDS::u16 id, melonDS::u16 count) { std::lock_guard<ShellMutex> lock(mutex); runs.addTestFind(kind, id, count); }
#ifndef IRON_RELEASE
    // tests (control port dressing): the dressing room without its screen (DressingRoom::test)
    QJsonObject dressingTest(melonDS::NDS* nds, const QJsonObject& command);
#endif
    QJsonObject caughtState() { std::lock_guard<ShellMutex> lock(mutex); return caught.state(); }   // control state.caught
    QJsonObject cutsceneState() { std::lock_guard<ShellMutex> lock(mutex); return cutscene.state(); }   // control state.cutscene (FieldCutscene.h)
    // control state.effects / object_shaders (IronObjects.h; the emulator thread, as frame())
    QJsonObject objectsState() const { return objects.state(); }
    void setObjectShaders(bool on) { objects.setEnabled(on); }
    QJsonArray outfitsState() const { return battlePicture->outfitsState(); }   // control state.battle_outfits / vram (BattleOutfits.h)
    // control state.world / world (IronWorld.h; the emulator thread, as frame())
    QJsonObject worldState() const { QJsonObject st = world.state(); st["step_down"] = effectsStepDown.state(); return st; }
    std::string setWorld(const QJsonObject& how)
    {
        if (how.contains("pretend")) effectsStepDown.pretend(how["pretend"].toObject());
        return world.set(how);
    }
    // The end of an emulated frame: the speed's part of the reading, to which this adds the effects' (EffectsStepDown.h; the emulator thread)
    void frameEnd(double now, EffectsWatch::Reading r)
    {
        const melonDS::WorldStatus& did = world.did();
        r.graphicsMs = did.GpuLastMs;
        r.processorMs = did.CpuLastMs;
        r.drawn = did.Drawn;
        r.free = playerFree;
        effectsStepDown.frame(now, r);
    }
    // The speed the game really runs at (FpsCounter.h; the emulator thread): so many frames in so many seconds; paused: none
    void framesRan(int frames, double seconds) { std::lock_guard<ShellMutex> lock(mutex); fpsCounter.measured(frames, seconds); }
    void framesPaused() { std::lock_guard<ShellMutex> lock(mutex); fpsCounter.paused(); }
    void inFront(bool front, double refresh) { effectsStepDown.inFront(front, refresh); }     // (the GUI thread)
    QString controlCoop(const QJsonObject& c);
    void testWild(melonDS::u16 species, melonDS::u16 level) { coop.requestTestWild(species, level); }   // control port test_wild
    // control port test_wild with list / mine: as the list's Fight / As mine buttons (fast start too)
    void testWildFromList(melonDS::u16 packed, bool mine) { std::lock_guard<ShellMutex> lock(mutex); tests.startFromList(packed, mine); }
    void openSettings(int tab) { std::lock_guard<ShellMutex> lock(mutex); settingsPage.open(std::max(tab, 0)); stateVersion++; }   // control port settings
    // the touch screen asked for on the map while the game's C-Gear is what it shows: our C-Gear
    // page instead (MenuCGear.cpp). true = ours opened (the touch screen stays down)
    bool cgearInstead() { std::lock_guard<ShellMutex> lock(mutex); return !dsShown.overlaySet && facts.field && !facts.fieldEvent && menus.openCGear(); }
    StatTraining& trainingForTests() { return training; }   // control port stat_training
    void requestTouchToggle() { std::lock_guard<ShellMutex> lock(mutex); touchToggleReq = true; }   // control port touch_screen
    void endTestBattleNow() { std::lock_guard<ShellMutex> lock(mutex); endTestBattle(); }   // control port end_test
    void openTestBattles(int view = 0)   // control port test_menu
    {
        std::lock_guard<ShellMutex> lock(mutex);
        tests.reopen(); tests.setView(view);
    }
private:
    bool coopToggleReq = false;          // (unused since rooms: the menu opens the co-op page)
    bool coopAutoJoined = false;         // IRON_COOP_JOIN: joined once at start (make coop-play)
    // the co-op page (feature menu -> Co-op; CoopPage.h): host, games nearby, join by address, rooms
    CoopPage coopPage{*this, coop};   // (an App screen in the list: AppShell::screens)
    AccountPage accountPage{*this};   // ACCOUNT SYNC (AccountPage.h; an App screen in the list)
    struct { QString trainer; bool saves = false; } accountWanted;   // what the X menu said when its button was pressed
    void coopConfig(std::string& address, std::string& name);
    std::string coopFile;
    QString coopLine;
    QStringList coopToasts;              // chats and waves under the status line
    CoopTag coopTag;                     // the partner's name over their head
    QTransform topScreen;                // DS top-screen pixels -> window (setTopScreen)
    float topAspectShown = 0, bottomAspectShown = 0;   // setScreenAspects
    melonDS::u32 viewMailbox = 0; int viewScan = 0;     // the game's IRONVIEW mailbox (writeViewMailbox)
    FieldPlace::View viewGiven;                          // what writeViewMailbox last wrote for the top screen (lock held; topViewGiven)
    int menuPreHide = 0;                                 // frames the band stays hidden after X, before our menu attaches
    bool xWasDown = false;
    bool menuBandSet = false;                            // the game's band / dim under its field menu hidden (our X menu is up)
    int menuBandMode = 0, menuBandGap = 0;              // 1 X menu / Save (band + dim hidden), 2 a page (band hidden, dim kept); frames bridged
    static constexpr melonDS::u32 MenuBandLayers = 0x0200 | 0x0400 | 0x0800 | 0x1000;   // BG1-3 + OBJ: all but the 3D
    void writeViewMailbox(melonDS::NDS* nds);
    bool topScreenShown = true;
    void coopToggle();
    void paintCoop(QPainter& p, const AppView& v);
    TextUI textUI{animClock};     // the game's text windows (outside battle)
    bool controlTurbo = false;           // setTurbo

    ButtonHold hold;   // buttonsScreens: which screen a held button's press was for

    // The shell's own steps on the field, at every frame's end: the route Pokedex's zone and toast,
    // then (while no cover is up) its page, our Town Map, the story's pages, the Credits page
    void fieldSteps(melonDS::NDS* nds);
    bool coverUp() const;   // a visible screen covers the rest (the title, a Menu, the catch card, ...)

    // --- The shell's own places in the list (design section 3, "What stays in the shell") ---
    // Their state stays the shell's; each is a small App screen over it (nested: it reads the
    // shell's fields). For C++ beginners: a class declared inside another may use its private members.
    class ShellPlace : public AppScreen
    {
    public:
        explicit ShellPlace(AppShell& shell) : shell(shell) {}
    protected:
        AppShell& shell;
    };
    // 2: portrait, the touch screen's frame (TouchFrame.h): drawn at the back (draw only)
    class TouchFrameScreen : public ShellPlace
    {
    public:
        using ShellPlace::ShellPlace;
        const char* name() const override { return "touch_frame"; }
        bool visible() const override { return !shell.touchOverlay.isEmpty(); }
        void paint(QPainter& p, const AppView& v) override;
    };
    // 9: the route Pokedex: the old NEW toast (place banners off: the game's band and the toast)
    // and Select + L, which asks for its page (asked while hidden, as every screen is for buttons;
    // an open page or a cover in front has the buttons first)
    class RouteDexScreen : public ShellPlace
    {
    public:
        using ShellPlace::ShellPlace;
        const char* name() const override { return "route_dex"; }
        bool visible() const override;
        void paint(QPainter& p, const AppView& v) override;
        bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    };
    // 10: the co-op status line, its toasts and the partner's name tag over the field (draw only).
    // The status line is the player's alone: a video leaves it out (AppView::forViewers, paintCoop)
    class CoopLineScreen : public ShellPlace
    {
    public:
        using ShellPlace::ShellPlace;
        const char* name() const override { return "coop_line"; }
        bool visible() const override;
        void paint(QPainter& p, const AppView& v) override { shell.paintCoop(p, v); }
    };
    // 10b: portrait, the touch screen's top band slides it down. Drawn at the back (the frame, 2),
    // tapped here: after every screen in front of the text box, before the text box and the
    // battle panel (D6, the written exception: docs/EMULATOR_UI.md). Taps only.
    class TouchBandScreen : public ShellPlace
    {
    public:
        using ShellPlace::ShellPlace;
        const char* name() const override { return "touch_band"; }
        bool visible() const override;
        void paint(QPainter&, const AppView&) override {}
        bool wantsPoint(QPoint at) const override;
        bool press(QPoint at) override;
    };
    // 27: the event editor's banner, over everything but the loading cover; a click opens its event
    // in the editor (D5)
    class EditorBannerScreen : public ShellPlace
    {
    public:
        using ShellPlace::ShellPlace;
        const char* name() const override { return "editor_banner"; }
        bool visible() const override { return shell.bannerClock.isValid(); }
        bool privateToPlayer() const override { return true; }   // the editor's note to the developer
        void paint(QPainter& p, const AppView& v) override { shell.paintEditorBanner(p, v.winW, v.winH); }
        bool wantsPoint(QPoint at) const override { return shell.bannerRect.contains(at); }
        bool press(QPoint at) override;
    };

    AppView viewFor(const AppScreen& s, int winW, int winH) const;   // the window as this screen sees it now
    AppFrame frameFacts(melonDS::NDS* nds) const;              // this frame as the screens' frame() sees it
    // The whole list, back to front from the front-most visible screen that covers the rest, with
    // the floor (below) and the places (AppScreen::showsUnderCovers) under it
    void paintScreens(QPainter& p, int winW, int winH);
    // What paintScreens draws, back to front: each screen and whether it is drawn under the cover
    // (a place behind it: AppView::underCover). Also state.under_covers (tests)
    struct Painted { AppScreen* screen; bool under; };
    std::vector<Painted> paintList() const;
    // How an input walk ended: no screen took it / a screen took it / a visible every-tap screen or
    // cover stopped it (nothing behind gets it; a key still goes on to the emulator: the window's)
    enum class WalkEnd { Passed, Taken, Stopped };
    struct Walked { WalkEnd end = WalkEnd::Passed; AppScreen* by = nullptr; };   // (by: who took / stopped / covered)
    // THE input walk (review S2): front to back over the list's visible screens (and hidden ones
    // with askHidden: the buttons, a tap anywhere), the first whose ask(screen) is true takes it; a
    // visible screen that takesEveryTap() stops it; one that covers() ends it. Each walk below is
    // a wrapper:
    template <class Ask> Walked walk(Ask ask, bool askHidden = false) const;
    bool keyScreens(int digit);                                 // key() and testKey()
    WalkEnd pressScreens(QPoint at);                            // taken: drag / release go to it
    void buttonsScreens(melonDS::NDS* nds, melonDS::u32& mask);   // (a screen that takes them all: the game gets none)
    // The order-free questions ask the whole list (std::any_of over `screens`, review B2):
    // turbo, hidesControls, the redraw tick, the picture's version, and these two:
    bool walksFree();          // on the map, nothing going on, nothing of ours up: a direction makes the player walk
    bool everyTapUp() const;   // a visible screen takes every tap (our page, a Menu, a cover played by touch)
    bool pageOpen() const;     // an open page: a visible every-tap screen that doesn't cover (Settings, Test battles, co-op)
    MessageTaps msgTaps;
    std::vector<AppScreen*> afterMessages;   // the screens up now that came after a message (noteAfterMessages)
    void noteAfterMessages();
    struct KeyOwner
    {
        const void* page = nullptr;       // (AppScreen::keyPage)
        bool typed = false;               // into a text of it
        bool operator!=(const KeyOwner& o) const { return page != o.page || typed != o.typed; }
    };
    static KeyOwner keyOwnerOf(const AppScreen& s) { return {s.keyPage(), s.typing()}; }
    KeyOwner keyOwner;                    // what took the last key's press (typeKey); no page: nothing of ours
    AppScreen* pressOwner = nullptr;      // the screen that took the last press: drag / release go to it
    struct { std::string press, wheel, key, buttons; } took;   // the screen that took the last of each ("" = none; buttons: the last held ones; state.input_took)
    // AppShellHost: what a screen may ask (the lock is held)
    void redraw() override { stateVersion++; }
    void showGameScreen(int how) override { overlayRequest = how; }
    void touchScreen(bool show) override { (show ? touchToggleReq : touchCloseReq) = true; }
    bool openMenu(melonDS::u16 id) override;
    void activate(int item) override { menuActivate(item); }
    const std::string& dataDir() const override { return romDataDir; }
    const GameFacts& game() const override { return facts; }
    AccountDoor accountDoor() const override { return accountPage.door(); }
    void accountFor(const QString& trainer, bool saves) override { accountWanted = {trainer, saves}; }
    const PanelStyle::PlayerTheme& theme() const override { return battle.theme(); }
    const OverlayClock& clock() const override { return animClock; }
    MessageTaps& messageTaps() override { return msgTaps; }
    FieldPlace::View topViewGiven() const override { return viewGiven; }
    KeyBindings::Hint controlHint(int action) const override;
    bool padInUse() const override;
    UiKeySheet& keySheet() override { return keys; }
    const AffixLines::Key& affixKey() const override { return affixKeyNow; }
    PadPictures pads;
    const PadPictures& padPictures() override { pads.find(romDataDir); return pads; }
    bool overField() const override;
    bool onScreenX() const override { return buttonsOnScreen() && !battle.menuUp(); }

    // the on-screen controls (the lock is held; hidesControls, trainingOpen, controlsUp, controlsShown)
    bool controlsHidden() const;
    bool fingersTaken() const;
    bool controlsThere() const { return touchControlsOn && !fingersTaken() && !controlsHidden(); }
    bool buttonsOnScreen() const;
    bool touchControlsOn = false;   // setTouchControls
    bool menuKeyXWas = false;       // menuKeyX() at the last frame's end (a change is drawn)

    // --- The list of App screens (AppScreen.h; Refactor 6b design sections 2 and 4) ---
    // The adapters over today's objects (ShellScreens.h) and the shell's own places (above), made
    // after every object they hold (declared last).
    TouchFrameScreen touchFrame{*this};
    MenusGhostScreen menusGhost{menus};
    AffixPlatesScreen affixPlates{*this, affixScreens};
    AffixBoxScreen affixBox{*this, affixScreens};
    ChampionScreen championBack{battle.championDemo(), false};
    AffixBanner affixBanner{*this, battle};
    // our own polygons in the game's picture of a battle: what our Pokemon wear, the affixes' effects
    std::shared_ptr<BattlePicture> battlePicture = std::make_shared<BattlePicture>(affixBanner.stage());
    TextBoxScreen textBox{*this, textUI, battle};
    RouteDexScreen routeDexScreen{*this};
    CoopLineScreen coopLineScreen{*this};
    TouchBandScreen touchBand{*this};
    PlaceBannerScreen placeBannerScreen{*this, placeBanner, routeDex};
    RunCard runCard{*this, runs, textUI.popups(), battle};   // a dungeon run's card and badge (RunCard.h)
    BattleBugButton battleBug{*this, battle, roundMenu, runCard};   // the red "!" in battles (BattleBugButton.h)
    int badgeFrames = 0;                             // since the save's badges were last read (fieldSteps)
    MegaCutIn megaCutIn{*this};                     // the trainer's cut-in as a Pokemon Mega Evolves (MegaCutIn.h)
    FollowerCard follower{*this, textUI};            // talking to the follower Pokemon: its portrait, the tap (FollowerCard.h)
    FieldCutscene cutscene{routeDex, opening};       // a cutscene a script asks for, played by the opening (FieldCutscene.h)
    IronObjects objects;                             // the shaders on the game's own effects (IronObjects.h)
    IronWorld world{animClock};                      // the light and weather on the game's map (IronWorld.h)
    EffectsStepDown effectsStepDown;     // ... off by itself on a slow computer
    SaveNews saveNews;                  // the save file can't be written: the note on the map
    bool playerFree = false;             // this frame the player walks: no battle, script, choice, menu or place banner
    ChampionScreen championFront{battle.championDemo(), true};
    TrainingScreen trainingScreen{*this, training, routeDex, coop};
    AffixSummaryScreen affixSummary{*this, affixScreens};
    CatchCardScreen catchCard{caught, textUI};
    TeamPreviewScreen teamPreviewScreen{teamPreview, "team_preview", true};
    NewGameScreen newGameScreen{newGame, "new_game", false};
    MenusScreen menusScreen{menus};
    EditorBannerScreen editorBanner{*this};
    ReportCover reportCover;
    CameraBar cameraBar{{&titleScreen, &opening, &loadingScreen}};   // a phone's camera band (CameraBar.h)
    FpsCounter fpsCounter;              // the frames a second at the top edge (FpsCounter.h)
    // Back to front (design section 4's order, its numbers): drawing walks it back to front, every
    // input front to back (AppScreen.h). The one exception is written: the touch screen's band
    // (10b) is tapped in front of the text box though its frame (2) is drawn at the back (D6).
    std::vector<AppScreen*> screens{
        &loadingFade,         // 1  the loading cover fading out (draw only)
        &touchFrame,          // 2  portrait: the touch screen's frame (draw only)
        &menusGhost,          // 3  the X menu's list sliding out (draw only)
        &affixPlates,         // 4  affixes on the party plates (draw only)
        &affixBox,            // 5  the PC box's tier (draw only)
        &championBack,        // 6  Bianca's demo: the spotlight (draw only)
        &battle,              // 7  the battle panel (with its level-up card)
        &battleBug,           // 7d the red "!" of a battle and its menu
        &affixBanner,         // 7c a legendary's affix acts: its banner (draw only)
        &coopWait,            // 7a a shared battle's white opening: the wait card (draw only)
        &textBox,             // 8  the game's text windows
        &follower,            // 8a the follower Pokemon's portrait beside the text box; a tap on it
        &routeDexScreen,      // 9  the route Pokedex: the old NEW toast, Select + L
        &coopLineScreen,      // 10 the co-op line (draw only; the line itself is the player's alone)
        &touchBand,           // 10b portrait: the touch screen's band (taps only, D6)
        &placeBannerScreen,   // 11 the place banner, the season card
        &runCard,             // 11a a dungeon run's badge and card (in front of the battle panel and the text box)
        &megaCutIn,           // 11b the trainer's cut-in of a Mega Evolution, and its Skip
        &testQuick,           // 13 a test battle's quick bar
        &reportNote,          // 14 "Report saved" (draw only)
        &roundMenu,           // 15 the round button and its menu
        &settingsPage,        // 16 the Settings page
        &tests,               // 17 Test battles' list
        &vsPrompt,            // 12 the VS prompt: in front of 16 and 17 (D8 b); the co-op page hides it
        &coopPage,            // 18 the co-op page
        &championFront,       // 19 Bianca's demo: the ribbon and her card (draw only)
        &titleScreen,         // 20 the title (a cover)
        &trainingScreen,      // 21 stat training (a cover)
        &affixSummary,        // 22 the affix summary / party card (a cover)
        &catchCard,           // 23 the catch card (a cover)
        &teamPreviewScreen,   // 24 Pick four (a cover)
        &newGameScreen,       // 25 the new-game page (a cover)
        &opening,             // 25a the opening (a cover; in front of the new-game page it follows)
        &pocketCard,          // 25b the Pocket Dimension's load card (behind the Menus: a Menu hides it)
        &menusScreen,         // 26 the Menus (a cover)
        &moves.offer,         // 26b a move offer's card (a cover while up; the first Skip's hint)
        &moves.page,          // 26c the Moves page (a cover while up: over our party screen and the summary card)
        &accountPage,         // 26c2 the account pages (a cover while up: the X menu and its Save run behind them for a gift)
        &keyBindings,         // 26d the Keys and buttons page (a cover while up: over Options or the Settings page)
        &keys,                // 26e the keyboard that slides up over whichever page asked for it (takes every tap while up)
        &editorBanner,        // 27 the event editor's banner
        &loadingScreen,       // 28 the loading screen (a cover)
        &cameraBar,           // 29 the bar where a phone's camera is (draw only)
        &fpsCounter,          // 29b the frames a second (draw only)
        &reportCover,         // 30 the report page over a game that runs on (draws nothing, takes everything)
    };
    // The floor (Q1 a, 2026-12-08; the written exception next to D6): these back places are drawn
    // under every cover, as they always were, though a cover hides everything else behind it.
    const std::vector<const AppScreen*> floor{&loadingFade, &touchFrame, &menusGhost, &affixPlates};
    // Who reads the game each frame, in its own order (AppScreen::frame; design section 8, risk 1):
    // two hand-written lists the shell runs at two points of frame(), between its own steps, so
    // every read stays where it was (Q2 a, 2026-12-08). Just after the battle's read and store
    // (the facts and the battle's State of this frame), before "End test battle" is driven:
    std::vector<AppScreen*> frameAfterRead{&affixBanner, &loadingScreen, &tests, &reportNote, &opening, &cutscene};
    // At the frame's end, with the scene known:
    std::vector<AppScreen*> frameAtEnd{&titleScreen, &pocketCard, &runCard, &battleBug, &follower, &textBox, &megaCutIn, &keys, &cameraBar};
};

#endif

