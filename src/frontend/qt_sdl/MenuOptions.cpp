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
#include "MenuOptionsPage.h"
#include "MenuOptions.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

#include "BattlePlace.h"
#include "BoardsFeed.h"
#include "Config.h"
#include "EffectsStepDown.h"
#include "FastForward.h"
#include "IronEngine.h"
#include "IronStickGame.h"
#include "KeyBindingsPage.h"
#include "MegaSceneLevel.h"
#include "NewGameSetup.h"
#include "SettingsPage.h"
#include "TouchControls.h"

using namespace melonDS;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

std::function<void(int, int, int)> MenuOptionsBridge::change;
bool MenuOptionsBridge::followers = false;
bool MenuOptionsBridge::outfits = false;
bool MenuOptionsBridge::megaScene = false;
std::function<const FastForward*()> MenuOptionsBridge::fastForward;
std::function<bool()> MenuOptionsBridge::fullScreen;
std::function<QString()> MenuOptionsBridge::fullScreenKey;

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

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
}

bool MenuOptionsWanted() { return g_optionsWanted; }
void MenuOptionsSetWanted(bool on) { g_optionsWanted = on; }

namespace OptionsScreen
{

// ---- reading (emulator thread) -------------------------------------------------------------
bool MenuOptions::read(const MenuReader& r)
{
    look = UiLook::For(UiLook::Screen::Options, TouchControls::PhoneLayout());
    buttonsNew = TouchControls::NewLook();
    battleNew = UiLook::For(UiLook::Screen::Battle, TouchControls::PhoneLayout());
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

// ---- the rows ------------------------------------------------------------------------------
std::vector<MenuOptions::Row> MenuOptions::rows(int tab) const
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
        r.value = settings & offBit ? 1 : 0; r.enabled = false; r.tag = "SET AT NEW GAME";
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
        out.back().capsOpts = QStringList{"SAVE", "NO SAVE"};
        if (MenuOptionsBridge::followers)   // (the save's own: a play bit, AppShell::applySetting)
            onOff("follower", "Follower", "Duotone · your first Pokémon walks with you",
                  "Follower: the first Pokémon of your party walks behind you. Face it and press A, or tap it, to see how it feels.",
                  OldGame, SettingsPage::GameFollowerRow, !(settings & NewGameSetup::FollowerOff));
        if (MenuOptionsBridge::outfits)
            step("outfits", "Outfits", "Duotone · whose Pokémon are dressed in battle",
                 "Outfits: whose Pokémon wear their outfits in your battles. Your friend chooses for their own screen.",
                 OldGame, SettingsPage::GameOutfitsRow, {"Everyone's", "Only mine", "None"}, cfg.GetInt("Duotone.Outfits"));
        if (const BoardsFeed* boards = BoardsFeed::Shared(); boards && boards->possible())
            onOff("live_boards", "New lines on the gate signs", "Duotone · asks our server, at start and while you play",
                  "New lines on the gate signs: we write them now and then. The game asks our server for them and sends nothing about you or your save.",
                  OldGame, SettingsPage::GameLiveBoardsRow, cfg.GetBool("Duotone.LiveBoards"));
        onOff("sprite_credits", "Hold a sprite to see its artists", "Duotone",
              battleNew ? "Hold a Pokémon's sprite in its summary for a card with the people who made it."
                        : "Hold a Pokémon's sprite (summary, battle) for a card with the people who made it.", OldGame, 4, cfg.GetBool("Duotone.SpriteCredits"));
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
            out.back().tag = "ALWAYS SET";
        }
        onOff("direct_battle", "Direct battle controls", "Duotone",
              "Direct battle controls: the battle screen's choices go straight into the battle.", OldGame, 2, cfg.GetBool("Duotone.DirectBattle"));
        onOff("targets_circle", "Targets next to the circle", "Duotone",
              "Targets next to the circle: pick targets as pills by the moves, instead of tapping the HP boxes.", OldGame, 1,
              cfg.GetBool("Duotone.TargetsByCircle"));
        if (MenuOptionsBridge::megaScene)
            step("mega_scene", "Mega Evolution scene", "Duotone · your trainer, then the change up close",
                 "Mega Evolution scene: plays when a Pokémon Mega Evolves; B skips it. Lighter: fewer light effects, for a slower device. Off: the Pokémon just changes.",
                 OldGame, SettingsPage::GameMegaSceneRow, {"Full", "Lighter", "Off"},
                 MegaSceneLevel::Full - MegaSceneLevel::OfSetting(cfg.GetInt("Duotone.MegaSceneLevel")));
        if (BattlePlace::Offered)
        {
            const bool gl = cfg.GetInt("3D.Renderer") != 0;
            onOff("battle_places", "3D battle backgrounds", "Duotone · battles in the real place, where there is one",
                  "3D battle backgrounds: some battles are fought in the place you stand in, with its weather, its light and people watching. Off: the game's own background.",
                  OldGame, SettingsPage::GameBattlePlacesRow, cfg.GetBool("Duotone.BattlePlaces"), gl);
            if (!gl) out.back().tag = "OPENGL ONLY";
        }
        if (!battleNew)   // (the new look's boxes have one size: the saved value is kept for today's)
            step("hp_boxes", "HP box size", "Duotone", "HP box size: the battle's HP boxes, bars and party balls (Auto: bigger on a phone).",
                 OldGame, SettingsPage::GameHpBoxRow, {"Auto", "Small", "Normal", "Large", "Extra large"}, cfg.GetInt("Duotone.HpBoxSize"));
        locked("numbers", "Battle panel numbers", "Battle panel numbers: chosen when the game was started, kept for this save.", NewGameSetup::NoNumbers);
        locked("pick_four", "Pick four", "Pick four: chosen when the game was started, kept for this save.", NewGameSetup::NoPickFour);
#ifndef IRON_RELEASE
        // (not compiled into the player build: tools/release/check.py DEV_STRINGS)
        if (IronEngine::DevSwitches())
            onOff("engine_battles", "Battles on the engine (developer)", "Duotone · developers",
                  "Battles on the engine: off = the game's own battle code (developers only).", OldGame, SettingsPage::GameEngineRow,
                  cfg.GetBool("Duotone.EngineBattles"), true);
        if (IronEngine::DevSwitches()) out.back().caps = "ENGINE BATTLES (DEV)";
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
        const QString needsGl = gl ? QString() : QString("OPENGL ONLY");
#ifndef __ANDROID__   // (always full screen there)
        if (MenuOptionsBridge::fullScreen)
        {
            onOff("full_screen", "Full screen", "Duotone", "Full screen: the game fills the whole screen.", OldVideo, SettingsPage::FullScreenRow,
                  MenuOptionsBridge::fullScreen());
            if (const QString key = MenuOptionsBridge::fullScreenKey(); !key.isEmpty()) out.back().help += QString(" Or press %1.").arg(key);
        }
#endif
        step("renderer", "3D renderer", "Duotone", "3D renderer: OpenGL draws at a higher resolution and shows Duotone's effects.",
             OldVideo, 0, {"Software", "OpenGL"}, gl ? 1 : 0);
        out.back().toggle = true;
        {
            QStringList res;
            for (int s = 1; s <= 8; s++) res << QString("%1x (%2 × %3)").arg(s).arg(256 * s).arg(192 * s);
            step("resolution", "Internal resolution", gl ? "Duotone" : "Duotone · OpenGL only", "Internal resolution: the 3D's size (OpenGL).",
                 OldVideo, 1, res, std::clamp(cfg.GetInt("3D.GL.ScaleFactor"), 1, 8) - 1, gl);
            out.back().tag = needsGl;
        }
        onOff("better_polygons", "Improved polygon splitting", gl ? "Duotone" : "Duotone · OpenGL only",
              "Improved polygon splitting: fewer seams in the 3D (OpenGL).", OldVideo, 2, cfg.GetBool("3D.GL.BetterPolygons"), gl);
        out.back().tag = needsGl;
        {
            const FastForward* const ff = MenuOptionsBridge::fastForward ? MenuOptionsBridge::fastForward() : nullptr;
            const bool hosts = ff && ff->hostPicks();
            step("fast_forward", "Fast forward speed", hosts ? "Duotone · the host's, for both of you" : "Duotone",
                 hosts ? "Fast forward speed: one for both of you. Only the host can change it." : "Fast forward speed: how fast fast forward runs.",
                 OldVideo, 3, QStringList(std::begin(FastForward::StepNames), std::end(FastForward::StepNames)), FastForward::StepOf(ff ? ff->fps() : cfg.GetDouble("FastForwardFPS")), !hosts);
            if (hosts) out.back().tag = "THE HOST'S";
        }
#ifndef __ANDROID__
        onOff("vsync", "VSync", "Duotone", "VSync: waits for the screen's refresh.", OldVideo, 4, cfg.GetBool("Screen.VSync"));
#endif
        onOff("battle_effects", "Battle effects", "Duotone · Mega / affixes", "Battle effects: the Mega Evolution burst, and what the affixes show.",
              OldVideo, FxRow, cfg.GetBool("Duotone.BattleEffects"));
        onOff("animated_selection", "Animated selection", "Duotone", "Animated selection: the highlight's colours run round its edge.",
              OldVideo, FxRow + 1, cfg.GetBool("Duotone.AnimatedSelection"));
        step("selection_colour", "Selection colour", "Duotone", "Selection colour: your character's colours, or the game's steel blue.",
             OldVideo, FxRow + 2, {"My character", "Classic"}, cfg.GetBool("Duotone.SelectionClassic") ? 1 : 0);
        out.back().toggle = true;
        out.back().caps = "SELECTION COLOR";
        step("world_effects", "World effects", gl ? "Duotone · light on the map" : "Duotone · OpenGL only",
             "World effects: light and weather drawn over the map.", OldVideo, SettingsPage::WorldRow,
             QStringList(std::begin(SettingsPage::WorldNames), std::end(SettingsPage::WorldNames)),
             gl ? EffectsStepDown::Now(cfg) : WorldLooks::Off, gl);
        out.back().tag = needsGl;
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
            if (!matters) out.back().tag = gl ? QString("WORLD EFFECTS IS OFF") : needsGl;
        }
        onOff("fps_counter", "FPS counter", "Duotone", "FPS counter: shows at the top how many frames a second the game really runs at.",
              OldVideo, SettingsPage::FpsCounterRow, cfg.GetBool("Duotone.FpsCounter"));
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
        out.back().caps = "HIDE BUTTONS WITH A CONTROLLER";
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
            // (the look of the on-screen buttons themselves decides, not this page's: a row that changes nothing isn't shown)
            if (buttonsNew)
                step("touch_solid", "Button look", "Duotone", "Button look: see-through buttons show the game behind them, solid ones are easier to find.",
                     OldControls, touchRow + 1, {"See-through", "Solid"}, st.touchSolid ? 1 : 0);
            else
                step("touch_look", "Stick look", "Duotone", "Stick look: see-through glass, or Duotone's dark card with a blue-to-pink rim.",
                     OldControls, touchRow + 1, {"Glass", "Duo"}, st.touchLook ? 1 : 0, st.touchStick != 0);
            out.back().toggle = true;
        }
    }
    else
    {
        action("debug_report", "Debug report (for a bug report)", "Save", "Debug report: saves what happened for a bug report.", 0, InPlace);
        out.back().done = "Debug report saved.";
        out.back().caps = "DEBUG REPORT";
        action("battle_log", "Battle log (the last engine battles)", "Save", "Battle log: saves the last battles on the engine.", 1, InPlace);
        out.back().done = "Battle log saved.";
        out.back().caps = "BATTLE LOG";
        action("credits", "Credits (sprites, code, licences)", "Open", "Credits: who made the sprites, the code and the licences.", 2,
               ShellPage::Credits);
        out.back().caps = "CREDITS";
#ifndef IRON_RELEASE
        action("test_battles", "Test battles (developer)", "Open", "Test battles (developer).", 3, ShellPage::TestBattles);
        out.back().caps = "TEST BATTLES (DEV)";
        action("dev_room", "Dev room (developer)", "Go", "Dev room / leave it (developer).", 4, ShellPage::DevRoom);
        out.back().caps = "DEV ROOM";
        action("capture", "Capture 2 s of frames (developer)", "Start", "Capture 2 s of frames (developer).", 5, ShellPage::CaptureFrames);
        out.back().caps = "CAPTURE 2 S OF FRAMES (DEV)";
#endif
    }
    return out;
}

