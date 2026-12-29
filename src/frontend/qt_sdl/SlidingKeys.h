/*
    Duotone: the keys of the keyboard that slides up from below (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md, "Typing".

    All of it but whose it is: the keys, what each input does, the slide, the picture. It belongs to
      - the shell's one sheet, for every screen over the game (UiKeySheet.h: open that one there);
      - a page that is up before there is a shell (the save select), which has one of its own.
    The owner says what time it is, whether a controller is in use, and hears when it must be painted again (Owner).
    It passes on its input, and paints it last, over its page:

        SlidingKeys keys{{.now = [] { return ...; }, .pad = [this] { return onPad; }, .changed = [this] { update(); }}};
        keys.open(art, field);
        keys.press(at); keys.drag(at); keys.release(at, lost); keys.key(qtKey, text);   // true: it was for the keys
        keys.buttons(b);                                                                // once a frame
        if (keys.shows()) keys.paint(p, room, windowSize, rosa, keep);

    Threads: whatever its owner calls it on, one at a time; it calls the field's functions there.
*/
#ifndef SLIDINGKEYS_H
#define SLIDINGKEYS_H

#include <functional>
#include <optional>
#include <vector>

#include <QJsonObject>
#include <QPainter>
#include <QPoint>
#include <QRect>
#include <QSizeF>
#include <QString>

#include "OverlayClock.h"
#include "UiKeyCursor.h"
#include "UiPage.h"

class SlidingKeys
{
public:
    // Name: begins with a capital, then small ones; only the signs the game's names have, with its pictures on a page of
    //       their own, typed as the game's codes (GameData::Glyph shows them). Words: small ones, any sign.
    // Code: only capitals, no Shift. Address: opens on the digits, small letters. Those two are never in a video
    enum class Letters { Name, Words, Code, Address };

    // Something the player confirms by typing it: over the keys the words, a line for each of the field's `most` letters and
    // two answers. Whatever else the player closes the keys with (a tap above them, B with nothing typed, Back) is `keep`
    struct Question
    {
        std::function<UiLine()> words;
        QString keep, go;                              // what is on the answers
        std::function<bool()> ready;                   // `go` can be given now (OK gives it too)
        std::function<void(bool go)> answer;           // the player has; the keys are on their way down
    };

    // Each function may close the keys, or open them for the next field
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
        std::optional<UiRoom> over;                    // the room of the page below, as it was last painted: on a phone the keys are as large as that page
        bool stays = false;                            // only OK, or the screen, closes it: for a screen that is there for nothing but typing
        std::optional<bool> rosa = {};                 // whose colours; none: the save's player's (a new game's name comes before its save)
        std::optional<Question> asks = {};             // in the band's place
        QString empty = {};                            // what the OK key says while nothing is typed, where it does something else then ("KEEP NAME"); empty: "OK"

        bool takes(QChar sign, const QString& now) const;   // it can have this sign, with `now` in it
        bool full(const QString& now) const { return most && now.size() >= most; }   // no sign more: a controller's key goes to OK, as the game's does
        QString okLabel(const QString& now) const { return now.isEmpty() && !empty.isEmpty() ? empty : QString("OK"); }
    };

    struct Owner
    {
        std::function<qint64()> now;                   // ms, what the slide runs by
        std::function<bool()> pad;                     // a controller is in use
        std::function<void()> changed;                 // paint it again
    };

    explicit SlidingKeys(Owner owner) : owner(std::move(owner)) {}

    void open(const RomArt& art, Field field);
    void close();                                      // it slides down, and calls nothing of the field's again
    bool isOpen() const { return up; }
    bool shows() const { return art && (up || moves()); }
    qreal risen() const { return slide.value(owner.now()); }   // 0 down, 1 up
    bool moves() const { return art && slide.moving(owner.now()); }
    const Field& what() const { return field; }

    bool buttons(const AppButtons& b);
    bool press(QPoint at);
    void drag(QPoint at);
    void release(QPoint at, bool lost);
    bool key(int qtKey, const QString& text);          // a computer's own, a phone's Back

    // room: the page's below, or the window. keep: it is the window's own paint (UiPage)
    void paint(QPainter& p, const UiRoom& room, QSizeF window, bool rosa, bool keep);
    void saveHits() { savedTargets = targets; }        // (AppScreen's)
    void restoreHits() { targets = savedTargets; }
    QRectF rect(const QString& label) const { return targets.rect("keys." + label); }   // where a key is, as last painted
    QJsonObject state() const;

private:
    enum Pages { Alphabet, Signs, Pictures };          // Pictures: a name's
    struct Key
    {
        enum What { Sign, Space, Shift, Page, Erase, Ok, Keep, Go } what = Sign;   // Keep, Go: a question's answers, over the keys
        QString label;                                 // what is on it; a Sign: what it types
        QRect at;                                      // grid pixels, from the keys' top left
        int page = Alphabet;                           // a Page: the one it shows
        bool can = true;                               // the field takes it now
        bool answers() const { return what == Keep || what == Go; }
    };
    std::vector<Key> keys() const;
    bool takes(QChar sign) const { return field.takes(sign, field.text()); }
    static QString nameOf(const Key& k);               // its target's
    void use(const Key& k);
    void use(Key::What what);                          // the first such key, if there is one
    void type(QChar sign);
    void erase();
    void toOkWhenFull();                               // a controller's key
    void leave();                                      // the player closes it
    bool startsName() const { return field.letters == Letters::Name && field.text().isEmpty(); }
    const Key* picked(const std::vector<Key>& all) const;
    void drawQuestion(UiPainter& ui, int top, const UiLine& words, const QString& text, const std::vector<Key>& all, const Key* chosen) const;
    bool lit(const Key& k, const Key* chosen) const { return targets.pressed() == nameOf(k) || &k == chosen; }   // under the finger, or the controller's
    void drawKey(UiPainter& ui, const Key& k, QPoint from, bool lit, bool rosa) const;

    const Owner owner;
    const RomArt* art = nullptr;
    Field field;                                       // its functions only while it is up
    bool up = false, capitals = false;
    bool leaving = false;                              // closed, and a button is still held: it isn't the page's
    int shown = Alphabet;                              // the page of keys
    struct { QString text; UiLine words; std::vector<Key> keys; } last;   // as last painted: what it goes down with
    UiKeyCursor cursor;                                // a controller's key: it is lit
    OverlayClock::Ramp slide;                          // 0 down, 1 up
    UiTargets targets, savedTargets;
    QRectF covered;                                    // the window under the sheet, as last painted (window units)
};

#endif
