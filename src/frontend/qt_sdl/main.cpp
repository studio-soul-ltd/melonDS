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
#include <string>

#include <QApplication>
#ifdef __APPLE__
#include <objc/runtime.h>
#include <objc/message.h>
#endif
#include <QStyle>
#include <QMessageBox>
#include <QMenuBar>
#include <QFileDialog>
#include <QInputDialog>
#include <QPainter>
#include <QKeyEvent>
#include <QMimeData>
#include <QVector>
#include <QProcessEnvironment>
#include <QCommandLineParser>
#include <QStandardPaths>
#include <QTimer>
#include <QSurfaceFormat>
#include <QDir>
#include <QFile>
#ifndef _WIN32
#include <QGuiApplication>
#include <QSocketNotifier>
#include <unistd.h>
#include <sys/socket.h>
#include <signal.h>
#endif

#include <SDL2/SDL.h>

#include "OpenGLSupport.h"
#include "duckstation/gl/context.h"

#include "main.h"
#include "IronPatch.h"
#include "FirstStart.h"
#include "CrashGuard.h"
#include "ReportPage.h"
#include "ReportSender.h"
#include "BoardsFeed.h"
#include "GiftAccount.h"
#include "IronEngine.h"
#include "UiLook.h"
#include <QFileInfo>
#include <QDesktopServices>
#include <QDirIterator>
#include <QElapsedTimer>
#ifdef __ANDROID__
#include <QJniObject>
#endif
#include "version.h"

#include "Config.h"

#include "EmuInstance.h"
#include "SaveFile.h"
#include "SaveManager.h"
#include "ArchiveUtil.h"
#include "CameraManager.h"
#include "MPInterface.h"
#include "Net.h"

#include "CLI.h"
#include "TesterData.h"

#include "Net_PCap.h"
#include "Net_Slirp.h"

using namespace melonDS;

QString* systemThemeName;


QString emuDirectory;

// A page in the player's browser
static void OpenInBrowser(const QUrl& url)
{
#ifndef IRON_RELEASE
    // (tests: no browser opens; the address goes into this file, a line each)
    if (qEnvironmentVariableIsSet("IRON_ACCOUNT_BROWSER"))
    {
        QFile f(qEnvironmentVariable("IRON_ACCOUNT_BROWSER"));
        if (f.open(QIODevice::Append)) f.write(url.toEncoded() + "\n");
        return;
    }
#endif
    QDesktopServices::openUrl(url);
}

const int kMaxEmuInstances = 16;
EmuInstance* emuInstances[kMaxEmuInstances];

CameraManager* camManager[2];
bool camStarted[2];

std::optional<LibPCap> pcap;
Net net;


QElapsedTimer sysTimer;


void NetInit()
{
    Config::Table cfg = Config::GetGlobalTable();
    if (cfg.GetBool("LAN.DirectMode"))
    {
        if (!pcap)
            pcap = LibPCap::New();

        if (pcap)
        {
            std::string devicename = cfg.GetString("LAN.Device");
            std::unique_ptr<Net_PCap> netPcap = pcap->Open(devicename, [](const u8* data, int len) {
                net.RXEnqueue(data, len);
            });

            if (netPcap)
            {
                net.SetDriver(std::move(netPcap));
            }
        }
    }
    else
    {
        net.SetDriver(std::make_unique<Net_Slirp>([](const u8* data, int len) {
            net.RXEnqueue(data, len);
        }));
    }
}


bool createEmuInstance()
{
    int id = -1;
    for (int i = 0; i < kMaxEmuInstances; i++)
    {
        if (!emuInstances[i])
        {
            id = i;
            break;
        }
    }

    if (id == -1)
        return false;

    auto inst = new EmuInstance(id);
    emuInstances[id] = inst;

    return true;
}

void deleteEmuInstance(int id)
{
    auto inst = emuInstances[id];
    if (!inst) return;

    delete inst;
    emuInstances[id] = nullptr;
}

void deleteAllEmuInstances(int first)
{
    for (int i = first; i < kMaxEmuInstances; i++)
        deleteEmuInstance(i);
}

std::vector<EmuInstance*> emuInstancesFrom(int first)
{
    std::vector<EmuInstance*> there;
    for (int i = first; i < kMaxEmuInstances; i++)
        if (emuInstances[i]) there.push_back(emuInstances[i]);
    return there;
}

