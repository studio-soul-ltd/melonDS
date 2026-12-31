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

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include <iostream>
#include <mutex>
#include <regex>
#include "toml/toml.hpp"

#include "Platform.h"
#include "Config.h"
#include "KeyBindings.h"
#include "MegaSceneLevel.h"
#include "WorldLooks.h"
#include "ScreenLayout.h"
#include "SettingsFile.h"
#include "main.h"

using namespace std::string_literals;


namespace Config
{
using namespace melonDS;


const char* kConfigFile = "melonDS.toml";

const char* kLegacyConfigFile = "melonDS.ini";
const char* kLegacyUniqueConfigFile = "melonDS.%d.ini";

toml::value RootTable;

// Duotone: the emulator thread, the audio and the window read and change the settings at the same
// time, and a read writes too (a setting that isn't there yet gets its default). DataLock is held
// for every touch of RootTable: by each public function of Array and Table, never by their callers
// and never while a file is written. The private helpers (ResolvePath, FindDefault) need it held.
static std::mutex DataLock;
// One Save at a time, so an older picture of the settings can't land on a newer one. Guards File.
// Always taken before DataLock.
static std::mutex SaveLock;
static SettingsFile File;

DefaultList<int> DefaultInts =
{
    {"Instance*.Keyboard", -1},
    {"Instance*.Joystick", -1},
    {"Instance*.Window*.Width", 256},
    {"Instance*.Window*.Height", 384},
    {"Screen.VSyncInterval", 1},
    // Duotone: the Settings page's volumes (%); master 50 on a fresh config (the lead, 2026-12-02:
    // 100 was way too loud); the save screen's mute sets master 0 and keeps the level it had in
    // UnmuteVolume (its unmute restores that)
    {"Duotone.MasterVolume", 50},
    {"Duotone.UnmuteVolume", 50},
    {"Duotone.MegaSceneLevel", MegaSceneLevel::NotChosen},   // Duotone: Mega Evolution's scene in a battle: 0 off, 1 lighter, 2 full; -1 the device's own default (MegaSceneLevel.h; Options, Battle)
    {"Duotone.WorldEffects", WorldLooks::NotChosen},   // Duotone: light and weather on the map: 0 off, 1 subtle, 2 strong; -1 the device's own default (WorldLooks.h; Settings page, Video)
    {"Duotone.WorldEffectsWindowLight", WorldLooks::Same},     // Duotone: pieces of them with a setting of their own: -1 the same as World effects, 0 off, 1 subtle, 2 strong (WorldLooks::Piece; EffectsStepDown.h)
    {"Duotone.WorldEffectsPeopleShadows", WorldLooks::Same},
    {"Duotone.WorldEffectsRoomDarkness", WorldLooks::Same},
    {"Duotone.HpBoxSize", 0},   // Duotone: the battle's HP boxes: 0 Auto, 1 Small, 2 Normal, 3 Large, 4 Extra large (Settings page, Game)
    {"Duotone.Outfits", 0},     // Duotone: whose Pokemon are dressed in battle: 0 everyone's, 1 only mine, 2 none (BattleOutfits::Choice; Options page, Game)
    {"Duotone.MusicVolume", 100},
    {"Duotone.EffectsVolume", 100},
    {"Duotone.StickDeadzone", 25},   // Duotone: the analog stick's dead zone, % (Settings page, Controls; IronStick.h)
    {"3D.Renderer", renderer3D_Software},
    {"3D.GL.ScaleFactor", 1},
#ifdef JIT_ENABLED
    {"JIT.MaxBlockSize", 32},
#endif
    {"Instance*.Firmware.Language", 1},
    {"Instance*.Firmware.BirthdayMonth", 1},
    {"Instance*.Firmware.BirthdayDay", 1},
    {"MP.AudioMode", 1},
    {"MP.RecvTimeout", 25},
    {"Instance*.Audio.Volume", 256},
    {"Mic.InputType", 1},
    {"Mouse.HideSeconds", 5},
    {"Instance*.DSi.Battery.Level", 0xF},
#ifdef GDBSTUB_ENABLED
    {"Instance*.Gdb.ARM7.Port", 3334},
    {"Instance*.Gdb.ARM9.Port", 3333},
#endif
    {"LAN.HostNumPlayers", 16},
};

RangeList IntRanges =
{
    {"Emu.ConsoleType", {0, 1}},
    {"3D.Renderer", {0, renderer3D_Max-1}},
    {"Screen.VSyncInterval", {1, 20}},
    {"3D.GL.ScaleFactor", {1, 16}},
    {"Audio.Interpolation", {0, 4}},
    {"Instance*.Audio.Volume", {0, 256}},
    {"Mic.InputType", {0, micInputType_MAX-1}},
    {"Instance*.Window*.ScreenRotation", {0, screenRot_MAX-1}},
    {"Instance*.Window*.ScreenGap", {0, 500}},
    {"Instance*.Window*.ScreenLayout", {0, screenLayout_MAX-1}},
    {"Instance*.Window*.ScreenSizing", {0, screenSizing_MAX-1}},
    {"Instance*.Window*.ScreenAspectTop", {0, AspectRatiosNum-1}},
    {"Instance*.Window*.ScreenAspectBot", {0, AspectRatiosNum-1}},
    {"MP.AudioMode", {0, 2}},
    {"LAN.HostNumPlayers", {2, 16}},
    {"Duotone.MegaSceneLevel", {MegaSceneLevel::NotChosen, MegaSceneLevel::Full}},
    {"Duotone.WorldEffects", {WorldLooks::NotChosen, WorldLooks::Strong}},
    {"Duotone.WorldEffectsWindowLight", {WorldLooks::Same, WorldLooks::Strong}},
    {"Duotone.WorldEffectsPeopleShadows", {WorldLooks::Same, WorldLooks::Strong}},
    {"Duotone.WorldEffectsRoomDarkness", {WorldLooks::Same, WorldLooks::Strong}},
};

DefaultList<bool> DefaultBools =
{
    {"Duotone.WorldEffectsTooSlow", false},   // Duotone: the world effects were too much for this computer: off until the player chooses (EffectsStepDown.h)
    {"Duotone.BattleEffects", true},   // Duotone: screen effects in battle (Mega Evolution; Settings page, Video)
#ifdef __ANDROID__
    {"Duotone.AnimatedSelection", false},   // Duotone: still in the Android build (battery: the running rim is a repaint and a GPU upload ~27 times a second; card i6jl46o1, the lead 2026-12-07). A desktop's --phone layout keeps it on
    {"Duotone.RimOffDone", false},   // Duotone: "Animated selection" was switched off once (Config.cpp PhoneRimOffOnce)
#else
    {"Duotone.AnimatedSelection", true},   // Duotone: the selection's colours run round its edge (Settings page, Video)
#endif
    {"Duotone.FpsCounter", false},          // Duotone: the frames a second at the window's top edge (FpsCounter.h; Options, Video)
    {"Duotone.KeyDefaultsDone", false},     // Duotone: this file has seen the keys' defaults (Config.cpp KeyDefaults)
    {"Duotone.TouchKeyMoved", false},       // Duotone: ... and the touch screen's key went from Shift to Ctrl once (the same)
    {"Duotone.VideoDefaultsDone", false},   // Duotone: the 2026-12-19 video defaults were applied once (Config.cpp VideoDefaultsOnce)
    {"Duotone.FullScreen", false},          // Duotone: the first window fills the screen (Options, Video; MainWindow::changeEvent keeps it)
    {"Duotone.SelectionClassic", false},
    {"Duotone.PlaceBanners", true},   // Duotone: our place-name banners over the game's band (Settings page, Video)   // Duotone: the selection in the game's steel blue, not the player's colours
    {"Duotone.SkipTitle", true},
    {"Duotone.BattlePlaces", false},   // Duotone: a battle in the 3D place it is fought on, where there is one (BattlePlace.h; Options, Battle)
    {"Duotone.LiveBoards", true},   // Duotone: new lines for the gates' electric boards from our service (BoardsFeed.h; Settings page, Game)
    {"Duotone.SpriteCredits", true},   // Duotone: hold a Pokemon's sprite to see who made it (Settings page, Game)
    {"Duotone.FieldPopups", true},   // Duotone: the map's Yes / No, lists, item card, heal note in our look (Settings page, Game)
    {"Duotone.DirectBattle", true},   // Duotone: the battle panel's choices go straight into the battle (Settings page)
    {"Duotone.BattleReportWords", true},   // Duotone: the red "!" in battles with its words until the first badge (the checkbox in its menu, BattleBugButton.h)
    {"Duotone.TargetsByCircle", false},   // Duotone: the battle's targets as pills next to the big circle (Settings page, Game)   // Duotone: straight into the game (Settings page)
    {"Duotone.Stick", true},             // Duotone: the analog stick walks / walks menus (Settings page, Controls)
    {"Duotone.StickStrength", true},     // Duotone: light push turns, full push runs
    {"Duotone.ExactFastForward", true},  // Duotone: fast forward: tile-exact steps, menus in real time
    {"Duotone.PadHidesTouch", true},
    {"Duotone.TouchSolid", false},      // Duotone: the on-screen buttons in the new look: solid instead of see-through
    {"Duotone.TouchStick", 1},          // Duotone: the phone's on-screen left side (default 1 since 2026-12-03, the lead): 0 D-pad, 1 stick where the thumb lands, 2 a stick that stays put (docs/CONTROLLER.md)
    {"Duotone.TouchStickLook", 0},      // Duotone: the on-screen stick's look: 0 glass (like the other buttons), 1 Duo     // Duotone: a controller in use hides the on-screen buttons (Android)
    {"Duotone.EngineBattles", true},   // Duotone: battles on the engine (Settings page; on by default since 2026-11-30; off = the game's code)
    {"Screen.Filter", true},
    {"3D.Soft.Threaded", true},
    {"3D.GL.HiresCoordinates", true},
    {"LimitFPS", true},
    {"Instance*.Window*.ShowOSD", true},
    {"Emu.DirectBoot", true},
    {"Instance*.DS.Battery.LevelOkay", true},
    {"Instance*.DSi.Battery.Charging", true},
#ifdef JIT_ENABLED
    {"JIT.BranchOptimisations", true},
    {"JIT.LiteralOptimisations", true},
#ifndef __APPLE__
    {"JIT.FastMemory", true},
#endif
#endif
    {"DSi.DSP.HLE", true},
};

DefaultList<std::string> DefaultStrings =
{
    {"DLDI.ImagePath",                  "dldi.bin"},
    {"DSi.SD.ImagePath",                "dsisd.bin"},
    {"Instance*.Firmware.Username",     "melonDS"}
};

DefaultList<double> DefaultDoubles =
{
    {"TargetFPS", 60.0},
    {"FastForwardFPS", 1000.0},
    {"SlowmoFPS", 30.0},
};

LegacyEntry LegacyFile[] =
{
    {"Key_A",      0, "Keyboard.A", true},
    {"Key_B",      0, "Keyboard.B", true},
    {"Key_Select", 0, "Keyboard.Select", true},
    {"Key_Start",  0, "Keyboard.Start", true},
    {"Key_Right",  0, "Keyboard.Right", true},
    {"Key_Left",   0, "Keyboard.Left", true},
    {"Key_Up",     0, "Keyboard.Up", true},
    {"Key_Down",   0, "Keyboard.Down", true},
    {"Key_R",      0, "Keyboard.R", true},
    {"Key_L",      0, "Keyboard.L", true},
    {"Key_X",      0, "Keyboard.X", true},
    {"Key_Y",      0, "Keyboard.Y", true},

    {"Joy_A",      0, "Joystick.A", true},
    {"Joy_B",      0, "Joystick.B", true},
    {"Joy_Select", 0, "Joystick.Select", true},
    {"Joy_Start",  0, "Joystick.Start", true},
    {"Joy_Right",  0, "Joystick.Right", true},
    {"Joy_Left",   0, "Joystick.Left", true},
    {"Joy_Up",     0, "Joystick.Up", true},
    {"Joy_Down",   0, "Joystick.Down", true},
    {"Joy_R",      0, "Joystick.R", true},
    {"Joy_L",      0, "Joystick.L", true},
    {"Joy_X",      0, "Joystick.X", true},
    {"Joy_Y",      0, "Joystick.Y", true},

    {"HKKey_Lid",                 0, "Keyboard.HK_Lid", true},
    {"HKKey_Mic",                 0, "Keyboard.HK_Mic", true},
    {"HKKey_Pause",               0, "Keyboard.HK_Pause", true},
    {"HKKey_Reset",               0, "Keyboard.HK_Reset", true},
    {"HKKey_FastForward",         0, "Keyboard.HK_FastForward", true},
    {"HKKey_FastForwardToggle",   0, "Keyboard.HK_FrameLimitToggle", true},
    {"HKKey_FullscreenToggle",    0, "Keyboard.HK_FullscreenToggle", true},
    {"HKKey_SwapScreens",         0, "Keyboard.HK_SwapScreens", true},
    {"HKKey_SwapScreenEmphasis",  0, "Keyboard.HK_SwapScreenEmphasis", true},
    {"HKKey_SolarSensorDecrease", 0, "Keyboard.HK_SolarSensorDecrease", true},
    {"HKKey_SolarSensorIncrease", 0, "Keyboard.HK_SolarSensorIncrease", true},
    {"HKKey_FrameStep",           0, "Keyboard.HK_FrameStep", true},
    {"HKKey_PowerButton",         0, "Keyboard.HK_PowerButton", true},
    {"HKKey_VolumeUp",            0, "Keyboard.HK_VolumeUp", true},
    {"HKKey_VolumeDown",          0, "Keyboard.HK_VolumeDown", true},
    {"HKKey_GuitarGripGreen",     0, "Keyboard.HK_GuitarGripGreen", true},
    {"HKKey_GuitarGripRed",       0, "Keyboard.HK_GuitarGripRed", true},
    {"HKKey_GuitarGripYellow",    0, "Keyboard.HK_GuitarGripYellow", true},
    {"HKKey_GuitarGripBlue",      0, "Keyboard.HK_GuitarGripBlue", true},

    {"HKJoy_Lid",                 0, "Joystick.HK_Lid", true},
    {"HKJoy_Mic",                 0, "Joystick.HK_Mic", true},
    {"HKJoy_Pause",               0, "Joystick.HK_Pause", true},
    {"HKJoy_Reset",               0, "Joystick.HK_Reset", true},
    {"HKJoy_FastForward",         0, "Joystick.HK_FastForward", true},
    {"HKJoy_FastForwardToggle",   0, "Joystick.HK_FrameLimitToggle", true},
    {"HKJoy_FullscreenToggle",    0, "Joystick.HK_FullscreenToggle", true},
    {"HKJoy_SwapScreens",         0, "Joystick.HK_SwapScreens", true},
    {"HKJoy_SwapScreenEmphasis",  0, "Joystick.HK_SwapScreenEmphasis", true},
    {"HKJoy_SolarSensorDecrease", 0, "Joystick.HK_SolarSensorDecrease", true},
    {"HKJoy_SolarSensorIncrease", 0, "Joystick.HK_SolarSensorIncrease", true},
    {"HKJoy_FrameStep",           0, "Joystick.HK_FrameStep", true},
    {"HKJoy_PowerButton",         0, "Joystick.HK_PowerButton", true},
    {"HKJoy_VolumeUp",            0, "Joystick.HK_VolumeUp", true},
    {"HKJoy_VolumeDown",          0, "Joystick.HK_VolumeDown", true},
    {"HKJoy_GuitarGripGreen",     0, "Joystick.HK_GuitarGripGreen", true},
    {"HKJoy_GuitarGripRed",       0, "Joystick.HK_GuitarGripRed", true},
    {"HKJoy_GuitarGripYellow",    0, "Joystick.HK_GuitarGripYellow", true},
    {"HKJoy_GuitarGripBlue",      0, "Joystick.HK_GuitarGripBlue", true},

    {"JoystickID", 0, "JoystickID", true},

    {"ScreenRotation", 0, "Window0.ScreenRotation", true},
    {"ScreenGap",      0, "Window0.ScreenGap", true},
    {"ScreenLayout",   0, "Window0.ScreenLayout", true},
    {"ScreenSwap",     1, "Window0.ScreenSwap", true},
    {"ScreenSizing",   0, "Window0.ScreenSizing", true},
    {"IntegerScaling", 1, "Window0.IntegerScaling", true},
    {"ScreenAspectTop",0, "Window0.ScreenAspectTop", true},
    {"ScreenAspectBot",0, "Window0.ScreenAspectBot", true},

    {"ScreenFilter",        1, "Screen.Filter", false},
    {"ScreenUseGL",         1, "Screen.UseGL", false},
    {"ScreenVSync",         1, "Screen.VSync", false},
    {"ScreenVSyncInterval", 0, "Screen.VSyncInterval", false},

    {"3DRenderer", 0, "3D.Renderer", false},
    {"Threaded3D", 1, "3D.Soft.Threaded", false},

    {"GL_ScaleFactor", 0, "3D.GL.ScaleFactor", false},
    {"GL_BetterPolygons", 1, "3D.GL.BetterPolygons", false},
    {"GL_HiresCoordinates", 1, "3D.GL.HiresCoordinates", false},

    {"LimitFPS", 1, "LimitFPS", false},
    {"MaxFPS", 0, "MaxFPS", false},
    {"AudioSync", 1, "AudioSync", false},
    {"ShowOSD", 1, "Window0.ShowOSD", true},

    {"ConsoleType", 0, "Emu.ConsoleType", false},
    {"DirectBoot", 1, "Emu.DirectBoot", false},

#ifdef JIT_ENABLED
    {"JIT_Enable", 1, "JIT.Enable", false},
    {"JIT_MaxBlockSize", 0, "JIT.MaxBlockSize", false},
    {"JIT_BranchOptimisations", 1, "JIT.BranchOptimisations", false},
    {"JIT_LiteralOptimisations", 1, "JIT.LiteralOptimisations", false},
    {"JIT_FastMemory", 1, "JIT.FastMemory", false},
#endif

    {"ExternalBIOSEnable", 1, "Emu.ExternalBIOSEnable", false},

    {"BIOS9Path", 2, "DS.BIOS9Path", false},
    {"BIOS7Path", 2, "DS.BIOS7Path", false},
    {"FirmwarePath", 2, "DS.FirmwarePath", false},

    {"DSiBIOS9Path", 2, "DSi.BIOS9Path", false},
    {"DSiBIOS7Path", 2, "DSi.BIOS7Path", false},
    {"DSiFirmwarePath", 2, "DSi.FirmwarePath", false},
    {"DSiNANDPath", 2, "DSi.NANDPath", false},

    {"DLDIEnable", 1, "DLDI.Enable", false},
    {"DLDISDPath", 2, "DLDI.ImagePath", false},
    {"DLDISize", 0, "DLDI.ImageSize", false},
    {"DLDIReadOnly", 1, "DLDI.ReadOnly", false},
    {"DLDIFolderSync", 1, "DLDI.FolderSync", false},
    {"DLDIFolderPath", 2, "DLDI.FolderPath", false},

    {"DSiSDEnable", 1, "DSi.SD.Enable", false},
    {"DSiSDPath", 2, "DSi.SD.ImagePath", false},
    {"DSiSDSize", 0, "DSi.SD.ImageSize", false},
    {"DSiSDReadOnly", 1, "DSi.SD.ReadOnly", false},
    {"DSiSDFolderSync", 1, "DSi.SD.FolderSync", false},
    {"DSiSDFolderPath", 2, "DSi.SD.FolderPath", false},

    {"FirmwareOverrideSettings", 1, "Firmware.OverrideSettings", true},
    {"FirmwareUsername", 2, "Firmware.Username", true},
    {"FirmwareLanguage", 0, "Firmware.Language", true},
    {"FirmwareBirthdayMonth", 0, "Firmware.BirthdayMonth", true},
    {"FirmwareBirthdayDay", 0, "Firmware.BirthdayDay", true},
    {"FirmwareFavouriteColour", 0, "Firmware.FavouriteColour", true},
    {"FirmwareMessage", 2, "Firmware.Message", true},
    {"FirmwareMAC", 2, "Firmware.MAC", true},

    {"MPAudioMode", 0, "MP.AudioMode", false},
    {"MPRecvTimeout", 0, "MP.RecvTimeout", false},

    {"LANDevice", 2, "LAN.Device", false},
    {"DirectLAN", 1, "LAN.DirectMode", false},

    {"SavStaRelocSRAM", 1, "Savestate.RelocSRAM", false},

    {"AudioInterp", 0, "Audio.Interpolation", false},
    {"AudioBitDepth", 0, "Audio.BitDepth", false},
    {"AudioVolume", 0, "Audio.Volume", true},
    {"DSiVolumeSync", 1, "Audio.DSiVolumeSync", true},
    {"MicInputType", 0, "Mic.InputType", false},
    {"MicDevice", 2, "Mic.Device", false},
    {"MicWavPath", 2, "Mic.WavPath", false},

    {"LastROMFolder", 2, "LastROMFolder", false},
    {"LastBIOSFolder", 2, "LastBIOSFolder", false},

    {"RecentROM_0", 4, "RecentROM[0]", false},
    {"RecentROM_1", 4, "RecentROM[1]", false},
    {"RecentROM_2", 4, "RecentROM[2]", false},
    {"RecentROM_3", 4, "RecentROM[3]", false},
    {"RecentROM_4", 4, "RecentROM[4]", false},
    {"RecentROM_5", 4, "RecentROM[5]", false},
    {"RecentROM_6", 4, "RecentROM[6]", false},
    {"RecentROM_7", 4, "RecentROM[7]", false},
    {"RecentROM_8", 4, "RecentROM[8]", false},
    {"RecentROM_9", 4, "RecentROM[9]", false},

    {"SaveFilePath", 2, "SaveFilePath", true},
    {"SavestatePath", 2, "SavestatePath", true},
    {"CheatFilePath", 2, "CheatFilePath", true},

    {"EnableCheats", 1, "EnableCheats", true},

    {"MouseHide",        1, "Mouse.Hide", false},
    {"MouseHideSeconds", 0, "Mouse.HideSeconds", false},
    {"PauseLostFocus",   1, "PauseLostFocus", false},
    {"UITheme",          2, "UITheme", false},

    {"RTCOffset",       3, "RTC.Offset", true},

    {"DSBatteryLevelOkay",   1, "DS.Battery.LevelOkay", true},
    {"DSiBatteryLevel",    0, "DSi.Battery.Level", true},
    {"DSiBatteryCharging", 1, "DSi.Battery.Charging", true},

    {"DSiFullBIOSBoot", 1, "DSi.FullBIOSBoot", true},

#ifdef GDBSTUB_ENABLED
    {"GdbEnabled", 1, "Gdb.Enabled", false},
    {"GdbPortARM7", 0, "Gdb.ARM7.Port", true},
    {"GdbPortARM9", 0, "Gdb.ARM9.Port", true},
    {"GdbARM7BreakOnStartup", 1, "Gdb.ARM7.BreakOnStartup", true},
    {"GdbARM9BreakOnStartup", 1, "Gdb.ARM9.BreakOnStartup", true},
#endif

    {"Camera0_InputType", 0, "DSi.Camera0.InputType", false},
    {"Camera0_ImagePath", 2, "DSi.Camera0.ImagePath", false},
    {"Camera0_CamDeviceName", 2, "DSi.Camera0.DeviceName", false},
    {"Camera0_XFlip", 1, "DSi.Camera0.XFlip", false},
    {"Camera1_InputType", 0, "DSi.Camera1.InputType", false},
    {"Camera1_ImagePath", 2, "DSi.Camera1.ImagePath", false},
    {"Camera1_CamDeviceName", 2, "DSi.Camera1.DeviceName", false},
    {"Camera1_XFlip", 1, "DSi.Camera1.XFlip", false},

    {"", -1, "", false}
};


static std::string GetDefaultKey(std::string path)
{
    std::string tables[] = {"Instance", "Window", "Camera"};

    std::string ret = "";
    int plen = path.length();
    for (int i = 0; i < plen;)
    {
        bool found = false;

        for (auto& tbl : tables)
        {
            int tlen = tbl.length();
            if ((plen-i) <= tlen) continue;
            if (path.substr(i, tlen) != tbl) continue;
            if (path[i+tlen] < '0' || path[i+tlen] > '9') continue;

            ret += tbl + "*";
            i = path.find('.', i+tlen);
            if (i == std::string::npos) return ret;

            found = true;
            break;
        }

        if (!found)
        {
            ret += path[i];
            i++;
        }
    }

    return ret;
}


Array::Array(toml::value& data) : Data(data)
{
}

size_t Array::Size()
{
    std::lock_guard<std::mutex> hold(DataLock);
    return Data.size();
}

void Array::Clear()
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::array newarray;
    Data = newarray;
}

