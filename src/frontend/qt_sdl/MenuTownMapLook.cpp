#include "MenuTownMapLook.h"

#include <algorithm>
#include <cmath>

using namespace TownMapLook;

namespace TownMapColours
{
constexpr QRgb Ground = 0xFF20698A, Rim = 0xFF61AAC3, Rule = 0xFFFBFBFB, FrameEdge = 0xFF181818, Frame = 0xFFFBB218;
constexpr UiInk Words = {0xFFFFFFFF, 0xFF184D69};
// the lens of the game's upper screen: its place's edge, the dark glass, the title's band, the page and its lines
constexpr QRgb LensEdge = 0xFF184D69, Glass = 0xFF282828, Band = 0xFFDBDBCB, BandEdge = 0xFF797979,
               Paper = 0xFFFBFBFB, PaperEdge = 0xFFAAAAAA, PaperMiddle = 0xFF717171, PaperLine = 0xFFDBDBCB;
constexpr QRgb UnseenEdge = 0xFF797979, Unseen = 0xFFC3C3B2;
constexpr UiInk UnseenSign = {0xFFFBFBFB, 0xFF797979};
}
using namespace TownMapColours;

namespace
{
constexpr int Dot = 4;                                      // the whole page is approved at the game's pixels ×4
constexpr QRect Window(34, 34, 1852, 1012), Head(34, 34, 1852, 118), Foot(34, 944, 1852, 102);
constexpr QRect Bar(40, 944, 1840, 96), Button(1126, 944, 432, 96);
constexpr QRect Zoom(1590, 948, 88, 88), Close(1682, 948, 88, 88), Back(1774, 948, 108, 88);
constexpr int Small = 30;                                   // a small line's height

// The pieces between the head and the foot, beside each other: the map's, the legend's, the lens's
struct Pieces { QRect map, legend, side; };
Pieces PiecesOf(const Places& at)
{
    const int top = Head.y() + Head.height() - at.up, end = Foot.y() - at.down, right = 1126;
    const QRect side(right, top, 760, end - top);
    if (!at.low) return {QRect(34, top, 1092, 684), QRect(34, top + 684, 1092, 108), side};
    const int beside = at.map.x() + at.map.width() + 4;
    return {QRect(34, top, beside - 34, end - top), QRect(beside, top, right - beside, end - top), side};
}

// The lens's rows, the game's pixels: its title's band, its page with a line across, the first of the ruled lines under that
// and from one to the next; middle: where the round glass is widest
struct LensRows { int band, page, across, ruled, step, end, middle; };
LensRows RowsOf(const Places& at)
{
    if (!at.low) return {21, 45, 99, 105, 12, 180, 112};
    const int high = at.lens.height() / Dot;
    return {5, 28, 64, 69, high >= 148 ? 12 : 11, high - 4, high - 60};
}

void DrawGround(UiPainter& ui, const Places& at) { ui.window(at.window, UiGround::Flat(Ground), Rim); }

// The lens, the game's pixels: a round glass, cut off at its sides and its foot, on it the title's band and the page.
// lines: the page's ruled lines
void DrawLens(UiPainter& ui, const QRect& Lens, const LensRows& rows, int lines)
{
    const int Wide = Lens.width() / Dot, High = Lens.height() / Dot;
    constexpr int Middle = 90;
    auto fill = [&](int from, int y, int to, QRgb colour) { ui.fill(QRect(Lens.x() + from * Dot, Lens.y() + y * Dot, (to - from + 1) * Dot, Dot), colour); };
    auto half = [&](int y, int wide, int high) { return wide * std::sqrt(std::max(0.0, 1 - double(y - rows.middle) * (y - rows.middle) / (high * high))); };
    for (int y = 0; y < High; y++)
    {
        if (y == 0 || y == High - 1) fill(0, y, Wide - 1, LensEdge);
        else { fill(0, y, 0, LensEdge); fill(Wide - 1, y, Wide - 1, LensEdge); }
        auto across = [&](double half, QRgb colour) { fill(std::max(0, int(std::ceil(Middle - half))), y, std::min(Wide - 1, int(std::floor(Middle + half))), colour); };
        if (y > 2) across(half(y, 96, 110), Glass);
        const double page = half(y, 94, 108);
        const int inBand = y - rows.band, inRuled = y - rows.ruled;
        if (inBand >= 0 && inBand <= 20) across(page, inBand == 0 || inBand == 20 ? BandEdge : Band);
        if (y < rows.page || y > rows.end) continue;
        const bool line = inRuled >= 0 && inRuled % rows.step == 0 && inRuled / rows.step < lines;
        across(page, y == rows.page || y == rows.end || y == rows.across || y == rows.across + 2 ? PaperEdge : y == rows.across + 1 ? PaperMiddle : line ? PaperLine : Paper);
    }
}

// The place's words as lines in the round page: the lines nearer its middle are longer
QStringList Lines(const UiPainter& ui, const QString& words, UiType type)
{
    constexpr int Room[] = {592, 628, 648};
    QStringList lines = {QString()};
    for (const QString& word : words.split(' ', Qt::SkipEmptyParts))
    {
        const QString more = lines.last().isEmpty() ? word : lines.last() + ' ' + word;
        if (lines.last().isEmpty() || ui.width(more, type) <= Room[std::min<int>(lines.size(), 3) - 1]) lines.last() = more;
        else lines << word;
    }
    if (lines.size() > 3) lines = QStringList{lines[0], lines[1], lines.mid(2).join(' ')};   // (words of ours that are too long: cut, and said to be)
    return lines;
}

// A kind the player hasn't seen: a "?" on a grey disc, 20 of the game's pixels wide, each of them `dot`
void DrawUnseen(UiPainter& ui, QPoint at, int dot)
{
    constexpr int Wide = 20;
    for (int y = 0; y < Wide; y++)
        for (const auto& [reach, colour] : {std::pair(9.9, UnseenEdge), std::pair(8.7, Unseen)})
        {
            const double down = y - 9.5, half = std::sqrt(std::max(0.0, reach * reach - down * down));
            const int from = int(std::ceil(9.5 - half)), to = int(std::floor(9.5 + half));
            if (to >= from) ui.fill(QRect(at.x() + from * dot, at.y() + y * dot, (to - from + 1) * dot, dot), colour);
        }
    ui.text(QRect(at.x(), at.y() + 3 * dot, 21 * dot, 15 * dot), "?", UnseenSign, dot == Dot ? UiType::Large : UiType::Body, UiPainter::Centre);
}

// What is there, two to a line. Where not all of it has room, "+2" stands after the last one, or in its place
// when both would be too wide
void DrawThere(UiPainter& ui, const QStringList& there, int room, QPoint first, int second, int right, int step)
{
    constexpr int Gap = 24;
    auto place = [&](int i) { return QRect(i % 2 ? second : first.x(), first.y() + i / 2 * step, (i % 2 ? right : second) - (i % 2 ? second : first.x()), Small); };
    auto more = [&](int shown) { return QString("+%1").arg(there.size() - shown); };
    int shown = std::min(int(there.size()), room);
    const bool cut = shown < int(there.size()), after = cut && ui.width(there[shown - 1], UiType::Note) + Gap + ui.width(more(shown), UiType::Note) <= place(shown - 1).width();
    if (cut && !after) shown--;
    for (int i = 0; i < shown; i++) ui.text(place(i), there[i], UiInks::Soft, UiType::Note);
    if (after) ui.text(place(shown - 1), more(shown), UiInks::Soft, UiType::Note, UiPainter::Right);
    else if (cut) ui.text(place(shown), more(shown), UiInks::Soft, UiType::Note);
}

void DrawSide(UiPainter& ui, const TownMapView& v, const Places& at)
{
    // what is there, two to a line, and under it a line for the shaking grass: two lines, or three and the rest lower
    constexpr int Left = 1174, Second = 1506, Right = 1802, Most = 3;
    const QRect& Lens = at.lens;
    const LensRows on = RowsOf(at);
    const auto rowAt = [&](int row) { return Lens.y() + row * Dot; };
    const int First = rowAt(on.ruled) + 10, RowHigh = on.step * Dot;
    const int own = v.shaking.isEmpty() ? 0 : 1, rows = std::clamp((int(v.there.size()) + 1) / 2 + own, 2, Most), more = rows - 2;
    DrawLens(ui, Lens, on, 4 + more);
    if (v.name.isEmpty()) return;
    ui.text(QRect(Lens.x(), rowAt(on.band) + 10, Lens.width(), 60), v.name, UiInks::Soft, UiType::Large, UiPainter::Centre);
    const UiType letters = at.low ? UiType::Body : UiType::Large;
    const QStringList lines = Lines(ui, v.words, letters);
    for (int i = 0; i < int(lines.size()); i++) ui.text(QRect(1194, rowAt(on.page) + (at.low ? 6 + i * 46 : 10 + i * 64), 648, UiText::High(letters)), lines[i], UiInks::Soft, letters);
    DrawThere(ui, v.there, 2 * (rows - own), QPoint(Left, First), Second, Right, RowHigh);
    if (own) ui.text(QRect(Left, First + (rows - 1) * RowHigh, Right - Left, Small), v.shaking, UiInks::Soft, UiType::Note);

    const QRect wild(Left, First + rows * RowHigh, Right - Left, Small);
    ui.text(wild, v.wild == TownMapView::Wild::Some ? "Wild Pokémon" : v.wild == TownMapView::Wild::None ? "No wild Pokémon live here." : "You haven't been there yet.", UiInks::Soft, UiType::Note);
    if (v.wild != TownMapView::Wild::Some) return;
    ui.text(wild, QString("Caught %1 / %2").arg(v.caught).arg(v.all), UiInks::Soft, UiType::Note, UiPainter::Right);
    const int n = std::min(int(v.kinds.size()), Kinds);
    // on a low page in the middle of what is left, a size smaller where a third line took the room
    const int under = wild.y() + wild.height(), left = rowAt(on.end) - under, dot = at.low && left < 32 * Dot ? 3 : Dot;
    const int feet = at.low ? under + (left + 32 * dot) / 4 * 2 : 856 + more * 16, top = feet - 22 * dot;
    for (int i = 0; i < n; i++)
    {
        const int middle = Lens.x() + Lens.width() / 2 + (2 * i - (n - 1)) * 50;
        if (v.kinds[i].picture.isNull()) DrawUnseen(ui, QPoint(middle - 10 * dot, top), dot);
        else ui.standing(QPoint(middle, feet), dot, v.kinds[i].picture);
    }
}

void DrawLegend(UiPainter& ui, const TownMapView& v, const Places& at)
{
    using UnovaMapLook::Sign;
    // sign: the room its picture takes; at: where the approved picture has it, as long as there are four at most
    struct Item { Sign sign; const char* words; int wide, down, at; };
    std::vector<Item> items = {{Sign::You, "You", 64, 846, 86}, {Sign::Fly, "You can fly there", 76, 848, 246}, {Sign::Place, "Place", 76, 848, 606}};
    if (v.dungeons || !v.rift) items.push_back({Sign::Dungeon, "Dungeon", 76, 848, 806});
    if (v.rift) items.push_back({Sign::Rift, "Today's Rift", 56, 848, 0});
    if (at.low)
    {
        // beside the map, one under another
        const int left = at.map.x() + at.map.width() + 20, step = 100;
        int y = at.map.y() + (at.map.height() - int(items.size()) * step) / 2;
        for (const Item& i : items)
        {
            UnovaMapLook::DrawSign(ui, QPoint(left + (i.sign == Sign::You ? 20 : i.sign == Sign::Rift ? 16 : 32), y + step / 2), i.sign, v.map);
            const int wide = 1118 - left - i.wide;
            const QStringList lines = ui.lines(i.words, wide, UiType::Note);
            for (int k = 0; k < int(lines.size()); k++) ui.text(QRect(left + i.wide, y + (step - int(lines.size()) * 34) / 2 + k * 34, wide, Small), lines[k], TownMapColours::Words, UiType::Note);
            y += step;
        }
        return;
    }
    int taken = 0, x = 86;
    for (const Item& i : items) taken += i.wide + ui.width(i.words, UiType::Note);
    const int gap = (1102 - x - taken) / std::max(1, int(items.size()) - 1);
    for (const Item& i : items)
    {
        const int left = items.size() <= 4 && i.at ? i.at : x;
        UnovaMapLook::DrawSign(ui, QPoint(left + (i.sign == Sign::You ? 20 : i.sign == Sign::Rift ? 16 : 32), i.down + 32), i.sign, v.map);
        const int wide = ui.text(QRect(left + i.wide, 866, 400, Small), i.words, TownMapColours::Words, UiType::Note);
        x = left + i.wide + wide + gap;
    }
}

void DrawFoot(UiPainter& page, const TownMapView& v, const Places& at)
{
    UiPainter ui = page.at(Dot);
    const int down = at.down;
    DrawGround(page, at);
    ui.promptBar(Bar.translated(0, -down));
    ui.text(QRect(78, 966 - down, 1036, 60), v.said, UiInks::Tab(false), UiType::Large);
    ui.pill(Button.translated(0, -down), v.flying ? "FLY HERE" : "WILD POKÉMON", v.can ? UiState::Picked : UiState::LockedPicked, UiPainter::Left);
    ui.part(QPoint(1594, 952 - down), Dot, v.closeUp ? "map.minus" : "map.plus");
    ui.part(QPoint(1706, 960 - down), Dot, "sign.close");
    ui.part(QPoint(1800, 960 - down), Dot, "sign.back");
}
}

