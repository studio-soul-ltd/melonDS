/*
    Duotone crash reports: the "Something went wrong" screen (Duotone docs/CRASH_REPORTS.md).

    A full-window page over the main window (a QWidget like FirstStart: it works before a game
    runs and on the phone), in the Duotone look (Duo colours, a DuoCard, GameButtons, DuoHighlight
    on the focused button), landscape. It shows:
      - what happened, in one plain line (CrashGuard::Describe);
      - "What were you doing?": a text box (optional);
      - what the report holds, and the line "Send uploads this report to the Duotone developer.";
      - Send and Don't send. Nothing uploads without Send.
    Send makes the .duoreport (DuoReport::Make) and uploads it (ReportSender); then "Sent. Thank
    you!" and Close, or why it failed with the fallbacks: Share (Android) / Show the file (PC) and
    Close. A report is never lost: the file stays in its folder either way.

    Two places show it (main.cpp): at start, for the last run's death (before the save screen;
    the game boots when it closes), and over a running game whose game crashed or froze
    (CrashGuard::Offer: the emulator pauses, the game's view is hidden, Close goes back).

    Touch, mouse, keys (Tab / arrows between the buttons, Enter, Esc = Don't send / Close) and a
    controller (D-pad, A / Start, B = Don't send / Close).

    Tests (not in the player build): IRON_REPORT_PAGE_NOTE = text typed in the box;
    IRON_REPORT_PAGE_PRESS = the buttons to press in turn ("send", "dontsend", "close", "share",
    "show"; '|' between them), one every IRON_REPORT_PAGE_PRESS_MS (default 1500);
    IRON_REPORT_PAGE_SHOT = a picture of the page at each state (<prefix>-<state>.png);
    IRON_REPORT_PAGE_SIZE = WxH, the window's size. It logs each step to stderr
    ("Duotone report page: ...") for tools/debug/crash_paths.py.

    GPL-3.0, like melonDS.
*/
#ifndef REPORTPAGE_H
#define REPORTPAGE_H

#include <QElapsedTimer>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <QWidget>

class QPlainTextEdit;
class ReportSender;

class ReportPage : public QWidget
{
    Q_OBJECT

public:
    // folder / kind: the report (CrashGuard::Pending or an offer). dataDir: the data folder
    // (device.txt, the service's address). fontDir: the pixel font's folder.
    ReportPage(const QString& folder, const QString& kind, const QString& dataDir, const QString& fontDir, QWidget* parent);

signals:
    void closed();   // the page has hidden and deletes itself

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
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
    void send();
    void sent(bool ok, const QString& message, const QString& id);
    void finish(const char* how);
    void setState(State s);
    void layoutBox();
    void tick();
    void gamepad();
    static QString label(Button b);
    static const char* word(Button b);

    QString folder, kind, dataDir, file, failure;
    State state = State::Asking;
    QPlainTextEdit* box = nullptr;
    ReportSender* sender = nullptr;
    QWidget* hidden = nullptr;        // the main window's view, hidden while the page is up
    QVector<Shown> shown;             // the buttons as last painted
    int focus = 0;                    // which of buttons() the keys / controller are on
    bool keysUsed = false;
    int pressed = -1;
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

#endif
