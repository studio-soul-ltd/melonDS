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

#include <stdlib.h>
#include <time.h>
#include <stdio.h>
#include <string.h>

#include <optional>
#include <vector>
#include <string>
#include <algorithm>

#include <SDL2/SDL.h>

#include "main.h"

#include "types.h"
#include "version.h"

#include "ScreenLayout.h"

#include "Args.h"
#include "NDS.h"
#include "NDSCart.h"
#include "GBACart.h"
#include "GPU.h"
#include "SPU.h"
#include "Wifi.h"
#include "Platform.h"
#include "LocalMP.h"
#include "Config.h"
#include "RTC.h"
#include "DSi.h"
#include "DSi_I2C.h"
#include "GPU3D_Soft.h"
#include "GPU3D_OpenGL.h"
#include "GPU3D_Compute.h"

#include "Savestate.h"
#include "IronDebug.h"
#include "CrashGuard.h"
#ifndef IRON_RELEASE
#include "CrashNow.h"
#endif
#include "IronStickGame.h"
#include "IronControl.h"
#include "IronEngine.h"

#include "EmuInstance.h"

using namespace melonDS;


EmuThread::EmuThread(EmuInstance* inst, QObject* parent) : QThread(parent)
{
    emuInstance = inst;

    emuStatus = emuStatus_Paused;
    emuPauseStack = emuPauseStackRunning;
    emuActive = false;
}

void EmuThread::attachWindow(MainWindow* window)
{
    connect(this, SIGNAL(windowTitleChange(QString)), window, SLOT(onTitleUpdate(QString)));
    connect(this, SIGNAL(windowEmuStart()), window, SLOT(onEmuStart()));
    connect(this, SIGNAL(windowEmuStop()), window, SLOT(onEmuStop()));
    connect(this, SIGNAL(windowEmuPause(bool)), window, SLOT(onEmuPause(bool)));
    connect(this, SIGNAL(windowEmuReset()), window, SLOT(onEmuReset()));
    connect(this, SIGNAL(autoScreenSizingChange(int)), window->panel, SLOT(onAutoScreenSizingChanged(int)));
    connect(this, SIGNAL(touchScreenBlank(bool)), window->panel, SLOT(onTouchScreenBlank(bool)));
    connect(this, SIGNAL(windowFullscreenToggle()), window, SLOT(onFullscreenToggled()));
    connect(this, SIGNAL(screenEmphasisToggle()), window, SLOT(onScreenEmphasisToggled()));

    if (window->winHasMenu())
    {
        connect(this, SIGNAL(windowLimitFPSChange()), window->actLimitFramerate, SLOT(trigger()));
        connect(this, SIGNAL(swapScreensToggle()), window->actScreenSwap, SLOT(trigger()));
        connect(this, SIGNAL(menuButtonPressed()), window, SLOT(onMenuButtonPressed()));
        connect(this, SIGNAL(overlayRequest(int)), window, SLOT(onOverlayRequest(int)));
        connect(this, SIGNAL(videoSettingsRequest()), window, SLOT(onOpenVideoSettings()));
        connect(this, SIGNAL(touchScreenClose()), window, SLOT(onCloseTouchScreen()));
    }
}

void EmuThread::detachWindow(MainWindow* window)
{
    disconnect(this, SIGNAL(windowTitleChange(QString)), window, SLOT(onTitleUpdate(QString)));
    disconnect(this, SIGNAL(windowEmuStart()), window, SLOT(onEmuStart()));
    disconnect(this, SIGNAL(windowEmuStop()), window, SLOT(onEmuStop()));
    disconnect(this, SIGNAL(windowEmuPause(bool)), window, SLOT(onEmuPause(bool)));
    disconnect(this, SIGNAL(windowEmuReset()), window, SLOT(onEmuReset()));
    disconnect(this, SIGNAL(autoScreenSizingChange(int)), window->panel, SLOT(onAutoScreenSizingChanged(int)));
    disconnect(this, SIGNAL(touchScreenBlank(bool)), window->panel, SLOT(onTouchScreenBlank(bool)));
    disconnect(this, SIGNAL(windowFullscreenToggle()), window, SLOT(onFullscreenToggled()));
    disconnect(this, SIGNAL(screenEmphasisToggle()), window, SLOT(onScreenEmphasisToggled()));

    if (window->winHasMenu())
    {
        disconnect(this, SIGNAL(windowLimitFPSChange()), window->actLimitFramerate, SLOT(trigger()));
        disconnect(this, SIGNAL(swapScreensToggle()), window->actScreenSwap, SLOT(trigger()));
        disconnect(this, SIGNAL(menuButtonPressed()), window, SLOT(onMenuButtonPressed()));
        disconnect(this, SIGNAL(overlayRequest(int)), window, SLOT(onOverlayRequest(int)));
        disconnect(this, SIGNAL(videoSettingsRequest()), window, SLOT(onOpenVideoSettings()));
        disconnect(this, SIGNAL(touchScreenClose()), window, SLOT(onCloseTouchScreen()));
    }
}