Array Array::GetArray(const int id)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back(toml::array());

    toml::value& arr = Data[id];
    if (!arr.is_array())
        arr = toml::array();

    return Array(arr);
}

int Array::GetInt(const int id)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back(0);

    toml::value& tval = Data[id];
    if (!tval.is_integer())
        tval = 0;

    return (int)tval.as_integer();
}

int64_t Array::GetInt64(const int id)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back(0);

    toml::value& tval = Data[id];
    if (!tval.is_integer())
        tval = 0;

    return tval.as_integer();
}

bool Array::GetBool(const int id)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back(false);

    toml::value& tval = Data[id];
    if (!tval.is_boolean())
        tval = false;

    return tval.as_boolean();
}

std::string Array::GetString(const int id)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back("");

    toml::value& tval = Data[id];
    if (!tval.is_string())
        tval = "";

    return tval.as_string();
}

double Array::GetDouble(const int id)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back(0.0);

    toml::value& tval = Data[id];
    if (!tval.is_floating())
        tval = 0.0;

    return tval.as_floating();
}

void Array::SetInt(const int id, int val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back(0);

    toml::value& tval = Data[id];
    tval = val;
}

void Array::SetInt64(const int id, int64_t val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back(0);

    toml::value& tval = Data[id];
    tval = val;
}

