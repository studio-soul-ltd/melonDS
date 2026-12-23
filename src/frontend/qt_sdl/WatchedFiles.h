/*
    Duotone: files of ours that are read again while the app runs when they change: the shaders and
    their numbers (GPL-3.0, same as melonDS). Used by IronWorld, IronObjects and whoever builds
    IronFx's program; each keeps one of these for its files and asks it when it likes.

    A file has changed when its time (as fine as the disk keeps it, not whole seconds) or its size
    has: an editor's save read half-written is seen again once it is whole.

    Pure (no Qt, no melonDS): tests/WatchedFilesTests.cpp.
*/
#ifndef WATCHEDFILES_H
#define WATCHEDFILES_H

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

class WatchedFiles
{
public:
    // Whether `paths` should be read (again): the first time, when one has changed, appeared or
    // gone since the last yes, and after refused(). Ask before reading: a write during the
    // reading then counts as a change.
    bool changed(const std::vector<std::string>& paths);
    // What was read couldn't be used (a file missing, or its text wrong): the next changed() says yes.
    void refused() { again = true; }

    // A file's whole text; false when it can't be read.
    static bool Read(const std::string& path, std::string& out);

private:
    using Stamp = std::pair<std::int64_t, std::int64_t>;   // time, size (-1 no such file)
    std::vector<Stamp> stamps;
    bool again = true;
};

#endif
