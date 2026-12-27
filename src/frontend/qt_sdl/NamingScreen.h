/*
    Duotone: the game's name screens in the new look (GPL-3.0, same as melonDS): the player's name, Hugh's, a
    Pokemon's nickname. Duotone docs/UI_LOOK_BUILD.md.

    TextUI reads the name screen and types into it, in both looks; this shows it. On a computer the page has all the
    keys (UiNamePage.h). On a phone, and as soon as a controller is used, the keyboard that slides up has them
    (UiKeySheet.h), under the same band. Not the caught screen's nickname: that page is its own.

    TextBoxScreen has one and asks it first: while on() the taps, keys and buttons are its.

    Threads: all of it under the shell's lock. TextUI calls paint() with its own lock held as well, so paint() asks
    TextUI nothing.
*/
#ifndef NAMINGSCREEN_H
#define NAMINGSCREEN_H

#include <QImage>
#include <QJsonObject>
#include <QPainter>

#include "AppScreen.h"
#include "TextUI.h"
#include "UiNamePage.h"

class NamingScreen
{
public:
    NamingScreen(AppShellHost& host, TextUI& text) : host(host), text(text) {}

    void frame(const AppFrame& f);                     // once a frame: which look, which keys, whose picture
    bool on() const { return art && gone == 0; }       // a name screen is up, in the new look

    void willPaint(const AppView& v) { view = v; }     // TextBoxScreen's paint, before TextUI's
    void press(QPoint at);
    void drag(QPoint at);
    void release(QPoint at, bool lost);
    bool key(int qtKey, const QString& typed);
    void buttons(melonDS::u32& mask, const AppButtons& b);
    QJsonObject state() const;

private:
    static constexpr int Gap = 30;                     // frames without it that aren't its end yet (one missed while reading)
    static constexpr int Again = 120;                  // ... after OK until the keyboard comes again, when the game didn't take the name
    static constexpr int Unheard = 240;                // ... until the game has typed what we sent; then what it shows counts

    void begin(const AppFrame& f, const TextUI::NamingShown& now);
    void sheetUpOrDown();
    void paint(QPainter& p, int winW, int winH, const TextUI::NamingShown& now);
    UiNamePage::Field field();
    QString typed();                                   // the name with what is still on its way into the game
    void send(const QString& after);

    AppShellHost& host;
    TextUI& text;
    UiNamePage page;
    const RomArt* art = nullptr;                       // the new look's parts; null: today's look
    AppView view;                                      // of the paint that runs
    QImage who;                                        // who is named, as they stand on the map; a Pokemon's icon
    bool rosa = false;                                 // the player's colours
    int gone = Gap + 1;                                // frames since the name screen was last read
    bool slides = false, opened = false;               // the sheet has the keys; we opened it
    int closedFor = Again;                             // frames since it was last up
    struct { QString name; int frames = Unheard; } sent;   // what the name will be, and for how long we have waited
};

#endif