int numEmuInstances()
{
    int ret = 0;

    for (int i = 0; i < kMaxEmuInstances; i++)
    {
        if (emuInstances[i])
            ret++;
    }

    return ret;
}


void broadcastInstanceCommand(int cmd, QVariant& param, int sourceinst)
{
    for (int i = 0; i < kMaxEmuInstances; i++)
    {
        if (i == sourceinst) continue;
        if (!emuInstances[i]) continue;

        emuInstances[i]->handleCommand(cmd, param);
    }
}


// Settings → Game "Battles on the engine" (Duotone.EngineBattles): on by default since 2026-11-30
// (the user). melonDS writes every default it reads into melonDS.toml, so a config from before
// then holds "EngineBattles = false" without anyone having chosen it: turned on once, marked by
// Duotone.EngineDefaultOn (after that, the player's own choice is kept).
static bool IronEngineBattlesSetting()
{
    Config::Table cfg = Config::GetGlobalTable();
    if (!cfg.GetBool("Duotone.EngineDefaultOn"))
    {
        cfg.SetBool("Duotone.EngineBattles", true);
        cfg.SetBool("Duotone.EngineDefaultOn", true);
    }
    return cfg.GetBool("Duotone.EngineBattles");
}

#ifdef __ANDROID__
// Duotone Android build. The app's external folder (Android/data/<package>/files) holds
// melonDS.toml and the hack's files laid out like the repo: build/Duotone.nds (+ .sav,
// battle_data.tsv, icons/) and assets/ (the pixel font). adb push or a file manager can copy
// them there; no storage permission is needed.
QString AndroidDataDir()
{
    // the app creates build/ and assets/ itself: folders made by adb belong to the shell user,
    // and the app can't look inside them
    for (const QString& p : QStandardPaths::standardLocations(QStandardPaths::AppDataLocation))
        if (p.contains("/Android/data/"))
        {
            QDir().mkpath(p + "/build/icons");
            QDir().mkpath(p + "/build/kyurem/gltf");   // the save screen's 3D Black Kyurem (pushed by build.sh)
            QDir().mkpath(p + "/build/item_icons");
            QDir().mkpath(p + "/build/type_icons");
            QDir().mkpath(p + "/assets/logos");
            QDir().mkpath(p + "/shaders/include");   // the shared shaders (IronFx.cpp; pushed by build.sh)
            return p;
        }
    QString p = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(p);
    return p;
}

#ifndef IRON_RELEASE
// Duotone test runs on a phone (tools/debug/phone.py): Android apps get no environment, so the
// IRON_* switches a test window takes as environment variables come as the launch intent's string
// extra "iron_env" ("KEY=VALUE;KEY=VALUE", `adb shell am start ... --es iron_env ...`). Only that
// launch has them: the player's own start from the launcher carries none. IRON_STDERR=<file in the
// data folder> sends stderr there (the engine's "[engine f=...]" lines; Android drops stderr).
// With IRON_CONTROL the player's config is read only (Config::ReadOnly), as on the PC.
static void IronAndroidTestEnv(const QString& dir)
{
    QJniObject act = QNativeInterface::QAndroidApplication::context();
    if (!act.isValid()) return;
    QJniObject intent = act.callObjectMethod("getIntent", "()Landroid/content/Intent;");
    if (!intent.isValid()) return;
    // (reopened from the recent apps list, Android hands back the first launch's intent, extras
    // and all: FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY = 0x00100000. Then it's the player, not a test.)
    if (intent.callMethod<jint>("getFlags") & 0x00100000) return;
    QJniObject extra = intent.callObjectMethod("getStringExtra", "(Ljava/lang/String;)Ljava/lang/String;",
                                               QJniObject::fromString("iron_env").object<jstring>());
    if (!extra.isValid()) return;
    for (const QString& kv : extra.toString().split(';', Qt::SkipEmptyParts))
    {
        const int eq = kv.indexOf('=');
        if (eq <= 0) continue;
        const QByteArray key = kv.left(eq).trimmed().toUtf8(), value = kv.mid(eq + 1).trimmed().toUtf8();
        if (!key.startsWith("IRON_")) continue;   // test switches only
        setenv(key.constData(), value.constData(), 1);
    }
    const QString err = qEnvironmentVariable("IRON_STDERR");
    if (!err.isEmpty() && !err.contains(".."))
    {
        if (freopen((dir + "/" + err).toUtf8().constData(), "w", stderr))
            setvbuf(stderr, nullptr, _IOLBF, 0);
    }
    if (qEnvironmentVariable("IRON_CONTROL") == "1") Config::ReadOnly = true;
    // (IronEngine read IRON_ENGINE_BATTLES at static start-up, before these existed)
    if (qEnvironmentVariableIsSet("IRON_ENGINE_BATTLES"))
        IronEngine::SetRelayMode(qEnvironmentVariable("IRON_ENGINE_BATTLES") == "1" ? 2 : 0);
    fprintf(stderr, "Duotone: test switches from the launch: %s\n", extra.toString().toUtf8().constData());
}

