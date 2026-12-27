/*
    Duotone: what moves by itself on the window's kept picture (GPL-3.0, same as melonDS).
    Duotone card i6jl46o1; AppShell::pictureChanges has the rule.

    The OpenGL view keeps the overlays' picture. What only turns or bobs in its place (the running rim of a
    selection, the arrow of a page that scrolls) says where it is as it is drawn, and while nothing else changes
    only that rectangle is painted again, not the whole window. It is painted again for as long as it says so.
*/
#ifndef MOVINGPARTS_H
#define MOVINGPARTS_H

#include <QPainter>
#include <QRect>
#include <QRectF>

namespace MovingParts
{
// Something moves inside `r` (the painter's units), wherever it is in there at the moment. From a paint, every time
void Note(QPainter& p, const QRectF& r);
// One was drawn a moment ago: it is due again
bool Any();

// Where they were in one whole paint of the window's picture (this thread's). Begin with the picture that is
// painted; End = its pixels they lie in, empty when none was drawn or one went into another picture (place unknown)
void RecordBegin(const QPaintDevice* target);
QRect RecordEnd();
}

#endif
