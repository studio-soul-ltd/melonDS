/*
    Duotone: the Settings page (GPL-3.0, same as melonDS). docs/EMULATOR_BATTLE_UI.md (the feature
    menu), docs/MENUS.md "App screens in the shell".

    The Settings page (feature menu): five tabs.
      Audio  Master / Music / Sound effects volume, 0-100% in steps of 10 (global config
             Duotone.MasterVolume / MusicVolume / EffectsVolume; EmuInstance::ironVol*: the music is
             ours, IronMusic, and the game's own output is its effects and cries, so each has a knob)
      Video  renderer, internal resolution, polygon splitting, fast-forward speed, VSync (PC), battle
             effects, the selection's two, place banners
             World effects (Duotone.WorldEffects: 0 off, 1 subtle, 2 strong; a device's default: WorldLooks.h; IronWorld.h;
             OpenGL only); under it its pieces' own: Window light, People's shadows indoors, Room darkness
             (-1 the same as World effects, 0-2 as it: EffectsStepDown.h; greyed while they can do nothing)
      Game   Skip the title (Duotone.SkipTitle: off = the emulator holds L + R while the game starts,
             which src/code/save/quick_continue.cpp reads as "show the title", and no quick start)
             Targets next to the circle (Duotone.TargetsByCircle, default off: the battle's targets
             are tapped on the glowing HP boxes; on = pills in the move list's rows)
             HP box size (Duotone.HpBoxSize: 0 Auto (Large on a phone), 1 Small, 2 Normal, 3 Large,
             4 Extra large; BattlePanel::hpScaleWanted); not shown while the battle has its new look
             Hold a sprite to see its artists (Duotone.SpriteCredits, default on: SpriteCredits.h)
             Duotone popups (Duotone.FieldPopups, default on: FieldPopups.h; off = the game's white menus)
             Show the pick-four tutorial again (GamePickLessonRow; card 2el81a6e): clears the save's
             play bit, so Pick four's question (PickLesson.h) comes back; pressable once it was answered
             Battles on the engine (Duotone.EngineBattles: IronEngine::UseSetting, mode 2 / 0;
             IRON_ENGINE_BATTLES=0 / 1 in the environment wins). Engine 12 (2026-12-01): shown
             only to developers (IRON_DEV=1 / IRON_DEV_BUILD, IronEngine::DevSwitches); players
             always battle on the engine and never see it
      More   (2026-12-02, the fold: what the round button's map menu had besides the X menu's
             Duotone row) Debug report, Save battle log, Credits (a page: the sprites' artists and
             tools/release/credits.json; SpriteCredits::PaintPage); in a developer's build (not IRON_RELEASE)
             also Test battles, Dev room / Leave dev room, Capture frames, Play the prologue (MoreRows)

    More rows than MostShown scroll (MenuScroll.h): a drag, the wheel, or the cursor going past the last
    one. A tap picks when the finger lifts, on the row it was pressed on. While the cursor's row is scrolled out of view
    the first press of a direction or A only brings the cursor to a row in view.

    An App screen (AppScreen.h; Refactor 6b step 6, entry 16 of the shell's list, AppShell::screens):
    every tap, and every DS button, is its own while it is open. Owned by the App shell, which
    walks it with the rest of the list. The settings' effects
    stay the shell's (change: the row changed, dir -1 / +1; the shell's applySetting writes the
    config and tells the parts that read it), and so do the facts the rows show beyond the config
    (factsNow, asked in layout() before each paint). It takes the shell's raw button edges (AppButtons: it never
    repeated held directions).

    Threads: buttons() on the emulator thread, paint() / press() / drag() / release() / wheel() /
    state() on the GUI thread, all with the shell's mutex held.
*/
#ifndef SETTINGSPAGE_H
#define SETTINGSPAGE_H

#include <algorithm>
#include <functional>
#include <string>

#include <QRect>
#include <QStringList>

#include "AppScreen.h"
#include "MenuScroll.h"
#include "WorldLooks.h"
#include "types.h"

