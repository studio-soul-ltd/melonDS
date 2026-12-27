/*
    Duotone: the settings (Config.h), the unit tests (Duotone docs/EMULATOR_PLATFORM.md "The
    settings file"):
      - from several threads at once: two read settings that aren't there yet (a read stores the
        default), one changes some, one empties and fills a list, one saves. Every value is right,
        every file saved is whole. On the code before the lock this ends in a toml11 exception or a
        crash. And several that each change one setting and save: the file has every change;
      - the file: a first start takes the given settings, a deleted file starts afresh, an empty or
        damaged one, or one that can't be read, gives the last good settings (the file is kept beside
        it, and never written over while it can't be), an old melonDS.ini still loads, a read-only
        window writes nothing;
      - a save that can't be done (settings that can't be written as TOML, a full disk) leaves the
        file as it was;
      - Windows: a file another program holds for a moment is saved and loaded all the same.

        cmake --build <build> --target duotone-config-tests && <build>/duotone-config-tests
        (duotone-config-tests-tsan: the same under ThreadSanitizer)
        (Duotone: make emulator-config-test runs both)

    Config.cpp and SettingsFile.cpp are built as they are; the few Platform functions it calls are here, on a folder of the
    test's own.

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <csignal>
#include <sys/resource.h>
#endif

#include <QFile>
#include <QTemporaryDir>

#include "toml/toml.hpp"
#include "Config.h"
#include "KeyBindings.h"
#include "Platform.h"
#include "SettingsFile.h"

namespace Config { extern toml::value RootTable; }

static QString Folder;   // the test's own, a new one for each test

namespace melonDS::Platform
{
std::string GetLocalFilePath(const std::string& name) { return (Folder + "/").toStdString() + name; }

FileHandle* OpenLocalFile(const std::string& name, FileMode)
{
    return reinterpret_cast<FileHandle*>(fopen(GetLocalFilePath(name).c_str(), "rb"));
}

bool CloseFile(FileHandle* f) { return fclose(reinterpret_cast<FILE*>(f)) == 0; }
bool IsEndOfFile(FileHandle* f) { return feof(reinterpret_cast<FILE*>(f)) != 0; }

bool FileReadLine(char* str, int count, FileHandle* f)
{
    return fgets(str, count, reinterpret_cast<FILE*>(f)) != nullptr;
}

bool FileExists(const std::string& path) { return QFile::exists(QString::fromStdString(path)); }

// As the app's: a file that can't be opened counts as one that isn't there
bool CheckFileWritable(const std::string& path)
{
    QFile f(QString::fromStdString(path));
    if (!f.open(QIODevice::ReadOnly)) return true;
    f.close();
    return f.open(QIODevice::Append);
}
void Log(LogLevel, const char*, ...) {}
}

static int Checks = 0, Failed = 0;

static void Check(bool ok, const std::string& what)
{
    Checks++;
    if (ok) return;
    Failed++;
    printf("FAIL %s\n", what.c_str());
}

static QString PathOf(const char* name) { return Folder + "/" + name; }

static QByteArray Read(const char* name)
{
    QFile f(PathOf(name));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static void Write(const char* name, const QByteArray& text)
{
    QFile f(PathOf(name));
    Check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), std::string("writes ") + name);
}

// The saved file is whole: TOML with the test's settings in it
static bool FileIsWhole()
{
    toml::value saved;
    return SettingsFile::Parse(Read("melonDS.toml"), saved) && saved.contains("Test");
}

static int64_t Volume() { return Config::GetGlobalTable().GetInt("Test.Volume"); }

static const char* FirstStart = "LimitFPS = true\n\n[Test]\nVolume = 7\n\n[Instance0]\n";
static const char* Players = "[Test]\nVolume = 42\n\n[Instance0]\n";

// --- the file ---

static void FirstStartTakesTheGivenSettings()
{
    Check(Config::Load(FirstStart), "first start: loads");
    Check(Volume() == 7, "first start: the given settings");
    Check(FileIsWhole(), "first start: they are in the file at once");
    Check(!QFile::exists(PathOf("melonDS.toml.damaged")), "first start: nothing set aside");
}

static void GoodFileLoads()
{
    Write("melonDS.toml", Players);
    Config::Load(FirstStart);
    Check(Volume() == 42, "a good file: its settings, not the first start's");
    Check(Read("melonDS.toml.bak") == Players, "a good file: kept as the last good one");
}

static void UnusableFileGivesTheLastGoodSettings()
{
    for (const QByteArray& text : {QByteArray(), QByteArray("\n \n"), QByteArray("[Test]\nVolume = 4\n[Inst")})
    {
        Write("melonDS.toml", Players);
        Config::Load(FirstStart);
        Write("melonDS.toml", text);
        QFile::remove(PathOf("melonDS.toml.damaged"));

        const std::string name = "unusable file \"" + text.trimmed().toStdString() + "\"";
        Check(Config::Load(FirstStart), name + ": loads");
        Check(Volume() == 42, name + ": the last good settings");
        Check(Read("melonDS.toml.damaged") == (text.trimmed().isEmpty() ? QByteArray() : text),
              name + ": its text is set aside");
        Config::Load(FirstStart);
        Check(Volume() == 42, name + ": the file is good again at the next start");
    }
}

static void UnusableFileWithoutALastGoodOne()
{
    Write("melonDS.toml", "");
    Config::Load(FirstStart);
    Check(Volume() == 7, "unusable file, no last good one: the first start's settings");
}

#ifndef _WIN32
static void SetMode(const QString& path, int owner)   // owner: 0 to 7, as chmod's first digit
{
    QFile::setPermissions(path, QFileDevice::Permissions(owner << 12));
}

static void UnreadableFileIsKept()
{
    Write("melonDS.toml", Players);
    Write("melonDS.toml.bak", "[Test]\nVolume = 9\n");
    SetMode(PathOf("melonDS.toml"), 0);
    Config::Load(FirstStart);
    Check(Volume() == 9, "a file that can't be read: the last good settings");
    SetMode(PathOf("melonDS.toml.damaged"), 6);
    Check(Read("melonDS.toml.damaged") == Players, "a file that can't be read: kept beside it");
    Config::Load(FirstStart);
    Check(Volume() == 9 && FileIsWhole(), "a file that can't be read: the new one can be");
}

static void UnreadableFileThatCantBeMovedIsLeftAlone()
{
    Write("melonDS.toml", Players);
    SetMode(PathOf("melonDS.toml"), 0);
    SetMode(Folder, 5);   // (nothing in it can be renamed or made)
    Config::Load(FirstStart);
    Config::Save();
    SetMode(PathOf("melonDS.toml"), 6);
    Config::Save();   // (it can be written in place by now, but it still isn't kept)
    Check(Volume() == 7, "a file that can't be read or moved: the first start's settings");
    Check(Read("melonDS.toml") == Players, "a file that can't be read or moved: untouched");
    SetMode(Folder, 7);
    Config::Save();
    Check(Read("melonDS.toml.damaged") == Players && FileIsWhole(), "... kept by the first save that can");
}

static void LinkStaysALink()
{
    Write("real.toml", "[Test]\nVol");
    QFile::link(PathOf("real.toml"), PathOf("melonDS.toml"));
    Config::Load(FirstStart);
    Check(QFile::symLinkTarget(PathOf("melonDS.toml")) == PathOf("real.toml") && FileIsWhole(),
          "a link to a damaged file: still a link, to a good one");
}
#else
// The file held by another program that lets nobody swap it (or, share = 0, open it)
struct Held
{
    HANDLE File;
    explicit Held(DWORD share)
        : File(CreateFileW(reinterpret_cast<LPCWSTR>(PathOf("melonDS.toml").utf16()), GENERIC_READ, share, nullptr,
                           OPEN_EXISTING, 0, nullptr))
    {
        Check(File != INVALID_HANDLE_VALUE, "the test holds the file");
    }
    ~Held() { CloseHandle(File); }
};

template<typename F> static void WhileHeldFor(int ms, DWORD share, F what)
{
    auto* held = new Held(share);
    std::thread letGo([&] { Sleep(ms); delete held; });
    what();
    letGo.join();
}

static void HeldFileIsSaved()
{
    Write("melonDS.toml", Players);
    Config::Load(FirstStart);
    for (DWORD share : {DWORD(FILE_SHARE_READ | FILE_SHARE_WRITE), DWORD(FILE_SHARE_READ), DWORD(0)})
    {
        const std::string name = "held for a moment (share " + std::to_string(share) + "): ";
        Config::GetGlobalTable().SetInt("Test.Volume", 50 + int(share));
        WhileHeldFor(30, share, [] { Config::Save(); });
        Config::Load(FirstStart);
        Check(Volume() == 50 + int64_t(share), name + "saved");
        Check(!QFile::exists(PathOf("melonDS.toml.damaged")), name + "nothing set aside");

        WhileHeldFor(30, share, [&] { Check(Config::Load(FirstStart), name + "loads"); });
        Check(Volume() == 50 + int64_t(share), name + "loaded");
    }
}

static void HeldTooLongIsLeftAlone()
{
    Write("melonDS.toml", Players);
    Config::Load(FirstStart);
    {
        Held held(FILE_SHARE_READ | FILE_SHARE_WRITE);
        Config::GetGlobalTable().SetInt("Test.Volume", 60);
        Config::Save();
        Check(Read("melonDS.toml") == Players, "held all the while: the file is as it was");
    }
    Config::Save();
    Check(FileIsWhole() && Read("melonDS.toml") != Players, "held all the while: the next save works");

    Write("melonDS.toml", Players);
    QFile::remove(PathOf("melonDS.toml.bak"));
    {
        Held held(0);
        Config::Load(FirstStart);
        Check(Volume() == 7, "can't be opened: the first start's settings");
    }
    Check(Read("melonDS.toml") == Players, "can't be opened: untouched");
    Config::Save();
    Check(Read("melonDS.toml.damaged") == Players, "can't be opened: kept by the first save that can");
}
#endif

// A try that moved the file aside, then could neither swap nor move it back (the state it leaves is
// made by hand): the next try saves, and keeps what was moved
static void NextTryKeepsTheMovedFile()
{
    const QByteArray bad = "[Test]\nVol";
    Write("melonDS.toml", bad);
    SettingsFile file(PathOf("melonDS.toml").toStdString());
    toml::value none;
    file.Read(none, true);
    QFile::rename(PathOf("melonDS.toml"), PathOf("melonDS.toml.damaged"));
    Check(file.Write(Players), "moved aside by an earlier try: the next one saves");
    Check(Read("melonDS.toml") == Players, "moved aside by an earlier try: the new file is there");
    Check(Read("melonDS.toml.damaged") == bad, "moved aside by an earlier try: still kept");
}

static void DeletedFileStartsAfresh()
{
    Write("melonDS.toml", Players);
    Config::Load(FirstStart);
    QFile::remove(PathOf("melonDS.toml"));
    Config::Load(FirstStart);
    Check(Volume() == 7, "a deleted file: a fresh start, not the last good settings");
}

static void OldIniLoads()
{
    Write("melonDS.ini", "LimitFPS=0\nAudioVolume=99\n");
    Config::Load(FirstStart);
    Check(Config::GetGlobalTable().GetTable("Instance0").GetInt("Audio.Volume") == 99, "an old melonDS.ini: its settings");
    Check(Volume() != 7, "an old melonDS.ini: not the first start's");
}

static void ReadOnlyWritesNothing()
{
    Write("melonDS.toml", "[Test]\nVol");
    Write("melonDS.toml.bak", Players);
    Config::ReadOnly = true;
    Config::Load(FirstStart);
    Check(Volume() == 42, "read-only: the last good settings");
    Config::Save();
    Config::ReadOnly = false;
    Check(Read("melonDS.toml") == "[Test]\nVol", "read-only: the file is untouched");
    Check(!QFile::exists(PathOf("melonDS.toml.damaged")), "read-only: nothing set aside");
}

// Taking another table's settings creates nothing on the way: an empty value would stop every save
static void MissingDefaultsStopNoSave()
{
    Config::Load("[Test]\nVolume = 7\n");
    Config::GetLocalTable(1).GetTable("Window1", "Window0");
    Config::GetGlobalTable().SetInt("Test.Volume", 8);
    Config::Save();
    Config::Load();
    Check(Volume() == 8, "no Instance0 or Window0 to copy: the save works");

    Config::GetLocalTable(0).GetTable("Window0").SetInt("Kind", 3);
    Check(Config::GetLocalTable(2).GetTable("Window0").GetInt("Kind") == 3, "a new instance: a copy of the first");
    Check(Config::GetLocalTable(0).GetTable("Window2", "Window0").GetInt("Kind") == 3, "a new window: a copy of the first");
}

static void SettingsThatCantBeWrittenKeepTheFile()
{
    Write("melonDS.toml", Players);
    Config::Load(FirstStart);
    Config::RootTable["Broken"] = toml::value();
    bool threw = false;
    try { Config::Save(); } catch (const std::exception&) { threw = true; }
    Check(!threw, "settings that can't be written: Save goes on");
    Check(Read("melonDS.toml") == Players, "settings that can't be written: the file is as it was");
}

static void FullDiskKeepsTheFile()
{
#ifndef _WIN32   // (a limit on a file's size stands in for the full disk)
    Write("melonDS.toml", Players);
    Config::Load(FirstStart);
    Config::GetGlobalTable().SetString("Test.Long", std::string(100000, 'x'));

    signal(SIGXFSZ, SIG_IGN);
    rlimit before;
    getrlimit(RLIMIT_FSIZE, &before);
    rlimit small = before;
    small.rlim_cur = 1000;
    setrlimit(RLIMIT_FSIZE, &small);
    Config::Save();
    setrlimit(RLIMIT_FSIZE, &before);

    Check(Read("melonDS.toml") == Players, "a full disk: the file is as it was");
    Config::Save();
    Check(Read("melonDS.toml").size() > 100000, "a full disk: the next save works");
#endif
}

// --- several threads ---

// One start of the app: threads that read, change and save together until each has done its part
static void ThreadsReadChangeAndSave()
{
    static constexpr int Count = 200, Saves = 10;
    Config::Load(FirstStart);

    std::atomic<int> wrong = 0, broken = 0, saves = 0;
    // reads settings that aren't there: each read stores a default
    auto reader = [&]
    {
        for (int i = 0; i < Count || saves < Saves; i++)
        {
            Config::Table local = Config::GetLocalTable(i % 4);
            const std::string key = "Read" + std::to_string(i % 20) + ".K" + std::to_string(i % Count);
            if (local.GetInt(key + "i") != 0) wrong++;
            if (local.GetBool(key + "b")) wrong++;
            if (!local.GetString(key + "s").empty()) wrong++;
            if (!Config::GetGlobalTable().GetArray("Lists.L" + std::to_string(i % 20)).GetString(i % 9).empty()) wrong++;
            std::this_thread::yield();
        }
    };
    std::thread first(reader), second(reader);
    std::thread changer([&]
    {
        for (int i = 0; i < Count || saves < Saves; i++)
        {
            Config::Table global = Config::GetGlobalTable();
            const std::string key = "Changed.K" + std::to_string(i % Count);
            global.SetInt(key, i);
            if (global.GetInt(key) != i) wrong++;
            global.SetInt(key, i % Count);
            std::this_thread::yield();
        }
    });
    std::thread saver([&]
    {
        for (; saves < Saves; saves++)
        {
            Config::Save();
            if (!FileIsWhole()) broken++;
        }
    });
    // as MainWindow::updateRecentFilesMenu
    std::thread lister([&]
    {
        for (int i = 0; i < Count || saves < Saves; i++)
        {
            Config::Array recent = Config::GetGlobalTable().GetArray("Recent");
            recent.Clear();
            for (int k = 0; k < 5; k++) recent.SetString(k, "rom" + std::to_string(k));
            if (recent.Size() != 5) wrong++;
            std::this_thread::yield();
        }
    });
    std::thread counter([&]
    {
        for (int i = 0; i < Count || saves < Saves; i++)
        {
            if (Config::GetGlobalTable().GetArray("Recent").Size() > 5) wrong++;
            std::this_thread::yield();
        }
    });
    first.join(); second.join(); changer.join(); saver.join(); lister.join(); counter.join();

    Check(wrong == 0, "threads: every value read is right");
    Check(broken == 0, "threads: every file saved is whole");

    Config::Save();
    Config::Load();
    int kept = 0;
    for (int i = 0; i < Count; i++)
        if (Config::GetGlobalTable().GetInt("Changed.K" + std::to_string(i)) == i) kept++;
    Check(kept == Count, "threads: every change is in the file");
}

// Each thread changes one setting and saves: whichever save is last, the file has every change
static void ThreadsEachSaveTheirChange()
{
    static constexpr int Threads = 6, Rounds = 40;
    Config::Load(FirstStart);
    int lost = 0;
    for (int round = 1; round <= Rounds; round++)
    {
        std::vector<std::thread> threads;
        for (int i = 0; i < Threads; i++)
            threads.emplace_back([=]
            {
                Config::GetGlobalTable().SetInt("Own.K" + std::to_string(i), round);
                Config::Save();
            });
        for (std::thread& t : threads) t.join();
        toml::value saved;
        const bool whole = SettingsFile::Parse(Read("melonDS.toml"), saved);
        for (int i = 0; i < Threads; i++)
            if (!whole || toml::find_or(saved, "Own", "K" + std::to_string(i), -1) != round) lost++;
    }
    Check(lost == 0, "threads that each save: " + std::to_string(lost) + " changes not in the file");
}

// --- the keys' defaults (KeyBindings.cpp FillUnset; Duotone: docs/EMULATOR_UI.md) ---

static int Key(const char* line)
{
    return Config::GetLocalTable(0).GetInt(line);
}

static void NewFileHasTheDefaultKeys()
{
    Config::Load(FirstStart);
    Check(Key("Keyboard.A") == 'J' && Key("Keyboard.Up") == 'W', "a new file: A and Up on their keys");
    Check(Key("Keyboard.HK_FastForward") == int(Qt::Key_Tab), "a new file: fast forward held on Tab");
    Check(Key("Keyboard.HK_FastForwardToggle") == int(Qt::Key_Space), "a new file: fast forward switched on Space");
    Check(Key("Keyboard.HK_FullscreenToggle") == int(Qt::Key_F12) && Key("Keyboard.HK_Pause") == -1, "a new file: full screen on F12, no key for Pause");
    Check(Key("Keyboard.HK_SwapScreens") == KeyBindings::ControlKey() && Key("Keyboard.HK_AffixNumbers") == int(Qt::Key_Shift), "a new file: the touch screen on Ctrl, the affix numbers on Shift");
    Check(Key("Joystick.A") != -1 && Key("Joystick.HK_FastForward") != -1, "a new file: the controller too");
    Config::Save();
    Config::Load(FirstStart);
    Check(Key("Keyboard.A") == 'J', "and after a restart");
}

// Every read of an older app wrote -1 for what was never set
static void NeverSetFileGetsTheDefaultKeys()
{
    QByteArray text = "[Test]\nVolume = 42\n\n[Instance0]\n";
    for (const char* device : {"Keyboard", "Joystick"})
    {
        text += QByteArray("\n[Instance0.") + device + "]\n";
        for (int i = 0; i < KeyBindings::Actions; i++) text += QByteArray(KeyBindings::Info(i).config) + " = -1\n";
    }
    Write("melonDS.toml", text);
    Config::Load(FirstStart);
    Check(Key("Keyboard.A") == 'J' && Key("Joystick.A") != -1, "an old file with no key at all: the defaults");
    Check(Volume() == 42, "and its other settings");
}

static void PlayersKeysStay()
{
    Write("melonDS.toml", "[Test]\nVolume = 42\n\n[Instance0.Keyboard]\nA = 49\nB = 50\nL = -1\nHK_FastForward = 74\n"
                          "\n[Instance0.Joystick]\nA = 1\nB = 0\nY = -1\n");
    Config::Load(FirstStart);
    Check(Key("Keyboard.A") == '1' && Key("Keyboard.B") == '2', "an old file: the player's keys stay");
    Check(Key("Keyboard.HK_FastForward") == 'J', "J on fast forward stays (it is A's default)");
    Check(Key("Keyboard.L") == -1, "a line that says none stays none");
    Check(Key("Joystick.A") == 1 && Key("Joystick.B") == 0 && Key("Joystick.Y") == -1, "the controller's stay");
    Check(Key("Joystick.HK_AffixNumbers") == -1, "in the controller's own numbers: the affix numbers' default could be a used button, so none");
    Config::Save();
    Config::Load(FirstStart);
    Check(Key("Keyboard.A") == '1' && Key("Keyboard.L") == -1, "and after a restart");
}

static void ClearedKeysStayCleared()
{
    Config::Load(FirstStart);
    for (int i = 0; i < KeyBindings::Actions; i++)
        Config::GetLocalTable(0).SetInt(std::string("Keyboard.") + KeyBindings::Info(i).config, -1);
    Config::Save();
    Config::Load(FirstStart);
    int left = 0;
    for (int i = 0; i < KeyBindings::Actions; i++)
        if (Key((std::string("Keyboard.") + KeyBindings::Info(i).config).c_str()) != -1) left++;
    Check(left == 0, "keys the player took off all stay off after a restart: " + std::to_string(left) + " came back");
}

// The touch screen's old default, Shift, becomes Ctrl once; the affix numbers get Shift
static void TouchKeyMovesOnce()
{
    const int shift = int(Qt::Key_Shift), ctrl = KeyBindings::ControlKey();
    auto old = [&](int touch, int b) {   // (an app from before: no line for the affix numbers, no TouchKeyMoved)
        Write("melonDS.toml", QByteArray("[Test]\nVolume = 42\n\n[Duotone]\nKeyDefaultsDone = true\n\n[Instance0.Keyboard]\nA = 74\nB = ")
                                  + QByteArray::number(b) + "\nHK_SwapScreens = " + QByteArray::number(touch) + "\n");
        Config::Load(FirstStart);
    };
    old(shift, 'K');
    Check(Key("Keyboard.HK_SwapScreens") == ctrl && Key("Keyboard.HK_AffixNumbers") == shift, "the touch screen goes to Ctrl, the affix numbers get Shift");
    Config::GetLocalTable(0).SetInt("Keyboard.HK_SwapScreens", shift);
    Config::GetLocalTable(0).SetInt("Keyboard.HK_AffixNumbers", -1);
    Config::Save();
    Config::Load(FirstStart);
    Check(Key("Keyboard.HK_SwapScreens") == shift && Key("Keyboard.HK_AffixNumbers") == -1, "put back on Shift, it stays there");
    old(shift, ctrl);
    Check(Key("Keyboard.HK_SwapScreens") == shift && Key("Keyboard.B") == ctrl && Key("Keyboard.HK_AffixNumbers") == -1, "Ctrl is B's: nothing moves");
    old('V', 'K');
    Check(Key("Keyboard.HK_SwapScreens") == 'V' && Key("Keyboard.HK_AffixNumbers") == shift, "a key of the player's own stays");
    old(shift, shift);
    Check(Key("Keyboard.HK_SwapScreens") == ctrl && Key("Keyboard.B") == shift && Key("Keyboard.HK_AffixNumbers") == -1, "B keeps Shift, the affix numbers get none");
}

static void Run(void (*test)())
{
    QTemporaryDir folder;
    Folder = folder.path();
    test();
}

int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0);   // (a crash still shows the failures before it)
    for (auto test : {FirstStartTakesTheGivenSettings, GoodFileLoads, UnusableFileGivesTheLastGoodSettings,
                      UnusableFileWithoutALastGoodOne, NextTryKeepsTheMovedFile, DeletedFileStartsAfresh, OldIniLoads,
                      ReadOnlyWritesNothing, MissingDefaultsStopNoSave,
                      NewFileHasTheDefaultKeys, NeverSetFileGetsTheDefaultKeys, PlayersKeysStay, TouchKeyMovesOnce, ClearedKeysStayCleared,
#ifdef _WIN32
                      HeldFileIsSaved, HeldTooLongIsLeftAlone,
#else
                      UnreadableFileIsKept, UnreadableFileThatCantBeMovedIsLeftAlone, LinkStaysALink,
#endif
                      SettingsThatCantBeWrittenKeepTheFile, FullDiskKeepsTheFile})
        Run(test);
    for (int start = 0; start < 10; start++)
        Run(ThreadsReadChangeAndSave);
    Run(ThreadsEachSaveTheirChange);
    printf("%d checks, %d failed\n", Checks, Failed);
    return Failed ? 1 : 0;
}
