/*
    Duotone: a page's ground, made in the game's pixels (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md.

    For a page approved at the game's own pixels, 4 grid pixels each, whose window begins at (40, 40): the Pokedex. A
    piece of the page makes only what lies in it, so a ground is written once for the whole page, in the page's own
    game pixels, and every piece gets its part.

        UiDots d(piece);
        d.rect(0, 0, 460, 24, Bar);
        d.each(0, 24, 460, 226, [](int x, int y) { return x % 8 == 6 || y % 8 == 0 ? Line : Face; });
        d.onto(ui);
*/
#ifndef UIDOTS_H
#define UIDOTS_H

#include <QImage>
#include <QPoint>
#include <QRect>

#include "UiPainter.h"

class UiDots
{
public:
    static constexpr int Dot = 4;
    static constexpr QPoint From{40, 40};
    static constexpr QPoint At(int x, int y) { return From + QPoint(x, y) * Dot; }
    static constexpr QRect At(int x, int y, int wide, int high) { return QRect(At(x, y), QSize(wide, high) * Dot); }

    // piece: grid pixels, from a whole dot to a whole dot
    explicit UiDots(const QRect& piece) : in((piece.topLeft() - From) / Dot, piece.size() / Dot), img(in.size(), QImage::Format_ARGB32_Premultiplied) { img.fill(0); }
    // columns x0 to x1 and rows y0 to y1, without the last
    void rect(int x0, int y0, int x1, int y1, QRgb colour) { each(x0, y0, x1, y1, [&](int, int) { return colour; }); }
    template <typename Colour> void each(int x0, int y0, int x1, int y1, Colour&& colour)
    {
        over(x0, y0, x1, y1, [&](int x, int y, QRgb) { return colour(x, y); });
    }
    // the same from what is there already: colour(x, y, now)
    template <typename Colour> void over(int x0, int y0, int x1, int y1, Colour&& colour)
    {
        const QRect r = QRect(x0, y0, x1 - x0, y1 - y0) & in;
        for (int y = r.top(); y <= r.bottom(); y++)
        {
            QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y - in.y())) - in.x();
            for (int x = r.left(); x <= r.right(); x++) row[x] = colour(x, y, row[x]);
        }
    }
    void onto(UiPainter& ui) const { ui.picture(At(in.x(), in.y()), Dot, img); }

private:
    const QRect in;
    QImage img;
};

#endif
