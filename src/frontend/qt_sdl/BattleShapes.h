/*
    Duotone: shapes the battle's new look draws itself, row by row (GPL-3.0, same as melonDS): the buttons of
    BattlePanelCommandLook.h, the Bag's and the party's plates of BattlePanelSideLook.h. And a picture greyed or faint.
*/
#ifndef BATTLESHAPES_H
#define BATTLESHAPES_H

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include <QImage>
#include <QPainter>

#include "UiPainter.h"

namespace BattleShapes
{
inline QRgb Shade(QRgb c, double by)
{
    const auto part = [&](int v) { return int(std::lround(v * by)); };
    return qRgb(part(qRed(c)), part(qGreen(c)), part(qBlue(c)));
}

// ---- a shape, row by row, in the game's pixels ---------------------------------------------------------
struct Span
{
    int from = 0, to = -1;   // both in it; none: to < from
    bool there() const { return to >= from; }
};
using Shape = std::vector<Span>;

// `shape` without its outermost pixels. Thick: the ones that touch by a corner go too, so a flat slope loses as much as its top
inline Shape Inside(const Shape& shape, bool thick)
{
    Shape out(shape.size());
    const int in = thick ? 1 : 0;
    for (size_t y = 1; y + 1 < shape.size(); y++)
    {
        const Span &above = shape[y - 1], &here = shape[y], &below = shape[y + 1];
        if (!above.there() || !here.there() || !below.there()) continue;
        out[y] = {std::max({here.from + 1, above.from + in, below.from + in}), std::min({here.to - 1, above.to - in, below.to - in})};
    }
    return out;
}

// Draws a shape's rows at `at`, k grid pixels to one of the game's
struct Pen
{
    UiPainter& ui;
    QPoint at;
    int k;

    void run(int from, int to, int y, QRgb colour) const { ui.fill(QRect(at.x() + from * k, at.y() + y * k, (to + 1 - from) * k, k), colour); }
    void shape(const Shape& s, QRgb colour) const
    {
        for (int y = 0; y < int(s.size()); y++)
            if (s[y].there()) run(s[y].from, s[y].to, y, colour);
    }
};

// ---- a picture drawn apart, then changed as a whole ------------------------------------------------------
using Draw = std::function<void(UiPainter&)>;

inline void Changed(UiPainter& ui, const RomArt& art, bool rosa, const QRect& r, const Draw& draw, const std::function<QRgb(QRgb)>& change)
{
    QImage img(r.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.translate(-r.topLeft());
    UiPainter own(p, art, rosa);
    draw(own);
    p.end();
    for (int y = 0; y < img.height(); y++)
        for (QRgb *c = reinterpret_cast<QRgb*>(img.scanLine(y)), *end = c + img.width(); c != end; c++) *c = change(*c);
    ui.picture(r.topLeft(), 1, img);
}

// Without its colours, and darker: it can't be used
inline void Greyed(UiPainter& ui, const RomArt& art, bool rosa, const QRect& r, const Draw& draw, qreal light = 0.55)
{
    Changed(ui, art, rosa, r, draw, [light](QRgb c) {
        const int grey = int(std::lround((0.2126 * qRed(c) + 0.7152 * qGreen(c) + 0.0722 * qBlue(c)) * light));
        return qRgba(grey, grey, grey, qAlpha(c));
    });
}

// What lies behind it shows through: `shows` of it stays
inline void Faint(UiPainter& ui, const RomArt& art, bool rosa, const QRect& r, const Draw& draw, qreal shows)
{
    Changed(ui, art, rosa, r, draw, [shows](QRgb c) {   // (premultiplied: every part of it alike)
        const auto part = [shows](int v) { return int(std::lround(v * shows)); };
        return qRgba(part(qRed(c)), part(qGreen(c)), part(qBlue(c)), part(qAlpha(c)));
    });
}
}

#endif
