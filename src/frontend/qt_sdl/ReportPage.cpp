/*
    Duotone crash reports: the "Something went wrong" screen (see ReportPage.h; its painting:
    ReportPagePaint.cpp, the new look: ReportPagePort.cpp). GPL-3.0, like melonDS.
*/
#include "ReportPage.h"

#include <QDir>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>

#include "CrashGuard.h"
#include "DuoReport.h"
#include "EmuInstance.h"
#include "EmuThread.h"
#include "PanelStyle.h"
#include "ReportBox.h"
#include "ReportKind.h"
#include "ReportSender.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "Window.h"

using namespace PanelStyle;

namespace
{
// Qt's own text box in the Duotone look's colours (PanelStyle::Duo)
QString TodaysBox()
{
    return QString("QPlainTextEdit { background: %1; color: %2; border: 2px solid %3; border-radius: 8px; "
                   "padding: 6px; selection-background-color: %4; }")
        .arg(Duo::Card.name(), Duo::Text.name(), Duo::Line.name(), Duo::Blue.name());
}
// ... and in the new look, where the page draws what is in it
const char* const NoBox = "QPlainTextEdit { background: transparent; border: 0; padding: 0; }";
}

ReportPage::ReportPage(const QString& folder, const QString& kind, const QString& dataDir, const QString& fontDir,
                       QWidget* parent)
    : QWidget(parent), folder(folder), kind(kind), dataDir(dataDir)
{
    LoadGameFont(fontDir);
    setFocusPolicy(Qt::StrongFocus);
    // the main window's view goes while the page is up (a native OpenGL view would draw over us)
    if (auto* mw = qobject_cast<QMainWindow*>(parent); mw && mw->centralWidget() && mw->centralWidget()->isVisible())
    {
        hidden = mw->centralWidget();
        hidden->hide();
    }
    parent->installEventFilter(this);

    box = new ReportBox(this);
    box->setTabChangesFocus(true);
    box->setPlaceholderText(QString::fromStdString(ReportKind::Example(kind.toStdString())));
    box->setStyleSheet(TodaysBox());
    connect(box, &ReportBox::looksOther, this, [this] { update(); });
    connect(box, &QPlainTextEdit::textChanged, this, [this] {
        if (box->toPlainText().size() > int(DuoReport::NoteMax))
        {
            QString t = box->toPlainText().left(int(DuoReport::NoteMax));
            box->setPlainText(t);
            box->moveCursor(QTextCursor::End);
        }
    });

#ifndef IRON_RELEASE
    box->setPlainText(qEnvironmentVariable("IRON_REPORT_PAGE_NOTE"));
    testPresses = qEnvironmentVariable("IRON_REPORT_PAGE_PRESS").split('|', Qt::SkipEmptyParts);
    if (qEnvironmentVariableIsSet("IRON_REPORT_PAGE_PRESS_MS")) pressMs = qEnvironmentVariableIntValue("IRON_REPORT_PAGE_PRESS_MS");
    shotPrefix = qEnvironmentVariable("IRON_REPORT_PAGE_SHOT");
    const QStringList sz = qEnvironmentVariable("IRON_REPORT_PAGE_SIZE").split('x');
    if (sz.size() == 2 && sz[0].toInt() > 0 && sz[1].toInt() > 0) parent->window()->resize(sz[0].toInt(), sz[1].toInt());
#endif

    lookNow();
    setGeometry(parent->rect());
    show();
    raise();
    setFocus();
    clock.start();
    nextPressAt = pressMs;
    connect(&timer, &QTimer::timeout, this, &ReportPage::tick);
    timer.start(33);
    fprintf(stderr, "Duotone report page: shown %s %s\n", kind.toUtf8().constData(), folder.toUtf8().constData());
    setState(State::Asking);
    gamepad();   // (what is held as the page opens is no press; the first tick would take one made since for held too)
}

QVector<ReportPage::Button> ReportPage::buttons() const
{
    switch (state)
    {
    case State::Asking: return {Button::Send, Button::DontSend};
    case State::Sending: return {};
    case State::Sent: return {Button::Close};
    case State::Failed: return {ReportSender::CanShare() ? Button::Share : Button::Show, Button::Close};
    }
    return {};
}

