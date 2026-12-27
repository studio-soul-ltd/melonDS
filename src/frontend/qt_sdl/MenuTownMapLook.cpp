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
constexpr QRect Window(34, 34, 1852, 1012), Head(34, 34, 1852, 118), MapPiece(34, 152, 1092, 684), Legend(34, 836, 1092, 108),
                Side(1126, 152, 760, 792), Foot(34, 944, 1852, 102);
constexpr QRect Lens(1126, 156, 724, 768), Bar(40, 944, 1840, 96), Button(1126, 944, 432, 96);
constexpr QRect Zoom(1590, 948, 88, 88), Close(1682, 948, 88, 88), Back(1774, 948, 108, 88);
constexpr int RowHigh = 48, Small = 30;                     // from a line of the lens's page to the next; a small line's height

void DrawGround(UiPainter& ui) { ui.window(Window, UiGround::Flat(Ground), Rim); }

// The lens, the game's pixels: a round glass, cut off at its sides and its foot, on it the title's band and the page.
// lines: the page's ruled lines, from its 105th row on
void DrawLens(UiPainter& ui, int lines)
{
    constexpr int Wide = Lens.width() / Dot, High = Lens.height() / Dot, Middle = 90, Across = 112;
    auto fill = [&](int from, int y, int to, QRgb colour) { ui.fill(QRect(Lens.x() + from * Dot, Lens.y() + y * Dot, (to - from + 1) * Dot, Dot), colour); };
    auto half = [](int y, int wide, int high) { return wide * std::sqrt(std::max(0.0, 1 - double(y - Across) * (y - Across) / (high * high))); };
    for (int y = 0; y < High; y++)
    {
        if (y == 0 || y == High - 1) fill(0, y, Wide - 1, LensEdge);
        else { fill(0, y, 0, LensEdge); fill(Wide - 1, y, Wide - 1, LensEdge); }
        auto across = [&](double half, QRgb colour) { fill(std::max(0, int(std::ceil(Middle - half))), y, std::min(Wide - 1, int(std::floor(Middle + half))), colour); };
        if (y > 2) across(half(y, 96, 110), Glass);
        const double page = half(y, 94, 108);
        if (y >= 21 && y <= 41) across(page, y == 21 || y == 41 ? BandEdge : Band);
        if (y < 45 || y > 180) continue;
        const bool line = y >= 105 && (y - 105) % 12 == 0 && (y - 105) / 12 < lines;
        across(page, y == 45 || y == 180 || y == 99 || y == 101 ? PaperEdge : y == 100 ? PaperMiddle : line ? PaperLine : Paper);
    }
}

// The place's words as large lines in the round page: the lines nearer its middle are longer
QStringList Lines(const UiPainter& ui, const QString& words)
{
    constexpr int Room[] = {592, 628, 648};
    QStringList lines = {QString()};
    for (const QString& word : words.split(' ', Qt::SkipEmptyParts))
    {
        const QString more = lines.last().isEmpty() ? word : lines.last() + ' ' + word;
        if (lines.last().isEmpty() || ui.width(more, UiType::Large) <= Room[std::min<int>(lines.size(), 3) - 1]) lines.last() = more;
        else lines << word;
    }
    if (lines.size() > 3) lines = QStringList{lines[0], lines[1], lines.mid(2).join(' ')};   // (words of ours that are too long: cut, and said to be)
    return lines;
}

// A kind the player hasn't seen: a "?" on a grey disc, 20 of the game's pixels wide
void DrawUnseen(UiPainter& ui, QPoint at)
{
    constexpr int Wide = 20;
    for (int y = 0; y < Wide; y++)
        for (const auto& [reach, colour] : {std::pair(9.9, UnseenEdge), std::pair(8.7, Unseen)})
        {
            const double down = y - 9.5, half = std::sqrt(std::max(0.0, reach * reach - down * down));
            const int from = int(std::ceil(9.5 - half)), to = int(std::floor(9.5 + half));
            if (to >= from) ui.fill(QRect(at.x() + from * Dot, at.y() + y * Dot, (to - from + 1) * Dot, Dot), colour);
        }
    ui.text(QRect(at.x(), at.y() + 12, 84, 60), "?", UnseenSign, UiType::Large, UiPainter::Centre);
}