void Array::SetBool(const int id, bool val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back(false);

    toml::value& tval = Data[id];
    tval = val;
}

void Array::SetString(const int id, const std::string& val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back("");

    toml::value& tval = Data[id];
    tval = val;
}

void Array::SetDouble(const int id, double val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    while (Data.size() < id+1)
        Data.push_back(0.0);

    toml::value& tval = Data[id];
    tval = val;
}


/*Table::Table()// : Data(toml::value())
{
    Data = toml::value();
    PathPrefix = "";
}*/

Table::Table(toml::value& data, const std::string& path) : Data(data)
{
    if (path.empty())
        PathPrefix = "";
    else
        PathPrefix = path + ".";
}

Array Table::GetArray(const std::string& path)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& arr = ResolvePath(path);
    if (!arr.is_array())
        arr = toml::array();

    return Array(arr);
}

// The value at a path, or null: unlike ResolvePath it creates nothing
static const toml::value* Find(const toml::value& root, const std::string& path)
{
    const size_t sep = path.find('.');
    const std::string key = path.substr(0, sep);
    if (!root.is_table() || !root.contains(key)) return nullptr;
    return sep == std::string::npos ? &root.at(key) : Find(root.at(key), path.substr(sep+1));
}

Table Table::GetTable(const std::string& path, const std::string& defpath)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tbl = ResolvePath(path);
    if (!tbl.is_table())
    {
        const toml::value* def = defpath.empty() ? nullptr : Find(Data, defpath);
        tbl = (def && def->is_table()) ? toml::value(*def) : toml::value(toml::table());
    }

    return Table(tbl, PathPrefix + path);
}

