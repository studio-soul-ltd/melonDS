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

#ifndef EMUINSTANCE_H
#define EMUINSTANCE_H

#include <QJsonObject>
#include <SDL2/SDL.h>
#include <atomic>
#include <vector>
#include <mutex>

#include "Platform.h"
#include "main.h"
#include "NDS.h"
#include "EmuThread.h"
#include "AppShell.h"
#include "IronMusic.h"
#include "RecorderSound.h"
#include "TimeStretch.h"
#include "Window.h"
#include "Config.h"
#include "KeyBindings.h"
#include "KeyboardInput.h"
#include "SaveManager.h"
#include "PocketKeeper.h"
#include "CartLease.h"
#include "FastForward.h"
#include "GlFunctions.h"
#include "PresentPacer.h"

const int kMaxWindows = 4;

enum
{
    micInputType_Silence,
    micInputType_External,
    micInputType_Noise,
    micInputType_Wav,
    micInputType_MAX,
};

enum
{
    renderer3D_Software = 0,
#ifdef OGLRENDERER_ENABLED
    renderer3D_OpenGL,
    renderer3D_OpenGLCompute,
#endif
    renderer3D_Max,
};

// Whether this renderer has the world pass (Renderer3D::HasWorldPass), for a setting read before there is one.
constexpr bool HasWorldPass(int renderer)
{
#ifdef OGLRENDERER_ENABLED
    return renderer == renderer3D_OpenGL;
#else
    return false;
#endif
}

bool isRightModKey(QKeyEvent* event);

class EmuInstance
{
public:
    EmuInstance(int inst);
    ~EmuInstance();

    int getInstanceID() { return instanceID; }
    std::string romFile() const { return baseROMDir + "/" + baseROMName; }   // the DS game's
    // Duotone: the save slot picked on the save screen (SaveSelect.h). Slot 1 = <ROM>.sav,
    // slot n = <ROM>.slot<n>.sav (+ the window's suffix, .2 for a second player); the save states
    // follow it (<ROM>.slot<n>.ml1), so a state never loads one slot's save into another.
    // ironSlotChosen: picked on the screen, so a missing file is a new game (melonDS would
    // otherwise fall back to the first window's save)
    int ironSaveSlot = 1;
    bool ironSlotChosen = false;
    bool ironSlotAsked = false;   // the save screen was shown (only before the first boot)
    // the event editor's debug mode (IronControl save_state / load_state): melonDS's own state files
    bool ironSaveState(const std::string& f) { return saveState(f); }
    bool ironLoadState(const std::string& f) { return loadState(f); }
    bool ironHasSave = false;     // the slot's save holds a game (set when the ROM is loaded)
    std::string ironSlotTag() const { return ironSaveSlot > 1 ? ".slot" + std::to_string(ironSaveSlot) : ""; }
    melonDS::u32 ironInputMask() const { return inputMask; }   // DS buttons, active low (save screen)
    // ... as the player holds them, before a screen of ours or a test changes what the game gets (the report page over a running game)
    melonDS::u32 ironPlayerMask() const { return playerMask.load(std::memory_order_relaxed); }
    melonDS::u32 ironHotkeys() const { return hotkeyMask; }    // the hotkeys held, bit i = HK_... i (tests)
    // Duotone: the key is a DS button before anything else: one is on it, and not only the one our own
    // layout puts there (Enter = Start, Backspace = Select: those keep their usual meaning too)
    bool playsButton(QKeyEvent* event) const;
    void forgetTap();   // Duotone: a Ctrl held now was for something else (a click, a page that took it): letting it go shows nothing (KeyboardInput.h)
    void keyReleaseAll();   // Duotone: no key is held any more (the window lost the keyboard)
    int getConsoleType() { return consoleType; }
    EmuThread* getEmuThread() { return emuThread; }
    bool isDeleting() const { return deleting; }   // Duotone: its windows close because it goes
    melonDS::NDS* getNDS() { return nds; }

