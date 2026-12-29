#include "MovePlate.h"

#include <algorithm>

void MovePlate::DrawPlate(UiPainter& ui, const QRect& r, const PlateTones& t)
{
    constexpr int Dot = 2, Deep = 10, Least = 2;
    const int high = r.height() / Dot, wide = r.width() / Dot;
    const auto in = [&](int row) { return std::max(Least, Deep - std::min(row, high - 1 - row) / 2); };
    const auto span = [&](int row, int from, int to, QRgb colour) { ui.fill(QRect(r.x() + from * Dot, r.y() + row * Dot, (to - from) * Dot, Dot), colour); };
    for (int row = 0; row < high; row++)
    {
        const int end = std::min(row, high - 1 - row), from = in(row);
        if (end == 0) { span(row, from, wide - from, t.edge); continue; }
        // where the edge steps the line is as long as the step, so it stays whole
        const int line = from + 1, next = line + 1 + (end > 1 && in(end - 1) > from ? 1 : 0);
        span(row, from, wide - from, t.edge);
        span(row, line, wide - line, row < 12 || end == 1 ? t.top : row < 27 ? t.line : t.foot);
        if (end == 1) continue;
        span(row, next, wide - next, row == high - 3 ? t.shade : t.inner);
        if (end > 2) span(row, next + 1, wide - next - 1, t.face);
    }
}
