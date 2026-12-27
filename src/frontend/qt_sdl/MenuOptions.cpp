/*
    Duotone: Options in the Duotone look (GPL-3.0, same as melonDS). A screen on the menu framework
    (MenuScreens.h, docs/MENUS.md "Options"), from mock-up B (build/mockups/B/options.html): one
    page in tabs, Game / Battle / Sound / Video / Controls / More, with the game's own options
    (text speed, battle scene, battle style, sound, save before IR) beside every Duotone setting,
    and the new-game settings shown locked ("SET AT NEW GAME").

    X -> Options in our X menu (and the X menu's Duotone "Settings") opens this instead of the
    game's Options app (overlay 140): the field menu keeps holding the field and the game's side
    (src/code/menu/options_screen.h) only changes the mailbox's screen to 50. The game's options
    are read live from the save's config block (a u16; options_screen.h has the bits) and every
    change is a command the game's side carries out at once with the game's own setters (sound also
    tells the sound driver, as overlay 140 does). There is no Confirm: a change applies at once and
    B goes back to the X menu, everything kept.

    Duotone's own settings are the emulator's config (Duotone.*, melonDS's 3D / screen keys, the
    stick's), changed through the old Settings page's code (MenuOptionsBridge::change ->
    AppShell::applySetting) so their side effects (volumes, the renderer, the battle panel's
    switches) stay in one place. The old page (SettingsPage) stays for where this
    screen can't come up (in battle, before the map; the control port's `settings`).

    The game's data (the mailbox's +0x40 block for screen 50, options_screen.h OptionsData):
      +0x00 the config block's address, +0x04 u16 its bits as published, +0x06 u16 the last option
      set, +0x08 u32 changes carried out, +0x0C GameData, +0x10 the player's info, +0x14 the money /
      badges block.
*/
#include "MenuOptions.h"
#include "MenuScreens.h"

#include <QJsonArray>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "BoardsFeed.h"
#include "Config.h"
#include "EffectsStepDown.h"
#include "IronEngine.h"
#include "IronStickGame.h"
#include "KeyBindingsPage.h"
#include "NewGameSetup.h"
#include "PanelStyle.h"
#include "SettingsPage.h"
#include "MenuScroll.h"

using namespace melonDS;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

std::function<void(int, int, int)> MenuOptionsBridge::change;
bool MenuOptionsBridge::followers = false;

namespace
{
// the game's side (options_screen.h): its commands, refusals and results are IronMailbox::Menu's (IRONMENU_reader.h)
// the game's options (OptionsOption) and their bits in the config block
int GameValue(u16 bits, int option)
{
    switch (option)
    {
    case OptTextSpeed: return std::min(2, bits & 0xF);
    case OptBattleScene: return (bits >> 7) & 1;
    case OptBattleStyle: return (bits >> 6) & 1;
    case OptSound: return (bits >> 4) & 3 ? 1 : 0;
    default: return (bits >> 9) & 1;
    }
}

// menu_act {"act": "options_screen", "on": false} / IRON_NO_MENU_OPTIONS=1: the game's own Options
bool g_optionsWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_OPTIONS");

// the old Settings page's tabs (SettingsPage::tab)
enum : int { OldAudio = 0, OldVideo = 1, OldGame = 2, OldControls = 3, OldMore = 4 };
#ifdef __ANDROID__
constexpr int FxRow = 4;   // (SettingsPage::FxRow: Android has no VSync row)
#else
constexpr int FxRow = 5;
#endif

enum Tab : int { TabGame = 0, TabBattle, TabSound, TabVideo, TabControls, TabMore, TabCount };
const char* const TabNames[TabCount] = {"Game", "Battle", "Sound", "Video", "Controls", "More"};
const char* const TabKeys[TabCount] = {"game", "battle", "sound", "video", "controls", "more"};

// An Action row: done in place (the old Settings page's row, through MenuOptionsBridge::change), or
// after the menu has closed (AppShell::menuActivate's numbers)
enum : int { InPlace = -1 };

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
}

bool MenuOptionsWanted() { return g_optionsWanted; }
void MenuOptionsSetWanted(bool on) { g_optionsWanted = on; }

class MenuOptions : public Menu
{
public:
    // One row of the page. Kinds: Choice = a segment per value; Level = 0-100 in tens (- bar +);
    // Step = ◀ value ▶ through `opts`; Action = one button; Locked = the new-game settings (greyed).
    enum Kind { Choice, Level, Step, Action, Locked };
    struct Row
    {
        QString key, label, note, help;
        Kind kind = Choice;
        QStringList opts;
        int value = 0;               // the option shown as chosen (Level: 0-100)
        bool enabled = true;
        int game = -1;               // a game option (OptTextSpeed ...)
        std::vector<int> gameValues; // segment -> the game's value
        int oldTab = -1, oldRow = -1;// a Duotone setting: the old Settings page's row
        bool toggle = false;         // (Duotone) one change flips it, whichever way
        int page = InPlace;          // (Action) menuActivate's number once the menu has closed, or InPlace
        QString done;                // (Action, in place) what the page says once it's done
    };

    // ---- reading (emulator thread) -------------------------------------------------------------
    bool read(const MenuReader& r) override
    {
        const u32 config = r.d32(OptionsData::OffConfig);
        if (!g_optionsWanted || !MenuReader::ram(config)) return false;
        bits = r.rd16(config);
        haveBits = true;
        const u32 res = r.d32(OptionsData::OffResults);
        if (res != results) pendingSet = false;   // (a change carried out: its result counts up)
        results = res;
        const u32 gameData = r.d32(OptionsData::OffGameData);
        if (MenuReader::ram(gameData)) settings = NewGameSetup::CurrentSettings(r.nds, gameData + 0x114);
        if (u32 pi = r.d32(OptionsData::OffPlayerInfo); MenuReader::ram(pi))
        {
            name = r.name(pi);
        }
        return true;
    }

    // (also after each change of the game's: a new question follows it; keep the place)
    void opened() override { pendingSet = false; }

