#include "CardParts.h"

#include <cstdlib>

#include "MoveButton.h"
#include "UiShape.h"

namespace CardColours
{
constexpr QRgb Ring = 0xFF808080, Paper = 0xFFFBFBFB;
}

namespace CardParts
{
void Halves(UiPainter& ui, const QRect& r, int dot, QRgb high, QRgb low)
{
    const int half = r.height() / dot / 2 * dot;
    ui.fill(QRect(r.x(), r.y(), r.width(), half), high);
    ui.fill(QRect(r.x(), r.y() + half, r.width(), r.height() - half), low);
}

void CutPlate(UiPainter& ui, const QRect& r, int dot, int cut, const UiColours::Octagon& tone)
{
    ui.octagon(r, cut, {{tone.layers[0], tone.layers[1], tone.layers[2], tone.layers[2]}});
    const int half = r.height() / dot / 2 * dot;
    const QRegion lower(r.x(), r.y() + half, r.width(), r.height() - half);
    for (const QRect& row : UiShape::Stepped(r, dot, cut).smaller().smaller().region() & lower) ui.fill(row, tone.layers[3]);
}

void PointedPlate(UiPainter& ui, const QRect& r, int dot, int cut, const UiColours::Octagon& tone)
{
    const auto layer = [&](int in, QRgb high, QRgb low) {
        const QRect at = Inset(r, in, dot);
        const int rows = at.height() / dot;
        for (int y = 0; y < rows; y++)
        {
            const int start = cut * std::abs(2 * y + 1 - rows) / rows * dot;
            ui.fill(QRect(at.x() + start, at.y() + y * dot, at.width() - 2 * start, dot), y < rows / 2 ? high : low);
        }
    };
    layer(0, tone.layers[0], tone.layers[0]);
    layer(1, tone.layers[1], tone.layers[1]);
    layer(2, tone.layers[2], tone.layers[3]);
}

void Paper(UiPainter& ui, const QRect& r, int dot)
{
    ui.fill(Inset(r, -1, dot), CardColours::Ring);
    ui.fill(r, UiColours::Black);
    ui.fill(Inset(r, 1, dot), CardColours::Paper);
}

int TagWide(const UiPainter& ui, const QString& word, UiType type, int dot, int room) { return ((ui.width(word, type) + dot - 1) / dot + room) * dot; }

void TagPlate(UiPainter& ui, const QRect& r, int dot, QRgb colour)
{
    ui.fill(r, UiColours::Black);
    ui.fill(Inset(r, 1, dot), colour);
}

void Cursor(UiPage& page, const char* name, const QRect& r, int dot, bool rosa)
{
    page.piece(Inset(r, -MoveButton::CursorOut, dot), PictureKey(name), [&](UiPainter& ui) { MoveButton::Cursor(ui, r, dot, rosa); });
}
}
