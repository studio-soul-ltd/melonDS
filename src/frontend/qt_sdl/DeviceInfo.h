/*
    Duotone crash reports: the device details (Duotone docs/CRASH_REPORTS.md "The device details:
    nothing personal").

    device.txt is "key: value" lines: the platform, the system, the CPU, memory, the GPU and its
    driver, free storage, the screen, the emulator's renderer and JIT, the app and game versions;
    on Android also the maker, model, SoC, the low-memory flag, the thermal state and battery saver
    (DuotoneReports.java's deviceInfo). Never anything that names the player or the device: no
    serial, Android ID, MAC, host or user name, account, address, locale or time zone. The keys
    are a fixed list (Keys); Duotone's tests check a made device.txt against it.

    GPL-3.0, like melonDS.
*/
#ifndef DEVICEINFO_H
#define DEVICEINFO_H

#include <string>
#include <utility>
#include <vector>

namespace DeviceInfo
{
using Fields = std::vector<std::pair<std::string, std::string>>;

// Every key device.txt may hold, in its order (Duotone's tools/debug/duoreport.py keeps the same list).
const std::vector<std::string>& Keys();

// The GPU and its driver as the renderer's OpenGL context names them (GL_RENDERER, GL_VERSION):
// noted once a context exists (Screen.cpp, AndroidGLView.cpp). Any thread.
void NoteGpu(const char* renderer, const char* version);
// What was noted ("" before a context).
std::pair<std::string, std::string> Gpu();

// The details now. dataDir: the drive whose free space counts (the data folder). gpu / gpuDriver:
// another run's (a dead run's mark), "" = this run's. The GUI thread (it asks Qt for the screen).
Fields Collect(const std::string& dataDir, const std::string& gpu = "", const std::string& gpuDriver = "");
// As device.txt.
std::string Text(const Fields& f);
// One line for the upload's summary and the Discord message:
// "Samsung SM-S918B · Android 14 · Snapdragon 8 Gen 2 · 8 GB" / "macOS 15.2 · Apple M2 · 16 GB".
std::string OneLine(const Fields& f);
}

#endif