#endif

// Duotone from the player's own game: FirstStart.cpp (the APK's assets/duotone, the PC packages').

// The battle engine's data (docs/BATTLE_ENGINE.md "On Android"): the APK carries battler's
// battle-data/data as assets/engine-data/ with a VERSION stamp (emulator/android/build.sh). The
// engine reads plain files, so they're copied to <data folder>/engine-data (IronEngine.cpp loads
// from there) when that folder's VERSION differs from the APK's: on first start and after an
// update that changes the data. The stamp is written last, so a copy cut short is redone.
static void IronPrepareEngineData(const QString& dir)
{
    const QString bundle = "assets:/engine-data";
    QFile vin(bundle + "/VERSION");
    if (!vin.open(QIODevice::ReadOnly)) return;        // an APK without the engine
    const QByteArray version = vin.readAll().trimmed();
    const QString to = dir + "/engine-data";
    QFile vout(to + "/VERSION");
    if (vout.open(QIODevice::ReadOnly) && vout.readAll().trimmed() == version) return;
    vout.close();
    QElapsedTimer t;
    t.start();
    QDir(to).removeRecursively();
    int n = 0;
    QDirIterator it(bundle, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        const QString from = it.next();
        const QString rel = from.mid(bundle.size() + 1);
        if (rel == "VERSION") continue;
        const QString dst = to + "/" + rel;
        QDir().mkpath(QFileInfo(dst).path());
        QFile::copy(from, dst);
        QFile::setPermissions(dst, QFile::ReadOwner | QFile::WriteOwner);
        n++;
    }
    if (vout.open(QIODevice::WriteOnly)) vout.write(version);
    melonDS::Platform::Log(melonDS::Platform::LogLevel::Info, "Duotone: battle engine data %s copied (%d files, %lld ms)\n",
                           version.constData(), n, (long long)t.elapsed());
}

// First start: the PC hack's layout (make controls) and its video settings: OpenGL renderer
// (on OpenGL ES) at 4x the DS resolution (8x drew more pixels than a phone's screen shows, at four
// times the GPU's cost), no polygon splitting, no VSync; the JIT; no OSD.
// Changed in game through the feature menu's "Video settings".
static const char* FirstStartSettings =
    "LimitFPS = true\n"
    "\n[JIT]\nEnable = true\n"
    "\n[Screen]\nUseGL = false\nVSync = false\nVSyncInterval = 1\n"
    "\n[3D]\nRenderer = 1\n"
    "\n[3D.GL]\nScaleFactor = 4\nBetterPolygons = false\n"
    "\n[Instance0]\n"   // explicit: toml11 can't save values into an implicit table
    "\n[Instance0.Window0]\nScreenSizing = 4\nScreenSwap = false\nScreenAspectTop = 3\nShowOSD = false\n";
#else
// First start on a PC (no melonDS.toml and no old melonDS.ini in the config folder: a player's
// fresh install): Duotone's layout and video as `make controls` sets them (tools/configure_melonds.py):
// one big top screen in the window's shape with the bottom screen as an overlay (ScreenSizing 4,
// ScreenAspectTop 3 "window"), OpenGL at 4x without polygon splitting (as on a phone), the frame
// limiter on, no OSD.
// (A machine without OpenGL falls back to the software renderer by itself: createScreenPanel.)
// The window's size: MainWindow (a fresh config has no Geometry).
static const char* FirstStartSettings =
    "LimitFPS = true\nFastForwardFPS = 1000.0\n"
    "\n[Screen]\nUseGL = true\n"
    "\n[3D]\nRenderer = 1\n"
    "\n[3D.GL]\nScaleFactor = 4\nBetterPolygons = false\n"
    "\n[Instance0]\n"   // explicit: toml11 can't save values into an implicit table
    "\n[Instance0.Window0]\nScreenSizing = 4\nScreenSwap = false\nScreenAspectTop = 3\nShowOSD = false\n";
