/*
    Copyright 2016-2025 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#include <QKeyEvent>
#include <SDL2/SDL.h>

#include "Platform.h"
#include "SDL_gamecontroller.h"
#include "SDL_sensor.h"
#include "main.h"
#include "Config.h"
#include <algorithm>
#include <cmath>
#include "IronStickGame.h"

using namespace melonDS;

std::shared_ptr<SDL_mutex> EmuInstance::joyMutexGlobal = nullptr;


void EmuInstance::inputInit()
{
    if (!joyMutexGlobal)
    {
        SDL_mutex* mutex = SDL_CreateMutex();
        joyMutexGlobal = std::shared_ptr<SDL_mutex>(mutex, SDL_DestroyMutex);
    }
    joyMutex = joyMutexGlobal;

    keyInputMask = 0xFFF;
    joyInputMask = 0xFFF;
    inputMask = 0xFFF;

    keyHotkeyMask = 0;
    joyHotkeyMask = 0;
    hotkeyMask = 0;
    lastHotkeyMask = 0;

    isTouching = false;
    touchX = 0;
    touchY = 0;

    joystick = nullptr;
    controller = nullptr;
    hasRumble = false;
    hasAccelerometer = false;
    hasGyroscope = false;
    isRumbling = false;

    inputLoadConfig();
}

void EmuInstance::inputDeInit()
{
    SDL_LockMutex(joyMutex.get());
    closeJoystick();
    SDL_UnlockMutex(joyMutex.get());
}

void EmuInstance::inputLoadConfig()
{
    SDL_LockMutex(joyMutex.get());

    inputLoadBindings();
    setJoystick(localCfg.GetInt("JoystickID"));
    IronStick::Load(globalCfg);   // Duotone: the analog stick's settings (Settings page, Controls)
    SDL_UnlockMutex(joyMutex.get());
}

void EmuInstance::inputLoadBindings()
{
    Config::Table keycfg = localCfg.GetTable("Keyboard");
    Config::Table joycfg = localCfg.GetTable("Joystick");

    SDL_LockMutex(joyMutex.get());
    for (int i = 0; i < KeyBindings::Actions; i++)
    {
        keyCodes[i] = keycfg.GetInt(KeyBindings::Info(i).config);
        joyStored[i] = joycfg.GetInt(KeyBindings::Info(i).config);
    }
    padChanged();
    SDL_UnlockMutex(joyMutex.get());
    keyReleaseAll();   // (a key held now may be another button's when it comes up)
}

void EmuInstance::padChanged()
{
    const KeyBindings::PadLayout layout = padLayout();
    for (int i = 0; i < KeyBindings::Actions; i++)
    {
        joyCodes[i] = KeyBindings::AsPlayed(joyStored[i], layout);
        joyRead[i] = KeyBindings::AsRead(joyStored[i], layout);
    }
    padNow = readPadFacts();
    hintTicks++;
}

KeyBindings::Bindings EmuInstance::inputBindings()
{
    KeyBindings::Bindings b;
    Config::Table keycfg = localCfg.GetTable("Keyboard");
    Config::Table joycfg = localCfg.GetTable("Joystick");
    SDL_LockMutex(joyMutex.get());
    const KeyBindings::PadLayout layout = padLayout();
    SDL_UnlockMutex(joyMutex.get());
    for (int i = 0; i < KeyBindings::Actions; i++)
    {
        b.codes[KeyBindings::Keyboard][i] = keycfg.GetInt(KeyBindings::Info(i).config);
        b.codes[KeyBindings::Controller][i] = KeyBindings::AsRead(joycfg.GetInt(KeyBindings::Info(i).config), layout);
    }
    return b;
}

void EmuInstance::inputChangeBindings(const KeyBindings::Bindings& from, const KeyBindings::Bindings& to)
{
    for (int d = 0; d < KeyBindings::Devices; d++)
    {
        Config::Table cfg = localCfg.GetTable(d == KeyBindings::Keyboard ? "Keyboard" : "Joystick");
        for (int i = 0; i < KeyBindings::Actions; i++)
            if (from.codes[d][i] != to.codes[d][i]) cfg.SetInt(KeyBindings::Info(i).config, to.codes[d][i]);
    }
    QMetaObject::invokeMethod(mainWindow, [this]() { Config::Save(); inputLoadBindings(); }, Qt::QueuedConnection);
}

static_assert(SDL_CONTROLLER_TYPE_XBOX360 == 1 && SDL_CONTROLLER_TYPE_XBOXONE == 2 && SDL_CONTROLLER_TYPE_PS3 == 3
              && SDL_CONTROLLER_TYPE_PS4 == 4 && SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO == 5 && SDL_CONTROLLER_TYPE_PS5 == 7
              && SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT == 11 && SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT == 12
              && SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR == 13, "KeyBindings::StyleOf's numbers are SDL's");
static_assert(SDL_CONTROLLER_BUTTON_DPAD_UP == 11 && SDL_CONTROLLER_AXIS_TRIGGERLEFT == 4 && SDL_CONTROLLER_BUTTON_MAX == 21 && SDL_CONTROLLER_AXIS_MAX == 6,
              "KeyBindings::ParseMapping's numbers are SDL's");
static_assert(SDL_CONTROLLER_BUTTON_MISC1 == KeyBindings::Extra && SDL_CONTROLLER_BUTTON_TOUCHPAD == KeyBindings::TouchPad);

EmuInstance::PadFacts EmuInstance::padFacts()
{
    SDL_LockMutex(joyMutex.get());
    const PadFacts f = padNow;
    SDL_UnlockMutex(joyMutex.get());
    return f;
}

EmuInstance::PadFacts EmuInstance::readPadFacts()
{
    PadFacts f;
    if (joystick)
    {
        const SDL_GameControllerType type = controller ? SDL_GameControllerGetType(controller) : SDL_CONTROLLER_TYPE_UNKNOWN;
        f.there = true;
        f.id = SDL_JoystickInstanceID(joystick);
        f.name = QString::fromUtf8(SDL_JoystickName(joystick));
        f.style = padStyle();
        // (PlayStation and Switch are only ever answered for a type or a vendor we know)
        f.known = f.style != KeyBindings::PadStyle::Xbox || type == SDL_CONTROLLER_TYPE_XBOX360 || type == SDL_CONTROLLER_TYPE_XBOXONE
               || SDL_JoystickGetVendor(joystick) == 0x045E;
        if (controller)
        {
            f.buttons = 0;
            for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++)
                if (SDL_GameControllerHasButton(controller, SDL_GameControllerButton(b))) f.buttons |= 1u << KeyBindings::ButtonNumber(b, f.style);
        }
    }
    return f;
}

// (joyMutex held)
KeyBindings::PadStyle EmuInstance::padStyle()
{
    return KeyBindings::StyleOf(controller ? SDL_GameControllerGetType(controller) : SDL_CONTROLLER_TYPE_UNKNOWN, joystick ? SDL_JoystickGetVendor(joystick) : 0);
}

void EmuInstance::padCapture(bool on)
{
    SDL_LockMutex(joyMutex.get());
    padCaught = KeyBindings::None;
    if (on) padWait.start();
    else padWait.stop();
    SDL_UnlockMutex(joyMutex.get());
}

KeyBindings::Hint EmuInstance::controlHint(int action)
{
    SDL_LockMutex(joyMutex.get());
    const KeyBindings::Hint h = KeyBindings::HintFor({{keyCodes, joyRead}}, padNow, padInUse, action);
    SDL_UnlockMutex(joyMutex.get());
    return h;
}

int EmuInstance::takePadCapture() { return padCaught.exchange(KeyBindings::None); }

// (joyMutex held)
KeyBindings::PadLayout EmuInstance::padLayout()
{
    using KeyBindings::PadLayout;
    PadLayout none;
    none.pad = joystick ? PadLayout::Unknown : PadLayout::NoPad;
    if (!controller) return none;
    KeyBindings::SdlPad pad;
    if (char* mapping = SDL_GameControllerMapping(controller))
    {
        pad.mapping = QString::fromUtf8(mapping);
        SDL_free(mapping);
    }
    pad.type = SDL_GameControllerGetType(controller);
    pad.style = padStyle();
    SDL_version sdl;
    SDL_GetVersion(&sdl);
    pad.overSdl3 = sdl.patch >= 50;   // (sdl2-compat: 2.32.50 on; SDL2 itself ends at 2.32.10)
    pad.dpadIsHat = SDL_GameControllerGetBindForButton(controller, SDL_CONTROLLER_BUTTON_DPAD_UP).bindType == SDL_CONTROLLER_BINDTYPE_HAT;
    return KeyBindings::KnownLayout(pad);
}

// (joyMutex held; walkX / walkY: the walking stick's axes, by the numbers this reading has)
KeyBindings::PadReading EmuInstance::readPad(int walkX, int walkY)
{
    KeyBindings::PadReading r;
    r.byLayout = controller != nullptr;
    r.walkX = walkX;
    r.walkY = walkY;
    if (controller)
    {
        const KeyBindings::PadStyle style = padStyle();
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++)
            if (SDL_GameControllerGetButton(controller, SDL_GameControllerButton(b))) r.buttons |= 1ull << KeyBindings::ButtonNumber(b, style);
        for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++)
            r.axes[a] = SDL_GameControllerGetAxis(controller, SDL_GameControllerAxis(a));
        return r;
    }
    for (int b = 0; b < std::min(64, SDL_JoystickNumButtons(joystick)); b++)
        if (SDL_JoystickGetButton(joystick, b)) r.buttons |= 1ull << b;
    for (int a = 0; a < std::min(int(r.axes.size()), SDL_JoystickNumAxes(joystick)); a++) r.axes[a] = SDL_JoystickGetAxis(joystick, a);
    for (int h = 0; h < std::min(int(r.hats.size()), SDL_JoystickNumHats(joystick)); h++) r.hats[h] = SDL_JoystickGetHat(joystick, h);
    return r;
}

void EmuInstance::inputRumbleStart(melonDS::u32 len_ms)
{
    SDL_LockMutex(joyMutex.get());

    if (controller && hasRumble && !isRumbling)
    {
        SDL_GameControllerRumble(controller, 0xFFFF, 0xFFFF, len_ms);
        isRumbling = true;
    }

    SDL_UnlockMutex(joyMutex.get());
}

void EmuInstance::inputRumbleStop()
{
    SDL_LockMutex(joyMutex.get());

    if (controller && hasRumble && isRumbling)
    {
        SDL_GameControllerRumble(controller, 0, 0, 0);
        isRumbling = false;
    }

    SDL_UnlockMutex(joyMutex.get());
}

float EmuInstance::inputMotionQuery(melonDS::Platform::MotionQueryType type)
{
    float values[3];
    SDL_LockMutex(joyMutex.get());
    if (type <= melonDS::Platform::MotionAccelerationZ)
    {
        if (controller && hasAccelerometer)
        {
            if (SDL_GameControllerGetSensorData(controller, SDL_SENSOR_ACCEL, values, 3) == 0)
            {
                // Map values from DS console orientation to SDL controller orientation.
                SDL_UnlockMutex(joyMutex.get());
                switch (type)
                {
                case melonDS::Platform::MotionAccelerationX:
                    return values[0];
                case melonDS::Platform::MotionAccelerationY:
                    return -values[2];
                case melonDS::Platform::MotionAccelerationZ:
                    return values[1];
                }
            }
        }
    }
    else if (type <= melonDS::Platform::MotionRotationZ)
    {
        if (controller && hasGyroscope)
        {
            if (SDL_GameControllerGetSensorData(controller, SDL_SENSOR_GYRO, values, 3) == 0)
            {
                // Map values from DS console orientation to SDL controller orientation.
                SDL_UnlockMutex(joyMutex.get());
                switch (type)
                {
                case melonDS::Platform::MotionRotationX:
                    return values[0];
                case melonDS::Platform::MotionRotationY:
                    return -values[2];
                case melonDS::Platform::MotionRotationZ:
                    return values[1];
                }
            }
        }
    }
    SDL_UnlockMutex(joyMutex.get());
    if (type == melonDS::Platform::MotionAccelerationZ)
        return SDL_STANDARD_GRAVITY;
    return 0.0f;
}


void EmuInstance::setJoystick(int id)
{
    SDL_LockMutex(joyMutex.get());
    joystickID = id;
    openJoystick();
    SDL_UnlockMutex(joyMutex.get());
}

void EmuInstance::openJoystick()
{
    closeJoystick();   // Duotone: the next one may be no GameController: nothing of the last one stays

    int num = SDL_NumJoysticks();
    if (num < 1) return;

    if (joystickID >= num)
        joystickID = 0;

#ifndef IRON_RELEASE
    // tests: only a pad a test attached (IronControl's virtual_pad), whatever is plugged into the machine
    static const bool testPads = qEnvironmentVariableIntValue("IRON_TEST_PADS") != 0;
    if (testPads && !SDL_JoystickIsVirtual(joystickID))
    {
        int id = 0;
        while (id < num && !SDL_JoystickIsVirtual(id)) id++;
        if (id == num) return;
        joystickID = id;
    }
#endif

    joystick = SDL_JoystickOpen(joystickID);
    if (!joystick) return;   // Duotone: inputProcess tries again each frame: nothing changed (closeJoystick said so if it did)

    if (SDL_IsGameController(joystickID))
    {
        controller = SDL_GameControllerOpen(joystickID);
    }

    if (controller)
    {
        if (SDL_GameControllerHasRumble(controller))
        {
            hasRumble = true;
        }
        if (SDL_GameControllerHasSensor(controller, SDL_SENSOR_ACCEL))
        {
            hasAccelerometer = SDL_GameControllerSetSensorEnabled(controller, SDL_SENSOR_ACCEL, SDL_TRUE) == 0;
        }
        if (SDL_GameControllerHasSensor(controller, SDL_SENSOR_GYRO))
        {
            hasGyroscope = SDL_GameControllerSetSensorEnabled(controller, SDL_SENSOR_GYRO, SDL_TRUE) == 0;
        }
    }
    padChanged();
}

void EmuInstance::closeJoystick()
{
    if (!controller && !joystick) return;
    if (controller)
    {
        SDL_GameControllerClose(controller);
        controller = nullptr;
        hasRumble = false;
        hasAccelerometer = false;
        hasGyroscope = false;
    }
    if (joystick)
    {
        SDL_JoystickClose(joystick);
        joystick = nullptr;
    }
    padChanged();
}


// distinguish between left and right modifier keys (Ctrl, Alt, Shift)
// Qt provides no real cross-platform way to do this, so here we go
// for Windows and Linux we can distinguish via scancodes (but both
// provide different scancodes)
bool isRightModKey(QKeyEvent* event)
{
#ifdef __WIN32__
    quint32 scan = event->nativeScanCode();
    return (scan == 0x11D || scan == 0x138 || scan == 0x36);
#elif __APPLE__
    quint32 scan = event->nativeVirtualKey();
    return (scan == 0x36 || scan == 0x3C || scan == 0x3D || scan == 0x3E);
#else
    quint32 scan = event->nativeScanCode();
    return (scan == 0x69 || scan == 0x6C || scan == 0x3E);
#endif
}

// Duotone: a key event as the keyboard's logic takes it (KeyboardInput.h)
static KeyBindings::KeyboardInput::Key keyOf(QKeyEvent* event)
{
#ifdef __APPLE__
    const quint32 native = event->nativeVirtualKey();   // (0 is its A too, a letter: the same with Shift)
#else
    const quint32 native = event->nativeScanCode();
#endif
    return {event->key(), int(event->modifiers()), isRightModKey(event), native};
}

bool EmuInstance::playsButton(QKeyEvent* event) const
{
    const u32 Select = 1 << 2, Start = 1 << 3;   // (the actions' order: KeyBindings.cpp's Table)
    const int key = event->key();
    const u32 usual = key == Qt::Key_Backspace ? Select : key == Qt::Key_Return ? Start : 0;   // the defaults (KeyBindings.cpp)
    return (keyboard.on(keyCodes, keyOf(event)).buttons & ~usual) != 0;
}

int EmuInstance::pageOnKey(QKeyEvent* event) const
{
    if (KeyBindings::IsModifier(event->key())) return -1;   // (when it is let go: onKeyRelease)
    const u32 hotkeys = keyboard.on(keyCodes, keyOf(event)).hotkeys;
    for (int i = 0; i < HK_MAX; i++)
        if (KeyBindings::IsPage(i) && hotkeys >> i & 1) return i;
    return -1;
}

bool EmuInstance::hotkeyOnKey(QKeyEvent* event) const { return keyboard.on(keyCodes, keyOf(event)).hotkeys != 0; }
bool EmuInstance::hotkeyOnKey(QKeyEvent* event, int hotkey) const { return keyboard.on(keyCodes, keyOf(event)).hotkeys >> hotkey & 1; }

int EmuInstance::plainKey(QKeyEvent* event) const { return keyboard.plainKey(keyOf(event)); }

int EmuInstance::keyCode(QKeyEvent* event) const { return KeyBindings::KeyCode(plainKey(event), event->modifiers(), isRightModKey(event)); }

void EmuInstance::onKeyHeard(QKeyEvent* event)
{
    keyboard.heard(keyOf(event));
    playsOnPad(false);
}

void EmuInstance::forgetTap() { keyboard.forgetTap(); }

void EmuInstance::keysChanged()
{
    const KeyBindings::KeyboardInput::Does down = keyboard.down();
    keyInputMask = ~down.buttons & 0xFFF;
    keyHotkeyMask = down.hotkeys;
}

void EmuInstance::onKeyPress(QKeyEvent* event)
{
    // (Duotone's pages are the window's: MainWindow::keyPressEvent)
    keyboard.press(keyCodes, keyOf(event));
    keysChanged();
}

void EmuInstance::onKeyRelease(QKeyEvent* event)
{
    keyTaps |= keyboard.release(keyCodes, keyOf(event));
    keysChanged();
}

void EmuInstance::keyReleaseAll()
{
    keyboard.releaseAll();
    keyTaps = 0;
    keysChanged();
}

bool EmuInstance::joystickButtonDown(int val)
{
    if (val == -1) return false;

    if (val & KeyBindings::ByLayout)   // Duotone: by SDL's layout (joyCodes has none for a controller SDL doesn't know: AsPlayed)
    {
        if (!controller) return false;
        const int button = (val & 0xFFFF) == KeyBindings::NoButton ? KeyBindings::NoButton : KeyBindings::ButtonNumber(val & 0xFFFF, padStyle());
        if (button != KeyBindings::NoButton && SDL_GameControllerGetButton(controller, SDL_GameControllerButton(button))) return true;
        if (!(val & KeyBindings::Axis)) return false;
        const int at = SDL_GameControllerGetAxis(controller, SDL_GameControllerAxis((val >> 24) & 0xF));
        const int way = (val >> 20) & 0xF;
        return way == 1 ? at < -16384 : at > (way == 2 ? 8192 : 16384);
    }

    bool hasbtn = ((val & 0xFFFF) != 0xFFFF);

    if (hasbtn)
    {
        if (val & 0x100)
        {
            int hatnum = (val >> 4) & 0xF;
            int hatdir = val & 0xF;
            Uint8 hatval = SDL_JoystickGetHat(joystick, hatnum);

            bool pressed = false;
            if      (hatdir == 0x1) pressed = (hatval & SDL_HAT_UP);
            else if (hatdir == 0x4) pressed = (hatval & SDL_HAT_DOWN);
            else if (hatdir == 0x2) pressed = (hatval & SDL_HAT_RIGHT);
            else if (hatdir == 0x8) pressed = (hatval & SDL_HAT_LEFT);

            if (pressed) return true;
        }
        else
        {
            int btnnum = val & 0xFFFF;
            Uint8 btnval = SDL_JoystickGetButton(joystick, btnnum);

            if (btnval) return true;
        }
    }

    if (val & 0x10000)
    {
        int axisnum = (val >> 24) & 0xF;
        int axisdir = (val >> 20) & 0xF;
        Sint16 axisval = SDL_JoystickGetAxis(joystick, axisnum);

        switch (axisdir)
        {
            case 0: // positive
                if (axisval > 16384) return true;
                break;

            case 1: // negative
                if (axisval < -16384) return true;
                break;

            case 2: // trigger
                if (axisval > 0) return true;
                break;
        }
    }

    return false;
}

// (joyMutex held) The stick that doesn't walk: its axis up and down, by SDL's layout and by the controller's own
// numbers (-1: not known); its X is the one before. With the analog stick off the left one is the D-pad
EmuInstance::OtherStick EmuInstance::otherStick(const IronStick::Settings& s)
{
    const bool left = s.stick && s.side;
    OtherStick o{left ? SDL_CONTROLLER_AXIS_LEFTY : SDL_CONTROLLER_AXIS_RIGHTY, left ? 1 : 3};
    if (!controller) return o;
    const SDL_GameControllerButtonBind b = SDL_GameControllerGetBindForAxis(controller, SDL_GameControllerAxis(o.y));
    o.ownY = b.bindType == SDL_CONTROLLER_BINDTYPE_AXIS ? b.value.axis : -1;
    return o;
}

// (joyMutex held) ironScroll for this frame
void EmuInstance::readScrollStick(const IronStick::Settings& s, bool playsPad)
{
    float x = 0, y = 0;
    const OtherStick o = otherStick(s);
    if (ironTestStickOwned) y = ironTestScroll / 1000.f;
    else if (playsPad && (controller || o.ownY < SDL_JoystickNumAxes(joystick)))
    {
        const auto at = [&](int axis, int own) { return (controller ? SDL_GameControllerGetAxis(controller, SDL_GameControllerAxis(axis)) : SDL_JoystickGetAxis(joystick, own)) / 32767.f; };
        x = at(o.y - 1, o.ownY - 1);
        y = at(o.y, o.ownY);
    }
    // (Android's; in a test's window a pretend one: control android_pad)
    if (const IronStick::PadState pad = IronStick::Pad(); pad.devices > 0 || pad.used)
    {
        const bool left = s.stick && s.side;
        x = left ? pad.lx : pad.rx;
        y = left ? pad.ly : pad.ry;
    }
    ironScroll = IronStick::ScrollPush(x, y, s.deadzone);
    if (ironScroll != 0 && KeyBindings::StickGiven(joyCodes, o.y, o.ownY, ironScroll < 0)) ironScroll = 0;
}

void EmuInstance::inputProcess()
{
    SDL_LockMutex(joyMutex.get());
    SDL_JoystickUpdate();

    if (joystick)
    {
        if (!SDL_JoystickGetAttached(joystick)) closeJoystick();
    }
    if (!joystick && (SDL_NumJoysticks() > 0))
    {
        openJoystick();
    }

    // Duotone: the analog stick (IronStick.h). Read here as a position; IronStick::Frame turns it
    // into one D-pad direction (dead zone, four ways with hysteresis). While it's on, the stick's
    // own axes no longer press Up / Down / Left / Right through their bindings (raw thresholds:
    // both axes at once on a diagonal, flickering), only its buttons / hat still do.
    const IronStick::Settings stickCfg = IronStick::Current();
    int stickAxis[2] = {-1, -1};
    ironStickValid = false;
#ifndef __ANDROID__
    if (stickCfg.stick && joystick && !ironTestStickOwned)
    {
        Sint16 ax = 0, ay = 0;
        if (controller)
        {
            const SDL_GameControllerAxis cx = stickCfg.side ? SDL_CONTROLLER_AXIS_RIGHTX : SDL_CONTROLLER_AXIS_LEFTX;
            const SDL_GameControllerAxis cy = stickCfg.side ? SDL_CONTROLLER_AXIS_RIGHTY : SDL_CONTROLLER_AXIS_LEFTY;
            ax = SDL_GameControllerGetAxis(controller, cx);
            ay = SDL_GameControllerGetAxis(controller, cy);
            SDL_GameControllerButtonBind bx = SDL_GameControllerGetBindForAxis(controller, cx);
            SDL_GameControllerButtonBind by = SDL_GameControllerGetBindForAxis(controller, cy);
            if (bx.bindType == SDL_CONTROLLER_BINDTYPE_AXIS) stickAxis[0] = bx.value.axis;
            if (by.bindType == SDL_CONTROLLER_BINDTYPE_AXIS) stickAxis[1] = by.value.axis;
            ironStickValid = true;
        }
        else if (SDL_JoystickNumAxes(joystick) >= (stickCfg.side ? 4 : 2))
        {
            stickAxis[0] = stickCfg.side ? 2 : 0;
            stickAxis[1] = stickCfg.side ? 3 : 1;
            ax = SDL_JoystickGetAxis(joystick, stickAxis[0]);
            ay = SDL_JoystickGetAxis(joystick, stickAxis[1]);
            ironStickValid = true;
        }
        ironStickX = std::max(-1.f, ax / 32767.f);
        ironStickY = std::max(-1.f, ay / 32767.f);
    }
#endif
#ifdef __ANDROID__
    // Duotone: a controller on Android (no SDL joysticks there: DuotoneActivity.java reads it and
    // hands it over, IronStick::Pad; docs/CONTROLLER.md "Android"). The chosen stick goes into
    // IronStick as the PC's does; with the stick off it presses the D-pad half way out, like the
    // PC's raw bindings. Buttons, the hat and the D-pad keys go in below (padDS).
    const IronStick::PadState pad = IronStick::Pad();
    u32 padDS = IronStick::PadToDS(pad.bits, pad.hx, pad.hy, stickCfg.padByLabel);
    if (pad.devices > 0 || pad.used)
    {
        const float sx = stickCfg.side ? pad.rx : pad.lx, sy = stickCfg.side ? pad.ry : pad.ly;
        if (stickCfg.stick) { ironStickValid = true; ironStickX = sx; ironStickY = sy; }
        else
        {
            if (pad.lx > 0.5f) padDS |= 1u << 4;
            if (pad.lx < -0.5f) padDS |= 1u << 5;
            if (pad.ly < -0.5f) padDS |= 1u << 6;
            if (pad.ly > 0.5f) padDS |= 1u << 7;
        }
    }
    // the buttons the phone has on screen and the PC on keys: R2 = fast forward (on / off), L2 =
    // the touch screen (as the TOUCH SCREEN button), the right stick's click / the controller's
    // home button = our menu (the round button)
    {
        static u32 lastHot[8] = {};
        const u32 hot = (pad.bits & (IronStick::PadL2 | IronStick::PadR2 | IronStick::PadThumbR | IronStick::PadMode))
                        | (pad.lt > 0.6f ? IronStick::PadL2 : 0) | (pad.rt > 0.6f ? IronStick::PadR2 : 0);
        const u32 fresh = hot & ~lastHot[instanceID & 7];
        lastHot[instanceID & 7] = hot;
        if (fresh & IronStick::PadR2) ironFFToggleReq = true;
        if ((fresh & IronStick::PadL2) && mainWindow)
            QMetaObject::invokeMethod(mainWindow, "onMenuButtonPressed", Qt::QueuedConnection);
        if (fresh & (IronStick::PadThumbR | IronStick::PadMode))
            QMetaObject::invokeMethod(emuThread, [this]() { appShell.toggleMenu(); }, Qt::QueuedConnection);
    }
#endif
    // Duotone: the phone's on-screen stick (TouchControls; docs/CONTROLLER.md "The on-screen
    // stick"): while a finger holds it, it is the stick, whatever the "Analog stick" setting
    {
        float tx = 0, ty = 0;
        ironStickTouch = IronStick::TouchGet(tx, ty);
        if (ironStickTouch) { ironStickValid = true; ironStickX = tx; ironStickY = ty; }
    }
    if (ironTestStick)
    {
        ironStickValid = true;
        ironStickTouch = false;
        ironStickX = ironTestStickX / 1000.f;
        ironStickY = ironTestStickY / 1000.f;
    }

    // Duotone: the Keys and buttons page waits for a button: the controller plays nothing meanwhile
    const int walkAxis = stickCfg.side ? SDL_CONTROLLER_AXIS_RIGHTX : SDL_CONTROLLER_AXIS_LEFTX;   // (its Y is the next)
    if (padWait.busy())
    {
        const int x = !stickCfg.stick ? -1 : controller ? walkAxis : stickAxis[0];
        const int y = !stickCfg.stick ? -1 : controller ? walkAxis + 1 : stickAxis[1];
        if (!joystick) padWait.lost();
        else if (const std::optional<int> code = padWait.feed(readPad(x, y))) padCaught = *code;
        ironStickValid = false;
    }
    const bool playsPad = joystick && !padWait.busy();
    readScrollStick(stickCfg, playsPad);

    joyInputMask = 0xFFF;
    if (playsPad)
    {
        for (int i = 0; i < 12; i++)
        {
            int val = joyCodes[i];
            if (i >= 4 && i <= 7 && ironStickValid && val != -1 && (val & 0x10000))
            {
                const int axisnum = (val >> 24) & 0xF;
                const bool layout = controller && (val & KeyBindings::ByLayout);
                const int x = layout ? walkAxis : stickAxis[0], y = layout ? walkAxis + 1 : stickAxis[1];
                if (axisnum == x || axisnum == y) val &= ~0x10000;   // (the stick's: IronStick)
            }
            if (ironScrollTaken && KeyBindings::HasOwnStick(joyCodes, i))
            {
                const OtherStick o = otherStick(stickCfg);   // (the D-pad's too, on a controller as it comes: a page scrolls with it now. Not where the player put it)
                const int axisnum = (val >> 24) & 0xF, y = val & KeyBindings::ByLayout ? o.y : o.ownY;
                if (axisnum == y || axisnum == y - 1) val &= ~0x10000;
            }
            if (joystickButtonDown(val))
                joyInputMask &= ~(1 << i);
        }
    }
    const bool padHeld = joyInputMask != 0xFFF || ironScroll != 0 || (playsPad && ironStickValid && !ironStickTouch && std::hypot(ironStickX, ironStickY) > stickCfg.deadzone);
    joyInputMask &= ~(ironTestPad.load() & 0xFFF);   // tests: keys as a player holds them
#ifdef __ANDROID__
    joyInputMask &= ~(padDS & 0xFFF);   // Duotone: the Android controller's buttons (above)
#endif

    inputMask = keyInputMask & joyInputMask & touchInputMask;
    // Duotone: a tap on an on-screen button lasts at least 4 frames
    if (u32 latch = touchPressLatch.exchange(0)) { touchLatchHeld |= latch; touchLatchFrames = 4; }
    if (touchLatchFrames > 0)
    {
        inputMask &= ~touchLatchHeld;
        if (--touchLatchFrames == 0) touchLatchHeld = 0;

    }
    playerMask.store(inputMask, std::memory_order_relaxed);

    joyHotkeyMask = 0;
    if (playsPad)
    {
        for (int i = 0; i < HK_MAX; i++)
            if (joystickButtonDown(joyCodes[KeyBindings::Buttons + i]))
                joyHotkeyMask |= (1 << i);
    }

    if (padHeld || joyHotkeyMask) playsOnPad(true);   // (controlHint)

    hotkeyMask = keyHotkeyMask | joyHotkeyMask | keyTaps.exchange(0);   // (a tap: down for this one frame)
    hotkeyPress = hotkeyMask & ~lastHotkeyMask;
    hotkeyRelease = lastHotkeyMask & ~hotkeyMask;
    lastHotkeyMask = hotkeyMask;
    SDL_UnlockMutex(joyMutex.get());
}

void EmuInstance::touchScreen(int x, int y)
{
    touchX = x;
    touchY = y;
    isTouching = true;
}

void EmuInstance::releaseScreen()
{
    isTouching = false;
}
