/*
    Duotone: the report page's text box (GPL-3.0, same as melonDS). A real Qt text box in both looks, so a phone's
    keyboard, paste and selection work as everywhere.

    In the new look it lies over the page's own field and draws nothing: the page writes the words in the game's
    letters (ReportPageLook.h, FieldText). Those stand elsewhere than Qt's would, so what depends on where a letter is
    is answered from them here: a press, a drag, the line up and down, a line's start and end, the wheel, and the place
    the system's keyboard asks for.
*/
#ifndef REPORTBOX_H
#define REPORTBOX_H

#include <functional>

#include <QPlainTextEdit>
#include <QPoint>
#include <QRect>

#include "ReportPageLook.h"

class ReportBox : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit ReportBox(QWidget* parent);

    // The new look's letters, null: Qt's own box. The page sets it, and where the field's grid is in the window
    void setLook(const RomArt* art);
    void setGrid(QPointF fieldTopLeft, qreal unit) { origin = fieldTopLeft; perPixel = unit; }

    // For the page's paint (only with a look): the words with those the keyboard is still putting together, the
    // first line in sight, the caret (-1: the keys go elsewhere) and what is chosen
    const ReportLook::FieldText& words() const { return shown; }
    int firstLine() const { return first; }
    int caret() const;
    // What is typed goes here. (Asked of the window, not of hasFocus(): a window behind another has no keyboard
    // now, and gives it to the field it had when it comes to the front)
    bool hasKeys() const { return window()->focusWidget() == this; }

    // What the player wrote, without the spaces round it; a word the keyboard is still putting together goes in first
    QString note();
    // Nothing but spaces so far, such a word counted
    bool blank() const { return toPlainText().trimmed().isEmpty() && composing.trimmed().isEmpty(); }

    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

signals:
    void looksOther();   // the page paints again what depends on the words, the caret or what is chosen

protected:
    void paintEvent(QPaintEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void inputMethodEvent(QInputMethodEvent* e) override;
    void focusInEvent(QFocusEvent* e) override;
    void focusOutEvent(QFocusEvent* e) override;

private:
    void finishWord();                       // a word the keyboard is still putting together goes into the text
    void laid();                             // the words are other ones: their lines anew
    void follow();                           // the caret's line comes in sight
    int placeAt(QPointF at) const;
    void go(int place, bool choosing);
    QRectF caretRect(int place) const;       // in the box

    const RomArt* art = nullptr;
    ReportLook::FieldText shown;
    QString composing;                       // not in the text yet
    int composingCaret = 0, first = 0;
    bool pressedHere = false;                // a key was pressed since the keys come here: before, a repeat is of the key that brought them
    QPointF origin;
    qreal perPixel = 1;
};

#endif