void EmuThread::run()
{
    Config::Table& globalCfg = emuInstance->getGlobalConfig();
    u32 mainScreenPos[3];

    //emuInstance->updateConsole();
    // No carts are inserted when melonDS first boots

    mainScreenPos[0] = 0;
    mainScreenPos[1] = 0;
    mainScreenPos[2] = 0;
    autoScreenSizing = 0;

    //videoSettingsDirty = false;

    if (emuInstance->usesOpenGL())
    {
        emuInstance->initOpenGL(0);

        useOpenGL = true;
        videoRenderer = globalCfg.GetInt("3D.Renderer");
    }
    else
    {
        useOpenGL = false;
        videoRenderer = 0;
    }

    //updateRenderer();
    videoSettingsDirty = true;

    u32 nframes = 0;
    double perfCountsSec = 1.0 / SDL_GetPerformanceFrequency();
    double lastTime = SDL_GetPerformanceCounter() * perfCountsSec;
    double frameLimitError = 0.0;
    double lastMeasureTime = lastTime;

    u32 winUpdateCount = 0, winUpdateFreq = 1;
    u8 dsiVolumeLevel = 0x1F;

    char melontitle[100];

    bool fastforward = false;
    bool slowmo = false;
    emuInstance->fastForwardToggled = false;
    emuInstance->slowmoToggled = false;

    // Duotone: watch for the DS X button (menu) to toggle the bottom-screen overlay

    CrashGuard::NameThisThread(CrashGuard::Thread::Emu);   // (crash reports name the thread: CrashGuard.h)
    ShellMutex::MeterThisThread();   // (its waits for the App shell's lock are counted: ShellLock.h, control state shell_lock)
    while (emuStatus != emuStatus_Exit)
    {
        // Duotone crash reports: a sign of life for the freeze watchdog (only emulating counts)
        CrashGuard::Beat(CrashGuard::Thread::Emu, emuStatus == emuStatus_Running);
        if (emuInstance->instanceID == 0)
            MPInterface::Get().Process();

        emuInstance->inputProcess();
        // the overlays' clock follows the game's frames only while it runs (paused: real time, so the
        // window's menus keep moving; OverlayClock.h)
        emuInstance->appShell.overlayClock().setRunning(emuStatus == emuStatus_Running);


        // Duotone: battle panel (reads battle RAM, presses the game's touch menu)
        if (emuStatus == emuStatus_Running)
        {
            // Duotone debugging (IronDebug.h): this window's DS for reports, the frame number events
            // carry, and the crash / stuck-screen watcher
            {
                static melonDS::NDS* registered[8] = {};
                const int id = emuInstance->instanceID & 7;
                if (registered[id] != emuInstance->nds)
                {
                    registered[id] = emuInstance->nds;
                    IronDebug::RegisterInstance(id, emuInstance->nds, "P" + std::to_string(id + 1));
                    IronDebug::Event(id, "emu", "running %s", emuInstance->baseROMName.c_str());
                }
                IronDebug::SetFrame(id, emuInstance->nds->NumFrames);
                IronDebug::Watch(id, emuInstance->nds);
#ifndef IRON_RELEASE
                CrashNow::EmuFrame(emuInstance->nds);   // (a developer's crash_now waiting: not in the player build)
#endif
            }
            emuInstance->appShell.frame(emuInstance, emuInstance->nds, emuInstance->baseROMDir);
            {
                // the analog stick and grid movement (IronStick.h, docs/CONTROLLER.md): the stick
                // as one D-pad direction; in fast forward a tap = one tile and menus repeat in
                // real time (before the panel / the game get the buttons)
                const AppShell::MoveCtx mc = emuInstance->appShell.moveContext(emuInstance->nds);
                IronStick::FrameIn fin;
                fin.context = mc.context;
                fin.playerState = mc.playerState;
                const bool stick = emuInstance->ironStickValid;
                const bool taken = emuInstance->appShell.takeStick(stick ? emuInstance->ironStickX : 0, stick ? emuInstance->ironStickY : 0);
                emuInstance->ironScrollTaken = emuInstance->appShell.takeScrollStick(emuInstance->ironScroll);
                fin.stickValid = stick && !taken;
                fin.sx = emuInstance->ironStickX;
                fin.sy = emuInstance->ironStickY;
                fin.touch = emuInstance->ironStickTouch;
                fin.fast = emuInstance->curFPS > emuInstance->targetFPS * 1.25;   // (last frame's speed)
                IronStick::Frame(emuInstance->instanceID, emuInstance->nds, emuInstance->inputMask, fin);
            }
            emuInstance->appShell.gamepad(emuInstance->nds, emuInstance->inputMask);   // D-pad / A / B drive the panel
            // the game's battle relay asks at each battle's start whether an engine is attached (IronEngine.h)
            IronEngine::Frame(emuInstance->nds);
            // the Pocket Dimension's store: the game's deposits and save asks (PocketKeeper.h)
            emuInstance->pocket.frame(emuInstance->nds, emuInstance->ndsSave.get());
            // Duotone tests: the remote control (IronControl.h; only with IRON_CONTROL set)
            IronControl::Frame(emuInstance->instanceID, emuInstance, emuInstance->nds, emuInstance->inputMask);
            emuInstance->appShell.watchMenuKey(emuInstance->inputMask);
            int overlay = emuInstance->appShell.takeOverlayRequest();
            if (overlay) emit overlayRequest(overlay);
            // "Touch screen" in the feature menu: same as the swap hotkey in "top only" mode
            if (emuInstance->appShell.takeTouchScreenToggle()) emit menuButtonPressed();
            if (emuInstance->appShell.takeTouchScreenClose()) emit touchScreenClose();
            {
                const auto& gpu = emuInstance->nds->GPU;
                const u32* touch = gpu.Framebuffer[gpu.FrontBuffer][1].get();
                if (touch && touchBlank.step(TouchBlank::Black(touch, gpu.GPU3D.IsRendererAccelerated())))
                    emit touchScreenBlank(touchBlank.blank());
            }
        }
        else if (emuActive)
        {
            emuInstance->appShell.pausedFrame();
            IronControl::Paused(emuInstance->instanceID, emuInstance, emuInstance->nds);
        }

        // (Duotone, 2026-12-03: the DS X button no longer brings up the touch screen: X is the
        // game's X button (on the map our X menu takes it); the touch screen has its own button
        // (the phone's TOUCH SCREEN, L2 on a controller, the swap hotkey on the PC))

        // Duotone's pages on a controller's button, or on Shift, Ctrl ... (other keys: MainWindow::keyPressEvent)
        for (int page = 0; page < HK_MAX; page++)
            if (KeyBindings::IsPage(page) && emuInstance->hotkeyPressed(page)) emuInstance->appShell.openPage(page);

        if (emuInstance->hotkeyPressed(HK_FrameLimitToggle)) emit windowLimitFPSChange();

        if (emuInstance->hotkeyPressed(HK_Pause)) emuTogglePause();
        if (emuInstance->hotkeyPressed(HK_Reset)) emuReset();
        if (emuInstance->hotkeyPressed(HK_FrameStep)) emuFrameStep();

        if (emuInstance->hotkeyPressed(HK_FullscreenToggle)) emit windowFullscreenToggle();

        // (Duotone: not on the title screen, which keeps its own layout until the main menu)
        const bool screenLocked = emuInstance->appShell.screenLocked();
        // (on the map with the game's C-Gear on the touch screen: Duotone's C-Gear page instead)
        if (emuInstance->hotkeyPressed(HK_SwapScreens) && !screenLocked && !emuInstance->appShell.cgearInstead()) emit swapScreensToggle();
        if (emuInstance->hotkeyPressed(HK_SwapScreenEmphasis) && !screenLocked) emit screenEmphasisToggle();

        if (emuStatus == emuStatus_Running || emuStatus == emuStatus_FrameStep)
        {
            if (emuStatus == emuStatus_FrameStep) emuStatus = emuStatus_Paused;

            if (emuInstance->hotkeyPressed(HK_SolarSensorDecrease))
            {
                int level = emuInstance->nds->GBACartSlot.SetInput(GBACart::Input_SolarSensorDown, true);
                if (level != -1)
                {
                    emuInstance->osdAddMessage(0, "Solar sensor level: %d", level);
                }
            }
            if (emuInstance->hotkeyPressed(HK_SolarSensorIncrease))
            {
                int level = emuInstance->nds->GBACartSlot.SetInput(GBACart::Input_SolarSensorUp, true);
                if (level != -1)
                {
                    emuInstance->osdAddMessage(0, "Solar sensor level: %d", level);
                }
            }

            if (emuInstance->nds->ConsoleType == 1)
            {
                DSi* dsi = static_cast<DSi*>(emuInstance->nds);
                double currentTime = SDL_GetPerformanceCounter() * perfCountsSec;

                // Handle power button
                if (emuInstance->hotkeyDown(HK_PowerButton))
                {
                    dsi->I2C.GetBPTWL()->SetPowerButtonHeld(currentTime);
                }
                else if (emuInstance->hotkeyReleased(HK_PowerButton))
                {
                    dsi->I2C.GetBPTWL()->SetPowerButtonReleased(currentTime);
                }

                // Handle volume buttons
                if (emuInstance->hotkeyDown(HK_VolumeUp))
                {
                    dsi->I2C.GetBPTWL()->SetVolumeSwitchHeld(DSi_BPTWL::volumeKey_Up);
                }
                else if (emuInstance->hotkeyReleased(HK_VolumeUp))
                {
                    dsi->I2C.GetBPTWL()->SetVolumeSwitchReleased(DSi_BPTWL::volumeKey_Up);
                }

                if (emuInstance->hotkeyDown(HK_VolumeDown))
                {
                    dsi->I2C.GetBPTWL()->SetVolumeSwitchHeld(DSi_BPTWL::volumeKey_Down);
                }
                else if (emuInstance->hotkeyReleased(HK_VolumeDown))
                {
                    dsi->I2C.GetBPTWL()->SetVolumeSwitchReleased(DSi_BPTWL::volumeKey_Down);
                }

                dsi->I2C.GetBPTWL()->ProcessVolumeSwitchInput(currentTime);
            }

            if (useOpenGL)
                emuInstance->makeCurrentGL();

            // update render settings if needed
            if (videoSettingsDirty)
            {
                emuInstance->renderLock.lock();
                if (useOpenGL)
                {
                    emuInstance->setVSyncGL(true);
                    videoRenderer = globalCfg.GetInt("3D.Renderer");
                }
#ifdef OGLRENDERER_ENABLED
                else
#endif
                {
                    videoRenderer = 0;
                }

                updateRenderer();

                videoSettingsDirty = false;
                emuInstance->renderLock.unlock();
            }

            // process input and hotkeys
            bool touching = emuInstance->isTouching;
            emuInstance->appShell.keepFromGame(emuInstance->inputMask, touching);
            emuInstance->nds->SetKeyMask(emuInstance->inputMask);

            if (touching)
                emuInstance->nds->TouchScreen(emuInstance->touchX, emuInstance->touchY);
            else
                emuInstance->nds->ReleaseScreen();
            if (emuInstance->hotkeyPressed(HK_Lid))
            {
                bool lid = !emuInstance->nds->IsLidClosed();
                emuInstance->nds->SetLidClosed(lid);
                emuInstance->osdAddMessage(0, lid ? "Lid closed" : "Lid opened");
            }

            // auto screen layout
            {
                mainScreenPos[2] = mainScreenPos[1];
                mainScreenPos[1] = mainScreenPos[0];
                mainScreenPos[0] = emuInstance->nds->PowerControl9 >> 15;

                int guess;
                if (mainScreenPos[0] == mainScreenPos[2] &&
                    mainScreenPos[0] != mainScreenPos[1])
                {
                    // constant flickering, likely displaying 3D on both screens
                    // TODO: when both screens are used for 2D only...???
                    guess = screenSizing_Even;
                }
                else
                {
                    if (mainScreenPos[0] == 1)
                        guess = screenSizing_EmphTop;
                    else
                        guess = screenSizing_EmphBot;
                }

                if (guess != autoScreenSizing)
                {
                    autoScreenSizing = guess;
                    emit autoScreenSizingChange(autoScreenSizing);
                }
            }


            // emulate
            u32 nlines;
            if (emuInstance->nds->GPU.GetRenderer3D().NeedsShaderCompile())
            {
                compileShaders();
                nlines = 1;
            }
            else
            {
                nlines = emuInstance->nds->RunFrame();
            }

            if (emuInstance->ndsSave)
                emuInstance->ndsSave->CheckFlush();

            if (emuInstance->gbaSave)
                emuInstance->gbaSave->CheckFlush();

            if (emuInstance->firmwareSave)
                emuInstance->firmwareSave->CheckFlush();

            if (!useOpenGL)
            {
                frontBufferLock.lock();
                frontBuffer = emuInstance->nds->GPU.FrontBuffer;
                frontBufferLock.unlock();
            }
            else
            {
                frontBuffer = emuInstance->nds->GPU.FrontBuffer;
                // Duotone: the window is drawn at most once per display refresh (PresentPacer.h,
                // docs/MENUS.md "Menus at 60 fps"): faster than the game's speed (fast forward,
                // a test battle's turbo, a fast test window) only the frame nearest each 60 Hz
                // slot is drawn, so the menus get a steady 60 a second and the frames between cost
                // no present and no repaint. Presenting every emulated frame blocked in the window
                // server's SwapBuffers for ~40% of the time (2026-12-01, sampled). Screenshots /
                // recordings read the renderer, not the window. A headless test window
                // (IRON_HEADLESS) still draws (the panel's tap areas are set as it paints) but
                // never presents (Screen.cpp: no SwapBuffers). (curFPS: the last frame's speed)
                // Android: every frame's fence still goes in (the GUI thread's view waits on it
                // before reading the DS screens); only asking it to paint is paced.
                emuInstance->frameDoneGL();
                const double nowDraw = SDL_GetPerformanceCounter() * perfCountsSec;
                if (emuInstance->presentPacer.due(nowDraw, emuInstance->curFPS, emuInstance->targetFPS))
                    emuInstance->drawScreenGL();
            }

#ifdef MELONCAP
            MelonCap::Update();
#endif // MELONCAP

            winUpdateCount++;
            if (winUpdateCount >= winUpdateFreq && !useOpenGL)
            {
                emit windowUpdate();
                winUpdateCount = 0;
            }
            
            if (emuInstance->hotkeyPressed(HK_FastForwardToggle)) emuInstance->fastForwardToggled = !emuInstance->fastForwardToggled;
            // Duotone: the on-screen fast-forward button
            if (emuInstance->ironFFToggleReq.exchange(false)) emuInstance->fastForwardToggled = !emuInstance->fastForwardToggled;
            if (emuInstance->hotkeyPressed(HK_SlowMoToggle)) emuInstance->slowmoToggled = !emuInstance->slowmoToggled;

            bool enablefastforward = emuInstance->hotkeyDown(HK_FastForward) | emuInstance->fastForwardToggled;
            // Duotone: a test battle starting or being ended runs flat out, silent (AppShell::turbo)
            emuInstance->ironTurbo = emuInstance->appShell.turbo();
            // Duotone co-op: in a room the host's fast forward counts for both games
            enablefastforward = emuInstance->appShell.coopFastForward(enablefastforward);
            enablefastforward |= emuInstance->ironTurbo.load();   // (after the room's: a test battle's turbo wins)
            bool enableslowmo = emuInstance->hotkeyDown(HK_SlowMo) | emuInstance->slowmoToggled;
            // Duotone: a test window started by tools/debug/testapp.py (IRON_TEST_FAST=1) runs as
            // fast as it can all the time (frames, not wall-clock time, are what tests wait on),
            // except while it records a video: then at the game's speed as before (wall-clock UI
            // animations look as a player sees them), unless turbo / fast forward is asked for
            static const bool ironTestFast = getenv("IRON_TEST_FAST") && atoi(getenv("IRON_TEST_FAST")) != 0;
            const bool ironTestFastNow = ironTestFast && !IronControl::IsRecording(emuInstance->instanceID);

            if (useOpenGL)
            {
                // when using OpenGL: when toggling fast-forward or slowmo, change the vsync interval
                if ((enablefastforward || enableslowmo) && !(fastforward || slowmo))
                {
                    emuInstance->setVSyncGL(false);
                }
                else if (!(enablefastforward || enableslowmo) && (fastforward || slowmo))
                {
                    emuInstance->setVSyncGL(true);
                }
            }

            fastforward = enablefastforward;
            slowmo = enableslowmo;
            emuInstance->ironFastForward = fastforward;   // Duotone: lights the Android fast-forward button

            if (slowmo) emuInstance->curFPS = emuInstance->slowmoFPS;
            else if (fastforward) emuInstance->curFPS = emuInstance->ironTurbo ? 1000.0 : (IronStick::WantsGameSpeed(emuInstance->instanceID) ? emuInstance->targetFPS : emuInstance->fastForwardFPS);
            else if (ironTestFastNow) emuInstance->curFPS = 1000.0;   // Duotone: a fast test window (above)
            else if (!emuInstance->doLimitFPS && !emuInstance->doAudioSync) emuInstance->curFPS = 1000.0;
            else emuInstance->curFPS = emuInstance->targetFPS;

            if (emuInstance->audioDSiVolumeSync && emuInstance->nds->ConsoleType == 1)
            {
                DSi* dsi = static_cast<DSi*>(emuInstance->nds);
                u8 volumeLevel = dsi->I2C.GetBPTWL()->GetVolumeLevel();
                if (volumeLevel != dsiVolumeLevel)
                {
                    dsiVolumeLevel = volumeLevel;
                    emit syncVolumeLevel();
                }

                emuInstance->audioVolume = volumeLevel * (256.0 / 31.0);
            }

            if (emuInstance->doAudioSync && !(fastforward || slowmo))
                emuInstance->audioSync();
            if (fastforward) emuInstance->audioFFCollect();   // Duotone: keep all of it for the time stretch
            emuInstance->audioWithoutDevice();
            // Duotone: the music is played by the emulator (IronMusic); the SPU asks it whether a
            // channel that starts is the game's music, which is then muted
            if (emuInstance->ironMusicNDS != emuInstance->nds)
            {
                emuInstance->ironMusicNDS = emuInstance->nds;
                EmuInstance* inst = emuInstance;
                emuInstance->nds->SPU.IronMuteQuery = [inst](melonDS::u32 ch) { return inst->ironMusic.muteChannel(inst->nds, ch); };
            }
            emuInstance->ironMusic.frame(emuInstance->nds);

            double frametimeStep = nlines / (emuInstance->curFPS * 263.0);

            if (frametimeStep < 0.001) frametimeStep = 0.001;

            if (emuInstance->doLimitFPS)
            {
                double curtime = SDL_GetPerformanceCounter() * perfCountsSec;

                frameLimitError += frametimeStep - (curtime - lastTime);
                if (frameLimitError < -frametimeStep)
                    frameLimitError = -frametimeStep;
                if (frameLimitError > frametimeStep)
                    frameLimitError = frametimeStep;

                if (round(frameLimitError * 1000.0) > 0.0)
                {
                    SDL_Delay(round(frameLimitError * 1000.0));
                    double timeBeforeSleep = curtime;
                    curtime = SDL_GetPerformanceCounter() * perfCountsSec;
                    frameLimitError -= curtime - timeBeforeSleep;
                }

                lastTime = curtime;
            }

            // Duotone: how long the frame took, its wait included (EffectsStepDown.h)
            {
                EffectsWatch::Reading r;
                r.gameFps = emuInstance->targetFPS;
                r.askedFps = emuInstance->curFPS;
                r.vsync = emuInstance->vsyncInterval;
                r.fastForward = fastforward;
                r.recording = IronControl::IsRecording(emuInstance->instanceID);
                emuInstance->appShell.frameEnd(SDL_GetPerformanceCounter() * perfCountsSec, r);
            }

            nframes++;
            if (nframes >= 30)
            {
                double time = SDL_GetPerformanceCounter() * perfCountsSec;
                double dt = time - lastMeasureTime;
                lastMeasureTime = time;

                u32 fps = round(nframes / dt);
                nframes = 0;

                float fpstarget = 1.0/frametimeStep;

                winUpdateFreq = fps / (u32)round(fpstarget);
                if (winUpdateFreq < 1)
                    winUpdateFreq = 1;
                    
                double actualfps = (59.8261 * 263.0) / nlines;
                snprintf(melontitle, sizeof(melontitle), "Duotone [%d/%.0f]", fps, actualfps);
#ifdef __ANDROID__
                // Duotone: no title bar on Android; the speed goes to the log every ~5 s
                static int ironFpsLog = 0;
                if (++ironFpsLog % 5 == 0) Platform::Log(Platform::LogLevel::Info, "Duotone speed: %d fps\n", fps);
#endif

                changeWindowTitle(melontitle);
            }
        }
        else
        {
            // paused
            nframes = 0;
            lastTime = SDL_GetPerformanceCounter() * perfCountsSec;
            lastMeasureTime = lastTime;

            emit windowUpdate();

            snprintf(melontitle, sizeof(melontitle), "Duotone");   // (Duotone: the app's name; melonDS in About)
            changeWindowTitle(melontitle);

            SDL_Delay(75);

            // (paused: a draw every pass, at the pause's own pace; counted with the others)
            if (useOpenGL && emuInstance->presentPacer.due(SDL_GetPerformanceCounter() * perfCountsSec, 0, emuInstance->targetFPS))
            {
                emuInstance->drawScreenGL();
            }
        }

        handleMessages();
    }
}

