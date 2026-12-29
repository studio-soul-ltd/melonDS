/*
    Duotone: the red "!" and its menu (GPL-3.0, same as melonDS). docs/MENUS.md "The Debug corner".

    What the button does, the same wherever it stands: over the X menu (MenuDebugCorner.h) and in battles
    (BattleBugButton.h). It opens a small menu:
      - Send a bug report: today's debug report, then the report page with a box for what went wrong
        (ReportPage, kind ReportKind::Bug); Send uploads it to us (ReportSender);
      - Save debug report: the debug report, kept on the device (as F11);
      - Save battle log: the last battle's log.
    AppShell::menuActivate does each (Report::page is its number).

    This class only knows what is open and picked. Its owner hands it the taps, the controller and the keys,
    does what a picked row says and closes it (shut) where that is right: a report closes the menu, a checkbox
    the owner added (extra) doesn't.

    A tap comes by name (BugCornerLook.h). An open menu takes every tap, and every button: a tap outside it
    closes it. Controller: Select opens and closes it; in it the D-pad moves, A picks, B closes. Keys: Esc closes.
*/
#ifndef BUGCORNER_H
#define BUGCORNER_H

#include <functional>
#include <optional>
#include <vector>

#include <QJsonObject>
#include <QRectF>

#include "BugCornerLook.h"
#include "MenuPad.h"

class BugCorner
{
public:
    struct Report { const char* key; const char* label; const char* sub; int page; };   // page: ShellPage's
    static const std::vector<Report>& Reports();

    // taken: it was the corner's. row: the row that was picked, -1 none; the first ones are Reports()
    struct Did { bool taken = false; int row = -1; };

    BugCorner();                                       // its rows: the reports
    void extra(const std::optional<BugCornerView::Row>& row);   // ... and one of the owner's after them, or none

    bool isOpen() const { return open; }
    int picked() const { return open && padShown ? focus : -1; }
    void setOpen(bool on, bool byPad = false);         // opened: the focus on the first row
    void shut() { open = false; }
    BugCornerView view() const;                        // what to draw (the words are the owner's)

    // canOpen false: the button takes the press and stays shut
    Did tap(const QString& name, bool canOpen = true);
    Did pad(const MenuPad& p, bool canOpen = true);
    bool key(int qtKey);

    // the control port: open, focus, pad_shown, button, card, rows [{key, label, rect, check, on}]
    QJsonObject state(const std::function<QRectF(const QString& name)>& where) const;
    // {"open": true | false} or {"pick": "send" | "save" | "log"}; taken false: neither
    Did act(const QJsonObject& a);

private:
    int rowOf(const QString& name) const;              // of "corner.<key>"; -1: none
    std::vector<BugCornerView::Row> rows;
    bool open = false;
    int focus = 0;
    bool padShown = false;                             // the focus is seen: the controller opened the menu or moved in it
};

#endif
