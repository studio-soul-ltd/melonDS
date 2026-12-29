/*
    Duotone: the partner's name over their head on the map (GPL-3.0, same as melonDS). docs/COOP.md.

    When it shows and where, without Qt (tests/CoopTagTests.cpp). AppShell feeds it
    once a frame with its mutex held and paints it (paintCoop).
*/
#ifndef COOPTAG_H
#define COOPTAG_H

#include <cmath>
#include <string>
#include <utility>

class CoopTag
{
public:
    struct Frame
    {
        bool onMap = false;        // our map is in view, no text box over it, and the game shows the partner there
        bool fieldEvent = false;   // a field event runs (a script, a warp, a battle about to start)
        bool faded = false;        // the top screen is on its way to black or white, or there
        double dx = 0, dz = 0;     // the partner from us, in tiles
        std::string name;
    };

    // One frame: true = draw it again (it moved by 1/32 of a tile, came, went, or changed its name).
    bool step(Frame f)
    {
        // (not over a fade, nor in what is left of the event that faded: a battle or a warp comes)
        eventFaded = f.fieldEvent && (eventFaded || f.faded);
        const bool close = std::fabs(f.dx) <= 9 && f.dz >= -6 && f.dz <= 6;   // near enough to be on screen
        const bool show = f.onMap && !eventFaded && close && !f.name.empty();
        const auto moved = [](double a, double b) { return std::lround(a * 32) != std::lround(b * 32); };
        if (show == isShown && (!show || (f.name == partner && !moved(f.dx, tilesX) && !moved(f.dz, tilesZ)))) return false;
        isShown = show;
        tilesX = f.dx;
        tilesZ = f.dz;
        partner = std::move(f.name);
        return true;
    }

    bool shown() const { return isShown; }
    double dx() const { return tilesX; }
    double dz() const { return tilesZ; }
    const std::string& name() const { return partner; }

private:
    bool isShown = false;
    bool eventFaded = false;   // the running field event has faded the screen: no tag until it ends
    double tilesX = 0, tilesZ = 0;
    std::string partner;
};

#endif
