/*
    Duotone: the debug report's note by the round button (GPL-3.0, same as melonDS).
    docs/DEBUGGING.md (debug reports), docs/MENUS.md "App screens in the shell".

    "Report saved" (or "Couldn't save the report", "Saved N frames", "Video saved (n s)", ...) in a
    green / red pill left of the round menu button for a few seconds: after F11, Settings -> More ->
    Debug report, the round button's Debug report in battle, F9 / F10 and frame captures.

    An App screen (Refactor 6, branch 2): its own file and state on the menu screens' interface,
    owned by the App shell (BattlePanel), which saves the report itself (IronDebug::Report) and
    tells this note what to say (show()), and where the round button is (setButton()) before
    painting it. Threads: any, with the shell's mutex held.
*/
#ifndef REPORTNOTE_H
#define REPORTNOTE_H

#include <QRect>
#include <QString>

#include "MenuScreens.h"

class ReportNote : public MenuScreen
{
public:
    // the note for `ms` milliseconds (ok: green, else red)
    void show(const QString& text, bool ok, int ms);
    bool up() const { return until != 0; }
    // every frame: true = the note's time ran out just now (it goes)
    bool expire();
    // the round button the note sits left of (window pixels; it may be empty: the note stays put)
    void setButton(const QRect& r, int d) { button = r; buttonD = d; }

    bool read(const MenuReader&) override { return up(); }
    void pad(MenuHost&, const MenuPad&) override {}
    void paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool keep) override;
    void lift(MenuHost&, QPointF, QPointF) override {}
    // control port state.report_note: up, ok, text
    QJsonObject state() const override;
    QString act(MenuHost& host, const QJsonObject& args) override;

private:
    qint64 until = 0;   // ms since epoch; 0 = no note
    bool ok = false;
    QString text;
    QRect button;
    int buttonD = 0;
};

#endif