QString ReportPage::label(Button b)
{
    switch (b)
    {
    case Button::Send: return "Send";
    case Button::DontSend: return "Don't send";
    case Button::Close: return "Close";
    case Button::Share: return "Share";
    case Button::Show: return "Show the file";
    }
    return QString();
}

const char* ReportPage::word(Button b)
{
    switch (b)
    {
    case Button::Send: return "send";
    case Button::DontSend: return "dontsend";
    case Button::Close: return "close";
    case Button::Share: return "share";
    case Button::Show: return "show";
    }
    return "?";
}

const char* ReportPage::word(State s)
{
    switch (s)
    {
    case State::Asking: return "asking";
    case State::Sending: return "sending";
    case State::Sent: return "sent";
    case State::Failed: return "failed";
    }
    return "?";
}

void ReportPage::setState(State s)
{
    state = s;
    focus = 0;
    pressed.clear();
    targets.lost();
    box->setVisible(state == State::Asking);
    if (state != State::Asking && box->hasKeys()) setFocus();
    layoutBox();
    update();
    fprintf(stderr, "Duotone report page: %s%s%s\n", word(state), failure.isEmpty() || state != State::Failed ? "" : " ",
            state == State::Failed ? failure.toUtf8().constData() : "");
    if (!shotPrefix.isEmpty())
    {
        const QString path = shotPrefix + "-" + word(state) + ".png";
        QTimer::singleShot(150, this, [this, path] { grab().save(path); });
    }
}

void ReportPage::activate(Button b)
{
    fprintf(stderr, "Duotone report page: pressed %s\n", word(b));
    switch (b)
    {
    case Button::Send: send(); break;
    case Button::DontSend: finish("not sent"); break;
    case Button::Close: finish(state == State::Sent ? "sent" : "closed"); break;
    case Button::Share:
    case Button::Show:
    {
        // (no file when making it failed: the folder holds the report's files)
        const QString where = file.isEmpty() ? folder : file;
        const bool opened = b == Button::Share ? ReportSender::Share(where) : ReportSender::Reveal(where);
        notice = opened ? QString() : QString("It couldn't be opened. The report is at: %1").arg(QDir::toNativeSeparators(where));
        if (!opened) fprintf(stderr, "Duotone report page: %s didn't open\n", word(b));
        update();
        break;
    }
    }
}

// Send: the .duoreport (the note goes in), then the upload, or straight to the fallbacks when no
// service is set up
void ReportPage::send()
{
    const QString note = box->note();
    sentBlank = note.isEmpty();
    if (sentBlank && !ReportKind::NoteNeeded(kind.toStdString()).empty())
    {
        fprintf(stderr, "Duotone report page: not sent, it needs a note\n");
        box->setFocus();
        keysUsed = false;
        update();
        return;
    }
    DuoReport::About about{folder.toStdString(), kind.toStdString(), note.toStdString(),
                           dataDir.toStdString()};
    std::string error;
    file = QString::fromStdString(DuoReport::Make(about, error));
    if (file.isEmpty())
    {
        failure = "the report couldn't be made (" + QString::fromStdString(error) + ")";
        setState(State::Failed);
        return;
    }
    fprintf(stderr, "Duotone report page: made %s\n", file.toUtf8().constData());
    const QString url = ReportSender::ServiceUrl(dataDir);
    if (url.isEmpty())
    {
        failure = "sending isn't set up in this version of Duotone";
        setState(State::Failed);
        return;
    }
    if (!sender)
    {
        sender = new ReportSender(dataDir, this);
        connect(sender, &ReportSender::finished, this, &ReportPage::sent);
    }
    setState(State::Sending);
    sender->send(url, file, QByteArray::fromStdString(DuoReport::SummaryJson(about)));
}

bool ReportPage::needsNote() const
{
    return sentBlank && box->blank() && !ReportKind::NoteNeeded(kind.toStdString()).empty();
}

QString ReportPage::question() const
{
    const std::string of = kind.toStdString();
    return QString::fromStdString(needsNote() ? ReportKind::NoteNeeded(of) : ReportKind::Question(of));
}

