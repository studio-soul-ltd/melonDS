#include "ReportBox.h"

#include <algorithm>

#include <QCoreApplication>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTextCursor>
#include <QWheelEvent>

ReportBox::ReportBox(QWidget* parent) : QPlainTextEdit(parent)
{
    connect(this, &QPlainTextEdit::textChanged, this, [this] { laid(); emit looksOther(); });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] { follow(); });
    connect(this, &QPlainTextEdit::selectionChanged, this, [this] { if (art) emit looksOther(); });
}

void ReportBox::setLook(const RomArt* to)
{
    if (to == art) return;
    art = to;
    setVerticalScrollBarPolicy(art ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    laid();
    viewport()->update();
}

void ReportBox::laid()
{
    if (!art) return;
    QString all = toPlainText();
    if (!composing.isEmpty()) all.insert(textCursor().position(), composing);
    shown = ReportLook::FieldText(*art, all);
    follow();
}

QString ReportBox::note()
{
    finishWord();
    return toPlainText().trimmed();
}

void ReportBox::finishWord()
{
    if (composing.isEmpty()) return;
    QInputMethod* keyboard = QGuiApplication::inputMethod();
    keyboard->commit();
    if (composing.isEmpty()) return;
    // (commit() is only a request, and not every system's keyboard answers it. reset() ends the word: Windows puts it in
    // the text then, others drop it, and what the text doesn't have goes in from here)
    const QString word = composing, before = toPlainText();
    keyboard->reset();
    if (toPlainText() != before) return;
    QInputMethodEvent e;
    e.setCommitString(word);
    QCoreApplication::sendEvent(this, &e);
}

int ReportBox::caret() const { return hasKeys() ? textCursor().position() + composingCaret : -1; }

void ReportBox::follow()
{
    if (!art) return;
    const int line = shown.lineOf(textCursor().position() + composingCaret), most = std::max(0, int(shown.lines().size()) - ReportLook::FieldLines);
    first = std::clamp(first, std::max(0, line - ReportLook::FieldLines + 1), line);
    first = std::min(first, most);
    emit looksOther();
}

int ReportBox::placeAt(QPointF at) const
{
    const QPointF grid = (at - origin) / perPixel;
    const ReportLook::Spot spot = ReportLook::SpotAt(ReportLook::FieldAt().topLeft() + grid.toPoint());
    const int line = std::min(first + spot.line, int(shown.lines().size()) - 1);
    return std::min(shown.placeAt(line, spot.left), int(toPlainText().size()));
}

void ReportBox::go(int place, bool choosing)
{
    QTextCursor c = textCursor();
    c.setPosition(std::clamp(place, 0, int(toPlainText().size())), choosing ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    setTextCursor(c);
}

QRectF ReportBox::caretRect(int place) const
{
    const QRect at = ReportLook::CaretAt(shown, place, first).translated(-ReportLook::FieldAt().topLeft());
    return QRectF(origin + QPointF(at.topLeft()) * perPixel, QSizeF(at.size()) * perPixel);
}

QVariant ReportBox::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (art && query == Qt::ImCursorRectangle) return caretRect(textCursor().position());
    if (art && query == Qt::ImAnchorRectangle) return caretRect(textCursor().anchor());
    return QPlainTextEdit::inputMethodQuery(query);
}

void ReportBox::paintEvent(QPaintEvent* e)
{
    if (!art) QPlainTextEdit::paintEvent(e);
}

void ReportBox::mousePressEvent(QMouseEvent* e)
{
    if (!art || e->button() != Qt::LeftButton) { QPlainTextEdit::mousePressEvent(e); return; }
    finishWord();
    go(placeAt(e->position()), e->modifiers() & Qt::ShiftModifier);
}

void ReportBox::mouseMoveEvent(QMouseEvent* e)
{
    if (!art) { QPlainTextEdit::mouseMoveEvent(e); return; }
    if (e->buttons() & Qt::LeftButton) go(placeAt(e->position()), true);
}

void ReportBox::mouseDoubleClickEvent(QMouseEvent* e)
{
    if (!art) { QPlainTextEdit::mouseDoubleClickEvent(e); return; }
    go(placeAt(e->position()), false);
    QTextCursor c = textCursor();
    c.select(QTextCursor::WordUnderCursor);
    setTextCursor(c);
}

void ReportBox::keyPressEvent(QKeyEvent* e)
{
    if (!e->isAutoRepeat()) pressedHere = true;
    else if (!pressedHere) return;
    const Qt::KeyboardModifiers held = e->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier);
    if (art && held == Qt::NoModifier)
    {
        constexpr int FarRight = 1 << 20;
        const bool choosing = e->modifiers() & Qt::ShiftModifier;
        const int at = textCursor().position(), line = shown.lineOf(at), last = int(shown.lines().size()) - 1;
        const auto on = [&](int to) { return to < 0 ? 0 : to > last ? int(toPlainText().size()) : shown.placeAt(to, shown.left(line, at)); };
        switch (e->key())
        {
        case Qt::Key_Up: go(on(line - 1), choosing); return;
        case Qt::Key_Down: go(on(line + 1), choosing); return;
        case Qt::Key_Home: go(shown.lines()[line].from, choosing); return;
        case Qt::Key_End: go(shown.placeAt(line, FarRight), choosing); return;
        default: break;
        }
    }
    QPlainTextEdit::keyPressEvent(e);
}

void ReportBox::wheelEvent(QWheelEvent* e)
{
    if (!art) { QPlainTextEdit::wheelEvent(e); return; }
    const int step = e->angleDelta().y() > 0 ? -1 : e->angleDelta().y() < 0 ? 1 : 0;
    first = std::clamp(first + step, 0, std::max(0, int(shown.lines().size()) - ReportLook::FieldLines));
    e->accept();
    emit looksOther();
}

void ReportBox::inputMethodEvent(QInputMethodEvent* e)
{
    composing = e->preeditString();
    composingCaret = int(composing.size());
    for (const QInputMethodEvent::Attribute& a : e->attributes())
        if (a.type == QInputMethodEvent::Cursor) composingCaret = std::clamp(a.start, 0, int(composing.size()));
    QPlainTextEdit::inputMethodEvent(e);
    laid();
    emit looksOther();
}

void ReportBox::focusInEvent(QFocusEvent* e)
{
    QPlainTextEdit::focusInEvent(e);
    pressedHere = false;
    if (art) emit looksOther();
}

void ReportBox::focusOutEvent(QFocusEvent* e)
{
    QPlainTextEdit::focusOutEvent(e);
    if (art) emit looksOther();
}
