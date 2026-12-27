#include "MenuRouteDexLook.h"

#include <algorithm>
#include <cmath>

#include "GameData.h"
#include "MenuBagShapes.h"
#include "PageFoot.h"

using namespace RouteDexLook;

namespace RouteDexColours
{
constexpr QRgb Rim = 0xFFC05808, Orange = 0xFFFB8218, OrangeLine = 0xFFC35908, Dark = 0xFF202020, DarkLine = 0xFF101010;
constexpr QRgb Bar = 0xFF101010, Yellow = 0xFFFBD318, YellowEnd = 0xFF826910, Edge = 0xFF181818;
// the grey stage: its two lines, the arrows on it (a dark one and a light one, each dotted)
constexpr QRgb StageEdge = 0xFF694908, StageLine = 0xFFE39A00, StageDark = 0xFF414141, StageDarkDot = 0xFF383838, StageLight = 0xFF494949, StageLightDot = 0xFF414141;
// the white plate: from its side in, its foot
constexpr QRgb PlateSide[] = {0xFF384149, 0xFF384149, 0xFF495151, 0xFF696969, 0xFF9A9A9A, 0xFFD3D3D3}, Plate = 0xFFEBEBEB, PlateFoot = 0xFFD3D3D3, PlateEnd = 0xFF384149;
// what the Pokemon stand on, and a cell on it: plain, picked
struct Ground { QRgb edge, rim, face; };
constexpr Ground Grass = {0xFF517141, 0xFF619A41, 0xFF59B238}, Water = {0xFF415971, 0xFF4878A0, 0xFF3088C8};
constexpr Ground GrassCell = {0xFF517141, 0xFF79C308, 0xFF517141}, GrassPicked = {0xFFFFFFFF, 0xFFD3EBA2, 0xFF3F8A28};
constexpr Ground WaterCell = {0xFF35617D, 0xFF61B2EB, 0xFF35617D}, WaterPicked = {0xFFFFFFFF, 0xFFC3EBFB, 0xFF18304C};
// the picked one's card: its tab with the stripes, its heading's band
constexpr QRgb Stripe = 0xFFFBEB18, StripeSoft = 0xFF9A8218, TabEnd = 0xFF302820, CardLine = 0xFFAAAAAA, Band = 0xFFDBDBDB;
constexpr QRgb BoxEdge = 0xFF000000, BoxDark = 0xFF515151, BoxLine = 0xFFC3C3C3, Box = 0xFFFBFBFB;
constexpr QRgb Groove = 0xFFBABABA, GrooveEdge = 0xFF282828, Handle = 0xFFFBCB38, FieldGroove = 0xFFD3E3C3;
constexpr QRgb Caught = 0xFFEB3830, CaughtEdge = 0xFF282828, CaughtGround = 0xFFAAAAAA, TagGround = 0xFF303038;
constexpr QRgb RowFace = 0xFF306161, RowSoft = 0xFF497979;   // a picked row's
constexpr UiInk Head = {0xFFDBDBDB, 0xFF8A8A8A}, OnRow = {0xFFDBDBDB, 0xFF828282}, Words = {0xFF595151, 0xFFA2A2AA}, Label = {0xFF797171, 0xFFC3C3CB};
constexpr UiInk White = {0xFFFBFBFB, 0xFF303030}, Soft = {0xFFD3E3C3, 0xFF2C4A20}, Gold = {0xFFFBE341, 0xFF4A4010}, More = {0xFFB8D8A0, 0xFF2C4A20};
constexpr UiInk Undiscovered = {0xFF929292, 0xFF414141}, TabOn = {0xFFFBFBFB, 0xFF505050}, TabOff = {0xFFB2B2B2, 0xFF383838}, TabNone = {0xFF606060, 0xFF181818};
constexpr UiInk Tiers[] = {White, {0xFF7BE87B, 0xFF12401A}, {0xFF7AB6FF, 0xFF122C58}, {0xFFFF8AD0, 0xFF501838}, {0xFFFBC33A, 0xFF4C3408}};
}
using namespace RouteDexColours;