int Table::GetInt(const std::string& path)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tval = ResolvePath(path);
    if (!tval.is_integer())
        tval = FindDefault(path, 0, DefaultInts);

    int ret = (int)tval.as_integer();

    std::string rngkey = GetDefaultKey(PathPrefix+path);
    if (IntRanges.count(rngkey) != 0)
    {
        auto& range = IntRanges[rngkey];
        ret = std::clamp(ret, std::get<0>(range), std::get<1>(range));
    }

    return ret;
}

int64_t Table::GetInt64(const std::string& path)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tval = ResolvePath(path);
    if (!tval.is_integer())
        tval = 0;

    return tval.as_integer();
}

bool Table::GetBool(const std::string& path)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tval = ResolvePath(path);
    if (!tval.is_boolean())
        tval = FindDefault(path, false, DefaultBools);

    return tval.as_boolean();
}

std::string Table::GetString(const std::string& path)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tval = ResolvePath(path);
    if (!tval.is_string())
        tval = FindDefault(path, ""s, DefaultStrings);

    return tval.as_string();
}

double Table::GetDouble(const std::string& path)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tval = ResolvePath(path);
    if (!tval.is_floating())
        tval = FindDefault(path, 0.0, DefaultDoubles);

    return tval.as_floating();
}

void Table::SetInt(const std::string& path, int val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    std::string rngkey = GetDefaultKey(PathPrefix+path);
    if (IntRanges.count(rngkey) != 0)
    {
        auto& range = IntRanges[rngkey];
        val = std::clamp(val, std::get<0>(range), std::get<1>(range));
    }

    toml::value& tval = ResolvePath(path);
    tval = val;
}