    MainWindow* getMainWindow() { return mainWindow; }
    int getNumWindows() { return numWindows; }
    MainWindow* getWindow(int id) { return windowList[id]; }

    void doOnAllWindows(std::function<void(MainWindow*)> func, int exclude = -1);
    void saveEnabledWindows();

    Config::Table& getGlobalConfig() { return globalCfg; }
    Config::Table& getLocalConfig() { return localCfg; }

    void broadcastCommand(int cmd, QVariant param = QVariant());
    void handleCommand(int cmd, QVariant& param);

    std::string instanceFileSuffix();

    void createWindow(int id = -1);
    void deleteWindow(int id, bool close);
    void deleteAllWindows();

    void osdAddMessage(unsigned int color, const char* fmt, ...);

    bool emuIsActive();
    void emuStop(melonDS::Platform::StopReason reason);

    bool usesOpenGL();
    void initOpenGL(int win);
    void deinitOpenGL(int win);
    void setVSyncGL(bool vsync);
    void makeCurrentGL();
    GlFunctions glFunctions();      // of the renderer's context, which is current (Duotone: BattlePlace.h)
    void releaseGL();
    void frameDoneGL();
    void drawScreenGL();

    // return: empty string = setup OK, non-empty = error message
    QString verifySetup();

    bool updateConsole() noexcept;

    void enableCheats(bool enable);
    melonDS::ARCodeFile* getCheatFile();

    void romIcon(const melonDS::u8 (&data)[512],
                 const melonDS::u16 (&palette)[16],
                 melonDS::u32 (&iconRef)[32*32]);
    void animatedROMIcon(const melonDS::u8 (&data)[8][512],
                         const melonDS::u16 (&palette)[8][16],
                         const melonDS::u16 (&sequence)[64],
                         melonDS::u32 (&animatedIconRef)[64][32*32],
                         std::vector<int> &animatedSequenceRef);

    void inputInit();
    void inputDeInit();
    void inputLoadConfig();
    // Duotone: the keys and controller buttons of the settings file (KeyBindings.h), read again
    // after a change; what is held now is let go. GUI thread
    void inputLoadBindings();
    // Duotone: the Keys and buttons page (KeyBindingsPage.h): every binding, the controller's as this one
    // reads it (KeyBindings::AsRead); the changed ones saved (from any thread: done on the GUI's)
    KeyBindings::Bindings inputBindings();
    void inputChangeBindings(const KeyBindings::Bindings& from, const KeyBindings::Bindings& to);
    // ... the controller in use, and the next button on it (PadCapture)
    using PadFacts = KeyBindings::PadFacts;
    PadFacts padFacts();
    void padCapture(bool on);
    // What to press for an action, by its key or, when the last thing the player pressed was on the
    // controller, its button (any thread; for a screen: AppShellHost::controlHint). From what is
    // ready here, no settings and no SDL: cheap enough for a paint
    KeyBindings::Hint controlHint(int action);
    bool playsWithPad() { return padInUse && padFacts().there; }   // now: the last press was a connected controller's
    melonDS::u32 controlHintTicks() const { return hintTicks; }   // moves when an answer may have changed
    int takePadCapture();   // the code caught, once; KeyBindings::None: nothing yet
    void inputRumbleStart(melonDS::u32 len_ms);
    void inputRumbleStop();

    bool inputHotkeyDown(int id) { return hotkeyDown(id); }
    float inputMotionQuery(melonDS::Platform::MotionQueryType type);

    void setJoystick(int id);
    int getJoystickID() { return joystickID; }
    SDL_Joystick* getJoystick() { return joystick; }
    std::shared_ptr<SDL_mutex> getJoyMutex() { return joyMutex; }

