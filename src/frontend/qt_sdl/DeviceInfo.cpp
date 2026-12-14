/*
    Duotone crash reports: the device details (see DeviceInfo.h). GPL-3.0, like melonDS.
*/
#include "DeviceInfo.h"

#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

#include <QGuiApplication>
#include <QScreen>
#include <QStorageInfo>
#include <QSysInfo>
#include <QFile>

#include "Config.h"

#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/sysctl.h>
#elif defined(_WIN32)
#include <windows.h>
#include <QSettings>
#endif
#ifdef __ANDROID__
#include <QJniObject>
#include <QCoreApplication>
#endif

namespace DeviceInfo
{
namespace
{
std::mutex g_mutex;
std::string g_gpu, g_gpuDriver;

std::string mb(unsigned long long bytes) { return std::to_string(bytes / (1024ull * 1024ull)); }

#if !defined(__APPLE__) && !defined(_WIN32)
// /proc/meminfo's value of `key` in bytes (Linux, Android); 0 when missing
unsigned long long procMem(const char* key)
{
    std::ifstream in("/proc/meminfo");
    std::string line;
    const std::string k = std::string(key) + ":";
    while (std::getline(in, line))
        if (line.compare(0, k.size(), k) == 0) return std::stoull(line.substr(k.size())) * 1024ull;
    return 0;
}
#endif

std::string cpuName()
{
#if defined(__APPLE__)
    char b[256] = {};
    size_t n = sizeof b - 1;
    if (sysctlbyname("machdep.cpu.brand_string", b, &n, nullptr, 0) == 0) return b;
    return "";
#elif defined(_WIN32)
    QSettings reg("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", QSettings::NativeFormat);
    return reg.value("ProcessorNameString").toString().trimmed().toStdString();
#else
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line))
        if (line.rfind("model name", 0) == 0 || line.rfind("Hardware", 0) == 0)
        {
            const size_t colon = line.find(':');
            if (colon != std::string::npos) return line.substr(colon + 2);
        }
    return "";
#endif
}

void memory(unsigned long long& total, unsigned long long& free)
{
    total = free = 0;
#if defined(__APPLE__)
    size_t n = sizeof total;
    sysctlbyname("hw.memsize", &total, &n, nullptr, 0);
    vm_statistics64_data_t vm{};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count) == KERN_SUCCESS)
        free = (unsigned long long)(vm.free_count + vm.inactive_count) * (unsigned long long)vm_kernel_page_size;
#elif defined(_WIN32)
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m)) { total = m.ullTotalPhys; free = m.ullAvailPhys; }
#else
    total = procMem("MemTotal");
    free = procMem("MemAvailable");
#endif
}

const char* platformName()
{
#if defined(__ANDROID__)
    return "android";
#elif defined(__APPLE__)
    return "mac";
#elif defined(_WIN32)
    return "windows";
#else
    return "linux";
#endif
}

std::string get(const Fields& f, const std::string& key)
{
    for (const auto& [k, v] : f)
        if (k == key) return v;
    return "";
}
}  // namespace

const std::vector<std::string>& Keys()
{
    static const std::vector<std::string> keys = {
        "platform", "os", "cpu", "cores", "arch", "ram_total_mb", "ram_free_mb", "gpu", "gpu_driver", "storage_free_mb",
        "screen", "refresh_hz", "renderer", "jit", "app", "fork", "game",
        // Android (DuotoneReports.deviceInfo)
        "maker", "model", "android", "sdk", "soc", "abi", "low_memory", "low_memory_threshold_mb", "thermal",
        "battery_saver"};
    return keys;
}

void NoteGpu(const char* renderer, const char* version)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_gpu = renderer ? renderer : "";
    g_gpuDriver = version ? version : "";
}

std::pair<std::string, std::string> Gpu()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return {g_gpu, g_gpuDriver};
}

