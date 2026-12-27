/*
    Duotone: the keyboard that slides up from below (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md.

    One for every screen of the shell's and every page of its menus that wants something typed where the player
    has no keyboard at hand: a phone, and a computer played with a controller. (Not yet for a window of its own, the
    save select and the report: it needs the shell.) It is a screen of the shell's own list, in front of the pages, so
    while it is up it gets every tap and button. The screen below says what it wants (a Field), and hears each key;
    what has been typed stays the screen's.

        if (host.keySheet().wanted()) host.keySheet().open(art, [this] { return isOpen(); }, {.text = [this] { return code; },
            .type = [this](const QString& s) { code += s; changed(); }, .erase = [this] { code.chop(1); changed(); },
            .done = [this] { join(); }, .letters = UiKeySheet::Letters::Code, .most = 6});

    A computer's own keys type into it too. The player closes it with a tap above it, B when nothing is typed, or OK (a field that `stays`: only OK);
    it closes itself once the screen is gone. The screen isn't told: isOpen(), and a tap on its field opens it again.

    Threads: all of it, and what it calls, under the shell's lock.
*/
#ifndef UIKEYSHEET_H
#define UIKEYSHEET_H

#include <functional>
#include <optional>
#include <vector>

#include <QRect>
#include <QString>

#include "AppScreen.h"
#include "OverlayClock.h"
#include "UiPage.h"

class UiKeySheet : public AppScreen
{
public:
    // Name: begins with a capital, then small ones; only the signs the game's names have, with its pictures on a page of
    //       their own, typed as the game's codes (GameData::Glyph shows them). Words: small ones, any sign.
    // Code: only capitals, no Shift. Address: opens on the digits, small letters. Those two are never in a video
    enum class Letters { Name, Words, Code, Address };

    // Each function may close the sheet, or open it for the next field. A page that is itself typing() ends or pauses that
    // before it opens the sheet: the window knows only that some text is typed into, not which (Window.cpp, keyWasTyped)
    struct Field
    {
        std::function<QString()> text;                 // what is typed now
        std::function<void(const QString&)> type;      // one key's sign
        std::function<void()> erase;                   // its last sign
        std::function<void()> done;                    // OK, and the sheet goes; none: no OK key
        std::function<bool(QChar)> may;                // the signs it can take; none: all of them
        Letters letters = Letters::Words;
        int most = 0;                                  // how many it can have; 0: any number
        bool priv = false;                             // the player's alone: not in a video
        QString label;                                 // not empty: a band over the keys with this and the text, for a screen whose own field the sheet covers
        bool stays = false;                            // only OK, or the screen, closes it: for a screen that is there for nothing but typing
        std::optional<bool> rosa = {};                 // whose colours; none: the save's player's (a new game's name comes before its save)

        bool takes(QChar sign, const QString& now) const;   // it can have this sign, with `now` in it
    };

    explicit UiKeySheet(AppShellHost& host) : host(host) {}

    bool wanted() const;                               // the player types with this here, not on a computer's keys
    // still: the screen that asks is up, asked every frame; when it isn't, the sheet goes and calls nothing of its again
    void open(const RomArt& art, std::function<bool()> still, Field field);
    void close();
    bool isOpen() const { return up; }

    // --- AppScreen ---
    const char* name() const override { return "key_sheet"; }
    bool visible() const override { return art && (up || slide.moving(host.clock().nowMs())); }
    bool takesEveryTap() const override { return up; }
    bool hidesControls(const AppView&) const override { return visible(); }
    melonDS::u32 version() const override { return ver; }
    bool animating() override { return art && slide.moving(host.clock().nowMs()); }
    void frame(const AppFrame&) override { if (up && !still()) close(); }
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    void paint(QPainter& p, const AppView& v) override;
    void saveHits() override { savedTargets = targets; }
    void restoreHits() override { targets = savedTargets; }
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool typing() const override { return up; }
    bool privateToPlayer() const override { return field.priv || field.letters == Letters::Code || field.letters == Letters::Address; }
    bool key(int qtKey, const QString& text) override;
    QJsonObject state() const override;

private:
    enum Pages { Alphabet, Signs, Pictures };          // Pictures: a name's
    struct Key
    {
        enum What { Sign, Space, Shift, Page, Erase, Ok } what = Sign;
        QString label;                                 // what is on it; a Sign: what it types
        int row = 0;
        QRect at;                                      // grid pixels, from the keys' top left
        int page = Alphabet;                           // a Page: the one it shows
        bool can = true;                               // the field takes it now
    };
    std::vector<Key> keys() const;
    bool takes(QChar sign) const { return field.takes(sign, field.text()); }
    static QString nameOf(const Key& k);               // its target's
    void use(const Key& k);
    void use(Key::What what);                          // the first such key, if there is one
    void type(QChar sign);
    void erase();
    bool startsName() const { return field.letters == Letters::Name && field.text().isEmpty(); }
    void move(int dx, int dy);
    const Key* picked(const std::vector<Key>& all) const;
    void drawKey(UiPainter& ui, const Key& k, QPoint from, bool lit, bool rosa) const;
    void changed() { ver++; host.redraw(); }

    AppShellHost& host;
    const RomArt* art = nullptr;
    std::function<bool()> still;
    Field field;                                       // its functions only while it is up
    bool up = false, capitals = false;
    bool leaving = false;                              // closed, and a button is still held: it isn't the page's
    int shown = Alphabet;                              // the page of keys
    struct { QString text; std::vector<Key> keys; } last;   // as last painted: what it goes down with
    bool pad = false;                                  // a controller moves on it: its key is lit
    QPoint pickedAt;                                   // ... that key's middle
    int heldFor = 0;                                   // frames a direction, or B, has been held
    OverlayClock::Ramp slide;                          // 0 down, 1 up
    UiTargets targets, savedTargets;
    QRectF covered;                                    // the window under the sheet, as last painted (window units)
    melonDS::u32 ver = 0;
};

#endif