// Changes `row` to segment / value `to` (Level: 0-100). false = nothing to do / can't.
bool MenuOptions::set(MenuHost& h, const Row& r, int to)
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
void MenuOptions::activate(MenuHost& h, const Row& r)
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
void MenuOptions::pad(MenuHost& h, const MenuPad& p)
{
    if (pendingSet) return;   // (a change of the game's is being carried out)
    if (p.any() && !message.isEmpty()) { message.clear(); h.redraw(); }
    if (p.b) { h.answer(CmdOptionsBack); return; }
    if (p.start || p.x) { h.close(); return; }
    if (p.l || p.r) { setTab((tab + (p.r ? 1 : TabCount - 1)) % TabCount); h.redraw(); return; }
    const std::vector<Row> rs = rows(tab);
    const int n = int(rs.size());
    if (n == 0) return;
    focus = std::clamp(focus, 0, look ? n - 1 : n);   // n = the Close button (desk)
    if (p.dy && focus < n && !sc.staysVisible(focus)) { focus = std::clamp(sc.nearestVisible(focus), 0, n - 1); sc.show(focus); h.redraw(); return; }   // (a drag left it out of view; not one the list is still on its way to)
    if (p.dy) { focus = std::clamp(focus + p.dy, 0, lastFocus(n)); if (focus < n) sc.show(focus); h.redraw(); return; }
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

void MenuOptions::setTab(int t)
{
    tab = std::clamp(t, 0, TabCount - 1);
    focus = 0;
    sc.reset();
    message.clear();
}

void MenuOptions::paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    phoneLayout = c.phone;
    if (look) paintLook(p, c, h, keep);
    else paintToday(p, c, h, keep);
}

