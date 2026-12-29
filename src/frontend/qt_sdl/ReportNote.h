/*
    Duotone: the debug report's note by the round button (GPL-3.0, same as melonDS).
    docs/DEBUGGING.md (debug reports), docs/MENUS.md "App screens in the shell".

    "Report saved" (or "Couldn't save the report", "Saved N frames", "Video saved (n s)", ...) in a
    green / red pill beside the round menu button for a few seconds: after F11, Settings -> More ->
    Debug report, the round button's Debug report in battle, F9 / F10 and frame captures.

    An App screen (AppScreen.h; Refactor 6b step 6, entry 14 of the shell's list, AppShell::screens),
    draw only, owned by the App shell, which saves the report itself (IronDebug::Report) and
    tells this note what to say (show()). It sits beside the round button (RoundMenu, entry 15,
    just in front of it), left of it, or right of it when the button is in the window's left half.
    It reads the button's rect when it paints: the round menu lays itself out first (AppScreen::layout), and this note is drawn before the button (design F2: they don't
    touch). Threads: any, with the shell's mutex held.
*/
#ifndef REPORTNOTE_H
#define REPORTNOTE_H

#include <QRect>
#include <QString>

#include "AppScreen.h"

class RoundMenu;

class ReportNote : public AppScreen
{
public:
    ReportNote(AppShellHost& host, const RoundMenu& round) : host(host), round(round) {}
    const char* name() const override { return "report_note"; }
    // the note for `ms` milliseconds (ok: green, else red)
    void show(const QString& text, bool ok, int ms);
    bool up() const { return until != 0; }
    // every frame (just after the battle's read, AppShell::frameAfterRead): the note's time ran
    // out just now: it goes (redrawn once to take it away: nothing else would, the rule at
    // AppShell::pictureChanges)
    void frame(const AppFrame& f) override;

    bool visible() const override;   // up, where the round button shows (it is drawn by it)
    // the tools' note to the person at the keyboard ("Recording video: F9 again to stop" for the
    // first 2.5 s of every F9 video, "Report saved"): the player's alone (AppAudience), never in a video
    bool privateToPlayer() const override { return true; }
    // the pill beside the round button (it keeps no tap areas: draw only)
    void paint(QPainter& p, const AppView& v) override;
    // control port state.report_note: up, ok, text, rect (where the window last drew it; no width: not yet)
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    qint64 until = 0;   // ms since epoch; 0 = no note
    bool ok = false;
    QString text;
    QRect drawn;        // in the window's last paint of it (tests: whole, and clear of the button)
    AppShellHost& host;
    const RoundMenu& round;   // the round button the note sits beside (its rect may be empty: the note stays put)
};

#endif