#endif

#ifdef IRON_RELEASE
// The player build (docs/RELEASE.md): the environment's test switches (IRON_SAVE_SLOT,
// IRON_SKIP_INTRO, IRON_DEV, IRON_COOP_PAIR, ...) are dropped at start, so none of them does
// anything; only where the data lives (IRON_CONFIG_DIR) and a silent, hidden window (IRON_MUTE,
// IRON_HEADLESS: nothing a player gains from) are kept.
static void IronReleaseEnvironment()
{
    static const QStringList keep = {"IRON_CONFIG_DIR", "IRON_MUTE", "IRON_HEADLESS"};
    for (const QString& kv : QProcessEnvironment::systemEnvironment().keys())
        if (kv.startsWith("IRON_") && !keep.contains(kv)) qunsetenv(kv.toUtf8().constData());
}
#endif

#if defined(IRON_RELEASE) && !defined(__ANDROID__)
// The player build's data folder in `parent`, made if need be; a tester's build brings the player's saves there
static QString PlayerDataFolder(const QDir& parent)
{
    parent.mkpath(TesterData::FolderName());
    const QString folder = parent.absoluteFilePath(TesterData::FolderName());
    if (!TesterData::Tester) return folder;
    const QStringList failed = TesterData::BringSaves(parent.absoluteFilePath(TesterData::PlayerFolder), folder).failed;
    if (!failed.isEmpty())
        QMessageBox::warning(nullptr, "Duotone Beta",
            "These saves couldn't be copied from your normal Duotone:\n" + failed.join("\n")
            + "\n\nThey are safe where they are. Close both Duotones, check that your disk has room, and open Duotone Beta again. "
              "Don't start a new game in their place first.");
    return folder;
}
#endif

void pathInit()
{
    // Duotone: IRON_CONFIG_DIR = a folder of the window's own for melonDS.toml (test windows:
    // tools/debug/testapp.py), so a test never reads or saves the player's config (a test window
    // that fell back to the software renderer saved Renderer = 0 into it, 2026-12-01)
    const QString ironConfigDir = qEnvironmentVariable("IRON_CONFIG_DIR");
    if (!ironConfigDir.isEmpty())
    {
        QDir().mkpath(ironConfigDir);
        emuDirectory = QDir(ironConfigDir).absolutePath();
        fprintf(stderr, "Duotone: config folder %s (IRON_CONFIG_DIR)\n", emuDirectory.toUtf8().constData());
        return;
    }
    // First, check for the portable directory next to the executable.
    QString appdirpath = QCoreApplication::applicationDirPath();
    QString portablepath = appdirpath + QDir::separator() + "portable";

#if defined(__APPLE__)
    // On Apple platforms we may need to navigate outside an app bundle.
    // The executable directory would be "melonDS.app/Contents/MacOS", so we need to go a total of three steps up.
    QDir bundledir(appdirpath);
    if (bundledir.cd("..") && bundledir.cd("..") && bundledir.dirName().endsWith(".app") && bundledir.cd(".."))
    {
        portablepath = bundledir.absolutePath() + QDir::separator() + "portable";
    }
#endif

    QDir portabledir(portablepath);
    if (portabledir.exists())
    {
        emuDirectory = portabledir.absolutePath();
    }
    else
    {
        // If no overrides are specified, use the default path.
#if defined(__WIN32__) && defined(IRON_RELEASE)
        // Duotone's Windows player build (docs/RELEASE.md "The Windows installer"): its game,
        // saves and settings in %LOCALAPPDATA%\Duotone, never next to the program (the installer
        // puts it in %LOCALAPPDATA%\Programs\Duotone and its uninstaller removes that folder;
        // a program writing beside itself also looks suspicious to virus scanners). A folder
        // named "portable" next to Duotone.exe still keeps everything there (above).
        {
            QString local = qEnvironmentVariable("LOCALAPPDATA");
            if (local.isEmpty())
                local = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
            emuDirectory = PlayerDataFolder(QDir(local));
        }
#elif defined(__WIN32__) && defined(WIN32_PORTABLE)
        emuDirectory = appdirpath;
#else
#ifdef __ANDROID__
        // Duotone Android build: config and game files in the app's own external folder
        // (Android/data/<package>/files), which adb and file managers can copy into
        emuDirectory = AndroidDataDir();
#ifndef IRON_RELEASE
        IronAndroidTestEnv(emuDirectory);   // (a developer's build only: the player build has no test switches)
#endif
#else
        QString confdir;
        QDir config(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation));
#ifdef IRON_RELEASE
        confdir = PlayerDataFolder(config);   // the player's app: its own folder (its game, saves, settings)
#else
        config.mkdir("melonDS");
        confdir = config.absolutePath() + QDir::separator() + "melonDS";
#endif
        emuDirectory = confdir;
        // Duotone: a window with the remote control on (a test window, the editor's debug game)
        // on the player's own config reads it but never saves it (Config::ReadOnly)
        if (qEnvironmentVariable("IRON_CONTROL") == "1")
        {
            Config::ReadOnly = true;
            fprintf(stderr, "Duotone: IRON_CONTROL on the player's config %s: read only (tests: IRON_CONFIG_DIR)\n", emuDirectory.toUtf8().constData());
        }
#endif
#endif
    }
}