// Standing on the line at `foot`, its drawn part in the middle
void DrawStanding(UiPainter& ui, const QImage& img, int middle, int foot)
{
    QRect drawn;
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
            if (qAlpha(img.pixel(x, y))) drawn |= QRect(x, y, 1, 1);
    if (!drawn.isEmpty()) ui.picture(QPoint(middle - drawn.width() * Dot / 2, foot - drawn.height() * Dot), Dot, img, drawn);
}

// What is there, two to a line. Where not all of it has room, "+2" stands after the last one, or in its place
// when both would be too wide
void DrawThere(UiPainter& ui, const QStringList& there, int room, QPoint first, int second, int right)
{
    constexpr int Gap = 24;
    auto place = [&](int i) { return QRect(i % 2 ? second : first.x(), first.y() + i / 2 * RowHigh, (i % 2 ? right : second) - (i % 2 ? second : first.x()), Small); };
    auto more = [&](int shown) { return QString("+%1").arg(there.size() - shown); };
    int shown = std::min(int(there.size()), room);
    const bool cut = shown < int(there.size()), after = cut && ui.width(there[shown - 1], UiType::Note) + Gap + ui.width(more(shown), UiType::Note) <= place(shown - 1).width();
    if (cut && !after) shown--;
    for (int i = 0; i < shown; i++) ui.text(place(i), there[i], UiInks::Soft, UiType::Note);
    if (after) ui.text(place(shown - 1), more(shown), UiInks::Soft, UiType::Note, UiPainter::Right);
    else if (cut) ui.text(place(shown), more(shown), UiInks::Soft, UiType::Note);
}

void DrawSide(UiPainter& ui, const TownMapView& v)
{
    // what is there, two to a line, and under it a line for the shaking grass: two lines, or three and the rest lower
    constexpr int First = 586, Left = 1174, Second = 1506, Right = 1802, Most = 3;
    const int own = v.shaking.isEmpty() ? 0 : 1, rows = std::clamp((int(v.there.size()) + 1) / 2 + own, 2, Most), more = rows - 2;
    DrawLens(ui, 4 + more);
    if (v.name.isEmpty()) return;
    ui.text(QRect(Lens.x(), 250, Lens.width(), 60), v.name, UiInks::Soft, UiType::Large, UiPainter::Centre);
    const QStringList lines = Lines(ui, v.words);
    for (int i = 0; i < int(lines.size()); i++) ui.text(QRect(1194, 346 + i * 64, 648, 60), lines[i], UiInks::Soft, UiType::Large);
    DrawThere(ui, v.there, 2 * (rows - own), QPoint(Left, First), Second, Right);
    if (own) ui.text(QRect(Left, First + (rows - 1) * RowHigh, Right - Left, Small), v.shaking, UiInks::Soft, UiType::Note);

    const QRect wild(Left, First + rows * RowHigh, Right - Left, Small);
    ui.text(wild, v.wild == TownMapView::Wild::Some ? "Wild Pokémon" : v.wild == TownMapView::Wild::None ? "No wild Pokémon live here." : "You haven't been there yet.", UiInks::Soft, UiType::Note);
    if (v.wild != TownMapView::Wild::Some) return;
    ui.text(wild, QString("Caught %1 / %2").arg(v.caught).arg(v.all), UiInks::Soft, UiType::Note, UiPainter::Right);
    const int n = std::min(int(v.kinds.size()), Kinds), top = 768 + more * 16;
    for (int i = 0; i < n; i++)
    {
        const int middle = Lens.x() + Lens.width() / 2 + (2 * i - (n - 1)) * 50;
        if (v.kinds[i].picture.isNull()) DrawUnseen(ui, QPoint(middle - 40, top));
        else DrawStanding(ui, v.kinds[i].picture, middle, top + 88);
    }
}

