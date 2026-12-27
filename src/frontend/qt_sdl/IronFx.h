/*
    Duotone: screen effects drawn with the shared shaders (shaders/ at the repository root,
    shaders/README.md). The first one: Mega Evolution's burst (shaders/mega_burst.glsl).

    How it fits together:
      - The battle panel (emulator thread) notices a Mega Evolution starting (the game's message
        "X's ... is reacting to ...", text 1228) and its form change (the field Pokemon's BattleMon
        form byte +0x141 turning into a Mega form), and calls StartMega / Swap. Tests start it
        through the control port (`fx`).
      - Tick() runs once per emulated frame and moves the effect's clock, so it keeps pace with the
        game (fast forward, recordings at game speed).
      - The screen drawing (Screen.cpp ScreenPanelGL::drawScreenGL on the PC, AndroidGLView.cpp on
        Android) asks Current() each frame; only while an effect is active does it draw the top
        screen through the effect's program (BuildFragment) instead of the plain one, so normal
        frames cost nothing. The software renderer view skips effects.

    Thread use: Start / Swap / Tick from the emulator thread or the control port, Current from the
    GUI / GL thread; all under one mutex (tiny critical sections).
*/

#ifndef IRONFX_H
#define IRONFX_H

#include <string>
#include <vector>

#include "types.h"

namespace melonDS { class NDS; }