namespace
{
constexpr int Dot = 4;                                    // both pages are approved at the game's pixels ×4
constexpr QPoint From(40, 40);                            // where theirs begin
constexpr int Wide = 460, FootTop = 226;                  // the page in them, down to its bar
constexpr QRect Page(40, 40, 1840, 1000);
constexpr QRect HeadPiece(34, 34, 1852, 102), FootPiece(34, 944, 1852, 102), Foot(40, 944, 1840, 96);   // (what is at the foot: on the approved page, FootOf moves it)

// The window on a page of `high` rows, for a piece at its top and for one at its foot
QRect WindowOf(int high) { return QRect(34, 34, 1852, high - 68); }
QRect WindowAtFoot(int high) { return WindowOf(high).translated(0, PixelCanvas::High - 68 - WindowOf(high).height()); }
// Down to the foot from `y`, in whole pixels of the game's: a hair of it lies under the foot
int ToFoot(int high, int y) { return (high - (PixelCanvas::High - FootPiece.y()) - y + Dot - 1) / Dot * Dot; }
constexpr QRect Button(64, 944, 352, 96), Zoom(1576, 948, 88, 88), Close(1668, 948, 88, 88), Back(1760, 948, 108, 88);

constexpr QPoint At(int x, int y) { return From + QPoint(x, y) * Dot; }
constexpr QRect At(int x, int y, int wide, int high) { return QRect(At(x, y), QSize(wide, high) * Dot); }

// Words by the row their capitals begin on, x and the width in the game's pixels: as large as the game's, the names on
// the cells, the smallest
int large(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiPainter::Align align = UiPainter::Left) { return ui.text(QRect(At(x, y) - QPoint(0, 10), QSize(wide * Dot, 60)), words, ink, UiType::Large, align); }
int body(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiPainter::Align align = UiPainter::Left) { return ui.text(QRect(At(x, y) - QPoint(0, 8), QSize(wide * Dot, 44)), words, ink, UiType::Body, align); }
int note(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiPainter::Align align = UiPainter::Left) { return ui.text(QRect(At(x, y) - QPoint(0, 4), QSize(wide * Dot, 30)), words, ink, UiType::Note, align); }

// ---- the pages' grounds, made in the game's pixels ---------------------------------------------------
// A piece of the page: what lies outside it isn't made
class Dots
{
public:
    explicit Dots(const QRect& piece) : in(QRect((piece.topLeft() - From) / Dot, piece.size() / Dot)), img(in.size(), QImage::Format_ARGB32_Premultiplied) { img.fill(0); }
    // columns x0 to x1 and rows y0 to y1, without the last
    void rect(int x0, int y0, int x1, int y1, QRgb colour) { each(x0, y0, x1, y1, [&](int, int) { return colour; }); }
    template <typename Colour> void each(int x0, int y0, int x1, int y1, Colour&& colour)
    {
        const QRect r = QRect(x0, y0, x1 - x0, y1 - y0) & in;
        for (int y = r.top(); y <= r.bottom(); y++)
            for (int x = r.left(); x <= r.right(); x++) img.setPixel(x - in.x(), y - in.y(), colour(x, y));
    }
    void onto(UiPainter& ui) const { ui.picture(At(in.x(), in.y()), Dot, img); }

private:
    const QRect in;
    QImage img;
};

// The orange ground, and the grey stage on it from row `top` to `foot`, black above that
void DrawPaper(Dots& d, int top, int foot)
{
    auto grid = [](int y0, QRgb face, QRgb line) { return [=](int x, int y) { return x % 8 == 6 || (y - y0) % 8 == 0 ? line : face; }; };
    d.each(0, 24, Wide, FootTop, grid(0, Orange, OrangeLine));
    d.each(0, 24, Wide, top, grid(top, Dark, DarkLine));
    const int middle = (top + foot) / 2;
    d.each(0, top + 3, Wide, foot, [&](int x, int y) {
        const int left = 8 + (std::abs(y - middle) + 1) / 2;
        const bool dark = (x - left + 64) % 64 < 32, dot = y % 2 == 1 && (x + (y - top) / 2) % 2 == 0;
        return dark ? (dot ? StageDarkDot : StageDark) : (dot ? StageLightDot : StageLight);
    });
    for (int y0 : {top, foot})
        for (int k = 0; k < 3; k++) d.rect(0, y0 + k, Wide, y0 + k + 1, k == 1 ? StageLine : StageEdge);
}

void DrawPlate(Dots& d, int x0, int x1, int y0, int y1)
{
    d.rect(x0, y0, x1, y1, Plate);
    d.rect(x0 + 5, y1 - 2, x1 - 5, y1 - 1, PlateFoot);
    d.rect(x0 + 1, y1 - 1, x1 - 1, y1, PlateEnd);
    for (int k = 0; k < int(std::size(PlateSide)); k++)
    {
        d.rect(x0 + k, y0, x0 + k + 1, y1 - 1, PlateSide[k]);
        d.rect(x1 - 1 - k, y0, x1 - k, y1 - 1, PlateSide[k]);
    }
}

// What the Pokemon stand on: round at the top, down to the bar
void DrawField(Dots& d, int x0, int x1, int y0, const Ground& c)
{
    d.rect(x0 + 3, y0, x1 - 3, FootTop, c.edge);
    d.rect(x0 + 1, y0 + 1, x1 - 1, FootTop, c.edge);
    d.rect(x0, y0 + 3, x1, FootTop, c.edge);
    d.rect(x0 + 3, y0 + 1, x1 - 3, FootTop, c.rim);
    d.rect(x0 + 2, y0 + 2, x1 - 2, FootTop, c.rim);
    d.rect(x0 + 1, y0 + 3, x1 - 1, FootTop, c.rim);
    d.rect(x0 + 3, y0 + 2, x1 - 3, FootTop, c.face);
    d.rect(x0 + 2, y0 + 3, x1 - 2, FootTop, c.face);
}

// A piece of either page: the window, and what `draw` puts on it
template <typename Draw> void DrawGround(UiPainter& page, const QRect& window, const QRect& piece, Draw&& draw)
{
    page.window(window, UiGround::Flat(Orange), Rim);
    Dots d(piece & Page);
    draw(d);
    d.onto(page);
}

// ---- what both pages have ----------------------------------------------------------------------------
void PaintHead(UiPage& page, const QString& title, const QString& left, const QString& right)
{
    page.piece(HeadPiece, PictureKey("routedex.head") << title << left << right, [&](UiPainter& ui) {
        DrawGround(ui, WindowOf(page.high()), HeadPiece, [](Dots& d) {
            d.rect(0, 0, Wide, 24, Bar);
            d.rect(0, 22, Wide, 23, Yellow);
            d.rect(3, 7, 5, 17, YellowEnd);
            d.rect(3, 8, 5, 16, Yellow);
        });
        large(ui, 8, 7, 260, title, Head);
        const int wide = ui.width(right, UiType::Note) / Dot + 1;
        note(ui, 452 - wide, 9, wide, right, Head, UiPainter::Right);
        note(ui, 272, 9, 452 - wide - 12 - 272, left, Head, UiPainter::Right);
    });
}

// The bar at the foot, a button or tab of the game's on it, the signs at its end
void DrawTab(UiPainter& ui, const QRect& r, const QString& words, bool on, UiInk ink)
{
    ui.part(r, on ? "dex.tab.on" : "dex.tab");
    ui.text(QRect(r.x(), r.y() + 32, r.width(), 30), words, ink, UiType::Note, UiPainter::Centre);
}

void DrawBar(UiPainter& page, const QRect& window)
{
    page.window(window, UiGround::Flat(Orange), Rim);
    UiPainter ui = page.at(Dot);
    ui.promptBar(Foot);
    ui.part(QPoint(1688, 960), Dot, "sign.close");
    ui.part(QPoint(1784, 960), Dot, "sign.back");
}

void PaintTips(UiPage& page, const UiPrompts& tips, int from, int to)
{
    if (tips.empty()) return;
    const QRect r(from, 968, to - from, UiPrompts::High);
    page.piece(r, PictureKey("routedex.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, r); }, FootOf(page));
}

void TouchSigns(UiPage& page)
{
    page.touch("routedex.close", Close, FootOf(page));
    page.touch("routedex.back", Back, FootOf(page));
}

// Where a bar's handle stands on `rows` rows of the game's pixels: its first and how many
struct Hold { int from, high; };
Hold HoldOf(int rows, double first, int seen, int all)
{
    const int high = std::max(8, rows * seen / std::max(1, all));
    return {int(std::lround((rows - high) * std::clamp(first / (all - seen), 0.0, 1.0))), high};
}

// `drawn` moved up by `by` grid pixels, as far as it stays inside `list`
void TouchMoving(UiPage& page, const QString& name, const QRect& drawn, int by, const QRect& list)
{
    if (const QRect r = drawn.translated(0, -by) & list; !r.isEmpty()) page.touch(name, r);
}

// The pieces of a list on its way: cut off at the list's ends
template <typename Draw> void Moving(QPainter& p, UiPage& page, const QRect& list, double pushed, Draw&& draw)
{
    p.save();
    if (pushed > 0) p.setClipRect(page.toWindow(list), Qt::IntersectClip);
    draw();
    p.restore();
}

// A cell, its corners cut
void DrawCell(UiPainter& ui, const QRect& r, const Ground& c)
{
    ui.fill(r.adjusted(Dot, 0, -Dot, 0), c.edge);
    ui.fill(r.adjusted(0, Dot, 0, -Dot), c.edge);
    ui.fill(r.adjusted(Dot, Dot, -Dot, -Dot), c.rim);
    ui.fill(r.adjusted(2 * Dot, 2 * Dot, -2 * Dot, -2 * Dot), c.face);
}

// ---- the map's page ------------------------------------------------------------------------------------
constexpr QRect PlatePiece(34, 808, 1038, 136), ListBarPiece(1832, 152, 20, 464);

void DrawPlace(UiPainter& ui, const QRect& r, const RouteDexMapView::Place& w)
{
    using Mark = RouteDexMapView::Place::Mark;
    const QRect row(r.x(), r.y(), 156 * Dot, 23 * Dot);
    ui.part(row, "dex.row", w.picked ? RomArt::Tones{{"face", RowFace}, {"soft", RowSoft}} : RomArt::Tones{});
    if (w.picked) ui.part(QRect(row.topLeft(), QSize(r.width(), row.height())), "dex.row.ends");
    if (w.mark == Mark::New) ui.part(row.topLeft() + QPoint(10, 5) * Dot, Dot, "dex.new");
    else if (w.mark != Mark::None) ui.part(row.topLeft() + QPoint(8, 6) * Dot, Dot, w.mark == Mark::Caught ? "dex.caught" : "dex.known");
    ui.text(QRect(row.x() + 24 * Dot, row.y() + 18, 128 * Dot, 60), w.name, w.picked ? OnRow : Head, UiType::Large);
}

// A Pokemon higher than `most` pixels without its feet: the box it stands in cuts them, as the game's Pokedex rows do
QImage inBox(const QImage& img, int most)
{
    const auto bare = [&](int y) { for (int x = 0; x < img.width(); x++) if (qAlpha(img.pixel(x, y))) return false; return true; };
    int top = 0, foot = img.height();
    while (top < foot && bare(top)) top++;
    while (foot > top && bare(foot - 1)) foot--;
    return foot - top > most ? img.copy(0, top, img.width(), most) : img;
}

// How the picked place's Pokemon are met, and the first of them in boxes. A phone's letters are a size larger; where its
// lines are too many for that above the boxes, they have the boxes' room (the plate says how many kinds there are)
void DrawHere(UiPainter& ui, const RouteDexMapView& v, const Places& at, bool phone)
{
    constexpr int Boxes = 21, Apart = 32;
    const auto words = phone ? body : note;
    const int foot = FootTop - at.less / Dot, from = (at.field - From.y()) / Dot + (!at.less ? 7 : phone ? 3 : 4), top = foot - Boxes - (phone ? 2 : 4);
    const int n = std::max(1, std::min(int(v.lines.size()), Lines)), least = phone ? 10 : 7, most = phone ? 12 : n > 4 ? 9 : 10;
    const bool boxes = (top - from + 2) / n >= least;
    // (five lines: a dungeon with water; they stand closer then, and closer still on a low page)
    const int step = std::min(most, ((boxes ? top : foot - 2) - from + 2) / n);
    for (int k = 0; k < std::min(int(v.lines.size()), Lines); k++)
    {
        const RouteDexMapView::Line& line = v.lines[k];
        const int wide = words(ui, 272, from + k * step, 90, line.what, White, UiPainter::Left) / Dot + 4;
        words(ui, 272 + wide, from + k * step, 174 - wide, line.value, line.waits ? Gold : Soft, UiPainter::Right);
    }
    if (!boxes) return;
    const int some = std::min(int(v.some.size()), v.kinds > Kinds ? Kinds - 1 : Kinds);
    for (int k = 0; k < some; k++)
    {
        const int x = 272 + k * Apart;
        DrawCell(ui, At(x, top, 30, Boxes), GrassCell);
        if (v.some[k].picture.isNull()) { body(ui, x + 3, top + 7, 24, "?", Soft, UiPainter::Centre); continue; }
        ui.standing(At(x + 13, top + 19), Dot, phone ? inBox(v.some[k].picture, 19) : v.some[k].picture);   // (a phone's lines end just over it)
        ui.part(At(x + 21, top + 1), Dot, v.some[k].caught ? "dex.ball" : "dex.seen");
    }
    if (v.kinds > some) note(ui, 272 + some * Apart + 2, top + 8, 174 - some * Apart - 2, QString("and %1 more").arg(v.kinds - some), White);
}
}

RouteDexLook::Places::Places(int high)
    : less((PixelCanvas::High - high) / 8 * 8), map(40, 136, 1024, 664 - less)
{
    // under the list its lines and cells keep the room they need
    constexpr int Top = 144, Under = 272;
    const int foot = FootPiece.y() - less;
    rows = std::min(5, (foot - Top - Under) / Step);
    list = QRect(1160, Top, 632, rows * Step);
    bar = QRect(1804, Top, 76, rows * Step);
    field = Top + rows * Step + (less ? 8 : 16);
}

void RouteDexLook::PaintMap(QPainter& p, UiPage& page, const RomArt& art, const RouteDexMapView& v, const UiPrompts& tips)
{
    const Places places(page.high());
    const QRect window = WindowOf(page.high()), atFoot = WindowAtFoot(page.high());
    page.back(UiColours::Shade);
    page.touch("routedex.window", window);
    PaintHead(page, "ROUTE POKÉDEX", v.season, v.total);

    PictureKey map("routedex.map");
    v.map.add(map);
    const QRect mapPiece(34, 136, 1038, places.map.height() + 8);
    page.piece(mapPiece, map, [&](UiPainter& page) {
        DrawGround(page, window, mapPiece, [](Dots& d) { d.rect(0, 24, 258, FootTop, Edge); });
        UiPainter ui = page.at(Dot);
        UnovaMapLook::Draw(ui, art, places.map, v.map);
    });
    page.touch("routedex.map", places.map);

    page.piece(PlatePiece, PictureKey("routedex.plate") << v.name << v.words << v.caught << v.kinds, [&](UiPainter& ui) {
        DrawGround(ui, atFoot, PlatePiece, [](Dots& d) {
            d.rect(0, 190, 258, FootTop, Edge);
            DrawPlate(d, 0, 256, 192, FootTop);
        });
        if (v.name.isEmpty()) { note(ui, 11, 205, 234, v.words, Words); return; }
        large(ui, 11, 197, 150, v.name + ':', Words);
        note(ui, 11, 213, v.kinds ? 160 : 234, v.words, Words);
        if (!v.kinds) return;
        large(ui, 162, 197, 84, QString("Caught %1 / %2").arg(v.caught).arg(v.kinds), Words, UiPainter::Right);
        const QRect bar(752, 904, 272, 16), in = bar.adjusted(4, 4, -4, -4);
        ui.fill(bar, CaughtEdge);
        ui.fill(in, CaughtGround);
        ui.fill(QRect(in.topLeft(), QSize(in.width() * v.caught / v.kinds, in.height())), Caught);
    }, FootOf(page));

    const QRect side(1072, 136, 814, ToFoot(page.high(), 136));
    page.piece(side, PictureKey("routedex.side"), [&](UiPainter& ui) {
        DrawGround(ui, window, side, [&](Dots& d) {
            DrawPaper(d, 34, places.less ? 74 : 100);
            DrawField(d, 264, 454, (places.field - From.y()) / Dot, Grass);
        });
    });
    if (!page.onPhone()) page.piece(ListBarPiece, PictureKey("routedex.bar") << v.first << v.pushed << v.all, [&](UiPainter& ui) {
        ui.fill(ListBarPiece.adjusted(Dot, 0, -Dot, 0), GrooveEdge);
        ui.fill(ListBarPiece.adjusted(2 * Dot, 0, -2 * Dot, 0), Groove);
        if (v.all <= places.rows) return;
        const Hold h = HoldOf(ListBarPiece.height() / Dot, v.first + v.pushed, places.rows, v.all);
        const QRect handle(ListBarPiece.x(), ListBarPiece.y() + h.from * Dot, ListBarPiece.width(), h.high * Dot);
        ui.fill(handle, GrooveEdge);
        ui.fill(handle.adjusted(Dot, 0, -Dot, -Dot), Handle);
    });
    // the rows, each a piece the list moves
    Moving(p, page, places.list, v.pushed, [&] {
        for (int i = 0; i < int(v.places.size()); i++)
        {
            const RouteDexMapView::Place& w = v.places[i];
            page.piece(places.row(i), PictureKey("routedex.row") << w.name << w.mark << w.picked, [&](UiPainter& fine) { UiPainter ui = fine.at(Dot); DrawPlace(ui, places.row(i), w); }, UiPage::Middle, QPointF(0, -v.pushed * Places::Step));
        }
    });
    for (int i = 0; i < int(v.places.size()); i++) TouchMoving(page, v.places[i].target, places.row(i), qRound(v.pushed * Places::Step), places.list);

    if (!v.lines.empty())
    {
        PictureKey here("routedex.here");
        here << v.kinds;
        for (const RouteDexMapView::Line& line : v.lines) here << line.what << line.value << line.waits;
        for (const RouteDexMapView::Kind& k : v.some) here << k.picture.cacheKey() << k.caught;
        page.piece(QRect(1104, places.field + 8, 752, FootPiece.y() - places.less - 4 - places.field - 8), here, [&](UiPainter& ui) { DrawHere(ui, v, places, page.onPhone()); });
    }

    page.piece(FootPiece, PictureKey("routedex.foot") << v.can << v.closeUp, [&](UiPainter& page) {
        DrawBar(page, atFoot);
        UiPainter ui = page.at(Dot);
        DrawTab(ui, Button, "SEE POKÉMON", v.can, v.can ? TabOn : TabNone);
        ui.part(QPoint(1580, 952), Dot, v.closeUp ? "map.minus" : "map.plus");
    }, FootOf(page));
    PaintTips(page, tips, 432, Zoom.x() - 8);
    page.touch("routedex.open", Button, FootOf(page));
    page.touch("routedex.zoom", Zoom, FootOf(page));
    TouchSigns(page);
}

// ---- a place's page ---------------------------------------------------------------------------------------
namespace
{
constexpr QRect CellsBarPiece(1232, 328, 12, 600);

// The picked one's side of the page: its sprite on the grey stage over its card, in the game's pixels. On a low page
// the card's facts stand closer, and the sprite's feet are beside the card's tab
struct Side
{
    explicit Side(const Cells& c)
        : low(c.less > 0), factStep(low ? 32 : 42), facts(low ? 28 : 31), high(low ? 62 : 82), card(FootTop - 2 - c.less / Dot - high),
          stageTop(70 - c.squeeze), stageFoot(low ? card - 2 : 140), stage(low ? stageTop + 2 : 70), stageEnd(low ? card + 5 : 135) {}
    QRect cardAt() const { return At(312, card, 142, high); }
    QRect spriteAt() const { return At(340, stage, 84, stageEnd - stage); }
    bool low;
    int factStep, facts;        // a fact to the next one, grid pixels; the first one's row on the card
    int high, card, stageTop, stageFoot, stage, stageEnd;
};
QRect LockedBox(const Cells& c) { return QRect(128, std::max(432 - c.less, c.at(0).y() + 8), 1080, 368); }

// The tags with the chance of each rarity, up to `right`
void DrawOdds(UiPainter& ui, const std::vector<RouteDexPlaceView::Odds>& odds, int right, int top)
{
    static const char* const Names[] = {"", "Trained", "Gifted", "Champion", "Legendary"};
    constexpr int In = 10, Between = 8, Gap = 16;
    for (int i = int(odds.size()) - 1; i >= 0; i--)
    {
        const RouteDexPlaceView::Odds& o = odds[i];
        const int word = ui.width(Names[o.tier], UiType::Note), chance = ui.width(o.chance, UiType::Note), wide = 2 * In + word + Between + chance;
        const QRect tag(right - wide, top, wide, 36);
        ui.fill(tag, TagGround);
        ui.text(QRect(tag.x() + In, tag.y() + 3, word, 30), Names[o.tier], Tiers[o.tier], UiType::Note);
        ui.text(QRect(tag.x() + In + word + Between, tag.y() + 3, chance, 30), o.chance, White, UiType::Note);
        right -= wide + Gap;
    }
}

void DrawKind(UiPainter& ui, const QRect& r, const RouteDexPlaceView::Cell& c, bool water)
{
    DrawCell(ui, r, water ? (c.picked ? WaterPicked : WaterCell) : c.picked ? GrassPicked : GrassCell);
    if (c.picture.isNull()) ui.text(QRect(r.x() + Dot, r.y() + 14 * Dot - 10, 30 * Dot, 60), "?", Soft, UiType::Large, UiPainter::Centre);
    else
    {
        ui.standing(QPoint(r.x() + 16 * Dot, r.y() + r.height() - 3 * Dot), Dot, c.picture);
        ui.part(QPoint(r.x() + 3 * Dot, r.y() + 3 * Dot), Dot, c.caught ? "dex.ball" : "dex.seen");
    }
    auto line = [&](int down, const QString& words, UiInk ink, UiPainter::Align align = UiPainter::Left) { ui.text(QRect(r.x() + 31 * Dot, r.y() + down * Dot - 4, 57 * Dot, 30), words, ink, UiType::Note, align); };
    ui.text(QRect(r.x() + 31 * Dot, r.y() + 5 * Dot - 8, (c.fresh ? 50 : 59) * Dot, 44), c.name, Tiers[c.tier], UiType::Body);
    line(16, c.level, Soft);
    line(25, c.chance, White, UiPainter::Right);
    if (!c.more.isEmpty()) line(25, c.more, c.moreTier ? Tiers[c.moreTier] : More);
    if (c.fresh) ui.part(QPoint(r.x() + 82 * Dot, r.y() + 4 * Dot), Dot, "dex.new");
}

// The largest letters a name has room with
void DrawTitle(UiPainter& ui, const QString& name, int row, int wide)
{
    const bool whole = ui.width(name, UiType::Large) <= wide * Dot;
    if (whole) large(ui, 320, row, wide, name, Words);
    else body(ui, 320, row + 1, wide, name, Words);
}

void DrawCard(UiPainter& ui, const RouteDexPlaceView& v, const Side& side)
{
    Dots d(side.cardAt());
    constexpr int X = 312, TabWide = 34, Stripes = 4, CardWide = 142, TabHigh = 6;
    const int Y = side.card, CardHigh = side.high - TabHigh;
    for (int k = 0; k < TabHigh; k++)
    {
        d.rect(X, Y + k, X + TabWide + k, Y + k + 1, Edge);
        d.rect(X + TabWide + k, Y + k, X + TabWide + k + 1, Y + k + 1, TabEnd);
    }
    for (int s = 0; s < Stripes; s++)
        for (int k = 1; k < 5; k++)
        {
            const int x = X + TabWide - 3 - 3 * (Stripes - s) + k;
            d.rect(x, Y + k, x + 2, Y + k + 1, Stripe);
            d.rect(x + 2, Y + k, x + 3, Y + k + 1, StripeSoft);
        }
    const int Top = Y + TabHigh;
    d.rect(X, Top, X + CardWide, Top + CardHigh, Edge);
    d.rect(X + 1, Top + 1, X + CardWide - 1, Top + CardHigh - 1, CardLine);
    d.rect(X + 2, Top + 2, X + CardWide - 2, Top + CardHigh - 2, Plate);
    d.rect(X + 2, Top + 2, X + CardWide - 2, Y + 25, Band);
    d.onto(ui);

    const int types = int(v.types.size());
    DrawTitle(ui, v.title, Y + 13, (types ? 410 - 38 * (types - 1) - 2 : 446) - 320);
    for (int i = 0; i < types; i++) ui.picture(At(410 - 38 * (types - 1 - i), Y + 11), Dot, BagShapes::TypeSign(v.types[i]));
    for (int k = 0; k < int(v.facts.size()); k++)
    {
        const RouteDexPlaceView::Fact& f = v.facts[k];
        const int y = At(0, Y + side.facts).y() - 4 + k * side.factStep, left = 320 * Dot + From.x(), right = 446 * Dot + From.x();
        const int label = ui.text(QRect(left, y, right - left, 30), f.what, Label, UiType::Note) + 12;
        const bool brief = !f.brief.isEmpty() && ui.width(f.value, UiType::Note) > right - left - label;
        ui.text(QRect(left + label, y, right - left - label, 30), brief ? f.brief : f.value, Words, UiType::Note, UiPainter::Right);
    }
}

void DrawLocked(UiPainter& ui, const RouteDexPlaceView& v, const QRect& r)
{
    const int row = (r.y() - From.y()) / Dot;
    ui.fill(r, BoxEdge);
    ui.fill(r.adjusted(Dot, Dot, -Dot, -Dot), BoxDark);
    ui.fill(r.adjusted(Dot, 3 * Dot, -Dot, -3 * Dot), BoxLine);
    ui.fill(r.adjusted(2 * Dot, 4 * Dot, -2 * Dot, -4 * Dot), Box);
    for (int k = 0; k < int(v.locked.size()); k++) large(ui, 32, row + 9 + k * 16, 252, v.locked[k], Words);
    // a ball for each Trainer beaten; more of them than there is room for: as many as their share
    constexpr int Most = 12;
    const int balls = std::min(v.trainers, Most), done = v.trainers > Most ? v.beaten * Most / v.trainers : v.beaten;
    for (int k = 0; k < balls; k++) ui.part(At(34 + k * 14, row + 66), Dot, k < done ? "dex.ball" : "dex.seen");
    large(ui, 204, row + 67, 78, QString("%1 / %2").arg(v.beaten).arg(v.trainers), Words, UiPainter::Right);
}

void DrawStage(UiPainter& ui, const RouteDexPlaceView& v, const Side& side)
{
    const QRect at = side.spriteAt();
    ui.part(side.low ? at : at.adjusted(0, 4 * Dot, 0, 0), "dex.corners");
    if (v.sprite.isNull()) return;
    // as large as its loop has room, in whole pixels
    const QSize own = v.spriteFrom.size();
    const int scale = std::clamp(std::min(at.width() / std::max(1, own.width()), (at.height() - 2 * Dot) / std::max(1, own.height())), 1, Dot);
    ui.picture(QPoint(1572 - own.width() * scale / 2, at.y() + at.height() - Dot - own.height() * scale), scale, v.sprite, v.spriteFrom);
}
}

RouteDexLook::Cells::Cells(int high, bool phone)
    : less((PixelCanvas::High - high) / 8 * 8), squeeze(std::min(8, less / Dot))
{
    constexpr int Most = 4, Step = 154, Least = 140;
    left = phone ? 88 : 96;
    across = phone ? 372 : 376;
    wide = phone ? 91 : 92;
    first = less ? 316 - squeeze * Dot : 324;
    const int room = FootPiece.y() - less - first;
    rows = std::min(Most, room / Least);
    step = std::min(Step, room / rows);
    list = phone ? QRect(84, first - 8, 1114, rows * step + 4) : QRect(92, first - 8, 1128, rows * step + 4);
    bar = phone ? QRect(1198, list.y(), 56, list.height()) : QRect(1220, list.y(), 44, list.height());
}

void RouteDexLook::PaintPlace(QPainter& p, UiPage& page, const RouteDexPlaceView& v, const UiPrompts& tips)
{
    using Stamp = RouteDexPlaceView::Stamp;
    const Cells cells(page.high(), page.onPhone());
    const Side side(cells);
    const QRect window = WindowOf(page.high()), atFoot = WindowAtFoot(page.high());
    const auto paper = [&](Dots& d) { DrawPaper(d, side.stageTop, side.stageFoot); };
    page.back(UiColours::Shade);
    page.touch("routedex.window", window);
    PaintHead(page, v.name, QString("Seen %1 / %2").arg(v.seen).arg(v.kinds), QString("Caught %1 / %2").arg(v.caught).arg(v.kinds));

    PictureKey words("routedex.words");
    words << v.name << v.season << v.words << v.oddsOf << v.stamp;
    for (const RouteDexPlaceView::Odds& o : v.odds) words << o.tier << o.chance;
    const int squeeze = cells.squeeze, line = 30 - squeeze / 4;
    const QRect wordsAt(34, 136, 1852, 156 - squeeze * Dot), below(34, wordsAt.y() + wordsAt.height(), 1852, ToFoot(page.high(), wordsAt.y() + wordsAt.height()));
    page.piece(wordsAt, words, [&](UiPainter& ui) {
        DrawGround(ui, window, wordsAt, [&](Dots& d) {
            paper(d);
            DrawPlate(d, 4, 456, 24, 62 - squeeze);
        });
        large(ui, 15, line, 250, QString("%1 (%2):").arg(v.name, v.season), Words);
        large(ui, 15, 46 - squeeze * 5 / 8, 250, v.words, Words);
        const int right = v.stamp == Stamp::None ? 446 : 406;
        if (!v.odds.empty())
        {
            note(ui, right - 150, line, 150, v.oddsOf, Words, UiPainter::Right);
            DrawOdds(ui, v.odds, At(right, 0).x(), 212 - 3 * squeeze);
        }
    });
    page.piece(below, PictureKey("routedex.below") << v.water, [&](UiPainter& ui) {
        DrawGround(ui, window, below, [&](Dots& d) {
            paper(d);
            DrawField(d, 8, 306, 66 - squeeze, v.water ? Water : Grass);
        });
    });
    // (over both: on a low page the plate is lower than the stamp)
    if (v.stamp != Stamp::None)
        page.piece(At(411, 24, 38, 38), PictureKey("routedex.stamp") << v.stamp, [&](UiPainter& ui) {
            if (v.stamp == Stamp::Caught) ui.part(At(411, 24), Dot, "dex.stamp.all");
            else ui.part(At(416, 29), Dot, "dex.stamp");
        });

    if (!v.locked.isEmpty())
    {
        const QRect box = LockedBox(cells);
        page.piece(box, PictureKey("routedex.locked") << v.locked.join('\n') << v.beaten << v.trainers, [&](UiPainter& ui) { DrawLocked(ui, v, box); });
    }
    else
    {
        if (v.rows > cells.rows && !page.onPhone())
            page.piece(CellsBarPiece, PictureKey("routedex.bar") << v.first << v.pushed << v.rows, [&](UiPainter& ui) {
                ui.fill(CellsBarPiece.adjusted(Dot, 0, -Dot, 0), FieldGroove);
                const Hold h = HoldOf(CellsBarPiece.height() / Dot, v.first + v.pushed, cells.rows, v.rows);
                ui.fill(QRect(CellsBarPiece.x(), CellsBarPiece.y() + h.from * Dot, CellsBarPiece.width(), h.high * Dot), Handle);
            });
        Moving(p, page, cells.list, v.pushed, [&] {
            for (int i = 0; i < int(v.cells.size()); i++)
            {
                const RouteDexPlaceView::Cell& c = v.cells[i];
                PictureKey key("routedex.cell");
                key << v.water << c.name << c.level << c.chance << c.more << c.tier << c.moreTier << c.picture.cacheKey() << c.caught << c.fresh << c.picked;
                page.piece(cells.at(i), key, [&](UiPainter& ui) { DrawKind(ui, cells.at(i), c, v.water); }, UiPage::Middle, QPointF(0, -v.pushed * cells.step));
            }
        });
        for (int i = 0; i < int(v.cells.size()); i++) TouchMoving(page, v.cells[i].target, cells.at(i), qRound(v.pushed * cells.step), cells.list);
    }

    if (v.known)
        page.piece(side.spriteAt(), PictureKey("routedex.sprite") << v.sprite.cacheKey() << v.spriteFrom.x() << v.spriteFrom.y() << v.spriteFrom.width() << v.spriteFrom.height(), [&](UiPainter& fine) { UiPainter ui = fine.at(Dot); DrawStage(ui, v, side); });
    else
        page.piece(side.spriteAt(), PictureKey("routedex.unseen"), [&](UiPainter& ui) { large(ui, 340, side.low ? (side.stage + side.stageEnd) / 2 - 8 : 100, 84, "Undiscovered", Undiscovered, UiPainter::Centre); });
    PictureKey card("routedex.card");
    card << v.title;
    for (int type : v.types) card << type << GameData::TypeIcon(type).cacheKey();
    for (const RouteDexPlaceView::Fact& f : v.facts) card << f.what << f.value << f.brief;
    page.piece(side.cardAt(), card, [&](UiPainter& ui) { DrawCard(ui, v, side); });

    PictureKey foot("routedex.tabs");
    for (const RouteDexPlaceView::Tab& t : v.tabs) foot << t.words << t.there << t.on;
    const auto tabAt = [](int i) { return QRect(64 + i * 304, 944, 296, 96); };   // (narrower than approved: B's prompt has room too)
    page.piece(FootPiece, foot, [&](UiPainter& page) {
        DrawBar(page, atFoot);
        UiPainter ui = page.at(Dot);
        for (int i = 0; i < int(v.tabs.size()); i++) DrawTab(ui, tabAt(i), v.tabs[i].words, v.tabs[i].on, v.tabs[i].on ? TabOn : v.tabs[i].there ? TabOff : TabNone);
    }, FootOf(page));
    for (int i = 0; i < int(v.tabs.size()); i++) if (v.tabs[i].there) page.touch(v.tabs[i].target, tabAt(i), FootOf(page));
    PaintTips(page, tips, 1284, Close.x() - 4);
    TouchSigns(page);
}
