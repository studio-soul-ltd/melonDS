/*
    Duotone: a phone's name card (GPL-3.0, same as melonDS): the one look of every name screen on
    a phone, the caught screen's nickname step and the new game's player's and Hugh's names
    (Playwright's mock-up build/mockups/caught/PhoneName, 2026-12-08; one painter since card
    ku0k6y6i's review, 2026-12-09). On the 776 x 362 design (CardPaint::PhoneW / PhoneH):

      left:  who is being named (a 44 x 44 picture) and the name box, our flat keys below them
             (NameKeyboard, 194 design pixels tall);
      right: the question at the top, the buttons at the foot (the first one primary: Done).

    The caller paints the card's frame (CardPaint::Frame), then Paint; the picture and the keys go
    in the rects it returns (the caught screen's sprite, TextUI's trainer or starter; the keys
    through NameKeyboard::paint), and the button rects are the caller's tap targets.
*/
#ifndef PHONENAMECARD_H
#define PHONENAMECARD_H

#include <QPainter>
#include <QString>
#include <vector>

namespace PhoneNameCard
{
// the name as the box shows it
struct Name
{
    QString text;
    int count = 0, max = 0;   // "count / max" at the right
    bool selected = false;    // the whole name shown selected (typing replaces it)
    bool caret = true;        // the caret after it (the caller blinks it)
};

struct Button
{
    QString label;
    bool focused = false;     // the controller's place
};

// where things went, in window pixels
struct Parts
{
    QRectF who, box, keys;            // the picture's place, the name box, the keys' place
    std::vector<QRectF> buttons;      // as given
};

// the name box alone (a PC's caught screen has it too)
void NameBox(QPainter& p, const QRectF& box, qreal s, const Name& name);

// The card's contents on `card` (scale `s`): the box, the question and the buttons (the first one
// primary), top to bottom at the right column's foot
Parts Paint(QPainter& p, const QRectF& card, qreal s, const QString& question, const Name& name,
            const std::vector<Button>& buttons);
}  // namespace PhoneNameCard

#endif
