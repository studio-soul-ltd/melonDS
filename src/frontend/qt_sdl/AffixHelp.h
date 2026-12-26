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
QRectF Paint(QPainter& p, const QRectF& r, bool right, const AffixLines::Key& key, const QString& what, Text text, Width width)
{
    const AffixLines::Help h = AffixLines::HelpFor(key, what);
    const qreal picture = key.pads && !h.pictures.empty() ? key.pads->width(r.height(), h.style, h.pictures) : 0;
    const QString& words = picture > 0 ? h.words : h.full;
    const qreal gap = picture > 0 ? r.height() * 0.3 : 0;
    const qreal room = std::min(r.width() - picture - gap, width(words) + 2), all = picture + gap + room;
    const QRectF at(right ? r.right() - all : r.left(), r.top(), all, r.height());
    if (picture > 0) key.pads->paint(p, QRectF(at.left(), r.top(), picture, r.height()), h.style, h.pictures);
    const int side = right ? Qt::AlignRight : Qt::AlignLeft;
    text(QRectF(at.right() - room, r.top(), room, r.height()), int(side | Qt::AlignVCenter | Qt::TextWordWrap), words);
    return at;
}
}

#endif
