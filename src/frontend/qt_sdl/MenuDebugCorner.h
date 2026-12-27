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
    A row closes the X menu, then the shell does it (MenuHost::openDuotonePage: ShellPage::SendBug,
    DebugReport, BattleLog; AppShell::menuActivate, once the game is back on the map).

    The button opens nothing until the X menu has slid in (arrived()): a row picked while the game's
    own menu is still opening left its page waiting for a later close.

    MenuXMenu owns one and hands it its paint, taps, controller and keys first. A tap comes by name, the
    same in both looks: "corner.button", "corner.card" (the open menu, between its rows), "corner.<key>" of a
    row. While the Debug menu is open it takes every one of them (a tap outside it closes it, not the X menu).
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
#include "MenuXMenuLook.h"

class MenuDebugCorner
{
public:
    static constexpr int RowCount = 3;   // Send a bug report, Save debug report, Save battle log

    void reset();   // the X menu opened: the Debug menu shut, its focus on the first row
    bool isOpen() const { return open; }

    // the button (and the Debug menu when open) over the X menu; `slide` = the X menu's slide-in
    // (0..1: the corner fades in with it); `keep` false = another size's picture (rects not kept). Today's look
    void paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, qreal slide, bool keep);
    QString at(QPointF pt) const;   // ... and what of it lies there, by name; empty: nothing
    // the new look draws the corner itself (MenuXMenuLook.h): what to show
    std::vector<XMenuView::CornerRow> rowsShown() const;
    int picked() const { return open && padShown ? focus : -1; }
    void arrived(bool in) { ready = in; }   // each frame: has the X menu slid in
    // what was tapped, by name: true = the corner's (the button, or anything while the Debug menu is open)
    bool tap(MenuHost& host, const QString& name);
    // the controller: true = taken (Select, or anything while the Debug menu is open)
    bool pad(MenuHost& host, const MenuPad& p);
    // a key: true = taken (Esc while the Debug menu is open)
    bool key(int qtKey);

    // control port menu_state's "debug": button, open, focus, card, rows [{key, label, rect}] (card and
    // rows: where the Debug menu is drawn when open; today's look gives them open or not). drawn: the new look's
    // targets while it is on
    QJsonObject state(const UiTargets* drawn) const;
    // menu_act {"act": "debug", "open": true | false} or {"act": "debug", "pick": "send" | "save" | "log"}
    QString act(MenuHost& host, const QJsonObject& a);

private:
    void pick(MenuHost& host, int row);

    bool open = false;
    int focus = 0;
    bool padShown = false;   // the focus ring: after the controller opened the menu or moved in it
    bool ready = false;      // the X menu has slid in: the button may open the menu
    QRectF button, card, rows[RowCount];   // where today's look drew them (window pixels; card / rows: when open)
};

#endif