namespace Config { class Table; }
class FastForward;

class SettingsPage : public AppScreen
{
public:
    explicit SettingsPage(AppShellHost& host) : host(host) {}
    const char* name() const override { return "settings_page"; }
    static constexpr int Tabs = 5;   // 0 Audio, 1 Video, 2 Game, 3 Controls, 4 More
    // Video: the "Battle effects" row (after VSync on the PC; Android has no VSync row)
#ifdef __ANDROID__
    static constexpr int FxRow = 4;
#else
    static constexpr int FxRow = 5;
#endif
    static constexpr int WorldRow = FxRow + 4;   // Video: "World effects" (after Battle effects, the selection's two, place banners)
    static constexpr const char* WorldNames[] = {"Off", "Subtle", "Strong"};   // DRAFT wording (WorldLooks::Strength)
    static constexpr int WorldChoices = 3;
    // ... then its pieces with a setting of their own, the last rows (WorldLooks::Piece, in its order); DRAFT wording
    static constexpr int WorldLastRow = WorldRow + WorldLooks::Pieces - 1;
    static constexpr int FullScreenRow = WorldLastRow + 1;   // (the Options page's only, and its first: this page doesn't show it)
    static constexpr int FpsCounterRow = FullScreenRow + 1;   // (the Options page's only too, and its last)
    static constexpr WorldLooks::Piece PieceOfRow(int row) { return WorldLooks::Piece(row - WorldRow); }
    static constexpr const char* PieceNames[] = {"World effects", "Window light", "People's shadows indoors", "Room darkness"};
    static constexpr int PieceChoices = 4;       // the same as World effects, then WorldNames
#ifdef IRON_RELEASE
    static constexpr int MoreRows = 3;   // More: Debug report, Save battle log, Credits
#else
    static constexpr int MoreRows = 7;   // + Test battles, Dev room, Capture frames, Play the prologue (developers)
#endif
    // the Controls tab's first on-screen stick row (after the analog stick's 5 and Android's 2 controller rows)
#ifdef __ANDROID__
    static constexpr int ControlsTouchRow = 7;
#else
    static constexpr int ControlsTouchRow = 5;
#endif
    // Controls: "Keys and buttons", there only on a device that has the page (KeyBindingsPage::Offered:
    // never one with the on-screen stick's rows, so in their place)
    static constexpr int ControlsKeysRow = ControlsTouchRow;
    // Game: "HP box size", for today's battle look only: the new look's boxes have one size, so there the row
    // is left out (the saved value stays, for today's look)
    static constexpr int GameHpBoxRow = 3;
    // Game: "Show the pick-four tutorial again", then (developers) "Battles on the engine", the last
    static constexpr int GamePickLessonRow = 6, GameEngineRow = 7;
    static constexpr int GameFollowerRow = 8, GameLiveBoardsRow = 9, GameOutfitsRow = 10, GameMegaSceneRow = 11, GameBattlePlacesRow = 12;   // (the Options page's only: this page doesn't show them)
    // the most rows a tab has (rowCount()): Video's WorldLastRow + 1, Controls' ControlsTouchRow + 2 on a
    // phone layout, More's MoreRows, Game's GameEngineRow + 1. hits.rows' size
    static constexpr int MaxRows = std::max({WorldLastRow + 1, ControlsTouchRow + 2, MoreRows, GameEngineRow + 1});

    // the rows a tab shows at once, as large as they have always been: Video's before its last three
    static constexpr int MostShown = WorldRow + 1;