void ReportPage::sent(bool ok, const QString& message, const QString& id)
{
    if (ok)
    {
        fprintf(stderr, "Duotone report page: the service has it as %s\n", id.toUtf8().constData());
        // sent: no longer offered, now (the app closing before Close: not offered again at the
        // next start, card 0jvmiu0o F2)
        CrashGuard::ClearPending(folder.toStdString());
        setState(State::Sent);
        emit reported(id);
        return;
    }
    failure = message;
    setState(State::Failed);
}

void ReportPage::finish(const char* how)
{
    fprintf(stderr, "Duotone report page: closed (%s)\n", how);
    CrashGuard::ClearPending(folder.toStdString());
    timer.stop();
    if (parentWidget()) parentWidget()->removeEventFilter(this);
    if (hidden) hidden->show();
    hide();
    emit closed();
    deleteLater();
}

void ReportPage::lookNow()
{
    const RomArt* now = UiLook::For(UiLook::Screen::Report, TouchControls::PhoneLayout());
    if (now == art) return;
    art = now;
    pressed.clear();
    targets = {};
    box->setStyleSheet(art ? NoBox : TodaysBox());
    box->setLook(art);
    layoutBox();
    update();
}

void ReportPage::tick()
{
    lookNow();
    gamepad();
    if (state == State::Sending) update();   // (the spinner)
    if (!testPresses.isEmpty() && clock.elapsed() >= nextPressAt && state != State::Sending)
    {
        nextPressAt = clock.elapsed() + pressMs;
        const QString want = testPresses.takeFirst();
        for (Button b : buttons())
            if (want == word(b)) { activate(b); return; }
        fprintf(stderr, "Duotone report page: test press %s: not on this screen\n", want.toUtf8().constData());
    }
}

// a controller (the DS buttons as mapped, read by the emulator thread also while paused or before
// a game runs): the D-pad moves between the buttons, A / Start presses, B = Don't send / Close
void ReportPage::gamepad()
{
    auto* mw = qobject_cast<MainWindow*>(parentWidget());
    EmuInstance* inst = mw ? mw->getEmuInstance() : nullptr;
    if (!inst) return;
    const unsigned mask = inst->ironPlayerMask() & 0xFFF;
    if (lastMask == 0x1000) lastMask = mask;
    const unsigned now = lastMask & ~mask;   // (active low: just pressed)
    lastMask = mask;
    const unsigned A = 1 << 0, B = 1 << 1, Start = 1 << 3, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
    const QVector<Button> bs = buttons();
    if (bs.isEmpty() || !now) return;
    if (now & (Up | Down | Left | Right))
    {
        if (!(now & Up) || !backIntoBox())
        {
            // (the first press shows where the focus is; in the new look it is seen all the time)
            if (keysUsed || (art && !box->hasKeys())) focus = (focus + ((now & (Right | Down)) ? 1 : bs.size() - 1)) % bs.size();
            keysUsed = true;
            if (box->hasKeys()) setFocus();
        }
        update();
    }
    if (now & (A | Start)) activate(bs[std::min<int>(focus, bs.size() - 1)]);
    else if (now & B) activate(bs.last());
}

// Up from the first button: into the text box again
bool ReportPage::backIntoBox()
{
    if (!(keysUsed || art) || focus != 0 || state != State::Asking || box->hasKeys()) return false;
    box->setFocus();
    keysUsed = false;
    return true;
}

void ReportPage::keyPressEvent(QKeyEvent* e)
{
    if (auto* mw = qobject_cast<MainWindow*>(parentWidget()); mw && mw->takesKey(e))
    {
        QWidget::keyPressEvent(e);   // the player's own keys (gamepad(), by way of the window) and Alt+Enter
        return;
    }
    if (MainWindow::isHeldPress(e)) { e->accept(); return; }
    const QVector<Button> bs = buttons();
    switch (e->key())
    {
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space:
        if (!bs.isEmpty()) activate(bs[std::min<int>(focus, bs.size() - 1)]);
        break;
    case Qt::Key_Escape:
        if (!bs.isEmpty()) activate(bs.last());
        break;
    case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_Tab: case Qt::Key_Backtab:
        if (bs.isEmpty()) break;
        if (keysUsed || art)   // (the first press shows where the focus is; in the new look it is seen all the time)
        {
            const bool back = e->key() == Qt::Key_Left || e->key() == Qt::Key_Up || e->key() == Qt::Key_Backtab;
            if ((e->key() == Qt::Key_Backtab || e->key() == Qt::Key_Up) && backIntoBox()) { update(); break; }
            focus = (focus + (back ? bs.size() - 1 : 1)) % bs.size();
        }
        keysUsed = true;
        update();
        break;
    default:
        QWidget::keyPressEvent(e);
        return;
    }
    e->accept();
}

