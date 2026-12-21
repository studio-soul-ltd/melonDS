/*
    Duotone: the X menu's Debug corner (GPL-3.0, same as melonDS). docs/MENUS.md "The Debug corner".

    The lead's design (2026-12-21, card w1vdw3mj): while the X menu is up, a black / red "!" app
    icon (MenuIcons::DebugIcon, on the same rounded tile as the menu's icons) sits at the screen's
    top left, apart from the menu (not one of its rows). Pressing it opens a small Debug menu under
    it, in the menu's look:
      - Send a bug report: today's debug report, then the report page with a box for what went
        wrong (ReportPage, kind ReportKind::Bug); Send uploads it to us (ReportSender);
      - Save debug report: the debug report, kept on the device (as F11);
      - Save battle log: the last battle's log.
    A row closes the X menu, then the shell does it (MenuHost::openDuotonePage with the pages
    below: AppShell::menuActivate, once the game is back on the map).

    MenuXMenu owns one and hands it its paint, taps, controller and keys first: while the Debug
    menu is open it takes every one of them (a tap outside it closes it, not the X menu).
    Controller: Select opens / closes it; in it the D-pad moves, A picks, B closes. Keys: Esc
    closes it.

    Not drawn in a video's paint (Canvas::viewers): a tool for the player, like the report note.
    Threads: as the X menu's (paint / lift on the GUI thread, pad on the emulator thread, the
    framework's mutex held).
*/
#ifndef MENUDEBUGCORNER_H
#define MENUDEBUGCORNER_H

#include <QJsonObject>
#include <QPainter>
#include <QRectF>

#include "MenuScreens.h"

class MenuDebugCorner
{
public:
    // The shell's pages for the three rows (AppShell::menuActivate; past MenuOptionsBridge's 100)
    static constexpr int PageSendBug = 101, PageSaveReport = 102, PageBattleLog = 103;

    void reset();   // the X menu opened: the Debug menu shut, its focus on the first row
    bool isOpen() const { return open; }

    // the button (and the Debug menu when open) over the X menu; `slide` = the X menu's slide-in
    // (0..1: the corner fades in with it); `keep` false = another size's picture (rects not kept)
    void paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, qreal slide, bool keep);
    // a tap pressed at `from` and lifted at `to`: true = the corner's (the button, or anything
    // while the Debug menu is open)
    bool lift(MenuHost& host, QPointF from, QPointF to);
    // the controller: true = taken (Select, or anything while the Debug menu is open)
    bool pad(MenuHost& host, const MenuPad& p);
    // a key: true = taken (Esc while the Debug menu is open)
    bool key(int qtKey);

    // control port menu_state's "debug": button, open, focus, card, rows [{key, label, rect}] (card and
    // rows: where the Debug menu is drawn when open, given open or not)
    QJsonObject state() const;
    // menu_act {"act": "debug", "open": true | false} or {"act": "debug", "pick": "send" | "save" | "log"}
    QString act(MenuHost& host, const QJsonObject& a);

private:
    void pick(MenuHost& host, int row);

    bool open = false;
    int focus = 0;
    bool padShown = false;   // the focus ring: after the controller opened the menu or moved in it
    QRectF button, card, rows[3];   // where they are drawn (window pixels; card / rows: when open)
};

#endif
