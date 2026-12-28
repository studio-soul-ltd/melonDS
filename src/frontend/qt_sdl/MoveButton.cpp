#include "MoveButton.h"

#include <algorithm>

#include "PanelStyle.h"
#include "UiPainter.h"

// The slanted ends: a type's bright, mid, shade and dark; the middle: its ground and its dots
namespace MoveButtonColours
{
struct Ends { QRgb bright, mid, shade, dark; };
constexpr Ends Normal = {0xFFE3E3E3, 0xFF797979, 0xFF616161, 0xFF494949}, Fire = {0xFFFB3028, 0xFFBA2018, 0xFF9A2018, 0xFF791810},
               Electric = {0xFFFBC328, 0xFFB28A18, 0xFF8A6918, 0xFF614910};
// the others' bright, by type; 0: the app's colour for the type (PanelStyle::TypeColour)
constexpr QRgb Bright[18] = {0, 0xFFF08C46, 0, 0, 0xFFD69C58, 0xFFC4B882, 0, 0, 0, 0, 0xFF4090F8, 0xFF70D840, 0, 0, 0xFF58CEF0, 0, 0xFF96787D, 0xFFF888C8};
struct Middle { QRgb fill, dot; };
constexpr Middle Grounds[] = {{0xFF383838, 0xFF282828}, {0xFF404860, 0xFF303850}, {0xFF644054, 0xFF523044}};
}

namespace MoveButton
{
namespace
{
constexpr int NormalType = 0, FireType = 9, ElectricType = 12, Types = 18;

QRgb Darker(QRgb c, int percent) { return qRgb(qRed(c) * percent / 100, qGreen(c) * percent / 100, qBlue(c) * percent / 100); }

MoveButtonColours::Ends EndsOf(int type)
{
    if (type == NormalType || type < 0 || type >= Types) return MoveButtonColours::Normal;
    if (type == FireType) return MoveButtonColours::Fire;
    if (type == ElectricType) return MoveButtonColours::Electric;
    const QRgb own = MoveButtonColours::Bright[type], bright = own ? own : PanelStyle::TypeColour(type).rgb();
    return {bright, Darker(bright, 72), Darker(bright, 58), Darker(bright, 44)};
}

// Where a row begins: out to a point near the top, then slowly back in; the right end is the same upside down
int Start(int y) { return y < 10 ? 12 - y : y < 14 ? 2 : 2 + (y - 12) / 2; }
int Last(QSize size, int y) { return size.width() - 1 - Start(size.height() - 1 - y); }
constexpr int EndColumns = 9;   // an end's, from its edge to the middle
}

QImage Picture(int type, Ground ground, QSize size)
{
    const MoveButtonColours::Ends c = EndsOf(type);
    const MoveButtonColours::Middle& in = MoveButtonColours::Grounds[int(ground)];
    const QRgb rows[] = {UiColours::Black, UiColours::Black, c.mid, UiColours::Black},
               columns[EndColumns] = {UiColours::Black, c.dark, c.mid, UiColours::Black, c.mid, c.bright, c.bright, c.shade, UiColours::Black};
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    for (int y = 0; y < size.height(); y++)
    {
        const int from = Start(y), to = Last(size, y), edge = std::min(y, size.height() - 1 - y);
        for (int x = from; x <= to; x++)
        {
            const int side = std::min(x - from, to - x);
            img.setPixel(x, y, edge < int(std::size(rows)) && side >= 3 ? rows[edge]
                               : side < EndColumns                      ? columns[side]
                               : x % 3 && y % 3                         ? in.dot
                                                                        : in.fill);
        }
    }
    return img;
}

QRect Inside(QSize size, int first, int last)
{
    int from = 0, to = size.width() - 1;
    for (int y = first; y <= last; y++)
    {
        from = std::max(from, Start(y) + EndColumns);
        to = std::min(to, Last(size, y) - EndColumns);
    }
    return QRect(from, first, to - from + 1, last - first + 1);
}

void Cursor(UiPainter& ui, const QRect& button, int dot, bool rosa)
{
    const auto corners = [&](const QRect& r, int longSide, int thick, QRgb colour) {
        const int far = longSide * dot, near = thick * dot;
        for (const bool right : {false, true})
            for (const bool foot : {false, true})
                for (const QSize s : {QSize(far, near), QSize(near, far)})
                    ui.fill(QRect(QPoint(right ? r.x() + r.width() - s.width() : r.x(), foot ? r.y() + r.height() - s.height() : r.y()), s), colour);
    };
    const int out = CursorOut * dot, line = out - dot;
    corners(button.adjusted(-out, -out, out, out), 9, 4, UiColours::Black);
    corners(button.adjusted(-line, -line, line, line), 7, 2, UiColours::StripeOf(rosa, true).dark);
}
}
