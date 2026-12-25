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
#include "IronStickGame.h"

using namespace melonDS;

const char* EmuInstance::buttonNames[12] =
{
    "A",
    "B",
    "Select",
    "Start",
    "Right",
    "Left",
    "Up",
    "Down",
    "R",
    "L",
    "X",
    "Y"
};

const char* EmuInstance::hotkeyNames[HK_MAX] =
{
    "HK_Lid",
    "HK_Mic",
    "HK_Pause",
    "HK_Reset",
    "HK_FastForward",
    "HK_FrameLimitToggle",
    "HK_FullscreenToggle",
    "HK_SwapScreens",
    "HK_SwapScreenEmphasis",
    "HK_SolarSensorDecrease",
    "HK_SolarSensorIncrease",
    "HK_FrameStep",
    "HK_PowerButton",
    "HK_VolumeUp",
    "HK_VolumeDown",
    "HK_SlowMo",
    "HK_FastForwardToggle",
    "HK_SlowMoToggle",
    "HK_GuitarGripGreen",
    "HK_GuitarGripRed",
    "HK_GuitarGripYellow",
    "HK_GuitarGripBlue"
};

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

    Config::Table keycfg = localCfg.GetTable("Keyboard");
    Config::Table joycfg = localCfg.GetTable("Joystick");

    for (int i = 0; i < 12; i++)
    {
        keyMapping[i] = keycfg.GetInt(buttonNames[i]);
        joyMapping[i] = joycfg.GetInt(buttonNames[i]);
    }

    for (int i = 0; i < HK_MAX; i++)
    {
        hkKeyMapping[i] = keycfg.GetInt(hotkeyNames[i]);
        hkJoyMapping[i] = joycfg.GetInt(hotkeyNames[i]);
    }

    setJoystick(localCfg.GetInt("JoystickID"));
    IronStick::Load(globalCfg);   // Duotone: the analog stick's settings (Settings page, Controls)
    SDL_UnlockMutex(joyMutex.get());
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
    if (controller) SDL_GameControllerClose(controller);

    if (joystick) SDL_JoystickClose(joystick);

    int num = SDL_NumJoysticks();
    if (num < 1)
    {
        controller = nullptr;
        joystick = nullptr;
        hasRumble = false;
        hasAccelerometer = false;
        hasGyroscope = false;
        return;
    }

    if (joystickID >= num)
        joystickID = 0;

    joystick = SDL_JoystickOpen(joystickID);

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
}

void EmuInstance::closeJoystick()
{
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

int getEventKeyVal(QKeyEvent* event)
{
    int key = event->key();
    int mod = event->modifiers();
    bool ismod = (key == Qt::Key_Control ||
                  key == Qt::Key_Alt ||
                  key == Qt::Key_AltGr ||
                  key == Qt::Key_Shift ||
                  key == Qt::Key_Meta);

    if (!ismod)
        key |= mod;
    else if (isRightModKey(event))
        key |= (1<<31);

    return key;
}


u32 EmuInstance::buttonsOnKey(QKeyEvent* event) const
{
    int keyKP = getEventKeyVal(event);
    if (event->modifiers() != Qt::KeypadModifier)
        keyKP &= ~event->modifiers();

    u32 buttons = 0;
    for (int i = 0; i < 12; i++)
        if (keyKP == keyMapping[i])
            buttons |= 1 << i;
    return buttons;
}

bool EmuInstance::playsButton(QKeyEvent* event) const
{
    const u32 Select = 1 << 2, Start = 1 << 3;   // (buttonNames' order)
    const int key = event->key();
    const u32 usual = key == Qt::Key_Backspace ? Select : key == Qt::Key_Return ? Start : 0;   // tools/configure_melonds.py LAYOUT
    return (buttonsOnKey(event) & ~usual) != 0;
}

void EmuInstance::onKeyPress(QKeyEvent* event)
{
    int keyHK = getEventKeyVal(event);
    keyInputMask &= ~buttonsOnKey(event);

    for (int i = 0; i < HK_MAX; i++)
        if (keyHK == hkKeyMapping[i])
            keyHotkeyMask |= (1<<i);
}

void EmuInstance::onKeyRelease(QKeyEvent* event)
{
    int keyHK = getEventKeyVal(event);
    keyInputMask |= buttonsOnKey(event);

    for (int i = 0; i < HK_MAX; i++)
        if (keyHK == hkKeyMapping[i])
            keyHotkeyMask &= ~(1<<i);
}

void EmuInstance::keyReleaseAll()
{
    keyInputMask = 0xFFF;
    keyHotkeyMask = 0;
}

bool EmuInstance::joystickButtonDown(int val)
{
    if (val == -1) return false;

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

void EmuInstance::inputProcess()
{
    SDL_LockMutex(joyMutex.get());
    SDL_JoystickUpdate();

    if (joystick)
    {
        if (!SDL_JoystickGetAttached(joystick))
        {
            SDL_JoystickClose(joystick);
            joystick = nullptr;
        }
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
            QMetaObject::invokeMethod(qApp, [this]() { appShell.toggleMenu(); }, Qt::QueuedConnection);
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

    joyInputMask = 0xFFF;
    if (joystick)
    {
        for (int i = 0; i < 12; i++)
        {
            int val = joyMapping[i];
            if (i >= 4 && i <= 7 && ironStickValid && val != -1 && (val & 0x10000))
            {
                const int axisnum = (val >> 24) & 0xF;
                if (axisnum == stickAxis[0] || axisnum == stickAxis[1]) val &= ~0x10000;   // (the stick's: IronStick)
            }
            if (joystickButtonDown(val))
                joyInputMask &= ~(1 << i);
        }
    }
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

    joyHotkeyMask = 0;
    if (joystick)
    {
        for (int i = 0; i < HK_MAX; i++)
            if (joystickButtonDown(hkJoyMapping[i]))
                joyHotkeyMask |= (1 << i);
    }

    hotkeyMask = keyHotkeyMask | joyHotkeyMask;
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