    // what a row's change does (the shell's applySetting): tab, row, dir -1 / +1 (toggles flip either way)
    std::function<void(int tab, int row, int dir)> change;
    // what the rows show besides the config and the game's facts (AppShellHost::game(): on the
    // map, for More's Test battles and Dev room): the shell's own, asked in layout() before each paint
    struct Facts
    {
        Config::Table* cfg = nullptr;   // the global config (every row's value)
        const FastForward* fastForward = nullptr;   // a co-op guest's speed is the host's, not the config's
        bool devRoom = false;           // in a dev room (More: "Leave dev room")
        qreal hpScale = 1;              // the HP boxes' Auto size (Game: "Auto (Large)")
        bool newBattleLook = false;     // the battle has its new look (Game: no "HP box size")
        bool rosa = false;              // the save's player is Rosa (the credit cards' colours)
        std::string romDir;             // battle_data.tsv's folder (the Credits page's data)
        bool pickLessonAnswered = false;// the save answered Pick four's question (Game: "Show again" pressable)
    };
    std::function<Facts()> factsNow;   // (the shell's; no config yet = nothing to paint)

    bool isOpen() const { return openNow; }
    // open at the tab (-1: the last one), the cursor on the first row
    void open(int tab = -1);
    void close() { openNow = false; creditsUp = false; }
    // More -> Credits: the old page (SpriteCredits::PaintPage) inside this one
    void openCredits() { openNow = true; tabNow = 4; creditsUp = true; scroll = 0; }
    void showCredits() { creditsUp = true; scroll = 0; }   // (from More, the page already open)
    bool creditsShown() const { return openNow && creditsUp; }
    int tab() const { return tabNow; }
    int cursor() const { return cursorNow; }
    int rowCount() const;   // the tab's rows (Close is one more for the cursor)

    // --- the App screen interface (AppScreen.h) ---
    bool visible() const override { return openNow; }
    bool takesEveryTap() const override { return true; }   // (while open: visible())
    bool hidesControls(const AppView&) const override { return true; }   // played by touch: tap, drag, Close
    void layout(const AppView&) override { if (factsNow) facts = factsNow(); }   // the rows' facts now
    // Emulator thread: every DS button is the page's while it's open (the game gets none)
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    // a point is the page's: Close, a row (the tabs and the Credits page aren't: the phone's
    // controls stay usable there)
    bool wantsPoint(QPoint at) const override;
    // a touch (window pixels): always taken while open
    bool press(QPoint at) override;
    void drag(QPoint at) override;                // the rows, or the Credits page, scrolled
    void release(QPoint at, bool lost) override;  // the drag ends; not dragged: the row under it is picked
    bool wheel(int steps) override;               // true = scrolled
    bool animating() override { return openNow && !creditsUp && rowsScroll.moving(); }
    void paint(QPainter& p, const AppView& v) override;
    void saveHits() override { savedHits = hits; savedScroll = rowsScroll; }
    void restoreHits() override { hits = savedHits; rowsScroll = savedScroll; }

    // where Close and the rows were painted (the shell keeps the window's across a test's picture)
    struct Hits { QRect rows[MaxRows], list, close; QStringList values; } hits;    // (rows: empty when scrolled out of view; list: all of them; values: what each row says)

    QJsonObject state() const override;   // open, tab, cursor, rows, credits, rows_at, close (window pixels)
    QString act(const QJsonObject& args) override;

private:
    AppShellHost& host;
    int rowAt(QPoint at) const;         // the row painted there, -1: none
    bool hpBoxRowHidden() const { return tabNow == 2 && facts.newBattleLook; }
    // the setting on the tab's row `shown`: its number for change (one on, after a row that is left out)
    int settingAt(int shown) const { return hpBoxRowHidden() && shown >= GameHpBoxRow ? shown + 1 : shown; }
    void toTab(int tab) { tabNow = tab; cursorNow = 0; rowsScroll.reset(); }

    Hits savedHits;
    MenuScroll rowsScroll, savedScroll;
    Facts facts;
    bool openNow = false;
    int tabNow = 0, cursorNow = 0;
    QRect tabRects[Tabs];
    bool creditsUp = false;
    qreal scroll = 0, scrollMax = 0;
    qreal pitch = 100;                  // a wheel step / the D-pad's speed (from the page's height)
    QRect creditsBackRect;              // the Credits page's Back button (window)
    struct { bool on = false; qreal y0 = 0, scroll0 = 0; } creditsPress;   // a drag on the Credits page
};

#endif