void Table::SetInt64(const std::string& path, int64_t val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tval = ResolvePath(path);
    tval = val;
}

void Table::SetBool(const std::string& path, bool val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tval = ResolvePath(path);
    tval = val;
}

void Table::SetString(const std::string& path, const std::string& val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tval = ResolvePath(path);
    tval = val;
}

void Table::SetDouble(const std::string& path, double val)
{
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tval = ResolvePath(path);
    toml::floating_format_info info = {.prec=10};
    tval = toml::value(val, info);
}

toml::value& Table::ResolvePath(const std::string& path)
{
    toml::value* ret = &Data;
    std::string tmp = path;

    size_t sep;
    while ((sep = tmp.find('.')) != std::string::npos)
    {
        ret = &(*ret)[tmp.substr(0, sep)];
        tmp = tmp.substr(sep+1);
    }

    return (*ret)[tmp];
}

template<typename T> T Table::FindDefault(const std::string& path, T def, const DefaultList<T>& list)
{
    std::string defkey = GetDefaultKey(PathPrefix+path);

    while (true)
    {
        auto found = list.find(defkey);
        if (found != list.end()) return found->second;
        size_t sep = defkey.rfind('.');
        if (sep == std::string::npos) return def;
        defkey = defkey.substr(0, sep);
    }
}