quint64 EmuThread::enqueue(Message msg)
{
    QMutexLocker g(&msgMutex);
    msgQueue.enqueue(std::move(msg));
    return ++msgsSent;
}

void EmuThread::sendAndWait(Message msg)
{
    const quint64 number = enqueue(std::move(msg));
    if (QThread::currentThread() == this) return;
    QMutexLocker g(&msgDoneMutex);
    while (msgsHandled < number) msgDone.wait(&msgDoneMutex);
}

void EmuThread::handleMessages()
{
    bool glborrow = false;

    msgMutex.lock();
    while (!msgQueue.empty())
    {
        Message msg = msgQueue.dequeue();
        switch (msg.type)
        {
        case msg_Exit:
            emuStatus = emuStatus_Exit;
            emuPauseStack = emuPauseStackRunning;

            emuInstance->audioDisable();
            MPInterface::Get().End(emuInstance->instanceID);
            break;

        case msg_EmuRun:
            emuStatus = emuStatus_Running;
            emuPauseStack = emuPauseStackRunning;
            emuActive = true;

            emuInstance->audioEnable();
            emit windowEmuStart();
            break;

        case msg_EmuPause:
            emuPauseStack++;
            if (emuPauseStack > emuPauseStackPauseThreshold) break;

            prevEmuStatus = emuStatus;
            emuStatus = emuStatus_Paused;

            if (prevEmuStatus != emuStatus_Paused)
            {
                emuInstance->audioDisable();
                emit windowEmuPause(true);
                emuInstance->osdAddMessage(0, "Paused");
            }
            break;

        case msg_EmuUnpause:
            if (emuPauseStack < emuPauseStackPauseThreshold) break;

            emuPauseStack--;
            if (emuPauseStack >= emuPauseStackPauseThreshold) break;

            emuStatus = prevEmuStatus;

            if (emuStatus != emuStatus_Paused)
            {
                emuInstance->audioEnable();
                emit windowEmuPause(false);
                emuInstance->osdAddMessage(0, "Resumed");
            }
            break;

        case msg_EmuStop:
            if (msg.param.value<bool>())
                emuInstance->nds->Stop();
            emuStatus = emuStatus_Paused;
            emuActive = false;

            emuInstance->audioDisable();
            emit windowEmuStop();
            break;

        case msg_EmuFrameStep:
            emuStatus = emuStatus_FrameStep;
            break;

        case msg_EmuReset:
            emuInstance->reset();

            emuStatus = emuStatus_Running;
            emuPauseStack = emuPauseStackRunning;
            emuActive = true;

            emuInstance->audioEnable();
            emit windowEmuReset();
            emuInstance->osdAddMessage(0, "Reset");
            break;

        case msg_InitGL:
            emuInstance->initOpenGL(msg.param.value<int>());
            useOpenGL = true;
            break;

        case msg_DeInitGL:
            emuInstance->deinitOpenGL(msg.param.value<int>());
            if (msg.param.value<int>() == 0)
                useOpenGL = false;
            break;

        case msg_BorrowGL:
            emuInstance->releaseGL();
            glborrow = true;
            break;

        case msg_BootROM:
            msgResult = 0;
            if (!emuInstance->loadROM(msg.param.value<QStringList>(), true, msgError))
                break;

            assert(emuInstance->nds != nullptr);
            emuInstance->nds->Start();
            msgResult = 1;
            break;

        case msg_BootFirmware:
            msgResult = 0;
            if (!emuInstance->bootToMenu(msgError))
                break;

            assert(emuInstance->nds != nullptr);
            emuInstance->nds->Start();
            msgResult = 1;
            break;

        case msg_InsertCart:
            msgResult = 0;
            if (!emuInstance->loadROM(msg.param.value<QStringList>(), false, msgError))
                break;

            msgResult = 1;
            break;

        case msg_EjectCart:
            emuInstance->ejectCart();
            break;

        case msg_InsertGBACart:
            msgResult = 0;
            if (!emuInstance->loadGBAROM(msg.param.value<QStringList>(), msgError))
                break;

            msgResult = 1;
            break;

        case msg_InsertGBAAddon:
            msgResult = 0;
            emuInstance->loadGBAAddon(msg.param.value<int>(), msgError);
            msgResult = 1;
            break;

        case msg_EjectGBACart:
            emuInstance->ejectGBACart();
            break;

        case msg_SaveState:
            msgResult = emuInstance->saveState(msg.param.value<QString>().toStdString());
            break;

        case msg_LoadState:
            msgResult = emuInstance->loadState(msg.param.value<QString>().toStdString());
            break;

        case msg_UndoStateLoad:
            emuInstance->undoStateLoad();
            msgResult = 1;
            break;

        case msg_ImportSavefile:
            {
                // Duotone: EmuInstance::importSave (the save's store file comes with it):
                // 0 failed, 1 imported, 2 imported without its store (MainWindow warns)
                msgResult = emuInstance->importSave(msg.param.value<QString>().toStdString());
            }
            break;

        case msg_EnableCheats:
            emuInstance->enableCheats(msg.param.value<bool>());
            break;
        }

        QMutexLocker g(&msgDoneMutex);
        msgsHandled++;
        msgDone.wakeAll();
    }
    msgMutex.unlock();

    if (glborrow)
    {
        glBorrowMutex.lock();
        glBorrowCond.wait(&glBorrowMutex);
        glBorrowMutex.unlock();
    }
}