    void touchScreen(int x, int y);
    AppShell appShell;   // Duotone: the App shell (AppShell.h): the battle panel and every App screen over the game
    IronMusic ironMusic;       // Duotone: the game's music played by the emulator (normal speed in fast forward)
    melonDS::NDS* ironMusicNDS = nullptr;   // the DS the SPU mute hook is installed on
    // Duotone: a recording with sound running (RecorderSound.h): the emulator thread mixes the DS's
    // sound and ironMusic in the game's time for the video; the speakers play that mix
    RecorderSound recorderSound;
    // Duotone: a recording with sound starts / ends (RecorderSound.h; IronControl's recorder):
    // the mix of the SPU and ironMusic moves to the emulator thread and back, with the sound
    // device locked so no callback is running across the switch (one reader of each at a time)
    void audioRecordStart(melonDS::NDS* nds, bool music = true);   // music: RecorderSound::start
    void audioRecordStop(melonDS::NDS* nds);
    // Duotone: DS keys held through the on-screen buttons (Android), active low like the others
    std::atomic<melonDS::u32> touchInputMask {0xFFF};
    // ...and keys newly pressed there (bits set = pressed): held for a few frames even if the
    // finger is already up, because touch events can arrive bunched together
    std::atomic<melonDS::u32> touchPressLatch {0};
    // Duotone: fast forward, ours or a co-op room's host's (FastForward.h): every key, button and option asks it
    FastForward fastForward;
    // Duotone: the emulator runs fast now, a test's turbo included (lights the on-screen button)
    std::atomic<bool> ironFastForward {false};
    std::atomic<bool> ironTurbo {false};   // a test battle starting / ending: full speed, no sound
    // Duotone: when the emulator thread draws the window: at most once per display refresh (PresentPacer.h)
    PresentPacer presentPacer;
    // Duotone: the analog stick (IronStick.h), read by inputProcess each frame: x right / y down,
    // -1 .. 1; valid = a controller with that stick is open (or a test's stick is set)
    float ironStickX = 0, ironStickY = 0;
    bool ironStickValid = false;
    bool ironStickTouch = false;   // Duotone: the stick this frame is the phone's on-screen one (IronStick::TouchGet)
    // Duotone: the other stick, as a page scrolls with it (IronStick::ScrollPush; 0 where the player gave that way to
    // something); taken = a page did last frame, and that stick isn't the D-pad's meanwhile
    float ironScroll = 0;
    bool ironScrollTaken = false;
    // tests (IronControl `stick`): a stick position (x, y in thousandths) and D-pad keys that go
    // through the stick / fast-forward shaping like a player's (control `press` goes round it)
    std::atomic<bool> ironTestStick {false};
    std::atomic<int> ironTestStickX {0}, ironTestStickY {0};
    std::atomic<int> ironTestScroll {0};         // the other stick, y in thousandths (its owner: ironTestStickOwned)
    std::atomic<melonDS::u32> ironTestPad {0};   // DS key bits held (bit set = held)
    // a test drives the stick (control `stick` was used): a controller plugged into the machine is
    // ignored from then on (a test PC has an HID game controller whose X axis rests far left:
    // with the run's stick setting on, the player turned left between the test's pushes)
    std::atomic<bool> ironTestStickOwned {false};
    // the sound fades in from silence (after the quick start, 2026-11-25): when it started (ms since
    // the epoch, 0 = no fade) and how long it takes; the audio callback scales its output by it
    std::atomic<qint64> ironFadeInStart {0};
    // the Settings page's volumes, 0-100 (global config Duotone.*Volume; applyIronVolumes reads them)
    std::atomic<int> ironVolMaster {100}, ironVolMusic {100}, ironVolEffects {100};
    void applyIronVolumes()
    {
        ironVolMaster = std::clamp(globalCfg.GetInt("Duotone.MasterVolume"), 0, 100);
        ironVolMusic = std::clamp(globalCfg.GetInt("Duotone.MusicVolume"), 0, 100);
        ironVolEffects = std::clamp(globalCfg.GetInt("Duotone.EffectsVolume"), 0, 100);
    }
    int ironFadeInMs = 900;
    melonDS::u32 touchLatchHeld = 0;
    int touchLatchFrames = 0;
    void releaseScreen();