bool LoadLegacyFile(int inst)
{
    Platform::FileHandle* f;
    if (inst > 0)
    {
        char name[100] = {0};
        snprintf(name, 99, kLegacyUniqueConfigFile, inst+1);
        f = Platform::OpenLocalFile(name, Platform::FileMode::ReadText);
    }
    else
    {
        f = Platform::OpenLocalFile(kLegacyConfigFile, Platform::FileMode::ReadText);
    }

    if (!f) return true;

    toml::value* root;// = GetLocalTable(inst);
    if (inst == -1)
        root = &RootTable;
    else
        root = &RootTable["Instance" + std::to_string(inst)];

    char linebuf[1024];
    char entryname[32];
    char entryval[1024];
    while (!Platform::IsEndOfFile(f))
    {
        if (!Platform::FileReadLine(linebuf, 1024, f))
            break;

        int ret = sscanf(linebuf, "%31[A-Za-z_0-9]=%[^\t\r\n]", entryname, entryval);
        entryname[31] = '\0';
        if (ret < 2) continue;

        for (LegacyEntry* entry = &LegacyFile[0]; entry->Type != -1; entry++)
        {
            if (!strncmp(entry->Name, entryname, 32))
            {
                if (!(entry->InstanceUnique ^ (inst == -1)))
                    break;

                std::string path = entry->TOMLPath;
                toml::value* table = root;
                size_t sep;
                while ((sep = path.find('.')) != std::string::npos)
                {
                    table = &(*table)[path.substr(0, sep)];
                    path = path.substr(sep+1);
                }

                int arrayid = -1;
                if (path[path.size()-1] == ']')
                {
                    size_t tmp = path.rfind('[');
                    arrayid = std::stoi(path.substr(tmp+1, path.size()-tmp-2));
                    path = path.substr(0, tmp);
                }

                toml::value& val = (*table)[path];

                switch (entry->Type)
                {
                    case 0:
                        val = strtol(entryval, nullptr, 10);
                        break;

                    case 1:
                        val = !!strtol(entryval, nullptr, 10);
                        break;

                    case 2:
                        val = entryval;
                        break;

                    case 3:
                        val = strtoll(entryval, nullptr, 10);
                        break;

                    case 4:
                        if (!val.is_array()) val = toml::array();
                        while (val.size() < arrayid+1)
                            val.push_back("");
                        val[arrayid] = entryval;
                        break;
                }

                break;
            }
        }
    }

    CloseFile(f);
    return true;
}