TownMapLook::Places::Places(int high) : low(high < PixelCanvas::High)
{
    // (in eights, so that the map and the lens stay on the game's pixels)
    const int less = (PixelCanvas::High - high) / 8 * 8;
    up = std::min(16, less / 8 * 4);
    down = less - up;
    window = QRect(Window.x(), Window.y() - up, Window.width(), Window.height() - less + 2 * up);
    lens = QRect(1126, 156 - up, 724, 768 - down + up);
    map = QRect(78, 156, 1024, 672);
    if (!low) return;
    const QSize whole = UnovaMapLook::Whole * 3;
    const int room = Foot.y() - down - 8 - lens.y();
    map = QRect(QPoint(map.x(), lens.y() + (room - whole.height()) / 4 * 2), whole);
}

void TownMapLook::Paint(UiPage& page, const RomArt& art, const TownMapView& v, const UiPrompts& tips)
{
    const Places at(page.high());
    const Pieces pieces = PiecesOf(at);
    page.back(UiColours::Shade);
    page.touch("townmap.window", at.window);

    constexpr int Right = 1850, Gap = 28;
    const int been = Right - UiText::Width(art, v.been, UiType::Note), you = been - Gap - UiText::Width(art, v.youAre, UiType::Note);
    const int line = 86 - at.up;
    page.piece(Head.translated(0, -at.up), PictureKey("townmap.head") << v.flying << v.youAre << v.been, [&](UiPainter& ui) {
        DrawGround(ui, at);
        ui.text(QRect(76, line, 300, Small), v.flying ? "Fly" : "Town Map", Words, UiType::Note);
        ui.text(QRect(been, line, Right - been + UiType::Note.scale, Small), v.been, UiInks::White, UiType::Note);
        if (!v.youAre.isEmpty()) ui.text(QRect(you, line, been - you, Small), v.youAre, Words, UiType::Note);
        ui.fill(QRect(78, line + 46, 1772, 2), Rule);
    });
    if (!tips.empty())
    {
        const int left = v.flying ? 168 : 220;
        const QRect r(left, line - 14, you - Gap - left, UiPrompts::High);
        page.piece(r, PictureKey("townmap.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, r); });
    }

    PictureKey map("townmap.map");
    v.map.add(map);
    page.piece(pieces.map, map << v.name, [&](UiPainter& page) {
        UiPainter ui = page.at(Dot);
        DrawGround(page, at);
        page.fill(at.map.adjusted(-4, -4, 4, 4), FrameEdge);
        page.fill(at.map.adjusted(-2, -2, 2, 2), Frame);
        UnovaMapLook::Draw(ui, art, at.map, v.map);
        if (v.name.isEmpty()) return;
        ui.part(at.map.topLeft() + QPoint(4, 8), Dot, "map.plaque");
        ui.text(QRect(at.map.topLeft() + QPoint(62, 26), QSize(480, 60)), v.name, UiInks::Soft, UiType::Large);
    });
    page.touch("townmap.map", at.map);
    page.piece(pieces.legend, PictureKey("townmap.legend") << v.map.town.cacheKey() << v.dungeons << v.rift, [&](UiPainter& page) {
        UiPainter ui = page.at(Dot);
        DrawGround(page, at);
        DrawLegend(ui, v, at);
    });

    PictureKey side("townmap.side");
    side << v.name << v.words << v.there.join('\n') << v.shaking << v.wild << v.caught << v.all;
    for (const TownMapView::Kind& k : v.kinds) side << k.picture.cacheKey();
    page.piece(pieces.side, side, [&](UiPainter& page) {
        UiPainter ui = page.at(Dot);
        DrawGround(page, at);
        DrawSide(ui, v, at);
    });

    page.piece(Foot.translated(0, -at.down), PictureKey("townmap.foot") << v.said << v.flying << v.can << v.closeUp, [&](UiPainter& ui) { DrawFoot(ui, v, at); });
    page.touch(v.flying ? "townmap.fly" : "townmap.wild", Button.translated(0, -at.down));
    page.touch("townmap.zoom", Zoom.translated(0, -at.down));
    page.touch("townmap.close", Close.translated(0, -at.down));
    page.touch("townmap.back", Back.translated(0, -at.down));
}