void DrawLegend(UiPainter& ui, const TownMapView& v)
{
    using UnovaMapLook::Sign;
    // sign: the room its picture takes; at: where the approved picture has it, as long as there are four at most
    struct Item { Sign sign; const char* words; int wide, down, at; };
    std::vector<Item> items = {{Sign::You, "You", 64, 846, 86}, {Sign::Fly, "You can fly there", 76, 848, 246}, {Sign::Place, "Place", 76, 848, 606}};
    if (v.dungeons || !v.rift) items.push_back({Sign::Dungeon, "Dungeon", 76, 848, 806});
    if (v.rift) items.push_back({Sign::Rift, "Today's Rift", 56, 848, 0});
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

void DrawFoot(UiPainter& page, const TownMapView& v)
{
    UiPainter ui = page.at(Dot);
    DrawGround(page);
    ui.promptBar(Bar);
    ui.text(QRect(78, 966, 1036, 60), v.said, UiInks::Tab(false), UiType::Large);
    ui.pill(Button, v.flying ? "FLY HERE" : "WILD POKÉMON", v.can ? UiState::Picked : UiState::LockedPicked, UiPainter::Left);
    ui.part(QPoint(1594, 952), Dot, v.closeUp ? "map.minus" : "map.plus");
    ui.part(QPoint(1706, 960), Dot, "sign.close");
    ui.part(QPoint(1800, 960), Dot, "sign.back");
}
}

void TownMapLook::Paint(UiPage& page, const RomArt& art, const TownMapView& v, const UiPrompts& tips)
{
    page.back(UiColours::Shade);
    page.touch("townmap.window", Window);

    constexpr int Right = 1850, Gap = 28;
    const int been = Right - UiText::Width(art, v.been, UiType::Note), you = been - Gap - UiText::Width(art, v.youAre, UiType::Note);
    page.piece(Head, PictureKey("townmap.head") << v.flying << v.youAre << v.been, [&](UiPainter& ui) {
        DrawGround(ui);
        ui.text(QRect(76, 86, 300, Small), v.flying ? "Fly" : "Town Map", Words, UiType::Note);
        ui.text(QRect(been, 86, Right - been + UiType::Note.scale, Small), v.been, UiInks::White, UiType::Note);
        if (!v.youAre.isEmpty()) ui.text(QRect(you, 86, been - you, Small), v.youAre, Words, UiType::Note);
        ui.fill(QRect(78, 132, 1772, 2), Rule);
    });
    if (!tips.empty())
    {
        const int left = v.flying ? 168 : 220;
        const QRect r(left, 72, you - Gap - left, UiPrompts::High);
        page.piece(r, PictureKey("townmap.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, r); });
    }

    PictureKey map("townmap.map");
    v.map.add(map);
    page.piece(MapPiece, map << v.name, [&](UiPainter& page) {
        UiPainter ui = page.at(Dot);
        DrawGround(page);
        page.fill(MapAt.adjusted(-4, -4, 4, 4), FrameEdge);
        page.fill(MapAt.adjusted(-2, -2, 2, 2), Frame);
        UnovaMapLook::Draw(ui, art, MapAt, v.map);
        if (v.name.isEmpty()) return;
        ui.part(MapAt.topLeft() + QPoint(4, 8), Dot, "map.plaque");
        ui.text(QRect(140, 182, 480, 60), v.name, UiInks::Soft, UiType::Large);
    });
    page.touch("townmap.map", MapAt);
    page.piece(Legend, PictureKey("townmap.legend") << v.map.town.cacheKey() << v.dungeons << v.rift, [&](UiPainter& page) {
        UiPainter ui = page.at(Dot);
        DrawGround(page);
        DrawLegend(ui, v);
    });

    PictureKey side("townmap.side");
    side << v.name << v.words << v.there.join('\n') << v.shaking << v.wild << v.caught << v.all;
    for (const TownMapView::Kind& k : v.kinds) side << k.picture.cacheKey();
    page.piece(Side, side, [&](UiPainter& page) {
        UiPainter ui = page.at(Dot);
        DrawGround(page);
        DrawSide(ui, v);
    });

    page.piece(Foot, PictureKey("townmap.foot") << v.said << v.flying << v.can << v.closeUp, [&](UiPainter& ui) { DrawFoot(ui, v); });
    page.touch(v.flying ? "townmap.fly" : "townmap.wild", Button);
    page.touch("townmap.zoom", Zoom);
    page.touch("townmap.close", Close);
    page.touch("townmap.back", Back);
}