Fields Collect(const std::string& dataDir, const std::string& gpu, const std::string& gpuDriver)
{
    Fields f;
    f.emplace_back("platform", platformName());
    f.emplace_back("os", QSysInfo::prettyProductName().toStdString());
    f.emplace_back("cpu", cpuName());
    f.emplace_back("cores", std::to_string(std::thread::hardware_concurrency()));
    f.emplace_back("arch", QSysInfo::currentCpuArchitecture().toStdString());
    unsigned long long total = 0, free = 0;
    memory(total, free);
    f.emplace_back("ram_total_mb", mb(total));
    f.emplace_back("ram_free_mb", mb(free));
    const auto noted = Gpu();
    f.emplace_back("gpu", gpu.empty() ? noted.first : gpu);
    f.emplace_back("gpu_driver", gpu.empty() ? noted.second : gpuDriver);
    QStorageInfo disk(QString::fromStdString(dataDir));
    f.emplace_back("storage_free_mb", disk.isValid() ? mb((unsigned long long)disk.bytesAvailable()) : "");
    if (QScreen* s = QGuiApplication::primaryScreen())
    {
        const QSize px = s->size() * s->devicePixelRatio();
        f.emplace_back("screen", std::to_string(px.width()) + "x" + std::to_string(px.height()) + " (scale "
                                     + QString::number(s->devicePixelRatio()).toStdString() + ")");
        f.emplace_back("refresh_hz", QString::number(s->refreshRate(), 'f', 0).toStdString());
    }
    Config::Table cfg = Config::GetGlobalTable();
    const int renderer = cfg.GetInt("3D.Renderer");
    std::string r = renderer == 0 ? "software" : renderer == 1 ? "OpenGL" : renderer == 2 ? "compute" : std::to_string(renderer);
    if (renderer != 0) r += ", scale " + std::to_string(cfg.GetInt("3D.GL.ScaleFactor"));
    f.emplace_back("renderer", r);
    f.emplace_back("jit", cfg.GetBool("JIT.Enable") ? "on" : "off");
    f.emplace_back("app", DUOTONE_APP_VERSION);
    f.emplace_back("fork", DUOTONE_FORK_REV);
    // the game: the player's bundle (FirstStart::CopyBundle's stamp: its VERSION); a developer's
    // build has none
    QFile stamp(QString::fromStdString(dataDir) + "/build/bundle.stamp");
    f.emplace_back("game", stamp.open(QIODevice::ReadOnly) ? QString::fromUtf8(stamp.readAll()).trimmed().toStdString()
                                                           : "developer build");
#ifdef __ANDROID__
    // the rest from Java (Build, ActivityManager, PowerManager): "key: value" lines
    QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject text = QJniObject::callStaticObjectMethod("com/duotone/melonds/DuotoneReports", "deviceInfo",
                                                         "(Landroid/content/Context;)Ljava/lang/String;", ctx.object());
    std::istringstream in(text.isValid() ? text.toString().toStdString() : std::string());
    std::string line;
    while (std::getline(in, line))
    {
        const size_t colon = line.find(": ");
        if (colon == std::string::npos) continue;
        const std::string key = line.substr(0, colon);
        bool known = false;
        for (const std::string& k : Keys()) known |= k == key;
        if (!known) continue;   // (only keys on the list ever go out)
        bool replaced = false;
        for (auto& kv : f)
            if (kv.first == key) { kv.second = line.substr(colon + 2); replaced = true; }
        if (!replaced) f.emplace_back(key, line.substr(colon + 2));
    }
#endif
    return f;
}

std::string Text(const Fields& f)
{
    std::string out;
    for (const auto& [k, v] : f)
    {
        out += k;
        out += ": ";
        out += v;
        out += '\n';
    }
    return out;
}

std::string OneLine(const Fields& f)
{
    std::vector<std::string> parts;
    const std::string maker = get(f, "maker"), model = get(f, "model");
    if (!model.empty()) parts.push_back(maker.empty() ? model : maker + " " + model);
    const std::string android = get(f, "android");
    parts.push_back(!android.empty() ? "Android " + android : get(f, "os"));
    const std::string soc = get(f, "soc");
    parts.push_back(!soc.empty() ? soc : get(f, "cpu"));
    const std::string ram = get(f, "ram_total_mb");
    if (!ram.empty() && ram != "0") parts.push_back(std::to_string((std::stoull(ram) + 512) / 1024) + " GB");
    const std::string gpu = get(f, "gpu");
    if (!gpu.empty()) parts.push_back(gpu);
    std::string out;
    for (const std::string& p : parts)
    {
        if (p.empty()) continue;
        if (!out.empty()) out += " \xC2\xB7 ";   // (a middle dot)
        out += p;
    }
    return out;
}
}  // namespace DeviceInfo