// ---- the new look (MenuOptionsLook.cpp) ------------------------------------------------------
namespace
{
// Capitals, but a number of times stays "4x" as the game writes it
QString Caps(const QString& words)
{
    QString s = words.toUpper();
    s.replace(QChar(0xD7), 'x');
    static const QRegularExpression times("(?<=[0-9])X");
    return s.replace(times, "x");
}

// A row's help as the well has it: without the row's name before it, which stands over it in capitals
QString HelpOf(const MenuOptions::Row& r)
{
    const QString name = r.label + ": ";
    if (!r.help.startsWith(name, Qt::CaseInsensitive)) return r.help;
    QString words = r.help.mid(name.size());
    if (!words.isEmpty()) words[0] = words[0].toUpper();
    return words;
}
}

OptionRow MenuOptions::rowOf(const Row& r)
{
    using Shape = OptionRow::Kind;
    OptionRow o;
    o.kind = r.kind == Level ? Shape::Level : r.kind == Step ? Shape::Step : r.kind == Action ? Shape::Action : Shape::Choice;
    o.key = r.key;
    o.name = r.caps.isEmpty() ? Caps(r.label) : r.caps;
    o.tag = r.tag;
    if (!r.capsOpts.isEmpty()) o.values = r.capsOpts;
    else for (const QString& v : r.opts) o.values << Caps(v);
    o.value = r.value;
    o.on = r.enabled;
    return o;
}

