/*
    Duotone: the keyboard that slides up from below (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md.

    One for every screen of the shell's and every page of its menus that wants something typed where the player
    has no keyboard at hand: a phone, and a computer played with a controller. The keys themselves are SlidingKeys.h's;
    this makes them a screen of the shell's list, in front of the pages, so while it is up it gets every tap and
    button. A page before the game, where there is no shell yet, has SlidingKeys of its own.

    The screen below says what it wants (a Field), and hears each key; what has been typed stays the screen's.

        if (host.keySheet().wanted()) host.keySheet().open(art, [this] { return isOpen(); }, {.text = [this] { return code; },
            .type = [this](const QString& s) { code += s; changed(); }, .erase = [this] { code.chop(1); changed(); },
            .done = [this] { join(); }, .letters = UiKeySheet::Letters::Code, .most = 6});

    A computer's own keys type into it too. The player closes it with a tap above it, B when nothing is typed, or OK
    (a field that `stays`: only OK); it closes itself once the screen is gone. The screen isn't told: isOpen(), and a
    tap on its field opens it again.

    Threads: all of it, and what it calls, under the shell's lock.
*/
#ifndef UIKEYSHEET_H
#define UIKEYSHEET_H

#include <functional>

#include "AppScreen.h"
#include "SlidingKeys.h"

class UiKeySheet : public AppScreen
{
public:
    using Letters = SlidingKeys::Letters;
    using Field = SlidingKeys::Field;

    explicit UiKeySheet(AppShellHost& host)
        : host(host), keys({[&host] { return host.clock().nowMs(); }, [&host] { return host.padInUse(); }, [this] { changed(); }}) {}

    bool wanted() const;                               // the player types with this here, not on a computer's keys
    // still: the screen that asks is up, asked every frame; when it isn't, the sheet goes and calls nothing of its again
    void open(const RomArt& art, std::function<bool()> still, Field field);
    void close();
    bool isOpen() const { return keys.isOpen(); }

    // --- AppScreen ---
    const char* name() const override { return "key_sheet"; }
    bool visible() const override { return keys.shows(); }
    bool takesEveryTap() const override { return keys.isOpen(); }
    bool hidesControls(const AppView&) const override { return visible(); }
    melonDS::u32 version() const override { return ver; }
    bool animating() override { return keys.moves(); }
    void frame(const AppFrame&) override { if (keys.isOpen() && !still()) close(); }
    bool buttons(const AppFrame&, melonDS::u32&, const AppButtons& b) override { return keys.buttons(b); }
    void paint(QPainter& p, const AppView& v) override;
    void saveHits() override { keys.saveHits(); }
    void restoreHits() override { keys.restoreHits(); }
    bool press(QPoint at) override { return keys.press(at); }
    void drag(QPoint at) override { keys.drag(at); }
    void release(QPoint at, bool lost) override { keys.release(at, lost); }
    bool typing() const override { return keys.isOpen(); }
    bool privateToPlayer() const override
    {
        const Field& f = keys.what();
        return f.priv || f.letters == Letters::Code || f.letters == Letters::Address;
    }
    bool key(int qtKey, const QString& text) override { return keys.key(qtKey, text); }
    QJsonObject state() const override { return keys.state(); }

private:
    void changed() { ver++; host.redraw(); }

    AppShellHost& host;
    std::function<bool()> still;                       // (the keys may close by themselves: it is asked only while they are up)
    SlidingKeys keys;
    melonDS::u32 ver = 0;
};

#endif
