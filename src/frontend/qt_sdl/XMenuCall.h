/*
    Duotone: the game's X menu opened for something of ours that the game can only do while that menu waits (the gifts:
    Gifts.h, MenuScreens::errand), and closed again after it. GPL-3.0, same as melonDS.

    The player sees none of it: the page that asked stands in front. A menu the player opened is used as it is, and stays.
    Only the rule: AppShell asks it once a frame and holds the button (tests/GiftsTests.cpp).
*/
#ifndef XMENUCALL_H
#define XMENUCALL_H

#include <utility>

class XMenuCall
{
public:
    struct Now
    {
        bool wanted = false;   // something waits for the menu, or is with it
        bool asks = false;     // the menu is up and would take a command (MenuScreens::xmenuAsks)
        bool free = false;     // the player could open it now: on the map, nothing running
    };

    // Each frame. True: close the menu now (it was opened here and nobody needs it any more)
    bool step(const Now& now)
    {
        if (now.asks)
        {
            frame = 0;
            return !now.wanted && std::exchange(opened, false);
        }
        if (frame) frame = frame < Again ? frame + 1 : 0;   // (wanted no more: closed above once it is up)
        else if (now.free)   // no menu, so none of ours either
        {
            opened = now.wanted;
            frame = now.wanted ? 1 : 0;
        }
        return false;
    }
    bool pressing() const { return frame > 0 && frame <= Held; }   // the DS X button, as if the player held it

private:
    static constexpr int Held = 4;     // frames, as AppShell::openXMenu
    static constexpr int Again = 40;   // frames until it is pressed once more: the game ignores X while it is busy

    int frame = 0;         // since the press began; 0: none under way
    bool opened = false;   // the menu that is up, or on its way, was opened here
};

#endif