    // ---- the rows ------------------------------------------------------------------------------
    std::vector<Row> rows(int tab) const
    {
        std::vector<Row> out;
        Config::Table cfg = Config::GetGlobalTable();
        auto game = [&](const char* key, const char* label, const char* note, const char* help, int option, QStringList opts,
                        std::vector<int> values) {
            Row r;
            r.key = key; r.label = label; r.note = note; r.help = help; r.kind = Choice; r.opts = opts; r.game = option;
            r.gameValues = values;
            const int v = GameValue(bits, option);
            for (size_t i = 0; i < values.size(); i++) if (values[i] == v) r.value = int(i);
            out.push_back(r);
        };
        auto onOff = [&](const char* key, const char* label, const char* note, const char* help, int oldTab, int oldRow, bool on,
                         bool enabled = true) {
            Row r;
            r.key = key; r.label = label; r.note = note; r.help = help; r.kind = Choice; r.opts = {"On", "Off"};
            r.value = on ? 0 : 1; r.oldTab = oldTab; r.oldRow = oldRow; r.toggle = true; r.enabled = enabled;
            out.push_back(r);
        };
        auto locked = [&](const char* key, const char* label, const char* help, u16 offBit) {
            Row r;
            r.key = key; r.label = label; r.help = help; r.kind = Locked; r.opts = {"On", "Off"};
            r.value = settings & offBit ? 1 : 0; r.enabled = false;
            out.push_back(r);
        };
        auto level = [&](const char* key, const char* label, const char* help, int oldRow, const char* cfgKey) {
            Row r;
            r.key = key; r.label = label; r.note = "Duotone"; r.help = help; r.kind = Level; r.oldTab = OldAudio; r.oldRow = oldRow;
            r.value = std::clamp(cfg.GetInt(cfgKey), 0, 100);
            out.push_back(r);
        };
        auto step = [&](const char* key, const char* label, const char* note, const char* help, int oldTab, int oldRow, QStringList opts,
                        int value, bool enabled = true) {
            Row r;
            r.key = key; r.label = label; r.note = note; r.help = help; r.kind = opts.size() <= 4 ? Choice : Step; r.opts = opts;
            r.value = std::clamp(value, 0, int(opts.size()) - 1); r.oldTab = oldTab; r.oldRow = oldRow; r.enabled = enabled;
            out.push_back(r);
        };
        auto action = [&](const char* key, const char* label, const char* button, const char* help, int oldRow, int page, bool enabled = true) {
            Row r;
            r.key = key; r.label = label; r.note = "Duotone"; r.help = help; r.kind = Action; r.opts = {button};
            r.oldTab = OldMore; r.oldRow = oldRow; r.page = page; r.enabled = enabled;
            out.push_back(r);
        };

        if (tab == TabGame)
        {
            game("text_speed", "Text speed", "game option · Slow is the original game's speed, Fast is instant",
                 "Text speed: how fast messages print. Slow is the speed Black 2 shipped with; Fast prints a whole box at once.",
                 OptTextSpeed, {"Slow", "Mid", "Fast"}, {0, 1, 2});
            onOff("skip_title", "Skip the title", "Duotone · Continue goes straight to the map",
                  "Skip the title: a saved game starts on the map, with no logos, title or menu.", OldGame, 0, cfg.GetBool("Duotone.SkipTitle"));
            game("save_before_ir", "Save before connecting", "game option (\"Save before IR\")",
                 "Save before connecting: the game saves before the C-Gear's infrared link starts.", OptSaveBeforeIR, {"Save", "Don't"}, {1, 0});
            if (MenuOptionsBridge::followers)   // (the save's own: a play bit, AppShell::applySetting)
                onOff("follower", "Follower", "Duotone · your first Pokémon walks with you",
                      "Follower: the first Pokémon of your party walks behind you. Face it and press A, or tap it, to see how it feels.",
                      OldGame, SettingsPage::GameFollowerRow, !(settings & NewGameSetup::FollowerOff));
            if (const BoardsFeed* boards = BoardsFeed::Shared(); boards && boards->possible())
                onOff("live_boards", "New lines on the gate signs", "Duotone · asks our server, at start and while you play",
                      "New lines on the gate signs: we write them now and then. The game asks our server for them and sends nothing about you or your save.",
                      OldGame, SettingsPage::GameLiveBoardsRow, cfg.GetBool("Duotone.LiveBoards"));
            onOff("sprite_credits", "Hold a sprite to see its artists", "Duotone",
                  "Hold a Pokémon's sprite (summary, battle) for a card with the people who made it.", OldGame, 4, cfg.GetBool("Duotone.SpriteCredits"));
            {
                // Pick four's question and tutorial (PickLesson.h, card 2el81a6e): asked once a save;
                // the shell clears the save's play bit (applySetting), so the question comes back
                const bool taught = settings & NewGameSetup::PickFourTaught;
                action("pick_lesson", "Show the pick-four tutorial again", "Show again",
                       taught ? "The \"Played VGC-style battles before?\" question and its tutorial come back before your next Pick four."
                              : "The pick-four question shows before your next Pick four already.",
                       SettingsPage::GamePickLessonRow, InPlace, taught);
                out.back().oldTab = OldGame;
                out.back().note = taught ? "Duotone · the question comes back before your next pick" : "Duotone · it shows before your next pick";
                out.back().done = "Done: the pick-four question comes back before your next Pick four.";
            }
            locked("affixes", "Affixes and rarity", "Affixes and rarity: chosen when the game was started, kept for this save.", NewGameSetup::NoAffixes);
            locked("level_cap", "Level cap", "Level cap: chosen when the game was started, kept for this save.", NewGameSetup::NoLevelCap);
            if (settings & NewGameSetup::PocketOn)   // (only a game that has it says so; never off here)
                locked("pocket", "Pocket Dimension (WIP)", "Pocket Dimension: unfinished. Chosen when the game was started, kept for this save.", 0);
        }
        else if (tab == TabBattle)
        {
            game("battle_scene", "Battle scene", "game option · move animations",
                 "Battle scene: Off skips the moves' animations.", OptBattleScene, {"On", "Off"}, {0, 1});
            {
                // Shift asks "Will you switch?" after you knock out a foe in a single battle. Every
                // player battle runs on the battle engine (docs/BATTLE_ENGINE.md), which never asks:
                // the option is the save's, kept, but it does nothing in Duotone (shown greyed).
                game("battle_style", "Battle style", "game option · the battle engine never offers the switch: Set always",
                     "Battle style: Duotone's battles run on its battle engine, which never asks to switch after a knockout.",
                     OptBattleStyle, {"Shift", "Set"}, {0, 1});
                out.back().enabled = false;
            }
            onOff("direct_battle", "Direct battle controls", "Duotone",
                  "Direct battle controls: the battle screen's choices go straight into the battle.", OldGame, 2, cfg.GetBool("Duotone.DirectBattle"));
            onOff("targets_circle", "Targets next to the circle", "Duotone",
                  "Targets next to the circle: pick targets as pills by the moves, instead of tapping the HP boxes.", OldGame, 1,
                  cfg.GetBool("Duotone.TargetsByCircle"));
            step("hp_boxes", "HP box size", "Duotone", "HP box size: the battle's HP boxes, bars and party balls (Auto: bigger on a phone).",
                 OldGame, 3, {"Auto", "Small", "Normal", "Large", "Extra large"}, cfg.GetInt("Duotone.HpBoxSize"));
            locked("numbers", "Battle panel numbers", "Battle panel numbers: chosen when the game was started, kept for this save.", NewGameSetup::NoNumbers);
            locked("pick_four", "Pick four", "Pick four: chosen when the game was started, kept for this save.", NewGameSetup::NoPickFour);
#ifndef IRON_RELEASE
            // (not compiled into the player build: tools/release/check.py DEV_STRINGS)
            if (IronEngine::DevSwitches())
                onOff("engine_battles", "Battles on the engine (developer)", "Duotone · developers",
                      "Battles on the engine: off = the game's own battle code (developers only).", OldGame, SettingsPage::GameEngineRow,
                      cfg.GetBool("Duotone.EngineBattles"), true);
#endif
        }
        else if (tab == TabSound)
        {
            game("sound", "Sound", "game option", "Sound: stereo or mono.", OptSound, {"Stereo", "Mono"}, {0, 1});
            level("master_volume", "Master volume", "Master volume: everything Duotone plays.", 0, "Duotone.MasterVolume");
            level("music_volume", "Music", "Music: the game's music.", 1, "Duotone.MusicVolume");
            level("effects_volume", "Sound effects and cries", "Sound effects and cries.", 2, "Duotone.EffectsVolume");
        }
        else if (tab == TabVideo)
        {
            const bool gl = cfg.GetInt("3D.Renderer") != 0;
            step("renderer", "3D renderer", "Duotone", "3D renderer: OpenGL draws at a higher resolution and shows Duotone's effects.",
                 OldVideo, 0, {"Software", "OpenGL"}, gl ? 1 : 0);
            out.back().toggle = true;
            {
                QStringList res;
                for (int s = 1; s <= 8; s++) res << QString("%1x (%2 × %3)").arg(s).arg(256 * s).arg(192 * s);
                step("resolution", "Internal resolution", gl ? "Duotone" : "Duotone · OpenGL only", "Internal resolution: the 3D's size (OpenGL).",
                     OldVideo, 1, res, std::clamp(cfg.GetInt("3D.GL.ScaleFactor"), 1, 8) - 1, gl);
            }
            onOff("better_polygons", "Improved polygon splitting", gl ? "Duotone" : "Duotone · OpenGL only",
                  "Improved polygon splitting: fewer seams in the 3D (OpenGL).", OldVideo, 2, cfg.GetBool("3D.GL.BetterPolygons"), gl);
            {
                static const double speeds[4] = {120, 180, 240, 1000};
                const double ff = cfg.GetDouble("FastForwardFPS");
                int i = 3;
                for (int k = 0; k < 4; k++) if (ff <= speeds[k] + 1) { i = k; break; }
                step("fast_forward", "Fast forward speed", "Duotone", "Fast forward speed: how fast fast forward runs.", OldVideo, 3,
                     {"2x", "3x", "4x", "Max"}, i);
            }
#ifndef __ANDROID__
            onOff("vsync", "VSync", "Duotone", "VSync: waits for the screen's refresh.", OldVideo, 4, cfg.GetBool("Screen.VSync"));
#endif
            onOff("battle_effects", "Battle effects", "Duotone · Mega / rarity flashes", "Battle effects: the Mega Evolution burst and the rarity flashes.",
                  OldVideo, FxRow, cfg.GetBool("Duotone.BattleEffects"));
            onOff("animated_selection", "Animated selection", "Duotone", "Animated selection: the highlight's colours run round its edge.",
                  OldVideo, FxRow + 1, cfg.GetBool("Duotone.AnimatedSelection"));
            step("selection_colour", "Selection colour", "Duotone", "Selection colour: your character's colours, or the game's steel blue.",
                 OldVideo, FxRow + 2, {"My character", "Classic"}, cfg.GetBool("Duotone.SelectionClassic") ? 1 : 0);
            out.back().toggle = true;
            step("world_effects", "World effects", gl ? "Duotone · light on the map" : "Duotone · OpenGL only",
                 "World effects: light and weather drawn over the map.", OldVideo, SettingsPage::WorldRow,
                 QStringList(std::begin(SettingsPage::WorldNames), std::end(SettingsPage::WorldNames)),
                 gl ? EffectsStepDown::Now(cfg) : WorldLooks::Off, gl);
            // its pieces with a setting of their own
            static constexpr struct { const char* key; const char* help; } pieces[] = {
                {"window_light", "Window light: the sunbeams through a room's windows and the light on its floor. Same: as strong as World effects."},
                {"people_shadows", "People's shadows indoors: soft ones on the floor, away from a room's windows. Same: as strong as World effects."},
                {"room_darkness", "Room darkness: rooms darker and warmer, so their light shows. Off: as bright as in the game. Same: as World effects."}};
            for (int row = SettingsPage::WorldRow + 1; row <= SettingsPage::WorldLastRow; row++)
            {
                const WorldLooks::Piece piece = SettingsPage::PieceOfRow(row);
                const bool matters = EffectsStepDown::Matters(cfg);
                const char* note = matters ? "Duotone" : !gl ? "Duotone · OpenGL only" : "Duotone · World effects is off";
                step(pieces[row - SettingsPage::WorldRow - 1].key, SettingsPage::PieceNames[piece], note, pieces[row - SettingsPage::WorldRow - 1].help,
                     OldVideo, row, QStringList {"Same"} + QStringList(std::begin(SettingsPage::WorldNames), std::end(SettingsPage::WorldNames)),
                     EffectsStepDown::Choice(cfg, piece) - WorldLooks::Same, matters);
            }
        }
        else if (tab == TabControls)
        {
            if (KeyBindingsPage::Offered())
            {
                action("key_bindings", "Keys and buttons", "Change", "Choose your own keys and controller buttons.",
                       SettingsPage::ControlsKeysRow, InPlace);
                out.back().oldTab = OldControls;
                out.back().note = "Duotone · keyboard and controller";
            }
            const IronStick::Settings st = IronStick::Current();
            onOff("stick", "Analog stick", "Duotone · moves, walks menus", "Analog stick: moves the player and walks the menus.", OldControls, 0, st.stick);
            step("stick_side", "Stick", "Duotone", "Stick: which stick moves you.", OldControls, 1, {"Left", "Right"}, st.side, st.stick);
            out.back().toggle = true;
            {
                QStringList dz;
                for (int v = 5; v <= 50; v += 5) dz << QString("%1%").arg(v);
                step("dead_zone", "Dead zone", "Duotone", "Dead zone: how far the stick moves before it counts.", OldControls, 2, dz,
                     int(std::round(st.deadzone * 100)) / 5 - 1, st.stick);
                out.back().kind = Step;
            }
            onOff("push_strength", "Light push turns, full push runs", "Duotone", "Light push turns, a medium one walks, a full one runs.", OldControls, 3,
                  st.strength, st.stick);
            onOff("exact_ff", "Fast forward: one tap = one tile", "Duotone", "Fast forward: a tap moves one tile; menus repeat at the real speed.",
                  OldControls, 4, st.exactFF);
#ifdef __ANDROID__
            step("pad_letters", "Controller A B X Y", "Duotone", "Controller A B X Y: by place like the DS, or by their letters.", OldControls, 5,
                 {"By place", "By letter"}, st.padByLabel ? 1 : 0);
            out.back().toggle = true;
            onOff("pad_hides_touch", "Hide on-screen buttons with a controller", "Duotone", "A controller in use hides the on-screen buttons.",
                  OldControls, 6, st.padHidesTouch);
            constexpr int touchRow = 7;   // (SettingsPage::ControlsTouchRow: after the 5 stick rows + Android's 2)
#else
            constexpr int touchRow = 5;
#endif
            if (phoneLayout)
            {
                // the phone's left side: the D-pad or the on-screen stick (TouchControls, docs/CONTROLLER.md
                // "The on-screen stick"; the old Settings page had these, the fold had lost them)
                step("touch_stick", "On-screen left", "Duotone · the phone's controls",
                     "On-screen left: the D-pad, a stick where your thumb lands, or a stick that stays put.", OldControls, touchRow,
                     {"D-pad", "Stick", "Fixed stick"}, std::clamp(st.touchStick, 0, 2));
                step("touch_look", "Stick look", "Duotone", "Stick look: see-through glass, or Duotone's dark card with a blue-to-pink rim.",
                     OldControls, touchRow + 1, {"Glass", "Duo"}, st.touchLook ? 1 : 0, st.touchStick != 0);
                out.back().toggle = true;
            }
        }
        else
        {
            action("debug_report", "Debug report (for a bug report)", "Save", "Debug report: saves what happened for a bug report.", 0, InPlace);
            out.back().done = "Debug report saved.";
            action("battle_log", "Battle log (the last engine battles)", "Save", "Battle log: saves the last battles on the engine.", 1, InPlace);
            out.back().done = "Battle log saved.";
            action("credits", "Credits (sprites, code, licences)", "Open", "Credits: who made the sprites, the code and the licences.", 2,
                   ShellPage::Credits);
#ifndef IRON_RELEASE
            action("test_battles", "Test battles (developer)", "Open", "Test battles (developer).", 3, ShellPage::TestBattles);
            action("dev_room", "Dev room (developer)", "Go", "Dev room / leave it (developer).", 4, ShellPage::DevRoom);
            action("capture", "Capture 2 s of frames (developer)", "Start", "Capture 2 s of frames (developer).", 5, ShellPage::CaptureFrames);
#endif
        }
        return out;
    }

