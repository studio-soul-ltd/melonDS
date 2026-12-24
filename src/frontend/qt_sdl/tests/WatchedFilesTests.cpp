/*
    Duotone: the watched files' unit tests (WatchedFiles.h):
      - the first look says yes, the next no while nothing changes;
      - a file read half-written and finished with the same time is seen (its size), and so is one
        of the same size with a time a millisecond later;
      - a refused reading is asked for again though nothing changed; a file gone or come is a change.

        cmake --build <build> --target duotone-watchedfiles-tests && <build>/duotone-watchedfiles-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "WatchedFiles.h"

namespace fs = std::filesystem;

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what);
}

void write(const fs::path& path, const char* text) { std::ofstream(path, std::ios::binary) << text; }
}

int main()
{
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path dir = fs::temp_directory_path() / ("duotone-watched-" + std::to_string(unique));
    fs::create_directories(dir);
    const fs::path a = dir / "a.json", b = dir / "b.glsl";
    const std::vector<std::string> both {a.string(), b.string()};
    write(a, "half");
    write(b, "text");
    const auto time = fs::last_write_time(a);

    WatchedFiles files;
    check(files.changed(both), "the first look reads");
    check(!files.changed(both), "nothing changed: not again");

    write(a, "half and whole");
    fs::last_write_time(a, time);
    check(files.changed(both), "a file finished with the same time is read again (its size)");
    check(!files.changed(both), "... once");

    write(a, "HALF AND WHOLE");
    fs::last_write_time(a, time + std::chrono::milliseconds(1));
    check(files.changed(both), "a file of the same size a millisecond later is read again");
    check(!files.changed(both), "... once");

    files.refused();
    check(files.changed(both), "a refused reading is asked for again");
    check(!files.changed(both), "... until it is refused again");

    fs::remove(b);
    check(files.changed(both), "a file gone is a change");
    write(b, "text");
    check(files.changed(both), "a file come back is a change");

    std::string text;
    check(WatchedFiles::Read(a.string(), text) && text == "HALF AND WHOLE", "a file's whole text");
    check(!WatchedFiles::Read((dir / "none").string(), text), "no such file: false");

    fs::remove_all(dir);
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