QString MenuOptions::helpNow(const std::vector<Row>& rs) const
{
    const int i = std::clamp(focus, 0, std::max(0, int(rs.size()) - 1));
    if (rs.empty()) return message;
    return message.isEmpty() || message == rs[i].help ? HelpOf(rs[i]) : message;
}

std::vector<UiPrompt> MenuOptions::prompts(const std::vector<Row>& rs) const
{
    using namespace UiButton;
    std::vector<UiPrompt> tips = {{{Up, Down}, "CHOOSE"}};
    if (focus >= 0 && focus < int(rs.size()) && rs[focus].enabled)
        tips.push_back(rs[focus].kind == Action ? UiPrompt{{A}, rowOf(rs[focus]).values.value(0)} : UiPrompt{{Left, Right}, "CHANGE"});   // (what its button says: SAVE, OPEN)
    tips.push_back({{L, R}, "TABS"});
    tips.push_back({{B}, "BACK"});
    return tips;
}

void MenuOptions::paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    const std::vector<Row> rs = rows(tab);
    const int n = int(rs.size());
    UiPage page(p, c.room(UiPage::Low), *look, false, targets, keep);   // (the game's Options are the same for Nate and Rosa)
    const OptionsLook::List list(page.high());
    sc.layout(list.step * page.unit(), list.rows, n);
    sc.step();
    OptionsView v;
    v.tab = tab;
    v.all = n;
    v.top = sc.top();
    v.pushed = sc.offsetPx() / (list.step * page.unit());
    for (int i = v.top; i < n && i < v.top + sc.drawCount(); i++)
    {
        if (i == focus) v.picked = int(v.rows.size());
        v.rows.push_back(rowOf(rs[i]));
    }
    v.help = helpNow(rs);
    OptionsLook::Paint(p, page, *look, v, UiPrompts([&](int a) { return h.controlHint(a); }, prompts(rs)));
    more.paint(page, list.at(n) | list.bar(), {qreal(n), qreal(list.rows), sc.at()}, h.shell() ? h.shell()->clock().nowMs() : 0, keep);
    if (keep) keepPlaces(page, rs);
}