    // Changes `row` to segment / value `to` (Level: 0-100). false = nothing to do / can't.
    bool set(MenuHost& h, const Row& r, int to)
    {
        if (!r.enabled) return false;
        if (r.game >= 0)
        {
            to = std::clamp(to, 0, int(r.gameValues.size()) - 1);
            if (to == r.value) return false;
            h.answer(CmdOptionsSet, u32(r.game), u32(r.gameValues[to]));
            pendingSet = true;
            return true;
        }
        if (!MenuOptionsBridge::change || r.oldTab < 0) return false;
        if (r.kind == Level)
        {
            to = std::clamp(to, 0, 100);
            const int steps = (to - r.value) / 10;
            for (int i = 0; i < std::abs(steps); i++) MenuOptionsBridge::change(r.oldTab, r.oldRow, steps > 0 ? 1 : -1);
            h.redraw();
            return steps != 0;
        }
        to = std::clamp(to, 0, int(r.opts.size()) - 1);
        if (to == r.value) return false;
        if (r.toggle) MenuOptionsBridge::change(r.oldTab, r.oldRow, 1);
        else
            for (int i = 0, n = std::abs(to - r.value); i < n; i++) MenuOptionsBridge::change(r.oldTab, r.oldRow, to > r.value ? 1 : -1);
        h.redraw();
        return true;
    }