namespace IronFx
{
// The game's own fade on one screen, read from its 2D engine's master brightness (bits 14-15 the
// mode: 1 = to white, 2 = to black; bits 0-4 the factor, 16 = full). white / black: 0..16.
struct Fade
{
    int white = 0, black = 0;
    bool full() const { return white >= 16 || black >= 16; }   // the screen is all white or all black
};
// The top / bottom screen's fade: engine A is on the top screen while POWCNT1 bit 15 is set,
// engine B otherwise (the game swaps them)
Fade TopFade(melonDS::NDS* nds);
Fade BottomFade(melonDS::NDS* nds);

// Mega Evolution's burst at the battle position (side 0 = ours, 1 = the foe's; slot 0 = the
// left one as we see it, 1 = the right one; `single` = one Pokemon a side, in the middle of its
// side). `hold`: the form change comes later (Swap); the build-up waits for it (at most ~6 s).
// typeColor: 0xRRGGBB of the Pokemon's type (mixed into the burst), or -1 for none.
void StartMega(int side, int slot, bool single, bool hold, int typeColor = -1);
// The flash (the peak of the burst) `delayFrames` emulated frames from now; the build-up is
// stretched to end there. The engine's Mega Evolution: the BattleMon's form byte changes when the
// game's change animation starts (4F ChangeForm); its new sprite shows SwapDelay frames later.
void Swap(int delayFrames = 1);
constexpr int SwapDelay = 76;   // measured 2026-11-30 (Charizard X in a double): old sprite mosaics out ~0.7 s, the Mega fades in at ~1.27 s
// The rarity flash (shaders/rarity_flash.glsl) at a battle position (as StartMega): tier 1
// Trained .. 4 Legendary; `ours` = the player's own Pokemon (drawn at 70%). Up to MaxSpots play
// together; a new one at a place that already has one replaces it. The clock moves per emulated
// frame but never faster than RarityMaxSpeed x real time: fast forward plays it faster, never
// skips it.
void StartRarity(int tier, int side, int slot, bool single, bool ours);
// The same at a place on the screen as the 3D engine drew it (DS pixels, x 0..256 across the
// shown picture: a battle sprite's box, the widened camera included). Returns its id (0 = none);
// MoveRarity keeps it on a moving sprite (false = it has ended).
int StartRarityAt(int tier, float x, float y, bool ours);
bool MoveRarity(int id, float x, float y);
constexpr int MaxSpots = 4;
// A beaten trainer leaving (shaders/trainer_leave.glsl; IronLeave.h starts it when the game's
// script says so, src/events/zz_areas.py trainers_leave): style 1 = "time" (fizzles back to its
// own age), 2 = "rift" (a tear in space takes it home). x, y = the middle of its sprite in DS
// pixels of the shown picture (as StartRarityAt), `size` = the sprite's height in DS pixels,
// `length` seconds in all, `hideAt` = the part of it (0..1) where the game deletes the character.
// Clock: emulated frames (Tick), like the game's script that waits for it. A new one replaces it.
void StartLeave(int style, float x, float y, float size, float length, float hideAt);
void MoveLeave(float x, float y);   // the camera moved: the sprite's new place
void StopLeave();
bool LeaveActive();                 // (tests, IronLeave) one is running
constexpr float RarityMaxSpeed = 2.0f;
float RarityLength(int tier);   // seconds: Trained 0.6, Gifted 0.9, Champion 1.2, Legendary 1.5
bool RarityActive();            // (tests) any rarity flash running
// Mega Evolution's scene in the battle (MegaCutIn.h, shaders/mega_glow.glsl), told anew every frame while
// the game plays it: `seconds` = where the scene's clock stands, taken from the game's own frames, so it
// needs no Tick (negative = the scene plays, nothing glows). The burst of a Mega Evolution without
// the scene (StartMega) ends with it: the scene has its own.
void SetMegaScene(float seconds);
void EndMegaScene();
constexpr float StoneBurst = 3.2f;   // on that clock, the stone bursts (mega_glow.glsl MG_BURST; the game's stone.h StoneBurst)
// Ends every effect (a battle ending).
void StopAll();
// The emulator thread, once per emulated frame.
void Tick();
// Settings → Video "Battle effects" (config Duotone.BattleEffects, default on).
void SetBattleEffects(bool on);
bool BattleEffects();
// Where the shader files are (<ROM dir>/../shaders).
void SetShaderDir(const std::string& dir);
std::string ShaderDir();

// What the screen drawing needs this frame (Current returns false = no effect: draw as usual).
struct Params
{
    float progress = 0;      // 0..1 through the effect (the flash at FlashAt)
    float time = 0;          // seconds since the effect started (for shimmer)
    float focusX = 0.5f, focusY = 0.5f;   // the Pokemon's place, uv of the top screen ((0,0) bottom-left), for the shown aspect
    float color[4] = {1, 1, 1, 1};        // duo_color
    float strength = 1;      // duo_strength
    int effect = 0;          // duo_effect (0 = Mega burst, 1 = the rarity flashes, 2 / 3 = a trainer leaving: time / rift, 4 = the glow of Mega Evolution's scene)
    // effect 1 (uniform arrays duo_spots / duo_spot_info, MaxSpots each): (focus uv x, y,
    // progress 0..1 or -1 = none, seconds since it started), (tier, strength, seed, length s);
    // effects 2 / 3: spotInfo[0] = (the sprite's height in screen heights, hideAt, seed, length s)
    float spots[MaxSpots][4] = {};
    float spotInfo[MaxSpots][4] = {};
};
// shownAspect: the top screen's width / height as drawn (the game's 3D is widened to it).
bool Current(float shownAspect, Params& out);
constexpr float FlashAt = 0.3f;   // the progress where the burst peaks (the form swaps)

// The effect's fragment shader for this host: `es` = OpenGL ES 3.00 (Android), else desktop
// GLSL 1.40; `varying` = the vertex shader's texture coordinate output (fTexcoord / vUV), which
// runs 0 .. 0.5 - pad down the top screen in the stacked screen texture (colours stored B, G, R).
// Uniforms set by the host: ScreenTex (unit 0), duo_time, duo_resolution, duo_scene_size,
// duo_progress, duo_focus, duo_color, duo_strength, duo_effect, duo_spots[4], duo_spot_info[4].
// One program holds every effect (each file's duo_post renamed); duo_effect picks one. Returns "" (and the reason in
// `error`) when the files can't be read.
std::string BuildFragment(bool es, const char* varying, std::string& error);
// The files it is made of (none: no shader folder yet), for the host's WatchedFiles: build again
// when they have changed.
std::vector<std::string> ShaderFiles();
// a compile / link error: printed once and kept for the debug report
void ReportError(const std::string& what);
}

#endif
