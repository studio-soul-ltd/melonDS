/*
    Duotone: a label that fits its button (MenuGadgets::Button). A label wider than its room keeps
    its start and ends in "…", so a row never loses the words that say what it is: a centred label
    that overflowed lost both ends (the Pocket's Build rows at a phone's size showed "20), 10 Planks
    (0 of 10) · needs 3 badges · b" for the Mine, 2026-12-19; Duotone docs/MENUS.md "Gadgets").

    `width` measures a string in the room's units: the painter's font metrics in the app, a stand-in
    in tests/LabelFitTests.cpp. So this header needs only Qt Core and is tested without a window.

    GPL-3.0, like melonDS.
*/
#pragma once

#include <QString>

namespace MenuLabel
{
// "…", the mark a shortened label ends with
inline QString Ellipsis() { return QString(QChar(0x2026)); }

// `label` as it fits `room`: whole when it fits; else its longest start (trailing spaces dropped)
// with "…" after it; "…" alone when not even one letter fits with it; empty when "…" doesn't fit
// either. `width(s)` must not shrink as `s` grows (true of any font's advance).
template <class Width>
QString Fit(const QString& label, double room, Width width)
{
    if (width(label) <= room) return label;
    const QString mark = Ellipsis();
    auto start = [&](int n) { QString s = label.left(n); while (!s.isEmpty() && s.back().isSpace()) s.chop(1); return s; };
    // the longest start that fits with the mark: binary search over its length
    int lo = 0, hi = int(label.size()) - 1;
    while (lo < hi)
    {
        const int mid = (lo + hi + 1) / 2;
        if (width(start(mid) + mark) <= room) lo = mid;
        else hi = mid - 1;
    }
    const QString head = start(lo);
    if (!head.isEmpty() && width(head + mark) <= room) return head + mark;
    return width(mark) <= room ? mark : QString();
}
}  // namespace MenuLabel