    // A (or a tap on an Action row's button)
    void activate(MenuHost& h, const Row& r)
    {
        if (!r.enabled) { message = r.help; h.redraw(); return; }
        if (r.kind == Action)
        {
            if (r.page == InPlace)
            {
                if (MenuOptionsBridge::change) MenuOptionsBridge::change(r.oldTab, r.oldRow, 1);
                message = r.done;
                h.redraw();
                return;
            }
            h.openDuotonePage(r.page);   // (after the game's menu has closed)
            h.close();
            return;
        }
        if (r.kind == Level) { set(h, r, r.value + 10 > 100 ? 0 : r.value + 10); return; }
        if (r.kind == Locked) return;
        set(h, r, (r.value + 1) % std::max<int>(1, int(r.opts.size())));
    }

    // ---- the buttons (emulator thread) ---------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override
    {
        if (pendingSet) return;   // (a change of the game's is being carried out)
        if (p.any() && !message.isEmpty()) { message.clear(); h.redraw(); }
        if (p.b) { h.answer(CmdOptionsBack); return; }
        if (p.start || p.x) { h.close(); return; }
        if (p.l || p.r) { setTab((tab + (p.r ? 1 : TabCount - 1)) % TabCount); h.redraw(); return; }
        const std::vector<Row> rs = rows(tab);
        const int n = int(rs.size());
        if (n == 0) return;
        focus = std::clamp(focus, 0, n);   // n = the Close button (desk)
        if (p.dy && focus < n && !sc.visible(focus)) { focus = std::clamp(sc.nearestVisible(focus), 0, n - 1); sc.show(focus); h.redraw(); return; }   // (a drag left it out of view)
        if (p.dy) { focus = std::clamp(focus + p.dy, 0, phoneLayout ? n - 1 : n); if (focus < n) sc.show(focus); h.redraw(); return; }
        if (focus == n) { if (p.a) h.answer(CmdOptionsBack); return; }
        const Row& r = rs[focus];
        if (p.dx)
        {
            if (r.kind == Level) set(h, r, r.value + 10 * p.dx);
            else if (r.kind == Choice || r.kind == Step) set(h, r, r.value + p.dx);
            h.redraw();
            return;
        }
        if (p.a) activate(h, r);
    }

