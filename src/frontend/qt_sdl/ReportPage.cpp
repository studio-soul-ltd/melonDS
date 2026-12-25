/*
    Duotone crash reports: the "Something went wrong" screen (see ReportPage.h). GPL-3.0, like melonDS.
*/
#include "ReportPage.h"

#include <QDateTime>
#include <QDir>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>

#include "CrashGuard.h"
#include "DuoReport.h"
#include "EmuInstance.h"
#include "EmuThread.h"
#include "PanelStyle.h"
#include "ReportKind.h"
#include "ReportSender.h"
#include "TouchControls.h"
#include "Window.h"

using namespace PanelStyle;

namespace
{
const char* stateWord(int s)
{
    static const char* words[] = {"asking", "sending", "sent", "failed"};
    return s >= 0 && s < 4 ? words[s] : "?";
}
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

    box = new QPlainTextEdit(this);
    box->setTabChangesFocus(true);
    box->setPlaceholderText(QString::fromStdString(ReportKind::Example(kind.toStdString())));
    // the Duotone look's colours (PanelStyle::Duo) for Qt's own text box
    box->setStyleSheet(QString("QPlainTextEdit { background: %1; color: %2; border: 2px solid %3; border-radius: 8px; "
                               "padding: 6px; selection-background-color: %4; }")
                           .arg(Duo::Card.name(), Duo::Text.name(), Duo::Line.name(), Duo::Blue.name()));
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

void ReportPage::setState(State s)
{
    state = s;
    focus = 0;
    pressed = -1;
    box->setVisible(state == State::Asking);
    if (state != State::Asking && box->hasFocus()) setFocus();
    layoutBox();
    update();
    fprintf(stderr, "Duotone report page: %s%s%s\n", stateWord(int(state)), failure.isEmpty() || state != State::Failed ? "" : " ",
            state == State::Failed ? failure.toUtf8().constData() : "");
    if (!shotPrefix.isEmpty())
    {
        const QString path = shotPrefix + "-" + stateWord(int(state)) + ".png";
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
    DuoReport::About about{folder.toStdString(), kind.toStdString(), box->toPlainText().trimmed().toStdString(),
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

void ReportPage::sent(bool ok, const QString& message, const QString& id)
{
    if (ok)
    {
        fprintf(stderr, "Duotone report page: the service has it as %s\n", id.toUtf8().constData());
        // sent: no longer offered, now (the app closing before Close: not offered again at the
        // next start, card 0jvmiu0o F2)
        CrashGuard::ClearPending(folder.toStdString());
        setState(State::Sent);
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

void ReportPage::tick()
{
    gamepad();
    if (state == State::Sending) update();   // (the spinner)
    if (!testPresses.isEmpty() && clock.elapsed() >= nextPressAt && state != State::Sending)
    {
        const QString want = testPresses.takeFirst();
        nextPressAt = clock.elapsed() + pressMs;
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
    const unsigned mask = inst->ironInputMask() & 0xFFF;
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
            if (keysUsed) focus = (focus + ((now & (Right | Down)) ? 1 : bs.size() - 1)) % bs.size();
            keysUsed = true;
            if (box->hasFocus()) setFocus();
        }
        update();
    }
    if (now & (A | Start)) activate(bs[std::min<int>(focus, bs.size() - 1)]);
    else if (now & B) activate(bs.last());
}

// Up from the first button: into the text box again
bool ReportPage::backIntoBox()
{
    if (!keysUsed || focus != 0 || state != State::Asking || box->hasFocus()) return false;
    box->setFocus();
    keysUsed = false;
    return true;
}

void ReportPage::keyPressEvent(QKeyEvent* e)
{
    if (auto* mw = qobject_cast<MainWindow*>(parentWidget()); mw && mw->getEmuInstance()->playsButton(e))
    {
        QWidget::keyPressEvent(e);   // the player's own keys: gamepad(), by way of the window
        return;
    }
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
        if (keysUsed)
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

void ReportPage::mousePressEvent(QMouseEvent* e)
{
    pressed = -1;
    for (int i = 0; i < shown.size(); i++)
        if (shown[i].rect.contains(e->position().toPoint())) pressed = i;
    if (!boxRect.contains(e->position().toPoint())) setFocus();   // (a tap outside the box: the keyboard goes)
    update();
}

void ReportPage::mouseReleaseEvent(QMouseEvent* e)
{
    const int was = pressed;
    pressed = -1;
    update();
    if (was >= 0 && was < shown.size() && shown[was].rect.contains(e->position().toPoint())) activate(shown[was].button);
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

namespace
{
// The page's one layout unit and its card (FirstStart's sizes: everything fits any window; a
// phone's card fills the window less its cutout)
struct Layout
{
    int u;
    QRect card, inner;
};

Layout layoutFor(int w, int h)
{
    const bool phone = TouchControls::PhoneLayout();
    const QRect area = phone ? TouchControls::FullArea(w, h).toRect() : QRect(0, 0, w, h);
    const int aw = area.width(), ah = area.height();
    const int u = phone ? std::max(3, std::min(aw / 50, ah / 33)) : std::max(3, std::min({std::min(w, h) / 40, w / 64, h / 37}));
    const int cw = std::min(aw - 2 * u, u * (phone ? 48 : 60)), ch = std::min(ah - 2 * u, u * 34);
    Layout l;
    l.u = u;
    l.card = QRect(area.x() + (aw - cw) / 2, area.y() + (ah - ch) / 2, cw, ch);
    l.inner = l.card.adjusted(u * 2.5, 0, -u * 2.5, 0);
    return l;
}
}  // namespace

// The text box is a real Qt widget (the phone's keyboard, selection, paste): placed where the
// paint leaves room for it
void ReportPage::layoutBox()
{
    const Layout l = layoutFor(width(), height());
    const int u = l.u;
    boxRect = QRect(l.inner.x(), l.card.y() + int(u * 10.4), l.inner.width(), int(u * 6.4));
    box->setGeometry(boxRect);
    QFont f = box->font();
    SetGameFont(f, std::max(8, int(u * 1.15)));
    box->setFont(f);
}

void ReportPage::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Duo::Bg);
    const Layout l = layoutFor(width(), height());
    const int u = l.u;
    const QRect& card = l.card;
    const QRect& inner = l.inner;
    DuoCard(p, card, u * 1.2);
    QFont font = p.font();

    int y = card.y() + u * 2;
    SetGameFont(font, std::max(9, int(u * 2.1)));
    p.setFont(font);
    OutlinedText(p, QRect(inner.x(), y, inner.width(), u * 3), Qt::AlignCenter, QString::fromStdString(ReportKind::Title(kind.toStdString())));
    y += int(u * 3.6);
    SetGameFont(font, std::max(7, int(u * 1.25)));
    p.setFont(font);
    p.setPen(Duo::Dim);
    p.drawText(QRect(inner.x(), y, inner.width(), u * 2), Qt::AlignCenter, QString::fromStdString(ReportKind::Describe(kind.toStdString())));
    y += int(u * 2.6);

    const QVector<Button> bs = buttons();
    if (state == State::Asking)
    {
        SetGameFont(font, std::max(7, int(u * 1.2)));
        p.setFont(font);
        p.setPen(Duo::Text);
        p.drawText(QRect(inner.x(), y, inner.width(), u * 2), Qt::AlignLeft | Qt::AlignVCenter,
                   QString::fromStdString(ReportKind::Question(kind.toStdString())));
        // (the text box: boxRect, from y + 2.2 u)
        y = boxRect.bottom() + u;
        SetGameFont(font, std::max(6, int(u * 0.95)));
        p.setFont(font);
        p.setPen(Duo::Dim);
        p.drawText(QRect(inner.x(), y, inner.width(), int(u * 3.4)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                   "The report holds what the game was doing (its memory, with your trainer's name and team), "
                   "the app's last steps and your device's type (model, system, memory). Nothing else about you.");
        y += int(u * 3.6);
        SetGameFont(font, std::max(7, int(u * 1.15)));
        p.setFont(font);
        p.setPen(Duo::Text);
        p.drawText(QRect(inner.x(), y, inner.width(), u * 2), Qt::AlignLeft | Qt::AlignVCenter,
                   "Send uploads this report to the Duotone developer.");
    }
    else if (state == State::Sending)
    {
        Spinner(p, QPointF(card.center().x(), y + u * 4), u * 1.6, QDateTime::currentMSecsSinceEpoch());   // (real time: no video shows this)
        SetGameFont(font, std::max(7, int(u * 1.3)));
        p.setFont(font);
        p.setPen(Duo::Text);
        p.drawText(QRect(inner.x(), y + u * 7, inner.width(), u * 2), Qt::AlignCenter, "Sending...");
    }
    else
    {
        const bool ok = state == State::Sent;
        SetGameFont(font, std::max(8, int(u * 1.6)));
        p.setFont(font);
        p.setPen(ok ? Duo::Green : Duo::Amber);
        p.drawText(QRect(inner.x(), y + u, inner.width(), u * 4), Qt::AlignCenter | Qt::TextWordWrap,
                   ok ? QString("Sent. Thank you!") : "Couldn't send it: " + failure + ".");
        SetGameFont(font, std::max(7, int(u * 1.1)));
        p.setFont(font);
        p.setPen(Duo::Dim);
        const QString more = ok                  ? "The developer will look at it."
                             : !notice.isEmpty() ? notice
                             : ReportSender::CanShare()
                                      ? "The report is saved on this phone. Share sends it another way (an email, a chat)."
                                      : "The report is saved on this computer. Show the file opens its folder: send it to the "
                                        "developer another way (an email, a chat).";
        p.drawText(QRect(inner.x(), y + u * 5.5, inner.width(), u * 4.5), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, more);
    }

    // the buttons, along the bottom
    shown.clear();
    if (bs.isEmpty()) return;
    const int bh = int(u * 3.4), bw = std::min(u * 15, (inner.width() - u * 2 * (int(bs.size()) - 1)) / int(bs.size()));
    const int total = bw * int(bs.size()) + u * 2 * (int(bs.size()) - 1);
    int x = card.center().x() - total / 2;
    const int by = card.bottom() - u * 2 - bh;
    for (int i = 0; i < bs.size(); i++)
    {
        const QRect r(x, by, bw, bh);
        const bool main = bs[i] == Button::Send || (bs[i] == Button::Close && bs.size() == 1) || bs[i] == Button::Share
                          || bs[i] == Button::Show;
        const QColor& base = main ? Duo::Blue : Duo::Pink;
        // (held down: the same button shaded toward the page's background, Duo tokens only)
        GameButton(p, r, pressed == i ? Tint(base, Duo::Bg, 0.3) : base, bh * 0.3);
        if (keysUsed && focus == i && !box->hasFocus())
            DuoHighlight(p, QRectF(r).adjusted(-u * 0.45, -u * 0.45, u * 0.45, u * 0.45), bh * 0.36, std::max(2, u / 3));
        SetGameFont(font, std::max(8, int(bh * 0.42)));
        p.setFont(font);
        OutlinedText(p, r, Qt::AlignCenter, label(bs[i]));
        shown.push_back({bs[i], r});
        x += bw + u * 2;
    }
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
    if (waiting.isEmpty())
    {
        if (paused) win->getEmuInstance()->getEmuThread()->emuUnpause();
        paused = false;
        return;
    }
    EmuThread* emu = win->getEmuInstance()->getEmuThread();
    if (!current && emu->emuIsRunning())
    {
        emu->emuPause();
        paused = true;
    }
    current = waiting.dequeue();
    auto* page = new ReportPage(current->folder, current->kind, dataDir, fontDir, win);
    connect(page, &ReportPage::closed, this, [this] {
        const std::function<void()> then = std::move(current->then);
        current.reset();
        if (then) then();
        if (!current) showNext();   // (`then` may have offered a page itself: it is up already)
    });
}