    // mic start/stop control from core
    void micStart();
    void micStop();
    int micReadInput(melonDS::s16* data, int maxlength);

    QMutex renderLock;

    // Duotone: "Import savefile" (Window menu; the control port's `pocket` {do: "import"}): the
    // file's bytes into the save memory, then the save and its store file beside it into the
    // slot's files (PocketKeeper::importFrom: the keeper writes the .sav first). The result is msg_ImportSavefile's: the window warns when the
    // save came but its store didn't (`storeError` then says why).
    enum ImportResult : int { ImportFailed = 0, Imported = 1, ImportedWithoutStore = 2 };
    ImportResult importSave(const std::string& path, QString* storeError = nullptr);

private:
    static int lastSep(const std::string& path);
    std::string getAssetPath(bool gba, const std::string& configpath, const std::string& ext, const std::string& file);

    QString verifyDSBIOS();
    QString verifyDSiBIOS();
    QString verifyDSFirmware();
    QString verifyDSiFirmware();
    QString verifyDSiNAND();

    std::string getEffectiveFirmwareSavePath();
    void initFirmwareSaveManager() noexcept;
    std::string getSavestateName(int slot);
    bool savestateExists(int slot);
    bool loadState(const std::string& filename);
    bool saveState(const std::string& filename);
    void undoStateLoad();
    void unloadCheats();
    void loadCheats();
    std::unique_ptr<melonDS::ARM9BIOSImage> loadARM9BIOS() noexcept;
    std::unique_ptr<melonDS::ARM7BIOSImage> loadARM7BIOS() noexcept;
    std::unique_ptr<melonDS::DSiBIOSImage> loadDSiARM9BIOS() noexcept;
    std::unique_ptr<melonDS::DSiBIOSImage> loadDSiARM7BIOS() noexcept;
    melonDS::Firmware generateFirmware(int type) noexcept;
    std::optional<melonDS::Firmware> loadFirmware(int type) noexcept;
    std::optional<melonDS::DSi_NAND::NANDImage> loadNAND(const std::array<melonDS::u8, melonDS::DSiBIOSSize>& arm7ibios) noexcept;
    std::optional<melonDS::FATStorageArgs> getSDCardArgs(const std::string& key) noexcept;
    std::optional<melonDS::FATStorage> loadSDCard(const std::string& key) noexcept;
    void setBatteryLevels();
    void reset();
    bool bootToMenu(QString& errorstr);
    melonDS::u32 decompressROM(const melonDS::u8* inContent, const melonDS::u32 inSize, std::unique_ptr<melonDS::u8[]>& outContent);
    void clearBackupState();
    // Duotone: the DS save now goes to `path` (read from it when `reload`): ndsSave and the
    // store file beside it move together (PocketKeeper.h)
    void setSavePath(const std::string& path, bool reload);
    std::pair<std::unique_ptr<melonDS::Firmware>, std::string> generateDefaultFirmware();
    bool parseMacAddress(void* data);
    void customizeFirmware(melonDS::Firmware& firmware, bool overridesettings) noexcept;

    bool loadROMData(const QStringList& filepath, std::unique_ptr<melonDS::u8[]>& filedata, melonDS::u32& filelen, std::string& basepath, std::string& romname) noexcept;
    QString getSavErrorString(std::string& filepath, bool gba);
    bool loadROM(QStringList filepath, bool reset, QString& errorstr);
    void ejectCart();
    bool cartInserted();
    QString cartLabel();

    bool loadGBAROM(QStringList filepath, QString& errorstr);
    void loadGBAAddon(int type, QString& errorstr);
    void ejectGBACart();
    bool gbaCartInserted();
    QString gbaAddonName(int addon);
    QString gbaCartLabel();

    void audioInit();
    void audioDeInit();
    void audioEnable();
    void audioDisable();
    void audioMute();
    void audioSync();
    void audioUpdateSettings();