// Where everything is, as today's look leaves it: for the control port and a finger that pulls the list
void MenuOptions::keepPlaces(const UiPage& page, const std::vector<Row>& rs)
{
    Hits H;
    for (int i = 0; i < TabCount; i++) H.tabs[i] = targets.rect(QString("options.tab.") + TabKeys[i]);
    H.close = targets.rect("options.close");
    H.panel = targets.rect("options.window");
    const OptionsLook::List list(page.high());
    H.body = page.toWindow(list.at(int(rs.size())));
    if (int(rs.size()) > list.rows) H.bar = page.toWindow(list.bar());
    H.rowStep = sc.rowPx();
    H.rowRects.resize(rs.size());
    for (int i = 0; i < int(rs.size()); i++)
    {
        const Row& r = rs[i];
        H.rowRects[i] = targets.rect("options.row." + r.key);
        auto hit = [&](int seg, const QString& name) { if (const QRectF at = targets.rect(name); !at.isEmpty()) H.controls.push_back({i, seg, at}); };
        if (r.kind == Choice || r.kind == Locked)
            for (int s = 0; s < int(r.opts.size()); s++) hit(s, targetOf(r, s));
        else if (r.kind == Action) hit(0, targetOf(r, 0));
        else
        {
            for (int seg : {-1, 1}) hit(seg, targetOf(r, seg));
            if (r.kind == Step) hit(0, targetOf(r, 0));
            else hit(100, "options.bar." + r.key);
        }
    }
    lastHits = H;
    lastRows = rs;
}

// ---- touch (GUI thread) -----------------------------------------------------------------------
void MenuOptions::drag(MenuHost& h, QPointF, QPointF to)
{
    targets.drag(to);
    if (!sc.drag(to)) return;
    targets.lost();   // (the list follows the finger: no tap)
    h.redraw();
}

bool MenuOptions::scrollStick(MenuHost& h, float y)
{
    if (!look || !h.shell() || sc.maxTop() <= 0) return false;
    if (sc.stick(y, h.shell()->clock().nowMs())) h.redraw();
    return true;
}

QString MenuOptions::targetOf(const Row& r, int seg)
{
    const char* what = r.kind == Action ? "do" : seg < 0 ? "less" : seg > 0 ? "more" : "next";
    return r.kind == Choice || r.kind == Locked ? QString("options.set.%1.%2").arg(r.key).arg(seg) : QString("options.%1.%2").arg(what, r.key);
}

namespace
{
// The level under a finger let go along a volume's bar, in tens
int LevelAt(const QRectF& bar, QPointF at) { return int(std::round(std::clamp((at.x() - bar.left()) / bar.width(), 0.0, 1.0) * 10)) * 10; }
}

QString MenuOptions::tappedToday(QPointF from, QPointF to) const
{
    const Hits& H = lastHits;
    auto same = [&](const QRectF& r) { return r.contains(from) && r.contains(to); };
    // (a row half scrolled out: only its part inside the list takes taps)
    auto inList = [&](const QRectF& r) { return same(r) && (H.bar.isEmpty() || (H.body.contains(from) && H.body.contains(to))); };
    for (int i = 0; i < TabCount; i++)
        if (same(H.tabs[i])) return QString("options.tab.") + TabKeys[i];
    if (same(H.close)) return "options.back";
    // a drag along a volume bar sets the level where it's let go
    for (const Hit& hit : H.controls)
        if (hit.seg == 100 && hit.r.contains(from) && (H.bar.isEmpty() || H.body.contains(from)) && hit.row < int(lastRows.size()))
            return QString("options.level.%1.%2").arg(lastRows[hit.row].key).arg(LevelAt(hit.r, to));
    for (const Hit& hit : H.controls)
        if (inList(hit.r) && hit.row < int(lastRows.size())) return targetOf(lastRows[hit.row], hit.seg);
    for (size_t i = 0; i < H.rowRects.size() && i < lastRows.size(); i++)
        if (inList(H.rowRects[i])) return "options.row." + lastRows[i].key;
    return !H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to) ? "options.away" : QString();
}