void setMPInterface(MPInterfaceType type)
{
    // switch to the requested MP interface
    MPInterface::Set(type);

    // set receive timeout
    // TODO: different settings per interface?
    MPInterface::Get().SetRecvTimeout(Config::GetGlobalTable().GetInt("MP.RecvTimeout"));

    // update UI appropriately
    // TODO: decide how to deal with multi-window when it becomes a thing
    for (int i = 0; i < kMaxEmuInstances; i++)
    {
        EmuInstance* inst = emuInstances[i];
        if (!inst) continue;

        MainWindow* win = inst->getMainWindow();
        if (win) win->updateMPInterface(type);
    }
}



MelonApplication::MelonApplication(int& argc, char** argv)
    : QApplication(argc, argv)
{
#if !defined(Q_OS_APPLE)
    setWindowIcon(QIcon(":/melon-icon"));
    #if defined(Q_OS_UNIX)
        setDesktopFileName(QString("ltd.studiosoul.duotone"));   // Duotone: the app id, as the Mac bundle id (card lrctj5hc)
    #endif
#endif
}

// TODO: ROM loading should be moved to EmuInstance
// especially so the preloading below and in main() can be done in a nicer fashion

bool MelonApplication::event(QEvent *event)
{
    if (event->type() == QEvent::FileOpen)
    {
        EmuInstance* inst = emuInstances[0];
        MainWindow* win = inst->getMainWindow();
        QFileOpenEvent *openEvent = static_cast<QFileOpenEvent*>(event);

        const QStringList file = win->splitArchivePath(openEvent->file(), true);
        win->preloadROMs(file, {}, true);
    }

    return QApplication::event(event);
}

