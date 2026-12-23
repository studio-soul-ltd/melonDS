/*
    Duotone: files read again when they change (WatchedFiles.h).
*/
#include "WatchedFiles.h"

#include <filesystem>
#include <fstream>
#include <sstream>

bool WatchedFiles::changed(const std::vector<std::string>& paths)
{
    std::vector<Stamp> now;
    for (const std::string& path : paths)
    {
        std::error_code noTime, noSize;
        const auto time = std::filesystem::last_write_time(path, noTime);
        const auto size = std::filesystem::file_size(path, noSize);
        now.emplace_back(noTime ? -1 : std::int64_t(time.time_since_epoch().count()), noSize ? -1 : std::int64_t(size));
    }
    if (!again && now == stamps) return false;
    again = false;
    stamps = std::move(now);
    return true;
}

bool WatchedFiles::Read(const std::string& path, std::string& out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream s;
    s << f.rdbuf();
    out = s.str();
    return true;
}