QString ReportPage::hit(QPoint at) const
{
    for (const Shown& s : shown)
        if (s.rect.contains(at)) return word(s.button);
    return {};
}

QString ReportPage::buttonPressed() const { return art ? targets.pressed() : pressed; }

void ReportPage::tapped(const QString& name)
{
    const QVector<Button> bs = buttons();
    if (bs.isEmpty()) return;
    const QString what = name.startsWith("report.") ? name.mid(7) : name;
    if (what == "cross" || what == "arrow") { activate(bs.last()); return; }
    for (Button b : bs)
        if (what == word(b)) { activate(b); return; }
}

void ReportPage::mousePressEvent(QMouseEvent* e)
{
    if (art) targets.press(e->position());
    else pressed = hit(e->position().toPoint());
    if (!boxRect.contains(e->position().toPoint())) setFocus();   // (a tap outside the box: the keyboard goes)
    update();
}

void ReportPage::mouseMoveEvent(QMouseEvent* e)
{
    if (!art) return;
    targets.drag(e->position());
    update();
}

void ReportPage::mouseReleaseEvent(QMouseEvent* e)
{
    const QString was = pressed, on = art ? targets.lift(e->position()) : hit(e->position().toPoint());
    pressed.clear();
    update();
    if (!on.isEmpty() && (art || on == was)) tapped(on);
}

bool ReportPage::eventFilter(QObject* o, QEvent* e)
{
    if (o == parentWidget() && e->type() == QEvent::Resize) setGeometry(parentWidget()->rect());
    return QWidget::eventFilter(o, e);
}

void ReportPage::resizeEvent(QResizeEvent*)
{
    layoutBox();
}

void ReportPage::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (art) paintLook(p, *art);
    else paintToday(p);
}

ReportOffers::ReportOffers(MainWindow* win, const QString& dataDir, const QString& fontDir)
    : QObject(win), win(win), dataDir(dataDir), fontDir(fontDir)
{
}

void ReportOffers::offer(const QString& folder, const QString& kind, std::function<void()> then)
{
    // (offered twice: once is enough, and whatever the second offer waits for runs with the first)
    auto join = [&then](Entry& e) {
        if (!then) return;
        if (!e.then) e.then = std::move(then);
        else e.then = [first = std::move(e.then), second = std::move(then)] { first(); second(); };
    };
    if (current && current->folder == folder) return join(*current);
    for (Entry& e : waiting)
        if (e.folder == folder) return join(e);
    waiting.enqueue({folder, kind, std::move(then)});
    if (!current) showNext();
}

void ReportOffers::showNext()
{
    EmuInstance* inst = win->getEmuInstance();
    if (!inst) return;   // (the window is closed: the report stays in its folder, offered at the next start)
    EmuThread* emu = inst->getEmuThread();
    const auto obey = [emu](ReportPause::Do what) {
        if (what == ReportPause::Do::Pause) emu->emuPause();
        if (what == ReportPause::Do::Unpause) emu->emuUnpause();
    };
    if (waiting.isEmpty()) return obey(pause.done());
    // (the player's own report in a battle with another player: that one doesn't wait for it)
    const bool runsOn = waiting.head().kind == ReportKind::Bug && inst->appShell.runsBehindReportPage();
    obey(pause.next(runsOn, emu->emuIsRunning()));
    current = waiting.dequeue();
    auto* page = new ReportPage(current->folder, current->kind, dataDir, fontDir, win);
    connect(page, &ReportPage::reported, this, &ReportOffers::reported);
    connect(page, &ReportPage::closed, this, [this] {
        const std::function<void()> then = std::move(current->then);
        current.reset();
        if (EmuInstance* inst = win->getEmuInstance()) inst->appShell.reportPageGone();
        if (then) then();
        if (!current) showNext();   // (`then` may have offered a page itself: it is up already)
    });
}