    void setTab(int t)
    {
        tab = std::clamp(t, 0, TabCount - 1);
        focus = 0;
        sc.reset();
        message.clear();
    }

    // ---- drawing (GUI thread) ------------------------------------------------------------------
    struct Hit { int row; int seg; QRectF r; };   // seg: the segment / -1 minus / +1 plus (Level, Step) / 0 the button (Action)
    struct Hits
    {
        QRectF tabs[TabCount], close, panel, body, bar;
        std::vector<QRectF> rowRects;
        std::vector<Hit> controls;
        qreal rowStep = 1;
    };

    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        const Theme& t = h.theme();
        phoneLayout = c.phone;
        const QColor accent = MenuStyle::OwnPalette() != 0 && MenuStyle::SettingsPage() ? t.title : t.accent(AccentOptions);   // (Settings in a colour direction: its row's)
        Hits H;
        p.setRenderHint(QPainter::Antialiasing);
        Dim(p, c);
        const qreal ox = c.area.center().x() - c.u(c.phone ? 640 : 512), oy = c.top576();
        const qreal E = c.extraH();   // (height past the 576 design: to the rows, the strip on the bottom)
        auto at = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(ox + c.u(x), oy + c.u(y), c.u(w), c.u(hh)); };
        const qreal W = c.phone ? 1280 : 1024;
        const QRectF panel = c.phone ? at(64, 16, 1200, 544 + E) : at(18, 18, 988, 540 + E);
        Panel(p, c, panel, t);
        H.panel = panel;
        const qreal L = c.phone ? 88 : 40, R = c.phone ? 1240 : 984;   // the content's left / right (units)

        // header: the title in Options' green, the line under it, the tabs (a phone: the X too)
        const qreal headY = c.phone ? 36 : 38, headH = c.phone ? 48 : 40;
        Font(p, c, 28);
        Text(p, at(L, headY, 200, headH), Qt::AlignLeft | Qt::AlignVCenter, "Options", accent);
        Font(p, c, 12);
        const qreal tabW = c.phone ? 112 : 92, tabGap = 8;
        const qreal closeW = c.phone ? 56 : 0;
        const qreal tabsRight = R - (c.phone ? closeW + 12 : 0);
        const qreal tabsLeft = tabsRight - TabCount * tabW - (TabCount - 1) * tabGap;
        if (tabsLeft - L > 330)
        {
            // (only where it fits whole: a phone's bigger text would cut it off)
            const QRectF sub = at(L + 128, headY, tabsLeft - L - 140, headH);
            const QString s = "the game's options + Duotone's settings";
            if (QFontMetricsF(p.font()).horizontalAdvance(s) <= sub.width())
                Text(p, sub, Qt::AlignLeft | Qt::AlignVCenter, s, t.textDim);
        }
        for (int i = 0; i < TabCount; i++)
        {
            const QRectF r = at(tabsLeft + i * (tabW + tabGap), headY, tabW, headH);
            H.tabs[i] = r;
            paintSegment(p, c, t, accent, r, TabNames[i], i == tab, true, c.phone ? 16 : 15);
        }
        if (c.phone)
        {
            H.close = at(R - closeW, headY - 4, closeW, closeW);
            Flat(p, c, H.close, c.u(14), t);
            p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
            const QRectF x = H.close.adjusted(H.close.width() * 0.32, H.close.height() * 0.32, -H.close.width() * 0.32, -H.close.height() * 0.32);
            p.drawLine(x.topLeft(), x.bottomRight());
            p.drawLine(x.topRight(), x.bottomLeft());
        }

        // the rows (scrolling when they don't fit)
        const std::vector<Row> rs = rows(tab);
        const int n = int(rs.size());
        const qreal bodyTop = headY + headH + (c.phone ? 16 : 14), bodyBottom = (c.phone ? 474 : 470) + E;
        const QRectF body = at(L - 4, bodyTop, R - L + 8, bodyBottom - bodyTop);
        H.body = body;
        const qreal gap = 8, minH = c.phone ? 60 : 48, maxH = c.phone ? 66 : 58;
        const qreal rowH = std::clamp((bodyBottom - bodyTop - gap * (n - 1)) / std::max(1, n), minH, maxH);
        const int fits = std::max(1, int((bodyBottom - bodyTop + gap) / (rowH + gap) + 0.01));
        const int maxScroll = std::max(0, n - fits);
        // (the view is never pulled to the focus here: only a focus that moves asks, sc.show)
        H.rowStep = c.u(rowH + gap);
        sc.layout(H.rowStep, fits, n);
        sc.step();
        const int scroll = sc.top();
        p.save();
        p.setClipRect(body.adjusted(-c.u(8), maxScroll > 0 ? 0 : -c.u(8), c.u(8), maxScroll > 0 ? 0 : c.u(8)));
        for (int i = scroll; i < n && i < scroll + sc.drawCount(); i++)
        {
            const Row& r = rs[i];
            const QRectF rr = at(L, bodyTop + (i - scroll) * (rowH + gap), R - L, rowH).translated(0, -sc.offsetPx());
            H.rowRects.resize(i + 1);
            H.rowRects[i] = rr;
            paintRow(p, c, t, accent, r, i, rr, i == focus, H);
        }
        p.restore();
        if (maxScroll > 0)   // where in the list: a thin bar at the right edge
        {
            const QRectF track = at(R + 8, bodyTop, 4, bodyBottom - bodyTop);
            H.bar = track.adjusted(-c.u(8), 0, c.u(10), 0);   // (grab it: wider than it's drawn)
            QPainterPath bp;
            bp.addRoundedRect(sc.thumb(track, c.u(12)), c.u(2), c.u(2));
            p.fillPath(bp, t.textDim);
        }

        // the bottom: what the focused row does (or a message), the keys, Close
        const QString help = !message.isEmpty() ? message : focus < n ? rs[focus].help : QString("Back to the X menu. Everything is kept.");
        if (c.phone) Strip(p, c, at(L, 488 + E, R - L, 52), t, help);
        else
        {
            Strip(p, c, at(L, 490 + E, 560, 46), t, help);
            Font(p, c, 11);
            Text(p, at(L + 574, 490 + E, 250, 46), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                 "↑↓ choose · ←→ change · L / R tabs · B back (saved)", t.textDim);
            H.close = at(R - 120, 490 + E, 120, 46);
            Flat(p, c, H.close, c.u(14), t);
            Font(p, c, 16);
            Text(p, H.close, Qt::AlignCenter, "Close", t.text);
            if (focus == n) Focus(p, c, H.close, c.u(14), t);
        }
        if (keep)
        {
            lastHits = H;
            lastRows = rs;
            lastCanvasPhone = c.phone;
        }
        (void)W;
    }

    // a segment / tab: chosen = the light fill with the accent's bar along the bottom
    static void paintSegment(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const QRectF& r, const QString& label, bool chosen,
                             bool enabled, qreal px)
    {
        p.save();
        QPainterPath path;
        path.addRoundedRect(r, c.u(12), c.u(12));
        if (chosen)
        {
            const QColor fill = enabled ? White : Grey2;
            p.fillPath(path, fill);
            QPainterPath bar;
            const QRectF b(r.left() + c.u(4), r.bottom() - c.u(7), r.width() - c.u(8), c.u(5));
            bar.addRoundedRect(b, c.u(2.5), c.u(2.5));
            p.fillPath(bar, enabled ? accent : accent.darker(150));
            Font(p, c, px);
            Text(p, r.adjusted(0, -c.u(2), 0, -c.u(2)), Qt::AlignCenter, label, QColor(24, 28, 38));
        }
        else
        {
            p.fillPath(path, t.surfaceRaised);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            Font(p, c, px);
            QColor col = enabled ? t.text : t.textDim;
            if (!enabled) col.setAlpha(150);
            Text(p, r, Qt::AlignCenter, label, col);
        }
        p.restore();
    }

    void paintRow(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const Row& r, int index, const QRectF& rr, bool focused,
                  Hits& H) const
    {
        // the row's card
        QPainterPath card;
        card.addRoundedRect(rr, c.u(14), c.u(14));
        p.fillPath(card, t.surfaceRaised);
        p.save();
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.drawPath(card);
        p.restore();
        if (focused) DrawSelection(p, card, c.u(4), t);

        // the controls, from the right
        const qreal segH = std::min(rr.height() - c.u(14), c.u(phoneLayout ? 48 : 40));
        const qreal segW = c.u(phoneLayout ? 112 : 96), segGap = c.u(10);
        const qreal cy = rr.center().y() - segH / 2;
        qreal right = rr.right() - c.u(16);
        qreal controlsLeft = right;
        const bool on = r.enabled;
        if (r.kind == Choice || r.kind == Locked)
        {
            const int k = int(r.opts.size());
            qreal w = segW;
            if (k >= 4) w = c.u(phoneLayout ? 92 : 76);
            for (int s = k - 1; s >= 0; s--)
            {
                const QRectF sr(right - w, cy, w, segH);
                right -= w + segGap;
                paintSegment(p, c, t, accent, sr, r.opts[s], s == r.value, on, phoneLayout ? 16 : 15);
                H.controls.push_back({index, s, sr});
            }
            controlsLeft = right;
        }
        else if (r.kind == Level)
        {
            const qreal bw = segH;   // the - / + buttons are square
            const QRectF plus(right - bw, cy, bw, segH);
            const QRectF pct(plus.left() - c.u(70), cy, c.u(62), segH);
            const qreal barW = c.u(phoneLayout ? 260 : 200);
            const QRectF bar(pct.left() - c.u(8) - barW, rr.center().y() - c.u(6), barW, c.u(12));
            const QRectF minus(bar.left() - c.u(12) - bw, cy, bw, segH);
            paintSegment(p, c, t, accent, minus, "−", false, on, 18);
            paintSegment(p, c, t, accent, plus, "+", false, on, 18);
            QPainterPath track;
            track.addRoundedRect(bar, c.u(6), c.u(6));
            p.fillPath(track, t.surface);
            QPainterPath fill;
            fill.addRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * r.value / 100.0, bar.height()), c.u(6), c.u(6));
            p.fillPath(fill, accent);
            Font(p, c, 15);
            Text(p, pct, Qt::AlignRight | Qt::AlignVCenter, QString("%1%").arg(r.value), t.text);
            H.controls.push_back({index, -1, minus});
            H.controls.push_back({index, 1, plus});
            H.controls.push_back({index, 100, bar.adjusted(0, -c.u(14), 0, c.u(14))});   // a tap on the bar: that level
            controlsLeft = minus.left();
        }
        else if (r.kind == Step)
        {
            const qreal bw = segH;
            const QRectF plus(right - bw, cy, bw, segH);
            const QRectF val(plus.left() - c.u(8) - c.u(210), cy, c.u(210), segH);
            const QRectF minus(val.left() - c.u(8) - bw, cy, bw, segH);
            paintSegment(p, c, t, accent, minus, "◀", false, on, 15);
            paintSegment(p, c, t, accent, plus, "▶", false, on, 15);
            paintSegment(p, c, t, accent, val, r.opts.value(r.value), true, on, 15);
            H.controls.push_back({index, -1, minus});
            H.controls.push_back({index, 1, plus});
            H.controls.push_back({index, 0, val});
            controlsLeft = minus.left();
        }
        else   // Action
        {
            const QRectF b(right - segW, cy, segW, segH);
            paintSegment(p, c, t, accent, b, r.opts.value(0), false, on, 15);
            H.controls.push_back({index, 0, b});
            controlsLeft = b.left();
        }

        // the label, its note under it (locked: a SET AT NEW GAME tag beside it)
        const QRectF textR(rr.left() + c.u(20), rr.top(), controlsLeft - rr.left() - c.u(30), rr.height());
        Font(p, c, phoneLayout ? 20 : 19);
        const QFontMetricsF fm(p.font());
        QColor labelCol = on || r.kind == Action ? t.text : t.textDim;
        if (r.kind == Locked)
        {
            Text(p, textR, Qt::AlignLeft | Qt::AlignVCenter, r.label, t.textDim);
            const qreal lw = fm.horizontalAdvance(r.label);
            Font(p, c, 10);
            const QString tag = "SET AT NEW GAME";
            const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(tag) + c.u(16);
            const QRectF tr(textR.left() + lw + c.u(10), rr.center().y() - c.u(11), tw, c.u(22));
            QPainterPath tp;
            tp.addRoundedRect(tr, c.u(8), c.u(8));
            p.fillPath(tp, t.surface);
            Text(p, tr, Qt::AlignCenter, tag, t.textDim);
            return;
        }
        if (r.note.isEmpty()) { Text(p, textR, Qt::AlignLeft | Qt::AlignVCenter, r.label, labelCol); return; }
        const qreal mid = rr.center().y();
        Text(p, QRectF(textR.left(), mid - c.u(24), textR.width(), c.u(24)), Qt::AlignLeft | Qt::AlignBottom, r.label, labelCol);
        Font(p, c, phoneLayout ? 14 : 13);
        Text(p, QRectF(textR.left(), mid + c.u(1), textR.width(), c.u(22)), Qt::AlignLeft | Qt::AlignTop,
             QFontMetricsF(p.font()).elidedText(r.note, Qt::ElideRight, textR.width()), t.textDim);
    }

    // ---- touch (GUI thread) --------------------------------------------------------------------
    // the rows follow the finger (MenuScroll: docs/MENUS.md "Scrolling"; a sideways drag on a
    // volume bar is not a scroll)
    void press(MenuHost& h, QPointF at) override { if (!pendingSet && sc.press(at, lastHits.body, lastHits.bar)) h.redraw(); }
    void drag(MenuHost& h, QPointF, QPointF to) override { if (sc.drag(to)) h.redraw(); }
    void wheel(MenuHost& h, int steps) override { sc.wheel(steps); h.redraw(); }
    bool animating() override { return sc.moving(); }

    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        if (sc.lift(to)) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
        if (pendingSet) return;
        const Hits& H = lastHits;
        auto same = [&](const QRectF& r) { return r.contains(from) && r.contains(to); };
        // (a row half scrolled out: only its part inside the list takes taps)
        auto inList = [&](const QRectF& r) { return same(r) && (H.bar.isEmpty() || (H.body.contains(from) && H.body.contains(to))); };
        message.clear();
        for (int i = 0; i < TabCount; i++)
            if (same(H.tabs[i])) { setTab(i); h.redraw(); return; }
        if (same(H.close)) { h.answer(CmdOptionsBack); return; }
        // a drag along a volume bar sets the level where it's let go
        for (const Hit& hit : H.controls)
        {
            if (hit.seg != 100 || !hit.r.contains(from) || (!H.bar.isEmpty() && !H.body.contains(from)) || hit.row >= int(lastRows.size())) continue;
            focus = hit.row;
            const int v = int(std::round(std::clamp((to.x() - hit.r.left()) / hit.r.width(), 0.0, 1.0) * 10)) * 10;
            set(h, lastRows[hit.row], v);
            h.redraw();
            return;
        }
        for (const Hit& hit : H.controls)
        {
            if (!inList(hit.r) || hit.row >= int(lastRows.size())) continue;
            const Row& r = lastRows[hit.row];
            focus = hit.row;
            if (!r.enabled) { message = r.help; h.redraw(); return; }
            if (r.kind == Choice) set(h, r, hit.seg);
            else if (r.kind == Level) set(h, r, r.value + 10 * hit.seg);
            else if (r.kind == Step) set(h, r, hit.seg == 0 ? (r.value + 1) % int(r.opts.size()) : r.value + hit.seg);
            else if (r.kind == Action) activate(h, r);
            h.redraw();
            return;
        }
        for (size_t i = 0; i < H.rowRects.size(); i++)
            if (inList(H.rowRects[i])) { focus = int(i); if (i < lastRows.size() && !lastRows[i].enabled) message = lastRows[i].help; h.redraw(); return; }
        if (!H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to)) h.answer(CmdOptionsBack);
    }

    bool key(MenuHost& h, int qtKey, const QString&) override
    {
        if (qtKey == Qt::Key_Escape) { h.answer(CmdOptionsBack); return true; }
        return false;
    }

    bool numberKey(MenuHost& h, int digit) override
    {
        if (digit < 1 || digit > TabCount) return false;
        setTab(digit - 1);
        h.redraw();
        return true;
    }

    void refused(int why) override
    {
        pendingSet = false;
        message = why == WhyOptionsValue ? QString("The game doesn't offer that value.")
                  : QString("The game didn't take that (reason %1).").arg(why);
    }

    // ---- control port --------------------------------------------------------------------------
    QJsonObject state() const override
    {
        QJsonArray tabs, rowsJson;
        for (int i = 0; i < TabCount; i++)
            tabs.append(QJsonObject{{"key", TabKeys[i]}, {"name", TabNames[i]}, {"rect", RectJson(lastHits.tabs[i])}});
        const std::vector<Row> rs = rows(tab);
        for (int i = 0; i < int(rs.size()); i++)
        {
            const Row& r = rs[i];
            static const char* kinds[] = {"choice", "level", "step", "action", "locked"};
            QJsonArray opts, rects;
            for (const QString& o : r.opts) opts.append(o);
            for (const Hit& hit : lastHits.controls)
                if (hit.row == i && lastRows.size() == rs.size()) rects.append(QJsonObject{{"seg", hit.seg}, {"rect", RectJson(hit.r)}});
            QJsonObject o{{"key", r.key}, {"label", r.label}, {"kind", kinds[r.kind]}, {"options", opts}, {"value", r.value},
                          {"value_text", r.kind == Level ? QString("%1%").arg(r.value) : r.opts.value(r.value)}, {"enabled", r.enabled},
                          {"source", r.game >= 0 ? "game" : r.kind == Locked ? "new_game" : "duotone"}, {"controls", rects}};
            if (i < int(lastHits.rowRects.size()) && lastRows.size() == rs.size()) o["rect"] = RectJson(lastHits.rowRects[i]);
            rowsJson.append(o);
        }
        return QJsonObject{{"tab", TabKeys[tab]}, {"tabs", tabs}, {"rows", rowsJson}, {"focus", focus}, {"scroll", sc.top()}, {"scroller", sc.json()}, {"scroll_list", RectJson(lastHits.body)}, {"scroll_bar", RectJson(lastHits.bar)},
                           {"bits", int(bits)}, {"text_speed", GameValue(bits, OptTextSpeed)}, {"battle_scene", GameValue(bits, OptBattleScene)},
                           {"battle_style", GameValue(bits, OptBattleStyle)}, {"sound", GameValue(bits, OptSound)},
                           {"save_before_ir", GameValue(bits, OptSaveBeforeIR)}, {"settings", int(settings)}, {"results", int(results)},
                           {"busy", pendingSet}, {"message", message}, {"name", name}, {"panel", RectJson(lastHits.panel)},
                           {"close", RectJson(lastHits.close)}};
    }

    // menu_act: {"act": "tab", "to": n | key}, {"act": "set", "key": row key, "value": index | label |
    // level}, {"act": "activate", "key"}, {"act": "focus", "key"}, {"act": "back"}, {"act":
    // "options_screen", "on": false}
    QString act(MenuHost& h, const QJsonObject& a) override
    {
        const QString what = a["act"].toString();
        if (what == "options_screen") { g_optionsWanted = a["on"].toBool(true); return {}; }
        if (what == "back") { h.answer(CmdOptionsBack); return {}; }
        if (what == "tab")
        {
            const QJsonValue v = a["to"];
            for (int i = 0; i < TabCount; i++)
                if ((v.isDouble() && v.toInt() == i) || (v.isString() && v.toString() == TabKeys[i])) { setTab(i); h.redraw(); return {}; }
            return "no such tab";
        }
        if (pendingSet) return "the last change is still being carried out";
        const QString key = a["key"].toString();
        for (int t = 0; t < TabCount; t++)
        {
            const std::vector<Row> rs = rows(t);
            for (int i = 0; i < int(rs.size()); i++)
            {
                if (rs[i].key != key) continue;
                if (what == "focus") { setTab(t); focus = i; h.redraw(); return {}; }
                if (what == "activate") { setTab(t); focus = i; activate(h, rs[i]); return {}; }
                if (what == "set")
                {
                    const Row& r = rs[i];
                    if (!r.enabled) return "that row can't be changed";
                    const QJsonValue v = a["value"];
                    int to = -1;
                    if (v.isDouble()) to = v.toInt();
                    else for (int k = 0; k < int(r.opts.size()); k++) if (r.opts[k].compare(v.toString(), Qt::CaseInsensitive) == 0) to = k;
                    if (to < 0) return "no such value";
                    setTab(t);
                    focus = i;
                    set(h, r, to);
                    return {};
                }
                return "unknown act (tab, set, activate, focus, back, options_screen)";
            }
        }
        return "no such row";
    }

private:
    u32 results = 0;   // the game's changes carried out (OptionsData +0x08)
    u16 bits = 0, settings = 0;
    bool haveBits = false;
    QString name, message;
    int tab = TabGame, focus = 0;
    MenuScroll sc;   // the rows' scroll (rows)
    bool pendingSet = false;
    bool phoneLayout = false, lastCanvasPhone = false;
    Hits lastHits;
    std::vector<Row> lastRows;
};

DUO_MENU_SCREEN(ScreenOptions, "options", MenuOptions);
