/*
    Duotone crash reports: the "Something went wrong" screen (Duotone docs/CRASH_REPORTS.md).

    A full-window page over the main window (a QWidget like FirstStart: it works before a game
    runs and on the phone), in the Duotone look (Duo colours, a DuoCard, GameButtons, DuoHighlight
    on the focused button), landscape. It shows:
      - what happened, in one plain line (CrashGuard::Describe);
      - "What were you doing?": a text box (optional; a bug report isn't sent without a note: Send then says so
        over the box, ReportKind::NoteNeeded);
      - what the report holds, and the line "Send uploads this report to the Duotone developer.";
      - Send and Don't send. Nothing uploads without Send.
    Send makes the .duoreport (DuoReport::Make) and uploads it (ReportSender); then "Sent. Thank
    you!" and Close, or why it failed with the fallbacks: Share (Android) / Show the file (PC) and
    Close. A report is never lost: the file stays in its folder either way, and when Share / Show
    the file can't open, the page says where the file is.

    Shown only through ReportOffers (below), from three places (main.cpp): at start, for the last
    run's death (before the save screen; the game boots when it closes); over a running game
    whose game crashed or froze (CrashGuard::Offer: the emulator pauses, the game's view is
    hidden, Close goes back); and for a bug report the player asked to send (CrashGuard::Show,
    from the X menu's Debug corner or the "!" in battles: the kind ReportKind::Bug, whose title and
    question are its own: "Send a bug report", "What went wrong?"). A device sends at most
    ReportSender::PerHour an hour: past it Send fails with the sender's reason (the fallbacks stay).

    In the new look (UiLook "report"): the approved page, its cross and its arrow (both as B). It is
    painted from the parts of the player's game, so before the first game was made it is today's.

    Touch, mouse, keys (Tab / arrows between the buttons, Enter, Esc = Don't send / Close) and a
    controller (D-pad, A / Start, B = Don't send / Close).

    Tests (not in the player build): IRON_REPORT_PAGE_NOTE = text typed in the box;
    IRON_REPORT_PAGE_PRESS = the buttons to press in turn ("send", "dontsend", "close", "share",
    "show"; '|' between them), one every IRON_REPORT_PAGE_PRESS_MS (default 1500);
    IRON_REPORT_PAGE_SHOT = a picture of the page at each state (<prefix>-<state>.png);
    IRON_REPORT_PAGE_SIZE = WxH, the window's size. It logs each step to stderr
    ("Duotone report page: ...") for tools/debug/crash_paths.py. The control port's report_page works
    the page as a hand does, and says how it is (test, below).

    GPL-3.0, like melonDS.
*/
#ifndef REPORTPAGE_H
#define REPORTPAGE_H

#include <functional>
#include <optional>

#include <QElapsedTimer>
#include <QJsonObject>
#include <QQueue>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include "ReportPause.h"
#include "UiPage.h"

class MainWindow;
class QPainter;
class ReportBox;
class ReportSender;

class ReportPage : public QWidget
{
    Q_OBJECT

public:
    // folder / kind: the report (CrashGuard::Pending or an offer). dataDir: the data folder
    // (device.txt, the service's address). fontDir: the pixel font's folder.
    ReportPage(const QString& folder, const QString& kind, const QString& dataDir, const QString& fontDir, QWidget* parent);

    // Developers and tests (control report_page; the window's thread): {"tap": a button's word, in the new look a
    // target's name ("report.cross")}, {"box": [x, y]} a tap at that part of the text box (0 to 1), {"key": "Up"},
    // {"text": what is typed}, {"shot": a picture's path}; then how the page is, or {"wrong": why it couldn't}
    QJsonObject test(const QJsonObject& asked);

signals:
    void reported(const QString& id);   // the report service has it under this number
    void closed();   // the page has hidden and deletes itself

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    enum class State { Asking, Sending, Sent, Failed };
    enum class Button { Send, DontSend, Close, Share, Show };
    struct Shown
    {
        Button button;
        QRect rect;
    };

    QVector<Button> buttons() const;   // this state's, left to right
    void activate(Button b);
    // A tap, by the name of what it was on, for both looks: a button's word ("send"), and in the new look the page's
    // two signs ("cross", "arrow": what B does)
    void tapped(const QString& name);
    QString hit(QPoint at) const;      // today's look: the button's word there
    QString buttonPressed() const;     // the one the finger or the mouse is on now
    void lookNow();                    // which look is on, asked once a tick
    void send();
    bool needsNote() const;            // Send was pressed with nothing written, there is still nothing, and this kind needs it
    QString question() const;          // the line over the text box: the kind's question, or that it needs a note
    void sent(bool ok, const QString& message, const QString& id);
    void finish(const char* how);
    void setState(State s);
    // today's look (ReportPagePaint.cpp): the text box's place, and all the rest
    void layoutBox();
    void paintToday(QPainter& p);
    // the new one (ReportPagePort.cpp, ReportPageLook.h)
    void layoutBoxLook();
    void paintLook(QPainter& p, const RomArt& parts);
    UiRoom room() const;               // where a page may draw: a phone's clear area
    void tick();
    void gamepad();
    bool backIntoBox();
    static QString label(Button b);
    static const char* word(Button b);
    static const char* word(State s);

    QString folder, kind, dataDir, file, failure;
    QString notice;                   // Share / Show the file couldn't open: where the file is
    State state = State::Asking;
    bool sentBlank = false;           // Send was pressed with nothing written
    ReportBox* box = nullptr;
    const RomArt* art = nullptr;      // the new look's parts; null: today's look
    UiTargets targets;                // ... and what can be tapped in it
    ReportSender* sender = nullptr;
    QWidget* hidden = nullptr;        // the main window's view, hidden while the page is up
    QVector<Shown> shown;             // the buttons as last painted
    int focus = 0;                    // which of buttons() the keys / controller are on
    bool keysUsed = false;
    QString pressed;                  // today's look: the button pressed
    unsigned lastMask = 0x1000;       // (the controller's last DS buttons; 0x1000 = none yet)
    QTimer timer;
    QElapsedTimer clock;
    QRect boxRect;
    // tests
    QStringList testPresses;
    int pressMs = 1500;
    qint64 nextPressAt = 0;
    QString shotPrefix;
};

// The one place report pages are shown: one at a time, the others wait their turn (a co-op pair's
// two players in one app, a game crash then a freeze). While pages are up the game is paused (when
// it was running); it goes on when the last one closes. But for the player's own report in a battle
// with another player: that battle runs on behind it (ReportPause.h, ReportCover.h).
class ReportOffers : public QObject
{
    Q_OBJECT

public:
    // win: the window the pages cover (its game is the one paused). dataDir, fontDir: as ReportPage's.
    ReportOffers(MainWindow* win, const QString& dataDir, const QString& fontDir);

    // Shows the report now, or after the pages before it; `then` runs when its page closes. A
    // folder already on screen or waiting isn't shown twice (its `then` joins the first offer's).
    void offer(const QString& folder, const QString& kind, std::function<void()> then = {});

signals:
    void reported(const QString& id);   // ReportPage::reported, of whichever page is up

private:
    struct Entry
    {
        QString folder, kind;
        std::function<void()> then;
    };
    void showNext();

    MainWindow* win;
    QString dataDir, fontDir;
    QQueue<Entry> waiting;
    std::optional<Entry> current;   // the page on screen
    ReportPause pause;
};

#endif
