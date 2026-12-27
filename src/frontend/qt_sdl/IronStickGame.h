// Duotone: the analog stick and grid movement, the emulator's side (IronStick.h has the logic;
// docs/CONTROLLER.md). Called on the emulator thread once per emulated frame, after the battle
// panel has read the game and before the panel / the game get the buttons.
#pragma once

#include <cstdint>
#include <QJsonObject>
#include <QString>
#include "IronStick.h"

namespace melonDS { class NDS; }
namespace Config { class Table; }

namespace IronStick
{

// the settings (Settings page, Controls; global config Duotone.Stick*); any thread
Settings Current();
void Set(const Settings& s);
void Load(Config::Table& globalCfg);
void Save(Config::Table& globalCfg, const Settings& s);

struct FrameIn
{
    int context = Menu;         // Field / Menu / Raw (AppShell::moveContext)
    uint32_t playerState = 0;   // the game's player state (Field), 0 = unknown
    bool stickValid = false;    // a stick was read this frame (a controller, or a test's)
    float sx = 0, sy = 0;       // its position, x right / y down, -1 .. 1
    bool fast = false;          // faster than the game's speed
    bool touch = false;         // the stick is the phone's on-screen one (used whatever the "Analog stick" setting)
};

// the direction the player holds, as the last Frame() saw it, as a DS key bit (active high; 0: none):
// the game may get it in pulses
uint32_t HeldDirection(int instance);
// the DS key mask (active low) for this frame: the stick's direction in, the D-pad shaped
// the shaper wants the game's own speed this frame (an undecided press in fast forward): EmuThread
bool WantsGameSpeed(int instance);
void Frame(int instance, melonDS::NDS* nds, uint32_t& mask, const FrameIn& in);

// tests (IronControl `stick_state`): what the mapper and the shaper see
QJsonObject DebugState(int instance);

// A controller on Android (IronStick.h "a controller on Android"; DuotoneActivity.java calls these
// through JNI on Android's UI thread, the control port's `android_pad` in tests). Any thread.
struct PadState
{
    bool used = false;          // a controller event came since the last one went away
    int devices = 0;            // controllers connected (InputManager)
    uint32_t bits = 0;          // PadBit: held buttons
    float lx = 0, ly = 0, rx = 0, ry = 0, hx = 0, hy = 0, lt = 0, rt = 0;   // sticks, hat, triggers
    QString name;               // the last controller used
};
PadState Pad();
void PadAxes(float lx, float ly, float rx, float ry, float hx, float hy, float lt, float rt);
bool PadKey(int keyCode, bool down);   // true: a controller key we use (the activity keeps it)
void PadDevices(int count, const QString& lastName);
// the phone's on-screen stick (TouchControls / ScreenPanel, GUI thread) -> the emulator thread's
// input (EmuInstance::inputProcess): on = a finger holds it, x right / y down -1 .. 1. The whole
// stick is copied under one lock, so `stick_state` (DebugState) sees its centre, base and home
// from the same moment as its value
void TouchSet(const TouchStick& stick);
bool TouchGet(float& x, float& y);
void PadShowTouch();                   // a touch where the hidden buttons are: show them again
bool PadHidesTouch();                  // the on-screen buttons are hidden for the controller

}  // namespace IronStick
