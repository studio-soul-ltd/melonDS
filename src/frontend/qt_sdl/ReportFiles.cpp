/*
    Duotone crash reports: the shared file helpers (see ReportFiles.h). GPL-3.0, like melonDS.
*/
#include "ReportFiles.h"

#include <ctime>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace ReportFiles
{
std::string Read(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void WriteWhole(const fs::path& p, const std::string& text)
{
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
    }
    std::error_code ec;
    fs::rename(tmp, p, ec);
}

std::string Field(const std::string& text, const std::string& key)
{
    std::istringstream in(text);
    std::string line;
    const std::string start = key + ":";
    while (std::getline(in, line))
    {
        if (line.compare(0, start.size(), start) != 0) continue;
        std::string v = line.substr(start.size());
        while (!v.empty() && v.front() == ' ') v.erase(v.begin());
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        return v;
    }
    return "";
}

const char* PlatformName()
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

std::string StampUtc(const char* fmt)
{
    std::time_t t = std::time(nullptr);
    char b[40];
    std::strftime(b, sizeof b, fmt, std::gmtime(&t));
    return b;
}

std::string ReportsDir(const std::string& romDir)
{
    return romDir + "/debug";
}

std::string DefaultReportsDir(const std::string& dataDir)
{
    return ReportsDir(dataDir + "/build");
}
}  // namespace ReportFiles
