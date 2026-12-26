/*
    Duotone: draws the small line that says how to see the affixes' numbers (GPL-3.0, same as melonDS):
    AffixLines.h HelpFor. A controller's button as its picture when there is one (PadPictures.h), else
    its name. The words are drawn by the screen's own text, so they look like the rest of it.
*/
#ifndef AFFIXHELP_H
#define AFFIXHELP_H

#include <algorithm>

#include "AffixLines.h"
#include "PadPictures.h"

namespace AffixHelp
{
// In r, from its left or against its right edge. text(rect, flags, words) draws, width(words) measures;
// words too wide for one line go over two. Returns the room it took
template <class Text, class Width>
QRectF Paint(QPainter& p, const QRectF& r, bool right, const AffixLines::Help& h, const PadPictures* pads, Text text, Width width)
{
    // (a button's picture is drawn a little over the words' line: at its height it is too small to read)
    const QRectF tall = r.adjusted(0, -r.height() * 0.3, 0, r.height() * 0.3);
    const qreal picture = pads && !h.pictures.empty() ? pads->width(tall.height(), h.style, h.pictures) : 0;
    // (a hair of room before the colon: at some sizes the game's font runs "t:" together)
    const QString words = QString(picture > 0 ? h.words : h.full).replace("t: ", QString("t") + QChar(0x200A) + ": ")
                              .replace("the Keys page", QString("the%1Keys%1page").arg(QChar(0xA0)));   // (over two lines: kept together)
    const qreal gap = picture > 0 ? r.height() * 0.3 : 0;
    const qreal room = std::min<qreal>(r.width() - picture - gap, width(words) + 2), all = picture + gap + room;
    const QRectF at(right ? r.right() - all : r.left(), r.top(), all, r.height());
    if (picture > 0) pads->paint(p, QRectF(at.left(), tall.top(), picture, tall.height()), h.style, h.pictures);
    const int side = right ? Qt::AlignRight : Qt::AlignLeft;
    text(QRectF(at.right() - room, r.top(), room, r.height()), int(side | Qt::AlignVCenter | Qt::TextWordWrap), words);
    return at;
}
}

#endif
