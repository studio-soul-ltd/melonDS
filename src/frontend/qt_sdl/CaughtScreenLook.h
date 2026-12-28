/*
    Duotone: the caught screen in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md and
    docs/MENUS.md "The caught screen".

    CaughtScreen drives the game, keeps the Pokemon and the three steps, in both looks. This shows the steps and takes
    the input while on(): the caught page (CaughtLook.h), its details on the Summary's page (SummaryLook.h) and the
    nickname on the shared page of keys (UiNamePage.h; on a phone UiKeySheet.h).

    Threads: as CaughtScreen, all of it under the shell's lock.
*/
#ifndef CAUGHTSCREENLOOK_H
#define CAUGHTSCREENLOOK_H

#include <optional>

#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QPoint>
#include <QRectF>
#include <QString>

#include "AppScreen.h"
#include "CaughtLook.h"
#include "CaughtScreen.h"
#include "PageScroll.h"
#include "SummaryLook.h"
#include "UiNamePage.h"
#include "UiPage.h"
#include "UiScroll.h"

class CaughtScreen::NewLook
{
public:
    NewLook(CaughtScreen& caught, AppShellHost& host, TextUI& text) : caught(caught), host(host), text(text) {}

    // Told by the CaughtScreen
    void begin();                                      // another Pokemon
    void stepped();                                    // another step
    void nameScreenUp();                               // the game's: what was typed before is on its way into it
    void frame();                                      // once a frame while shown: which look, a phone's keyboard

    bool on() const { return art; }

    bool paint(QPainter& p, const AppView& v);         // false: today's look paints it
    void press(QPoint at);
    void drag(QPoint at);
    void release(QPoint at, bool lost);
    void key(int qtKey, const QString& typed);
    void buttons(melonDS::u32 pressed, melonDS::u32 held);
    bool scrollStick(float y);
    void addTo(QJsonObject& state) const;

private:
    static constexpr int Again = 120;                  // frames after OK until the keyboard comes again, when the game didn't take the name
    static constexpr int Unheard = 240;                // ... until the game has typed what we sent; then what it shows counts

    void choose();
    bool asks() const { return caught.phase != Finishing && caught.ask == Ask::None; }   // the player may still do something
    bool takesName() const { return caught.phase == Naming && caught.step == Step::Name && asks(); }

    CaughtLook::View caughtView() const;
    SummaryView summaryView();
    void paintCaught(QPainter& p, const AppView& v, const RomArt& parts);
    void paintDetails(QPainter& p, const AppView& v, const RomArt& parts);
    void paintName(QPainter& p, const AppView& v, const RomArt& parts);
    MonFigure figure() const;

    void tapped(const QString& name);
    void caughtButtons(melonDS::u32 pressed);
    void detailButtons(melonDS::u32 pressed);
    void turnTab(int by);
    void showTab(int tab);
    QPointF felt(QPointF at) const;

    UiNamePage::Field field();
    QString typed() const;                             // the name with what is still on its way into the game
    void send(const QString& after) { sent = {after, 0}; }
    void keepName() { caught.finish(text, Ask::Keep); }

    CaughtScreen& caught;
    AppShellHost& host;
    TextUI& text;

    const RomArt* art = nullptr;                       // the new look's parts; null: today's look
    bool upright = false;                              // the window's last paint: an upright one keeps today's look
    bool rosa = false;                                 // the player's colours
    UiTargets targets;                                 // the caught page's and the details'

    // The caught page's pictures, the same ones for every paint
    QImage icon, foot;
    std::vector<QImage> types;

    // The details
    std::optional<SummaryView> summary;                // all but what changes from paint to paint
    int moveFocus = 0;
    PageScroll scroll;
    UiScroll scrollSign;
    QRectF scrollView;

    // The nickname
    UiNamePage page;
    int closedFor = Again;                             // frames since the sheet was last up
    QString heard;                                     // the name on the game's own screen
    struct { QString name; int frames = Unheard; } sent;   // what it will be, and for how long we have waited
};

#endif