QString MenuOptions::tappedInLook(QPointF from, QPointF to)
{
    const QString down = targets.at(from);
    const bool beside = down.isEmpty() && targets.at(to).isEmpty();
    const QString tapped = targets.lift(to);
    if (down.startsWith("options.bar.")) return QString("options.level.%1.%2").arg(down.section('.', 2)).arg(LevelAt(targets.rect(down), to));
    return beside ? "options.away" : tapped;
}

void MenuOptions::lift(MenuHost& h, QPointF from, QPointF to)
{
    const bool scrolled = sc.lift(to);
    const QString tapped = look ? tappedInLook(from, to) : tappedToday(from, to);
    if (scrolled) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    if (pendingSet) return;
    message.clear();
    if (!tapped.isEmpty()) tap(h, tapped);
}

// A tap, by its name, whichever look it was on
void MenuOptions::tap(MenuHost& h, const QString& name)
{
    const QString what = name.section('.', 1, 1), key = name.section('.', 2, 2);
    if (what == "back" || what == "away") { h.answer(CmdOptionsBack); return; }
    if (what == "close") { h.close(); return; }
    if (what == "tab")
    {
        for (int i = 0; i < TabCount; i++) if (key == TabKeys[i]) setTab(i);
        h.redraw();
        return;
    }
    const std::vector<Row> rs = rows(tab);
    const auto it = std::find_if(rs.begin(), rs.end(), [&](const Row& r) { return r.key == key; });
    if (it == rs.end()) return;
    const Row& r = *it;
    const int step = r.kind == Level ? 10 : 1, n = name.section('.', 3, 3).toInt();
    focus = int(it - rs.begin());
    if (!r.enabled) message = r.help;
    else if (what == "set" || what == "level") set(h, r, n);
    else if (what == "less") set(h, r, r.value - step);
    else if (what == "more") set(h, r, r.value + step);
    else if (what == "next") set(h, r, (r.value + 1) % int(r.opts.size()));
    else if (what == "do") activate(h, r);
    h.redraw();
}

bool MenuOptions::key(MenuHost& h, int qtKey, const QString&)
{
    if (qtKey == Qt::Key_Escape) { h.answer(CmdOptionsBack); return true; }
    return false;
}

bool MenuOptions::numberKey(MenuHost& h, int digit)
{
    if (digit < 1 || digit > TabCount) return false;
    setTab(digit - 1);
    h.redraw();
    return true;
}

void MenuOptions::refused(int why)
{
    pendingSet = false;
    message = why == WhyOptionsValue ? QString("The game doesn't offer that value.")
              : QString("The game didn't take that (reason %1).").arg(why);
}

// ---- control port --------------------------------------------------------------------------
QJsonObject MenuOptions::state() const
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
        QJsonObject o{{"key", r.key}, {"label", r.label}, {"help", r.help}, {"kind", kinds[r.kind]}, {"options", opts}, {"value", r.value},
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
                       {"close", RectJson(lastHits.close)}, {"back", RectJson(look ? targets.rect("options.back") : lastHits.close)},
                       {"look", look != nullptr}, {"held", targets.pressed()}, {"help", look ? helpNow(rs) : QString()}, {"more", more.state()}};
}

// menu_act: {"act": "tab", "to": n | key}, {"act": "set", "key": row key, "value": index | label |
// level}, {"act": "activate", "key"}, {"act": "focus", "key"}, {"act": "back"}, {"act":
// "options_screen", "on": false}
QString MenuOptions::act(MenuHost& h, const QJsonObject& a)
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
}  // namespace OptionsScreen

using OptionsScreen::MenuOptions;
DUO_MENU_SCREEN(ScreenOptions, "options", MenuOptions);
