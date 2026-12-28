/*
    Duotone: full screen as a setting (GPL-3.0, same as melonDS; Duotone docs/EMULATOR_PLATFORM.md
    "Full screen").

    Whoever asks for it (Options' row, its key or button, Alt+Enter, the green button of a Mac's window, a Linux
    window manager), it is the window that goes full screen, and the setting (Duotone.FullScreen) follows what the
    window says it is: MainWindow::changeEvent tells it here. So the row and the setting can't be of two minds.

    Pure: the GUI thread's, no window and no config in it.
*/
#ifndef FULLSCREEN_H
#define FULLSCREEN_H

#include <optional>

class FullScreen
{
public:
    // saved: what the settings file says, for the window that remembers it (the first one's)
    explicit FullScreen(bool saved = false) : saved(saved) {}

    bool atStart() const { return saved; }   // the window is to go full screen as the app starts
    bool now() const { return full; }

    // The window says it changed: it fills the screen now, or doesn't. true = that is news.
    bool windowIs(bool nowFull)
    {
        // (a start has such messages before the window went full screen: no news, so the setting stays)
        if (nowFull == full) return false;
        full = nowFull;
        return true;
    }

    // ... what to write in the settings file then: nothing when it says so already
    std::optional<bool> toSave()
    {
        if (saved == full) return std::nullopt;
        saved = full;
        return saved;
    }

private:
    bool saved;
    bool full = false;
};

#endif // FULLSCREEN_H
