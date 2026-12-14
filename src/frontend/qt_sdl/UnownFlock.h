/*
    Duotone: the Unown of a boss's swarm, ready to draw (GPL-3.0, same as melonDS). Shared by the
    swarm over the map (FieldSwarm.h) and the vortex round a boss in the mist (RevealScreen.h);
    card rrzf4n77 (Playwright, 2026-12-14: "like the movie": a dense swarm streaming round in the
    dark, blue-violet, their eyes catching the light). Nothing is taken from any film: the
    pictures are the walking Unown of the player's own ROM (a/0/4/8, the files Duotone's
    duo/swarms.json lists), tinted in the Duotone look's colours.

    Each letter is made once in three looks: Near (its front, frames 2 and 3 of six: Duotone's
    docs/MAP_STUDIO.md "Frames by facing"; tinted Blue, a soft Pastel glow), Mid (its front,
    tinted between Blue and Pink, the look's violet) and Far (its back, frames 0 and 1: flying
    away; tinted Blue, fading into the mist). Never the side frames (4, 5): an Unown is flat,
    side-on it is a sliver; never mirrored (its letter would read backwards). A Unown is drawn by
    its letter, look and the time (the two frames alternate).

    Threads: load() on the emulator thread, paint on the GUI thread, both with the shell's mutex
    held (AppScreen.h).
*/
#ifndef UNOWNFLOCK_H
#define UNOWNFLOCK_H

#include <QImage>
#include <QPainter>
#include <QPointF>
#include <vector>

#include "types.h"

class UnownFlock
{
public:
    enum Look { Near = 0, Mid = 1, Far = 2 };

    // the letters from the ROM in memory (`files` = a/0/4/8 file numbers); again only when the ROM
    // or the list changed. false = none readable.
    bool load(const melonDS::u8* rom, melonDS::u32 len, const std::vector<int>& files);
    bool ready() const { return !letters.empty(); }
    int count() const { return int(letters.size()); }

    // One Unown: its middle at `at`, `h` window pixels tall, letter `letter` (any number: taken
    // modulo the letters), `nowMs` (its float: the frames alternate FrameMs apart, `beat` shifts
    // it), opacity `alpha`.
    void paint(QPainter& p, QPointF at, qreal h, int letter, Look look, qint64 nowMs, int beat, double alpha) const;

private:
    static constexpr int FrameMs = 180;
    struct Letter { QImage frames[3][2]; };   // [look][frame]
    std::vector<Letter> letters;
    QImage glow;                                   // the Near look's glow (one picture for all)
    const melonDS::u8* loadedRom = nullptr;
    std::vector<int> loadedFiles;
};

#endif
