/*
    Duotone: the settings (Config.h), the unit tests (Duotone docs/EMULATOR_PLATFORM.md "The
    settings file"):
      - from several threads at once: two read settings that aren't there yet (a read stores the
        default), one changes some, one saves. Every value is right, every file saved is whole. On
        the code before the lock this ends in a toml11 exception or a crash;
      - the file: a first start takes the given settings, a deleted file starts afresh, an empty or
        damaged one gives the last good settings (the damaged one is kept beside it), an old
        melonDS.ini still loads, a read-only window writes nothing;
      - a save that can't be done (settings that can't be written as TOML, a full disk) leaves the
        file as it was.

        cmake --build <build> --target duotone-config-tests && <build>/duotone-config-tests
        (duotone-config-tests-tsan: the same under ThreadSanitizer)
        (Duotone: make emulator-config-test runs both)

    Config.cpp is built as it is; the few Platform functions it calls are here, on a folder of the
    test's own.

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <thread>
#ifndef _WIN32
#include <csignal>
#include <sys/resource.h>
#endif

#include <QFile>
#include <QTemporaryDir>

#include "toml/toml.hpp"
#include "Config.h"
#include "Platform.h"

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
bool CheckFileWritable(const std::string&) { return true; }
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
    try { return toml::parse_str(Read("melonDS.toml").toStdString()).contains("Test"); }
    catch (const std::exception&) { return false; }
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
    first.join(); second.join(); changer.join(); saver.join();

    Check(wrong == 0, "threads: every value read is right");
    Check(broken == 0, "threads: every file saved is whole");

    Config::Save();
    Config::Load();
    int kept = 0;
    for (int i = 0; i < Count; i++)
        if (Config::GetGlobalTable().GetInt("Changed.K" + std::to_string(i)) == i) kept++;
    Check(kept == Count, "threads: every change is in the file");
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
                      UnusableFileWithoutALastGoodOne, DeletedFileStartsAfresh, OldIniLoads,
                      ReadOnlyWritesNothing, SettingsThatCantBeWrittenKeepTheFile, FullDiskKeepsTheFile})
        Run(test);
    for (int start = 0; start < 10; start++)
        Run(ThreadsReadChangeAndSave);
    printf("%d checks, %d failed\n", Checks, Failed);
    return Failed ? 1 : 0;
}
