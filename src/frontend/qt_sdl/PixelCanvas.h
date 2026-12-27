/*
    Duotone: the new look's pixel grid (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md.

    A screen in the new look is laid out on a grid of 1920 x 1080 pixels (the approved pictures'), wider
    or higher when the window's shape is, and only ever draws on that grid. Most of the game's pixels are
    2 grid pixels wide, its letters and icons 2 or 3. Here is decided, once, how the grid meets the
    window:

      s = screen pixels per grid pixel that would just fit the window
      sharp   one grid pixel = a whole number of screen pixels: s is whole, or up to SharpRoom over
              it (the grid is as much bigger than the design)
      odd     anything between: OddSizes says which. Soft (decided until Playwright says otherwise,
              2026-12-27) fills the window: drawn at the next whole number, made smaller once, smoothly.
              Sharp keeps to the whole number below: everything smaller, on a bigger grid. Under 1
              nothing whole fits, so both are soft: a phone with 1080 rows, whose clear area has some
              1045 (s = 0.97), is one of those

    paint() draws a piece of the grid through a kept picture (MenuPictures.h), so a repaint that changes
    nothing in it is one copy, and the smoothing is done once. The picture goes by itself a moment after
    the screen stops drawing it.
*/
#ifndef PIXELCANVAS_H
#define PIXELCANVAS_H

#include <functional>
#include <type_traits>
#include <vector>

#include <QPainter>
#include <QPoint>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>

// Everything a piece's drawing depends on, in any order that is always the same:
//   PictureKey("xmenu.list") << rosa << row.label << row.count
class PictureKey
{
public:
    explicit PictureKey(const char* what) { *this << QString(what); }
    PictureKey& operator<<(const QString& s)
    {
        numbers.push_back(s.size());
        for (QChar c : s) numbers.push_back(c.unicode());
        return *this;
    }
    template <typename N, typename = std::enable_if_t<std::is_arithmetic_v<N> || std::is_enum_v<N>>>
    PictureKey& operator<<(N n) { numbers.push_back(static_cast<qreal>(n)); return *this; }

    std::vector<qreal> numbers;
};

class PixelCanvas
{
public:
    enum class Odd { Soft, Sharp };
    static constexpr Odd OddSizes = Odd::Soft;
    static constexpr qreal SharpRoom = 0.12;
    static constexpr int Wide = 1920, High = 1080;   // the design's
    // What the pieces of one paint may cover together, in whole screens of the design, and how many they
    // may be: more doesn't stay kept beside each other (MenuPictures::MaxBytes, MaxKept) at 4K or on a
    // phone with 1440 rows, and is drawn anew at every paint. A screen's test counts its own
    static constexpr qreal MostCovered = 1.5;
    static constexpr int MostPieces = 40;

    // room: where the screen may draw, in window units (the whole window; a phone's clear area);
    // density: screen pixels per window unit (PanelStyle::DeviceScale of the painter)
    PixelCanvas(const QRectF& room, qreal density, Odd odd = OddSizes);

    QSize size() const { return grid; }      // never less than the design's; one side or both may be more
    bool soft() const { return pixel != drawn; }

    // A grid rectangle in window units (tap areas, what the camera makes room for)
    QRectF toWindow(const QRect& r) const;

    // Draws the grid's `piece` with `draw`: a painter in grid pixels, no smoothing. `draw` may depend on
    // nothing but `key`. shift: the piece moved by so many window units (a page sliding in)
    void paint(QPainter& p, const QRect& piece, const PictureKey& key, const std::function<void(QPainter&)>& draw, QPointF shift = {}) const;

private:
    qreal density, pixel;   // screen pixels per window unit; per grid pixel as shown
    int drawn;              // ... as drawn (the same when sharp)
    QPoint origin;          // the grid's top left, in screen pixels
    QSize grid;
};

#endif