    void micOpen();
    void micClose();
    void micLoadWav(const std::string& name);
    void setupMicInputData();

    int audioGetNumSamplesOut(int outlen);
    // Duotone: fast forward plays faster at the normal pitch (time-stretched:
    // TimeStretch.h). The emulator thread collects everything the SPU makes each frame
    // (its own buffer is too small for fast forward and drops sound); the audio callback
    // stretches it.
public:
    void audioFFCollect();                        // emulator thread, every frame while fast-forwarding
    void audioWithoutDevice();                    // emulator thread, every frame: with no sound device, the frame's sound is dropped
    QJsonObject audioState();                     // tests: is there a device, and how much sound waits to be played
private:
    void audioFFReset();
    TimeStretch ffStretch;                        // fast forward's sound, from audioFFCollect to the audio callback
    std::atomic<bool> ffActive{false};
    static void audioCallback(void* data, Uint8* stream, int len);

    int micGetNumSamplesIn(int inlen);
    void micResample(melonDS::s16* inbuf, int inlen);
    static void micCallback(void* data, Uint8* stream, int len);

    // Duotone: the PC keyboard (KeyboardInput.h). Every key the window hears, whoever takes it
    void onKeyHeard(QKeyEvent* event);
    int plainKey(QKeyEvent* event) const;   // Qt's key as it is without Shift
    int keyCode(QKeyEvent* event) const;    // ... as the settings hold it (KeyBindings::KeyCode)
    void onKeyPress(QKeyEvent* event);
    void onKeyRelease(QKeyEvent* event);

    void openJoystick();
    void closeJoystick();
    bool joystickButtonDown(int val);
    // Duotone: the page on this key (KeyBindings::IsPage), else -1; one on Shift, Ctrl ... opens by onKeyRelease
    int pageOnKey(QKeyEvent* event) const;
    bool hotkeyOnKey(QKeyEvent* event) const;   // any hotkey is on it
    bool hotkeyOnKey(QKeyEvent* event, int hotkey) const;

    void inputProcess();

    bool hotkeyDown(int id)     { return hotkeyMask    & (1<<id); }
    bool hotkeyPressed(int id)  { return hotkeyPress   & (1<<id); }
    bool hotkeyReleased(int id) { return hotkeyRelease & (1<<id); }

    void loadRTCData();
    void saveRTCData();
    void setDateTime();

    bool deleting;

    int instanceID;

    EmuThread* emuThread;

    MainWindow* mainWindow;
    MainWindow* windowList[kMaxWindows];
    int numWindows;

    Config::Table globalCfg;
    Config::Table localCfg;

    int consoleType;
    melonDS::NDS* nds;

    int cartType;
    std::string baseROMDir;
    std::string baseROMName;
    std::string baseAssetName;
    bool changeCart;
    std::unique_ptr<melonDS::NDSCart::CartCommon> nextCart;

    int gbaCartType;
    std::string baseGBAROMDir;
    std::string baseGBAROMName;
    std::string baseGBAAssetName;
    bool changeGBACart;
    std::unique_ptr<melonDS::GBACart::CartCommon> nextGBACart;

    // HACK
public:
    std::unique_ptr<SaveManager> ndsSave;
    // Duotone: the Pocket Dimension's store file beside ndsSave's file (PocketKeeper.h)
    PocketKeeper pocket;
    // the cart's ROM lent to loaders on other threads (the island): ended wherever a cart dies (CartLease.h)
    CartLease cartLease;
    // before a cart object may die: whoever keeps a pointer into its ROM lets go. Called wherever
    // that can happen (updateConsole, loadROM, ejectCart, the destructor)
    void cartGoes();
    std::unique_ptr<SaveManager> gbaSave;
    std::unique_ptr<SaveManager> firmwareSave;

