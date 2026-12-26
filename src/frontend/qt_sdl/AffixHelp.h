/*
    Duotone: draws the small line that says how to see the affixes' numbers (GPL-3.0, same as melonDS):
    AffixLines.h HelpFor. A controller's button as its picture when there is one (PadPictures.h), else
    its name; the pictures are dark, as our cards are, so one has a light edge here. The words are drawn by the screen's own text, so they look like the rest of it.
*/
#ifndef AFFIXHELP_H
#define AFFIXHELP_H

#include <algorithm>
#include <cmath>

#include "AffixLines.h"
#include "PadPictures.h"
#include "PanelStyle.h"

namespace AffixHelp
{
constexpr qreal Edge = 1;                  // the light edge round a button's picture

// The height to ask PadPictures for beside words this high: twice the picture's own pixels wherever
// the words are big enough to read (at its own size a stick is a dark dot), more on a big screen
inline qreal PictureHeight(qreal words)
{
    const qreal tall = words * 1.6;
    return tall < 20 ? tall : std::max<qreal>(tall, 32);
}

// The button's pictures from `at`'s left, in the middle of its height, with the edge round their shape
inline void PaintButton(QPainter& p, const QRectF& at, const AffixLines::Help& h, const PadPictures& pads)
{
    QImage picture(at.size().toSize() + QSize(1, 1), QImage::Format_ARGB32_Premultiplied);
    picture.fill(Qt::transparent);
    {
        QPainter q(&picture);
        pads.paint(q, QRectF(QPointF(Edge, 0), at.size()), h.style, h.pictures);
    }
    QImage shape = picture;
    {
        QPainter q(&shape);
        q.setCompositionMode(QPainter::CompositionMode_SourceIn);
        q.fillRect(shape.rect(), PanelStyle::Duo::Text);
    }
    const QPointF to(std::round(at.left()), std::round(at.top()));
    for (const qreal dx : {-Edge, 0.0, Edge})
        for (const qreal dy : {-Edge, 0.0, Edge}) p.drawImage(to + QPointF(dx, dy), shape);
    p.drawImage(to, picture);
}

// In r, from its left or against its right edge. text(rect, flags, words) draws, width(words) measures;
// words too wide for one line go over two. Returns the room it took
template <class Text, class Width>
QRectF Paint(QPainter& p, const QRectF& r, bool right, const AffixLines::Help& h, const PadPictures* pads, Text text, Width width)
{
    // (words, and their width with a hair to spare)
    const auto wide = [&](const QString& s) { return width(s) + 2; };
    const qreal tall = PictureHeight(r.height());
    const qreal button = pads && !h.pictures.empty() ? pads->width(tall, h.style, h.pictures) : 0;
    if (button > 0)
    {
        const qreal gap = r.height() * 0.3, before = wide(h.before), after = wide(h.after);
        const qreal picture = button + 2 * Edge, all = before + gap + picture + gap / 2 + after;
        const QRectF at(right ? r.right() - all : r.left(), r.top(), all, r.height());
        const int flags = int(Qt::AlignLeft | Qt::AlignVCenter);
        text(QRectF(at.left(), r.top(), before, r.height()), flags, h.before);
        PaintButton(p, QRectF(at.left() + before + gap, r.center().y() - tall / 2, picture, tall), h, *pads);
        text(QRectF(at.right() - after, r.top(), after, r.height()), flags, h.after);
        return at;
    }
    // (a hair of room before the colon: at some sizes the game's font runs "t:" together)
    const QString words = QString(h.full).replace("t: ", QString("t") + QChar(0x200A) + ": ")
                              .replace("the Keys page", QString("the%1Keys%1page").arg(QChar(0xA0)));   // (over two lines: kept together)
    const qreal room = std::min<qreal>(r.width(), wide(words));
    const QRectF at(right ? r.right() - room : r.left(), r.top(), room, r.height());
    text(at, int((right ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter | Qt::TextWordWrap), words);
    return at;
}
}

#endif