bool LoadLegacy()
{
    for (int i = -1; i < 16; i++)
        LoadLegacyFile(i);

    return true;
}

#ifdef __ANDROID__
// Duotone: turns "Animated selection" off once on every phone, existing installs included (the
// lead, 2026-12-07: the running rim costs battery for little; a player who wants it turns it back
// on in Settings, Video). Needed because reading a setting stores its default in the config
// (Table::GetBool), so every phone that ran an older build holds "on" and the Android default
// (DefaultBools) never reaches it. Duotone.RimOffDone marks the switch as done; it is saved with
// the rest of the config at the next Save, so the switch never runs again after that.
static void PhoneRimOffOnce()
{
    Table global = GetGlobalTable();
    if (global.GetBool("Duotone.RimOffDone"))
        return;
    global.SetBool("Duotone.AnimatedSelection", false);
    global.SetBool("Duotone.RimOffDone", true);
}
#endif

// Duotone: moves every install, existing ones included, to the video defaults of 2026-12-19 once
// (Playwright: 4x the DS resolution and no polygon splitting on phones and PCs; a fresh install
// starts with the same, main.cpp FirstStartSettings). A stored config keeps
// whatever it holds, so without this the old 8x (phones) and polygon splitting (PCs) would stay.
// Duotone.VideoDefaultsDone marks it done and is saved with the config at the next Save, so a
// player who picks another resolution afterwards keeps it. Test windows' configs come with the
// mark set (tools/debug/testapp.py), so a recording's own 8x is left alone.
static void VideoDefaultsOnce()
{
    Table global = GetGlobalTable();
    if (global.GetBool("Duotone.VideoDefaultsDone"))
        return;
    global.SetInt("3D.GL.ScaleFactor", 4);
    global.SetBool("3D.GL.BetterPolygons", false);
    global.SetBool("Duotone.VideoDefaultsDone", true);
}