    bool doLimitFPS;
    double curFPS;
    double targetFPS;
    std::atomic<int> vsyncInterval {0};     // Duotone: refreshes a picture waits for now, 0 vsync off (EffectsStepDown.h)
    double slowmoFPS;
    bool slowmoToggled;
    bool doAudioSync;
private:

    std::unique_ptr<melonDS::Savestate> backupState;
    bool savestateLoaded;
    std::string previousSaveFile;

    std::unique_ptr<melonDS::ARCodeFile> cheatFile;
    bool cheatsOn;

    SDL_AudioDeviceID audioDevice;
    int audioFreq;
    int audioBufSize;
    float audioSampleFrac;
    bool audioMuted;
    SDL_cond* audioSyncCond;
    SDL_mutex* audioSyncLock;

    int mpAudioMode;

    bool micStarted;

    SDL_AudioDeviceID micDevice;
    int micFreq;
    int micBufSize;
    float micSampleFrac;

    melonDS::s16 micExtBuffer[4096];
    melonDS::u32 micExtBufferWritePos;
    melonDS::u32 micExtBufferCount;

    melonDS::u32 micWavLength;
    melonDS::s16* micWavBuffer;

    melonDS::s16* micBuffer;
    melonDS::u32 micBufferLength;
    melonDS::u32 micBufferReadPos;

    SDL_mutex* micLock;

    //int audioInterp;
    int audioVolume;
    bool audioDSiVolumeSync;
    int micInputType;
    std::string micDeviceName;
    std::string micWavPath;

    // Duotone: every action's key and controller button (KeyBindings.h: the DS buttons, then the
    // hotkeys). The keys: GUI thread; the controller's: joyMutex
    KeyBindings::Codes keyCodes, joyCodes;
    // joyCodes is what plays on this controller (KeyBindings::AsPlayed); the settings file's; what the names go by (AsRead)
    KeyBindings::Codes joyStored, joyRead;
    PadFacts padNow;                                   // (joyMutex) the controller in use
    void padChanged();                                 // (joyMutex held) another controller, none, or other bindings
    PadFacts readPadFacts();                           // (joyMutex held)
    KeyBindings::KeyboardInput keyboard;               // (GUI thread)
    std::atomic<melonDS::u32> keyTaps {0};             // hotkeys that act once, for the next inputProcess
    void keysChanged();
    std::atomic<bool> padInUse {false};                // the last press was the controller's, not the keyboard's
    void playsOnPad(bool on) { if (padInUse.exchange(on) != on) hintTicks++; }
    std::atomic<melonDS::u32> hintTicks {0};           // (controlHintTicks)
    KeyBindings::PadCapture padWait;                   // (joyMutex)
    std::atomic<int> padCaught {KeyBindings::None};
    KeyBindings::PadReading readPad(int walkX, int walkY);
    struct OtherStick { int y, ownY; };
    OtherStick otherStick(const IronStick::Settings& s);
    void readScrollStick(const IronStick::Settings& s, bool playsPad);
    KeyBindings::PadStyle padStyle();       // the controller's kind (joyMutex held)
    KeyBindings::PadLayout padLayout();

    int joystickID;
    SDL_Joystick* joystick;
    SDL_GameController* controller;
    bool hasAccelerometer = false;
    bool hasGyroscope = false;
    bool hasRumble = false;
    bool isRumbling = false;

    static std::shared_ptr<SDL_mutex> joyMutexGlobal;
    std::shared_ptr<SDL_mutex> joyMutex;

    melonDS::u32 keyInputMask, joyInputMask;
    melonDS::u32 keyHotkeyMask, joyHotkeyMask;
    melonDS::u32 hotkeyMask, lastHotkeyMask;
    melonDS::u32 hotkeyPress, hotkeyRelease;

    melonDS::u32 inputMask;
    std::atomic<melonDS::u32> playerMask {0xFFF};   // (ironPlayerMask)

    bool isTouching;
    melonDS::u16 touchX, touchY;

    friend class EmuThread;
    friend class MainWindow;
};

#endif //EMUINSTANCE_H
