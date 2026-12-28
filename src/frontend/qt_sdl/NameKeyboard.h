/*
    Duotone name keyboard for melonDS (GPL-3.0, same as melonDS).

    Our own keys for the game's name screens (the player's name, Hugh's, a Pokemon's nickname),
    in the Duotone look (docs/EMULATOR_OVERLAYS.md "Name keyboard", docs/MENUS.md "The caught
    screen"). TextUI owns the name screen (it reads the game's name back and paints the name card)
    and keeps one NameKeyboard: it hands this the controller's buttons, taps on the keys and PC
    keys typed, and paints the keys where the card (or the caught screen) wants them. What is
    typed queues here as the game's codes; tapGame turns it into taps on the game's own
    bottom-screen keyboard (its page switched first).

    Two layouts, by the device: a PC's full keys (11 units across, QWERTY letters with digits on
    top, a symbols page with the game's pictures, Shift / page / Space / Delete / OK) and a phone's
    flat keys (Android or IRON_PHONE_LAYOUT: TouchControls::PhoneLayout; Playwright's mock-up
    PhoneName: ten across, A-J / K-T / U-Z, then abc|ABC / 1?! / Space / Delete; the symbols and
    pictures on pages of their own; no OK: the screen's Done is beside them). A phone types names
    on these keys only (no phone keyboard).

    Threads: every call is made with TextUI's mutex held (TextUI locks it). `version` is TextUI's
    stateVersion: a change here repaints the overlay.
*/

#ifndef NAMEKEYBOARD_H
#define NAMEKEYBOARD_H

#include <deque>
#include <utility>
#include <vector>

#include <QPainter>
#include <QRectF>
#include <QString>

#include "types.h"

class NameKeyboard
{
public:
    explicit NameKeyboard(melonDS::u32& version);   // the device's keys (flat on a phone: TouchControls::PhoneLayout)

    // a key's tap area (window coordinates) and code, as last painted
    using Rects = std::vector<std::pair<QRectF, int>>;
    // tests (control port state): the page, the controller's key and whether its highlight shows,
    // the phone's flat keys, and each key as last painted
    struct Info { int page = 0, sel = 0; bool pad = false, flat = false; Rects keys; };

    // A new name screen: capitals first, no controller highlight, and no taps for a moment (it
    // is found while still fading in)
    void reset();

    // typing (GUI thread): a PC keyboard's key, or a phone's hardware keyboard's (text = what it
    // types; true = used); the name card's Delete / Done
    bool typeKey(const QString& text, int qtKey);
    void typeDelete() { typed.push_back(Delete); }
    void typeOK() { typed.push_back(OK); }
    // emulator thread: what was typed -> taps on the game's keyboard (gamePage = the page it
    // shows; -1 = no name screen work found)
    void tapGame(int gamePage, std::deque<std::pair<int, int>>& taps);
    bool waits() const { return !typed.empty(); }   // something typed is still to become a tap

    // the controller (emulator thread): takes the buttons it uses while the name screen is up
    void pad(melonDS::u32& mask, bool nameUp, int nameLen);
    // tests (control port naming_pad): buttons pressed as the controller would (3 frames, 3 up)
    void padTest(melonDS::u32 buttons) { tests.push_back(buttons); }

    // the controller's key put on OK (the flat keys: the first key), its highlight shown or not
    void focusOK(bool padShown);
    bool padShown() const { return padOn; }
    bool flat() const { return isFlat; }   // the phone's flat keys (else a PC's full ones)

    // painting (painting thread) in `area`: a PC's keys on a DuoCard of their own, a phone's
    // flat ones on the caller's card (PhoneNameCard's keys rect: 194 design pixels tall).
    // cardAlpha: the PC keys' card's opacity (0-255; see-through over Juniper's dream: TextUI)
    void paint(QPainter& p, QRectF area, int cardAlpha = 235);
    void clearRects() { rects.clear(); }
    void shiftRects(QPointF by);
    void restoreRects(const Rects& keys) { rects = keys; }
    QRectF bounds() const;   // all the keys as last painted (empty: none)

    // touch: a key is pressed in when touched and types when lifted on a key (sliding types the
    // one lifted on). touchDown: true = a key was touched; touchMove / touchUp: false = no key
    // is being touched (the caller's own)
    bool touchDown(int x, int y);
    bool touchMove(int x, int y);
    bool touchUp(int x, int y, int nameLen);

    Info info() const { return {page, sel, padOn, isFlat, rects}; }

private:
    // One key: row, x from / to (units), code: >= 0 a character, else Delete / OK / Shift,
    // Page - p = show page p. Characters go into `typed` as a PC keyboard's do.
    struct Cell { int row; qreal x0, x1; int code; };
    static constexpr int Delete = -1, OK = -2, Shift = -4, Page = -10;
    std::vector<Cell> layout(int pg) const;
    int rows() const { return isFlat ? 4 : 5; }   // layout's rows (the last = the function keys)
    int find(const std::vector<Cell>& cells, int row, qreal x) const;   // the cell in `row` nearest x
    void press(int code, int nameLen);
    void paintFull(QPainter& p, QRectF area, int cardAlpha);
    void paintFlat(QPainter& p, QRectF area);

    melonDS::u32& version;
    const bool isFlat;                             // the phone's flat keys (else a PC's full ones)
    int page = 0;                                  // the page shown: 0 ABC, 1 abc, 2 symbols, 3 pictures (the flat keys only)
    int sel = 0;                                   // the controller's key (index into layout(page))
    int letters = 0;                               // the letter page to go back to from the symbols (0 ABC, 1 abc)
    bool padOn = false;                            // the controller was used on this screen: its highlight shows
    melonDS::u32 held = 0;
    int holdFrames = 0;
    std::deque<melonDS::u32> tests;                // padTest's presses still to make
    int testTimer = 0;
    struct { bool on = false; int code = 0; } touch;   // a finger on a key: acted on when lifted
    Rects rects;                                   // painting thread: our keys (window coordinates), code
    std::deque<int> typed;                         // GUI -> emulator: characters, Delete, OK
    int settle = 0;                                // tapGame: frames this name screen has been up (taps wait for it)
    int pageTries = 0, pageWait = 0;               // tapGame: the game's page switch being waited for (per keyboard; were function statics)
};

#endif