int main(int argc, char** argv)
{
    sysTimer.start();
    srand(time(nullptr));
#ifdef IRON_RELEASE
    IronReleaseEnvironment();
#endif

    for (int i = 0; i < kMaxEmuInstances; i++)
        emuInstances[i] = nullptr;

    // Duotone: IRON_DENSITY = a test window's pixels for each of its units (a phone's window on a computer: 3)
    qputenv("QT_SCALE_FACTOR", qEnvironmentVariableIsSet("IRON_DENSITY") ? qgetenv("IRON_DENSITY") : QByteArray("1"));

#if QT_VERSION_MAJOR == 6 && defined(__WIN32__)
    // Allow using the system dark theme palette on Windows
    qputenv("QT_QPA_PLATFORM", "windows:darkmode=2");
#endif

    printf("melonDS " MELONDS_VERSION "\n");
    printf(MELONDS_URL "\n");

    // easter egg - not worth checking other cases for something so dumb
    if (argc != 0 && (!strcasecmp(argv[0], "derpDS") || !strcasecmp(argv[0], "./derpDS")))
        printf("did you just call me a derp???\n");

#ifdef __ANDROID__
    {
        // Duotone Android build: OpenGL ES 3 everywhere, and every context shares textures
        // with Qt's global one (the 3D renderer's context and the screen view's)
        QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
        fmt.setRenderableType(QSurfaceFormat::OpenGLES);
        fmt.setVersion(3, 0);
        fmt.setDepthBufferSize(24);
        fmt.setStencilBufferSize(8);
        QSurfaceFormat::setDefaultFormat(fmt);
        QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    }
#endif
#ifdef _WIN32
    // Duotone (the opening, OpeningView.cpp; Duotone docs/OPENING_SCENE_SPIKE.md a): desktop
    // OpenGL for Qt's own contexts (the opening's, the save screen's Kyurem). Without it Qt asks
    // its GPU blocklist first, and on a test PC that refused every context ("disable_desktopgl"
    // for a GPU it couldn't name). Must be set before the application object is made.
    QCoreApplication::setAttribute(Qt::AA_UseDesktopOpenGL);
#endif
    MelonApplication melon(argc, argv);
#ifdef __APPLE__
    // Duotone (2026-12-03, the lead): a headless test window (IRON_HEADLESS=1, tools/debug/testapp.py)
    // never becomes the front app on a Mac: no Dock icon, and opening it never switches the user's
    // desktop (Space) to it. Checked: it still runs, renders and takes the same screenshots.
    if (getenv("IRON_HEADLESS") && atoi(getenv("IRON_HEADLESS")) != 0)
    {
        id app = ((id(*)(id, SEL))objc_msgSend)((id)objc_getClass("NSApplication"), sel_registerName("sharedApplication"));
        ((void(*)(id, SEL, long))objc_msgSend)(app, sel_registerName("setActivationPolicy:"), 2L);   // NSApplicationActivationPolicyProhibited
    }
#endif
    pathInit();
    // Duotone crash reports (CrashGuard.h, Duotone docs/CRASH_REPORTS.md): this run's lock and mark,
    // the native crash handler and the watchdog, ended by any return from main or exit()
    const CrashGuard::Session crashGuard = CrashGuard::Begin(emuDirectory.toStdString(), DUOTONE_APP_VERSION);
    QTimer crashGuardBeat;   // the GUI thread's sign of life for the watchdog
    QObject::connect(&crashGuardBeat, &QTimer::timeout, [] { CrashGuard::Beat(CrashGuard::Thread::Gui); });
    crashGuardBeat.start(1000);

    CLI::CommandLineOptions* options = CLI::ManageArgs(melon);

    // http://stackoverflow.com/questions/14543333/joystick-wont-work-using-sdl
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");

    // a Switch controller's A is the one with the letter A (SDL2's own default, said here: the
    // bindings by layout count on it, KeyBindings.h)
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "1");

    SDL_SetHint(SDL_HINT_APP_NAME, "melonDS");

    if (SDL_Init(SDL_INIT_HAPTIC) < 0)
    {
        printf("SDL couldn't init rumble\n");
    }
    if (SDL_Init(SDL_INIT_JOYSTICK) < 0)
    {
        printf("SDL couldn't init joystick\n");
    }
    if (SDL_Init(SDL_INIT_SENSOR) < 0)
    {
        printf("SDL couldn't init motion sensors\n");
    }
    if (SDL_Init(SDL_INIT_AUDIO) < 0)
    {
        const char* err = SDL_GetError();
        QString errorStr = "Failed to initialize SDL. This could indicate an issue with your audio driver.\n\nThe error was: ";
        errorStr += err;

        QMessageBox::critical(nullptr, "melonDS", errorStr);
        return 1;
    }

    SDL_JoystickEventState(SDL_ENABLE);

    SDL_InitSubSystem(SDL_INIT_VIDEO);
    SDL_EnableScreenSaver(); SDL_DisableScreenSaver();

    if (!Config::Load(FirstStartSettings))
        QMessageBox::critical(nullptr,
                              "melonDS",
                              "Unable to write to config.\nPlease check the write permissions of the folder you placed melonDS in.");
    if (const int saves = SaveFile::FinishAll(SaveManager::RescueFolder()))   // (before anything reads a save; one another Duotone has is left alone)
        printf("Duotone: %d save file(s) completed from their rescue\n", saves);
    CrashGuard::ReportDeadRuns();   // (after the config: device.txt names the renderer and JIT)
    ReportSender::NoteTls();        // (whether a report could go out: https)

    camStarted[0] = false;
    camStarted[1] = false;
    camManager[0] = new CameraManager(0, 640, 480, true);
    camManager[1] = new CameraManager(1, 640, 480, true);

    systemThemeName = new QString(QApplication::style()->objectName());

    {
        Config::Table cfg = Config::GetGlobalTable();
        QString uitheme = cfg.GetQString("UITheme");
        if (!uitheme.isEmpty())
        {
            QApplication::setStyle(uitheme);
        }
    }

    // fix for Wayland OpenGL glitches
    QGuiApplication::setAttribute(Qt::AA_NativeWindows, false);
    QGuiApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings, true);

    // default MP interface type is local MP
    // this will be changed if a LAN or netplay session is initiated
    setMPInterface(MPInterface_Local);

    NetInit();

    std::optional<BoardsFeed> boards;   // the gates' live lines (here: it outlives every game)

    createEmuInstance();

    {
        MainWindow* win = emuInstances[0]->getMainWindow();
        bool memberSyntaxUsed = false;
        const auto prepareRomPath = [&](const std::optional<QString> &romPath,
                                        const std::optional<QString> &romArchivePath) -> QStringList
        {
            if (!romPath.has_value())
                return {};

            if (romArchivePath.has_value())
                return {*romPath, *romArchivePath};

            const QStringList path = win->splitArchivePath(*romPath, true);
            if (path.size() > 1) memberSyntaxUsed = true;
            return path;
        };

        const QStringList dsfile = prepareRomPath(options->dsRomPath, options->dsRomArchivePath);
        const QStringList gbafile = prepareRomPath(options->gbaRomPath, options->gbaRomArchivePath);

        if (memberSyntaxUsed) printf("Warning: use the a.zip|b.nds format at your own risk!\n");

        // Duotone: a player's app (it has a bundle: the APK, make release's packages) makes its game
        // and files from the player's Black 2 (FirstStart.h), then starts it straight away; a
        // developer's build takes the ROM from the command line as before. The last run's crash
        // report comes first, when there is one (ReportPage.h): the game starts when it closes.
#ifdef __ANDROID__
        IronPrepareEngineData(emuDirectory);
#endif
        const QString ironBundle = dsfile.isEmpty() ? FirstStart::BundleDir() : QString();
        if (!ironBundle.isEmpty()) FirstStart::CopyBundle(emuDirectory, ironBundle);   // (before the engine loads its data)
        boards.emplace(BoardsFeed::ForPlayers(emuDirectory));   // (after the bundle: its address comes with it)
        // battles on the engine (Settings → Game, default on; IRON_ENGINE_BATTLES=0 / 1 wins)
        IronEngine::UseSetting(IronEngineBattlesSetting());
        // where the pixel font is before a game runs: the bundle's copy, else beside a developer's ROM
        const QString fontDir = dsfile.isEmpty() ? emuDirectory + "/assets" : QFileInfo(dsfile[0]).absolutePath() + "/../assets";
        const bool fullscreen = options->fullscreen, bootOption = options->boot;
        auto bootGame = [=]() {
            QStringList ironRom = dsfile;
            bool ironBoot = bootOption;
            if (!ironBundle.isEmpty() && FirstStart::Ready(emuDirectory, ironBundle))
            {
                ironRom = {FirstStart::RomPath(emuDirectory)};
                ironBoot = true;
            }
            else if (!ironBundle.isEmpty())
            {
                auto* first = new FirstStart(emuDirectory, ironBundle, win);
                QObject::connect(first, &FirstStart::ready, win, [win](const QString& rom) { win->preloadROMs({rom}, {}, true); });
            }
#ifdef __ANDROID__
            else if (ironRom.isEmpty() && QFile::exists(emuDirectory + "/build/Duotone.nds"))   // (a developer's push)
            {
                ironRom = {emuDirectory + "/build/Duotone.nds"};
                ironBoot = true;
            }
            win->preloadROMs(ironRom, gbafile, ironBoot);
#else
            win->preloadROMs(ironRom, gbafile, ironBoot);
            // Duotone co-op on one machine (make coop-play): a second player in a second window
            // of this melonDS, with the same ROM; it saves to <ROM>.sav.2 (melonDS's own rule for a
            // second instance), so the two saves stay apart
            if (qEnvironmentVariableIsSet("IRON_COOP_PAIR") && !dsfile.isEmpty() && createEmuInstance())
            {
                MainWindow* win2 = emuInstances[1]->getMainWindow();
                win2->preloadROMs(dsfile, {}, true);
                win2->move(win->x() + win->width() / 2 + 40, win->y() + 40);   // offset so both are visible
            }
#endif
            if (fullscreen) win->setFullScreen(true);
        };
#ifdef __ANDROID__
        win->showFullScreen();   // hides Android's status and navigation bars
#endif
        // the player's account, where this build has the service's addresses (AccountAddress.h). A player who
        // never connected: nothing is read and nothing is sent
        if (const auto address = AccountAddress::Find(emuDirectory))
        {
            QString entry = TesterData::FolderName() + " account";   // (a tester's build: its own session)
#ifndef IRON_RELEASE
            // (a developer's service has an entry of its own in the key store: the player's own session stays, and never goes there)
            const bool own = qEnvironmentVariableIsSet("IRON_ACCOUNT_SERVICE");
            if (own) entry += " " + qEnvironmentVariable("IRON_ACCOUNT_SERVICE");
#endif
            Account::Parts parts{*address, AccountKeys::System(entry), AccountMarks::InSettings(), OpenInBrowser};
#ifndef IRON_RELEASE
            if (own && qEnvironmentVariableIsSet("IRON_ACCOUNT_KEYS")) parts.keys = AccountKeys::InFile(qEnvironmentVariable("IRON_ACCOUNT_KEYS"));
#endif
            auto account = std::make_unique<Account>(std::move(parts));
            win->getEmuInstance()->appShell.useGifts(GiftsFrom(account.get()));
            win->getEmuInstance()->appShell.useAccount(std::move(account), [address = *address](AccountFlow::Paper which) {
                OpenInBrowser(which == AccountFlow::Paper::Terms ? address.terms : address.privacy);
            });
        }
        // the "Something went wrong" screen, one page at a time (ReportOffers): a game's crash or
        // freeze while it runs (IronDebug::Watch) comes over the game, the emulator paused until the
        // last page closes
        auto* offers = new ReportOffers(win, emuDirectory, fontDir);
        QObject::connect(offers, &ReportOffers::reported, win, [win](const QString& id) { if (EmuInstance* inst = win->getEmuInstance()) inst->appShell.accountReportSent(id); });
        CrashGuard::SetOfferHandler([offers](const std::string& folder, const std::string& kind) {
            // (its body catches everything; clang-tidy still flags the lambda Qt moves into the event)
            QMetaObject::invokeMethod(offers, [offers, folder, kind] {   // NOLINT(bugprone-exception-escape)
                try
                {
                    offers->offer(QString::fromStdString(folder), QString::fromStdString(kind));
                }
                catch (...)   // (no screen: the report stays in its folder, offered at the next start)
                {
                    fprintf(stderr, "Duotone report page: can't show it\n");
                }
            }, Qt::QueuedConnection);
        });
        const CrashGuard::Pending pending = CrashGuard::PendingReport();
        bool showPending = pending.any();
#ifndef IRON_RELEASE
        if (qEnvironmentVariable("IRON_REPORT_PAGE") == "0") showPending = false;   // (test windows: not at start)
#endif
        // the last run's report first: the game starts when its page closes. (No game is loaded yet: its new look is
        // read from the one that will be, when it is made already)
        const QString nextGame = dsfile.isEmpty() ? FirstStart::RomPath(emuDirectory) : dsfile[0];
        if (showPending && QFile::exists(nextGame)) UiLook::SetGame(nextGame);
        if (showPending) offers->offer(QString::fromStdString(pending.folder), QString::fromStdString(pending.kind), bootGame);
        else bootGame();
    }

    int ret = melon.exec();

    delete options;

    // if we get here, all the existing emu instances should have been deleted already
    // but with this we make extra sure they are all deleted
    deleteAllEmuInstances();

    delete camManager[0];
    delete camManager[1];

    Config::Save();

    SDL_Quit();
    return ret;   // (crashGuard ends here: a clean quit, no report next time)
}