void EmuThread::changeWindowTitle(char* title)
{
    emit windowTitleChange(QString(title));
}

void EmuThread::initContext(int win)
{
    sendAndWait({.type = msg_InitGL, .param = win});
}

void EmuThread::deinitContext(int win)
{
    sendAndWait({.type = msg_DeInitGL, .param = win});
}

void EmuThread::borrowGL()
{
    sendAndWait(msg_BorrowGL);
}

void EmuThread::returnGL()
{
    glBorrowMutex.lock();
    glBorrowCond.wakeAll();
    glBorrowMutex.unlock();
}

void EmuThread::emuRun()
{
    sendAndWait(msg_EmuRun);
}

void EmuThread::emuPause(bool broadcast)
{
    sendAndWait(msg_EmuPause);

    if (broadcast)
        emuInstance->broadcastCommand(InstCmd_Pause);
}

void EmuThread::emuUnpause(bool broadcast)
{
    sendAndWait(msg_EmuUnpause);

    if (broadcast)
        emuInstance->broadcastCommand(InstCmd_Unpause);
}

void EmuThread::emuTogglePause(bool broadcast)
{
    if (emuStatus == emuStatus_Paused)
        emuUnpause(broadcast);
    else
        emuPause(broadcast);
}

void EmuThread::emuStop(bool external)
{
    sendAndWait({.type = msg_EmuStop, .param = external});
}