// Duotone: every action has a line in the file, for the keyboard and the controller: what the player
// chose, None when they cleared it, else its default (KeyBindings.h FillUnset says which, and how
// a file from before the defaults is told apart: Duotone.KeyDefaultsDone). Before any read, which
// would write -1. A new window's settings are copied from Instance0's, so they have them too.
// Before that, once (Duotone.TouchKeyMoved), the touch screen's old default key becomes the new one
// (KeyBindings.h MoveTouchKey); a player who puts it back on Shift later keeps it there.
static void KeyDefaults()
{
    Table global = GetGlobalTable();
    const bool first = !global.GetBool("Duotone.KeyDefaultsDone"), moved = global.GetBool("Duotone.TouchKeyMoved");
#ifdef __ANDROID__
    const bool desk = false;
#else
    const bool desk = true;
#endif
    {
        std::lock_guard<std::mutex> hold(DataLock);
        std::vector<std::string> instances{"Instance0"};
        for (const auto& [name, value] : RootTable.as_table())
            if (name != "Instance0" && name.rfind("Instance", 0) == 0 && value.is_table()) instances.push_back(name);
        for (const std::string& name : instances)
            for (int d = 0; d < KeyBindings::Devices; d++)
            {
                toml::value& instance = RootTable[name];
                if (!instance.is_table()) instance = toml::table();
                toml::value& lines = instance[d == KeyBindings::Keyboard ? "Keyboard" : "Joystick"];
                if (!lines.is_table()) lines = toml::table();
                KeyBindings::Stored stored;
                for (int i = 0; i < KeyBindings::Actions; i++)
                {
                    const char* key = KeyBindings::Info(i).config;
                    if (lines.contains(key) && lines.at(key).is_integer()) stored[i] = int(lines.at(key).as_integer());
                }
                if (d == KeyBindings::Keyboard && desk && !moved) KeyBindings::MoveTouchKey(stored);
                KeyBindings::FillUnset(stored, KeyBindings::Device(d), first, desk);
                for (int i = 0; i < KeyBindings::Actions; i++) lines[KeyBindings::Info(i).config] = *stored[i];
            }
    }
    if (first) global.SetBool("Duotone.KeyDefaultsDone", true);
    if (!moved) global.SetBool("Duotone.TouchKeyMoved", true);
}

// Duotone: until 2026-12-29 the Mega Evolution scene was a switch, Duotone.MegaScene. A player who had it off keeps it off
// (MegaSceneLevel.h); on was the default, so it says nothing.
static void KeepMegaSceneOff()
{
    bool off;
    {
        std::lock_guard<std::mutex> hold(DataLock);
        const toml::value* old = Find(RootTable, "Duotone.MegaScene");
        off = old && old->is_boolean() && !old->as_boolean();
    }
    Table global = GetGlobalTable();
    if (off && global.GetInt("Duotone.MegaSceneLevel") == MegaSceneLevel::NotChosen)
        global.SetInt("Duotone.MegaSceneLevel", MegaSceneLevel::Off);
}

bool Load(const std::string& firstStart)
{
    const std::string path = Platform::GetLocalFilePath(kConfigFile);
    const bool writable = SettingsFile::Retry([&] { return Platform::CheckFileWritable(path); });

    toml::value settings;
    SettingsFile::From from;
    {
        std::lock_guard<std::mutex> one(SaveLock);
        File = SettingsFile(path);
        from = File.Read(settings, writable && !ReadOnly);
    }
    const bool legacy = from == SettingsFile::From::Nothing
                     && Platform::FileExists(Platform::GetLocalFilePath(kLegacyConfigFile));
    if (from == SettingsFile::From::Nothing && !legacy)
        SettingsFile::Parse(QByteArray::fromStdString(firstStart), settings);

    {
        std::lock_guard<std::mutex> hold(DataLock);
        RootTable = std::move(settings);
        if (legacy) LoadLegacy();
    }

#ifdef __ANDROID__
    PhoneRimOffOnce();   // every load path, a fresh install included
#endif
    VideoDefaultsOnce();   // every load path and platform, a fresh install included
    KeyDefaults();
    KeepMegaSceneOff();
    if (writable && from != SettingsFile::From::File) Save();
    return writable;
}

bool ReadOnly = false;

void Save()
{
    if (ReadOnly) return;   // Duotone: a remote-controlled window on the player's config (main.cpp pathInit)

    const std::string path = Platform::GetLocalFilePath(kConfigFile);
    try
    {
        // each try writes the settings as they are by then, and holds no lock while it waits
        const bool saved = SettingsFile::Retry([&]
        {
            std::lock_guard<std::mutex> one(SaveLock);
            QByteArray text;
            {
                std::lock_guard<std::mutex> hold(DataLock);
                text = QByteArray::fromStdString(toml::format(RootTable));
            }
            return Platform::CheckFileWritable(path) && File.Write(text);
        });
        if (!saved)
            Platform::Log(Platform::LogLevel::Error, "settings: %s couldn't be written\n", path.c_str());
    }
    catch (const std::exception& err)   // (toml11 can't write them: the file keeps what it had)
    {
        Platform::Log(Platform::LogLevel::Error, "settings: not saved: %s\n", err.what());
    }
}


Table GetLocalTable(int instance)
{
    if (instance == -1)
        return Table(RootTable, "");

    std::string key = "Instance" + std::to_string(instance);
    std::lock_guard<std::mutex> hold(DataLock);
    toml::value& tbl = RootTable[key];
    if (tbl.is_empty())
    {
        const toml::value* first = Find(RootTable, "Instance0");
        tbl = (first && first->is_table()) ? toml::value(*first) : toml::value(toml::table());
    }

    return Table(tbl, key);
}

}
