/*
    Duotone: the report page in the new look (GPL-3.0, same as melonDS): what it shows, from ReportPage's state, and
    where its text box goes. The painting: ReportPageLook.h. Here too: the control port's report_page, for both looks.
*/
#include "ReportPage.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDateTime>
#include <QImage>
#include <QJsonArray>
#include <QKeySequence>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include "EmuInstance.h"
#include "ReportBox.h"
#include "ReportKind.h"
#include "ReportPageLook.h"
#include "ReportSender.h"
#include "TouchControls.h"
#include "UiPrompts.h"
#include "Window.h"

UiRoom ReportPage::room() const
{
    return TouchControls::PhoneLayout() ? UiRoom::Phone(TouchControls::ContentArea(width(), height(), 0), ReportLook::PhoneRows) : UiRoom(QRectF(rect()));
}

// (the page's grid without a paint: where the field is depends on the window alone)
void ReportPage::layoutBoxLook()
{
    QImage none(1, 1, QImage::Format_ARGB32_Premultiplied);
    none.setDevicePixelRatio(devicePixelRatioF());
    QPainter p(&none);
    UiPage page(p, room(), *art, false);
    const QRectF field = UiCentred(page).toWindow(ReportLook::FieldAt());
    boxRect = field.toAlignedRect();
    box->setGeometry(boxRect);
    box->setGrid(field.topLeft() - QPointF(boxRect.topLeft()), page.unit());
}

void ReportPage::paintLook(QPainter& p, const RomArt& parts)
{
    using namespace ReportLook;
    const std::string of = kind.toStdString();
    View v;
    v.title = QString::fromStdString(ReportKind::Title(of)).toUpper();
    v.what = QString::fromStdString(ReportKind::Describe(of));
    if (state == State::Asking)
    {
        v.question = question();
        v.needsNote = needsNote();
        v.example = QString::fromStdString(ReportKind::Example(of));
        v.field = &box->words();
        v.first = box->firstLine();
        v.caret = box->caret();
        v.chosenFrom = box->textCursor().selectionStart();
        v.chosenTo = box->textCursor().selectionEnd();
    }
    else if (state == State::Sending)
    {
        v.kind = View::Kind::Sending;
        v.lights = int(QDateTime::currentMSecsSinceEpoch() / 150 % (Lights + 1));   // (that it goes on, not how far; no video shows this)
    }
    else
    {
        v.kind = View::Kind::Told;
        v.good = state == State::Sent;
        v.outcome = v.good ? QString("Sent. Thank you!") : "Couldn't send it: " + failure + ".";
        if (v.good) v.more = {"The developer will look at it."};
        else if (!notice.isEmpty()) v.more = {notice};
        else if (ReportSender::CanShare()) v.more = {"The report is saved on this phone.", "SHARE sends it another way (an email, a chat)."};
        else v.more = {"The report is saved on this computer.", "SHOW THE FILE opens its folder: send it to the", "developer another way (an email, a chat)."};
    }
    const QVector<Button> bs = buttons();
    v.lit = std::min<int>(focus, int(bs.size()) - 1);
    for (int i = 0; i < bs.size(); i++)
    {
        const QString target = word(bs[i]);
        if (targets.pressed() == "report." + target) v.lit = i;
        v.buttons.push_back({target, label(bs[i]).toUpper()});
    }

    auto* mw = qobject_cast<MainWindow*>(parentWidget());
    EmuInstance* inst = mw ? mw->getEmuInstance() : nullptr;
    const auto hint = [&](int action) { return inst ? inst->controlHint(action) : KeyBindings::Hint(); };
    const UiPrompt ok{{UiButton::A}, "OK"};
    std::vector<UiPrompt> shown;
    if (bs.size() == 1) shown = {ok};
    else if (bs.size() > 1) shown = {{{UiButton::Left, UiButton::Right}, "CHOOSE"}, ok, {{UiButton::B}, "CLOSE"}};
    // (a computer's keys write while the caret is in the field: those of the game's buttons too)
    if (box->hasKeys() && hint(UiButton::A).device == KeyBindings::Keyboard) shown.clear();

    UiPage page(p, room(), parts, false, targets, true);
    Paint(page, parts, v, UiPrompts(hint, shown));
}

QJsonObject ReportPage::test(const QJsonObject& asked)
{
    lookNow();
    // (the page knows where its buttons are from its paint, and nobody paints a window that isn't shown: a headless test's)
    const auto painted = [this] { grab(); };
    painted();
    // (as a hand does it: the press and the letting go, sent to what is there)
    const auto tapAt = [this](QPointF at) {
        QWidget* on = childAt(at.toPoint());
        if (!on) on = this;
        if (box->isAncestorOf(on)) box->setFocus(Qt::MouseFocusReason);
        for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease})
        {
            QMouseEvent e(type, on->mapFrom(this, at), mapToGlobal(at), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(on, &e);
        }
    };
    if (const QString name = asked["tap"].toString(); !name.isEmpty())
    {
        QPointF at = art ? targets.rect(name).center() : QPointF();
        for (const Shown& s : shown)
            if (!art && name == word(s.button)) at = QRectF(s.rect).center();
        if (at.isNull()) return {{"wrong", "nothing here is called " + name}};
        tapAt(at);
    }
    if (const QJsonArray part = asked["box"].toArray(); part.size() == 2)
    {
        if (!box->isVisible()) return {{"wrong", "there is no box now"}};
        tapAt(boxRect.topLeft() + QPointF(boxRect.width() * part[0].toDouble(), boxRect.height() * part[1].toDouble()));
    }
    if (const QString text = asked["text"].toString(); !text.isEmpty()) box->insertPlainText(text);
    // (a word the system's keyboard is still putting together)
    if (const QString word = asked["composing"].toString(); !word.isEmpty())
    {
        QInputMethodEvent e(word, {});
        QCoreApplication::sendEvent(box, &e);
    }
    if (const QString name = asked["key"].toString(); !name.isEmpty())
    {
        const QKeySequence keys(name);
        if (keys.isEmpty() || keys[0].key() == Qt::Key_unknown) return {{"wrong", "no key is called " + name}};
        // (each goes to where the keys go by then: a press may move them)
        const auto send = [&](QEvent::Type type, bool repeat) {
            QKeyEvent e(type, keys[0].key(), Qt::NoModifier, QString(), repeat);
            QCoreApplication::sendEvent(box->hasKeys() ? static_cast<QWidget*>(box) : this, &e);
        };
        send(QEvent::KeyPress, false);
        if (asked["held"].toBool()) send(QEvent::KeyPress, true);
        send(QEvent::KeyRelease, false);
    }
    if (const QString path = asked["shot"].toString(); !path.isEmpty() && !grab().save(path)) return {{"wrong", "no picture could be written there"}};

    const QVector<Button> bs = buttons();
    QJsonObject o{{"new_look", art != nullptr}, {"state", word(state)}, {"in_box", box->hasKeys()}, {"text", box->toPlainText()},
                  {"asks", question()}, {"needs_note", needsNote()},
                  {"caret", box->textCursor().position()}, {"focus", bs.isEmpty() ? "" : word(bs[std::min<int>(focus, int(bs.size()) - 1)])}};
    if (art)
    {
        painted();
        o["first_line"] = box->firstLine();
        o["lines"] = int(box->words().lines().size());
        o["crowded"] = targets.crowded().join(' ');
    }
    return o;
}