void EmuThread::emuExit()
{
    sendAndWait(msg_Exit);
}

void EmuThread::emuFrameStep()
{
    if (emuPauseStack < emuPauseStackPauseThreshold)
        sendMessage(msg_EmuPause);
    sendAndWait(msg_EmuFrameStep);
}

void EmuThread::emuReset()
{
    sendAndWait(msg_EmuReset);
}

bool EmuThread::emuIsRunning()
{
    return emuStatus == emuStatus_Running;
}

bool EmuThread::emuIsActive()
{
    return emuActive;
}

int EmuThread::bootROM(const QStringList& filename, QString& errorstr)
{
    sendAndWait({.type = msg_BootROM, .param = filename});
    if (!msgResult)
    {
        errorstr = msgError;
        return msgResult;
    }

    sendAndWait(msg_EmuRun);
    errorstr = "";
    return msgResult;
}

int EmuThread::bootFirmware(QString& errorstr)
{
    sendAndWait(msg_BootFirmware);
    if (!msgResult)
    {
        errorstr = msgError;
        return msgResult;
    }

    sendAndWait(msg_EmuRun);
    errorstr = "";
    return msgResult;
}

int EmuThread::insertCart(const QStringList& filename, bool gba, QString& errorstr)
{
    MessageType msgtype = gba ? msg_InsertGBACart : msg_InsertCart;

    sendAndWait({.type = msgtype, .param = filename});
    errorstr = msgResult ? "" : msgError;
    return msgResult;
}

