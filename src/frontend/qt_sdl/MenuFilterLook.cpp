#include "MenuFilterLook.h"

#include <algorithm>
#include <numeric>

#include "GameData.h"

using namespace BagShapes;

// What only the filters have
namespace FilterColours
{
constexpr QRgb MoreEdge = 0xFF000000, More = 0xFFC8C8C8;   // the sign that there is more
}

namespace
{
constexpr int High = 60, Lower = 84, RowGap = 20, Ring = 4;    // Lower: the list begins so much lower under them. Ring: the cursor's line, all round
constexpr int WideOfFour = 272, WideOfFive = 224;              // of four and fewer, of more
constexpr int TypeColumns = 4, TypeStep = 80;

void Draw(UiPainter& ui, const QRect& r, const FilterToggle& t, bool picked)
{
    const bool plain = !t.category && !t.opens && t.types.empty();
    ui.toggle(r, plain ? t.words : QString(), t.on, picked, plain ? t.icon : QImage());
    if (plain) return;
    const UiInk ink = t.on ? UiInks::White : UiInks::ToggleOff;
    auto words = [&](int x) { ui.text(QRect(r.x() + x, r.y() + 16, r.width() - x - 8, 30), t.words, ink, UiType::Note); };
    if (t.category)
    {
        ui.icon(r.topLeft() + QPoint(50, 30), 2, t.icon, t.on ? 1 : UiColours::IconOff);
        words(92);
        return;
    }
    for (size_t i = 0; i < t.types.size(); i++) ui.picture(r.topLeft() + QPoint(20 + 76 * int(i), 18), 2, TypeSign(t.types[i]));
    if (!t.words.isEmpty()) words(t.types.empty() ? 24 : 106);
    if (t.opens && !t.on)
        ui.pixels(QPoint(r.x() + r.width() - 52, r.y() + 22), 2, {"....###....", "....#w#....", "#####w#####", ".#wwwwwww#.", "..#wwwww#..", "...#www#...", "....#w#....", ".....#....."},
                  {{'#', FilterColours::MoreEdge}, {'w', FilterColours::More}});
}

// As wide as the item's box under them: what is left is shared between them. Three and fewer stand as four do
std::vector<QRect> TogglesAt(const std::vector<FilterToggle>& row, int top)
{
    const int count = int(row.size());
    std::vector<int> wide;
    for (const FilterToggle& t : row) wide.push_back(t.wide ? t.wide : count > 4 ? WideOfFive : WideOfFour);
    const int left = Box.width() - std::accumulate(wide.begin(), wide.end(), 0);
    std::vector<QRect> at;
    int before = 0;
    for (int i = 0; i < count; i++)
    {
        const int gaps = count < 4 ? i * RowGap : qRound(i * left / qreal(2 * (count - 1))) * 2;   // (on the game's pixels, two of the grid's)
        at.emplace_back(Box.x() + before + gaps, top, wide[i], High);
        before += wide[i];
    }
    return at;
}

// The types stand where the list does, on a phone at least a finger apart
QRect TypeAt(int i, const Places& at, const UiPage& page)
{
    const int step = page.onPhone() ? std::max(TypeStep, page.finger()) : TypeStep;
    return QRect(Box.x() + i % TypeColumns * (WideOfFour + RowGap), at.list.y() + i / TypeColumns * step, WideOfFour, High);
}

void PaintOne(UiPage& page, const QRect& r, const FilterToggle& t, bool picked)
{
    PictureKey key("filter");
    t.add(key);
    page.piece(r.adjusted(-Ring, -Ring, Ring, Ring), key << picked, [&](UiPainter& ui) { Draw(ui, r, t, picked); });
    page.touch(t.target, r);
}
}

void FilterToggle::add(PictureKey& key) const
{
    key << words << icon.cacheKey() << on << category << opens << types.size();
    for (int type : types) key << type << GameData::TypeIcon(type).cacheKey();
}

void FilterView::add(PictureKey& key) const
{
    key << row.size() << at;
    for (const FilterToggle& t : row) t.add(key);
}

BagShapes::Places FilterLook::PlacesOf(const UiPage& page, int all, bool filters) { return filters ? BagShapes::Places(page, all, 4, Lower) : BagShapes::Places(page, all); }

void FilterLook::DrawRow(UiPainter& ui, const FilterView& v, const Places& at)
{
    const std::vector<QRect> row = TogglesAt(v.row, at.top);
    for (size_t i = 0; i < row.size(); i++) Draw(ui, row[i], v.row[i], int(i) == v.at);
}

void FilterLook::Paint(UiPage& page, const FilterView& v, const Places& at)
{
    const std::vector<QRect> row = TogglesAt(v.row, at.top);
    for (size_t i = 0; i < row.size(); i++) PaintOne(page, row[i], v.row[i], int(i) == v.at);
}

void FilterLook::PaintTypes(UiPage& page, const FilterView& v, const Places& at)
{
    const std::vector<QRect> row = TogglesAt(v.row, at.top);
    for (size_t i = 0; i < row.size(); i++) PaintOne(page, row[i], v.row[i], false);   // (the cursor's line stays dimmed round the one it came from)
    for (size_t i = 0; i < v.types.size(); i++) PaintOne(page, TypeAt(int(i), at, page), v.types[i], int(i) == v.typeAt);
}
