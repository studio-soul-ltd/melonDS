/*
    Duotone: the debug report's note by the round button (GPL-3.0, same as melonDS).
    docs/DEBUGGING.md (debug reports), docs/MENUS.md "App screens in the shell".

    "Report saved" (or "Couldn't save the report", "Saved N frames", "Video saved (n s)", ...) in a
    green / red pill left of the round menu button for a few seconds: after F11, Settings -> More ->
    Debug report, the round button's Debug report in battle, F9 / F10 and frame captures.

    An App screen (AppScreen.h; Refactor 6b step 6, entry 14 of the shell's list, AppShell::screens),
    draw only, owned by the App shell, which saves the report itself (IronDebug::Report) and
    tells this note what to say (show()), and where the round button is (setButton()) before
    painting it: it is painted between the round button and the open round menu (AppShell::paintMenu).
    Threads: any, with the shell's mutex held.
*/
#ifndef REPORTNOTE_H
#define REPORTNOTE_H

#include <QRect>
#include <QString>

#include "AppScreen.h"

class ReportNote : public AppScreen
{
public:
    const char* name() const override { return "report_note"; }
    // the note for `ms` milliseconds (ok: green, else red)
    void show(const QString& text, bool ok, int ms);
    bool up() const { return until != 0; }
    // every frame: true = the note's time ran out just now (it goes)
    bool expire();
    // the round button the note sits left of (window pixels; it may be empty: the note stays put)
    void setButton(const QRect& r, int d) { button = r; buttonD = d; }

    bool visible() const override { return up(); }
    // the pill left of the round button (it keeps no tap areas: draw only)
    void paint(QPainter& p, const AppView& v) override;
    // control port state.report_note: up, ok, text
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    qint64 until = 0;   // ms since epoch; 0 = no note
    bool ok = false;
    QString text;
    QRect button;
    int buttonD = 0;
};

#endif