void EmuThread::ejectCart(bool gba)
{
    sendAndWait(gba ? msg_EjectGBACart : msg_EjectCart);
}

int EmuThread::insertGBAAddon(int type, QString& errorstr)
{
    sendAndWait({.type = msg_InsertGBAAddon, .param = type});
    errorstr = msgResult ? "" : msgError;
    return msgResult;
}

int EmuThread::saveState(const QString& filename)
{
    sendAndWait({.type = msg_SaveState, .param = filename});
    return msgResult;
}

int EmuThread::loadState(const QString& filename)
{
    sendAndWait({.type = msg_LoadState, .param = filename});
    return msgResult;
}

int EmuThread::undoStateLoad()
{
    sendAndWait(msg_UndoStateLoad);
    return msgResult;
}

int EmuThread::importSavefile(const QString& filename)
{
    sendMessage(msg_EmuReset);
    sendAndWait({.type = msg_ImportSavefile, .param = filename});
    return msgResult;
}

void EmuThread::enableCheats(bool enable)
{
    sendAndWait({.type = msg_EnableCheats, .param = enable});
}

void EmuThread::updateRenderer()
{
    if (videoRenderer != lastVideoRenderer)
    {
        switch (videoRenderer)
        {
            case renderer3D_Software:
                emuInstance->nds->GPU.SetRenderer3D(std::make_unique<SoftRenderer>());
                break;
            case renderer3D_OpenGL:
                emuInstance->nds->GPU.SetRenderer3D(GLRenderer::New());
                break;
            case renderer3D_OpenGLCompute:
                emuInstance->nds->GPU.SetRenderer3D(ComputeRenderer::New());
                break;
            default: __builtin_unreachable();
        }
    }
    lastVideoRenderer = videoRenderer;

    auto& cfg = emuInstance->getGlobalConfig();
    switch (videoRenderer)
    {
        case renderer3D_Software:
            static_cast<SoftRenderer&>(emuInstance->nds->GPU.GetRenderer3D()).SetThreaded(
                    cfg.GetBool("3D.Soft.Threaded"),
                    emuInstance->nds->GPU);
            break;
        case renderer3D_OpenGL:
            static_cast<GLRenderer&>(emuInstance->nds->GPU.GetRenderer3D()).SetRenderSettings(
                    cfg.GetBool("3D.GL.BetterPolygons"),
                    cfg.GetInt("3D.GL.ScaleFactor"));
            break;
        case renderer3D_OpenGLCompute:
            static_cast<ComputeRenderer&>(emuInstance->nds->GPU.GetRenderer3D()).SetRenderSettings(
                    cfg.GetInt("3D.GL.ScaleFactor"),
                    cfg.GetBool("3D.GL.HiresCoordinates"));
            break;
        default: __builtin_unreachable();
    }
}

void EmuThread::compileShaders()
{
    int currentShader, shadersCount;
    u64 startTime = SDL_GetPerformanceCounter();
    // kind of hacky to look at the wallclock, though it is easier than
    // than disabling vsync
    do
    {
        emuInstance->nds->GPU.GetRenderer3D().ShaderCompileStep(currentShader, shadersCount);
    } while (emuInstance->nds->GPU.GetRenderer3D().NeedsShaderCompile() &&
             (SDL_GetPerformanceCounter() - startTime) * perfCountsSec < 1.0 / 6.0);
    emuInstance->osdAddMessage(0, "Compiling shader %d/%d", currentShader+1, shadersCount);
}
