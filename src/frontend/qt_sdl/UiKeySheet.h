/*
    Duotone: the keyboard that slides up from below (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md.

    One for every screen in the new look that wants something typed where the player has no keyboard at
    hand: a phone, and a computer played with a controller. It is a screen of the shell's own list, in front
    of the pages, so while it is up it gets every tap and button. The screen below says what it
    wants (a Field), and hears each key; what has been typed stays the screen's.

        if (host.keySheet().wanted()) host.keySheet().open(art, {.text = [this] { return code; },
            .type = [this](const QString& s) { code += s; changed(); }, .erase = [this] { code.chop(1); changed(); },
            .done = [this] { join(); }, .letters = UiKeySheet::Letters::Code});

    A computer's own keys type into it too. The player closes it with a tap above it, B when nothing is
    typed, or OK; a screen that closes while it is up must close() it.

    Threads: all of it, and what it calls, under the shell's lock.
*/
#ifndef UIKEYSHEET_H
#define UIKEYSHEET_H

#include <functional>
#include <vector>

#include <QRect>
#include <QString>

#include "AppScreen.h"
#include "OverlayClock.h"
#include "UiPage.h"

class UiKeySheet : public AppScreen
{
public:
    // Name: begins with a capital, then small ones. Words: small ones. Code: only capitals, no Shift
    enum class Letters { Name, Words, Code };

    struct Field
    {
        std::function<QString()> text;                 // what is typed now
        std::function<void(const QString&)> type;      // one key's sign
        std::function<void()> erase;                   // its last sign
        std::function<void()> done;                    // OK, and the sheet goes; none: no OK key
        std::function<bool(QChar)> may;                // the signs it can take; none: all of them
        Letters letters = Letters::Words;
        QString label;                                 // not empty: a band over the keys with this and the text, for a screen whose own field the sheet covers
    };

    explicit UiKeySheet(AppShellHost& host) : host(host) {}

    bool wanted() const;                               // the player types with this here, not on a computer's keys
    void open(const RomArt& art, Field field);
    void close();
    bool isOpen() const { return up; }

    // --- AppScreen ---
    const char* name() const override { return "key_sheet"; }
    bool visible() const override { return art && (up || slide.value(host.clock().nowMs()) > 0); }
    bool takesEveryTap() const override { return up; }
    bool hidesControls(const AppView&) const override { return visible(); }
    melonDS::u32 version() const override { return ver; }
    bool animating() override { return art && slide.value(host.clock().nowMs()) != slide.target(); }
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    void paint(QPainter& p, const AppView& v) override;
    void saveHits() override { savedTargets = targets; }
    void restoreHits() override { targets = savedTargets; }
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool typing() const override { return up; }
    bool privateToPlayer() const override { return field.letters == Letters::Code; }   // (a room's code: not in a video)
    bool key(int qtKey, const QString& text) override;
    QJsonObject state() const override;

private:
    struct Key
    {
        enum What { Sign, Shift, Page, Space, Erase, Ok } what = Sign;
        QString label;                                 // what is on it; a Sign: what it types
        int row = 0;
        QRect at;                                      // grid pixels, from the keys' top left
    };
    std::vector<Key> keys() const;
    bool can(const Key& k) const { return k.what != Key::Sign || !field.may || field.may(k.label[0]); }
    static QString nameOf(const Key& k);               // its target's
    void use(const Key& k);
    void type(const QString& sign);
    void move(int dx, int dy);
    const Key* picked(const std::vector<Key>& all) const;
    void drawKey(UiPainter& ui, const Key& k, QPoint from, bool lit, bool rosa) const;
    void changed() { ver++; host.redraw(); }

    AppShellHost& host;
    const RomArt* art = nullptr;
    Field field;
    bool up = false, capitals = false, signs = false;
    bool pad = false;                                  // a controller moves on it: its key is lit
    QPoint pickedAt;                                   // ... that key's middle
    QString pressed;                                   // the target under a finger
    int heldFor = 0;                                   // frames a direction has been held
    OverlayClock::Ramp slide;                          // 0 down, 1 up
    UiTargets targets, savedTargets;
    QRectF covered;                                    // the window under the sheet, as last painted (window units)
    melonDS::u32 ver = 0;
};

#endif
