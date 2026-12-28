#include "MenuTownMapLook.h"

#include <algorithm>
#include <cmath>

using namespace TownMapLook;

namespace TownMapColours
{
constexpr QRgb Ground = 0xFF20698A, Rim = 0xFF61AAC3, Rule = 0xFFFBFBFB, FrameEdge = 0xFF181818, Frame = 0xFFFBB218, Strip = 0xFF181820;
constexpr UiInk Words = {0xFFFFFFFF, 0xFF184D69};
// the card, in the colours of the game's upper screen: its edge and line, the paper, the name's band, a heading's
constexpr QRgb CardEdge = 0xFF282828, CardLine = 0xFFAAAAAA, Paper = 0xFFFBFBFB, Band = 0xFFDBDBCB, BandEdge = 0xFF797979, Heading = 0xFF184D69;
constexpr UiInk OnHeading = {0xFFFBFBFB, 0xFF303030}, Remark = {0xFF797171, 0xFFC3C3CB};
constexpr QRgb BoxEdge = 0xFF797979, Seen = 0xFFDFEECF, Unseen = 0xFFC3C3B2;
constexpr UiInk UnseenSign = {0xFFFBFBFB, 0xFF696961};
}
using namespace TownMapColours;

namespace
{
constexpr int Dot = 4;                                      // the whole page is approved at the game's pixels ×4
constexpr int Left = 78, Right = 1842, Margin = 34;
// the foot's row, from where the bar begins
constexpr QRect Bar(40, 0, 1840, 96), Said(78, 0, 582, 96), List(672, 0, 432, 96), Button(1126, 0, 432, 96);
constexpr QRect Zoom(1590, 4, 88, 88), Close(1682, 4, 88, 88), Back(1774, 4, 108, 88);

void DrawGround(UiPainter& ui, const Places& at) { ui.window(at.window, UiGround::Flat(Ground), Rim); }

// ---- the head ----------------------------------------------------------------------------------------
// The title, what to press, where the player is. A long place's name and long keys together: the words at the right
// are a size smaller then, rather than a prompt left out
void DrawHead(UiPainter& ui, const TownMapView& v, const Places& at, const UiPrompts& tips)
{
    const int line = at.low ? 56 : 76, high = UiText::High(UiType::Body);
    const int title = Left + ui.text(QRect(Left, line, 300, high), v.flying ? "FLY" : "TOWN MAP", Words);
    constexpr int Gap = 28;
    UiType type = UiType::Body;
    int been = 0, you = 0;
    auto stand = [&] {
        been = Right - ui.width(v.been, type);
        you = v.youAre.isEmpty() ? been : been - Gap - ui.width(v.youAre, type);
        return tips.empty() || tips.width(ui) <= you - title - 2 * Gap;
    };
    if (!stand()) { type = UiType::Note; stand(); }
    ui.text(QRect(been, line, Right - been + type.scale, high), v.been, UiInks::White, type);
    if (!v.youAre.isEmpty()) ui.text(QRect(you, line, been - you, high), v.youAre, Words, type);
    if (!tips.empty()) tips.draw(ui, QRect(title + Gap, line - 12, you - title - 2 * Gap, UiPrompts::High));
    ui.fill(QRect(Left, line + 52, Right - Left, 2), Rule);
}

// ---- the map -----------------------------------------------------------------------------------------
// The lists' own arrow at each edge of the frame with more of Unova beyond it: in the edge's middle, or beside that where
// a place's mark or the player stands there
void DrawMore(UiPainter& ui, const QRect& map, const GameMapView& v)
{
    constexpr int Size = 8 * Dot, In = 8;
    const QRect& seen = v.shown;
    const int scale = map.width() / seen.width();
    auto on = [&](QPoint place) { return map.topLeft() + (place - seen.topLeft()) * scale; };
    QRegion taken;
    if (v.youThere) taken += QRect(on(v.you) + QPoint(-5, -18) * Dot, QSize(10, 18) * Dot);
    for (int i = 0; i < int(v.marks.size()); i++)
    {
        const QPoint place = on(v.marks[i].at);
        const int half = i == v.picked ? 10 : 7;   // (its ring; a town's own, a dungeon's diamond)
        taken += QRect(place - QPoint(half, half) * scale, QSize(2 * half, 2 * half) * scale);
        if (i == v.picked) taken += QRect(place + QPoint(-1, -14) * Dot, QSize(16, 16) * Dot);
    }
    auto clear = [&](QPoint at, QPoint aside) {
        for (const int way : {0, 1, -1})
            if (!taken.intersects(QRect(at + aside * way, QSize(Size, Size)))) return at + aside * way;
        return at;
    };
    const QPoint middle = map.topLeft() + QPoint(map.width() - Size, map.height() - Size) / 2, across(map.width() / 4, 0), down(0, map.height() / 4);
    if (seen.y() > 0) ui.moreArrow(clear(QPoint(middle.x(), map.y() + In), across), false);
    if (seen.y() + seen.height() < UnovaMap::H) ui.moreArrow(clear(QPoint(middle.x(), map.y() + map.height() - Size - In), across), true);
    if (seen.x() > 0) ui.moreAside(clear(QPoint(map.x() + In, middle.y()), down), false);
    if (seen.x() + seen.width() < UnovaMap::W) ui.moreAside(clear(QPoint(map.x() + map.width() - Size - In, middle.y()), down), true);
}

// ---- the legend --------------------------------------------------------------------------------------
void DrawLegend(UiPainter& ui, const TownMapView& v, const Places& at)
{
    using UnovaMapLook::Sign;
    struct Item { Sign sign; const char* words; int middle, wide; };   // wide: the room its picture takes, `middle` its middle in that
    std::vector<Item> items = {{Sign::You, "You", 20, 60}, {Sign::Fly, "Can fly", 32, 76}, {Sign::Place, "Place", 32, 76}, {Sign::Dungeon, "Dungeon", 32, 76}};
    if (v.rift) items.push_back({Sign::Rift, "Today's Rift", 16, 48});
    int x = at.legend.x() + (at.low ? 22 : 8), taken = 0;
    for (const Item& i : items) taken += i.wide + ui.width(i.words);
    const int gap = std::min(100, (at.legend.x() + at.legend.width() - 16 - x - taken) / int(items.size() - 1));
    for (const Item& i : items)
    {
        UnovaMapLook::DrawSign(ui, QPoint(x + i.middle, at.legend.y() + at.legend.height() / 2), i.sign, v.map);
        x += i.wide;
        x += ui.text(QRect(x, at.legend.y(), at.legend.x() + at.legend.width() - x, at.legend.height()), i.words, at.low ? OnHeading : Words) + gap;
    }
}

// ---- the card ----------------------------------------------------------------------------------------
constexpr int Inside = 28, CardEnd = 8, LineStep = 46, HeadingHigh = 48;
QRect InCard(const Places& at, int y, int high) { return QRect(at.card.x() + Inside, y, at.card.width() - 2 * Inside, high); }

// A colour on `r`, its four corners cut in steps of two
void Cut(UiPainter& ui, const QRect& r, int steps, QRgb colour)
{
    for (int i = 0; i < steps; i++)
    {
        const int in = 2 * (steps - i);
        ui.fill(QRect(r.x() + in, r.y() + 2 * i, r.width() - 2 * in, 2), colour);
        ui.fill(QRect(r.x() + in, r.y() + r.height() - 2 * i - 2, r.width() - 2 * in, 2), colour);
    }
    ui.fill(r.adjusted(0, 2 * steps, 0, -2 * steps), colour);
}

void DrawHeading(UiPainter& ui, const Places& at, int y, const QString& words, const QString& right = QString())
{
    const QRect r(at.card.x() + 6, y, at.card.width() - 12, HeadingHigh);
    ui.fill(r, Heading);
    ui.text(r.adjusted(18, 0, -18, 0), words, OnHeading);
    if (!right.isEmpty()) ui.text(r.adjusted(18, 0, -18, 0), right, OnHeading, UiType::Body, UiPainter::Right);
}

// What is there, from y on. Where all of it would be too high the lines stand closer: none is left out
void DrawThere(UiPainter& ui, const TownMapView& v, const Places& at, int y)
{
    DrawHeading(ui, at, y, "What's here");
    y += HeadingHigh + 12;
    constexpr int Least = 6, Most = 16;   // between the last of them and the shaking grass
    const int high = UiText::High(UiType::Body), n = int(v.there.size()), own = v.shaking.isEmpty() || !n ? 0 : 1;
    const int room = at.card.y() + at.card.height() - CardEnd - y - (v.shaking.isEmpty() ? 0 : high) - own * Least;
    const int step = n ? std::min(42, room / n) : 0;
    for (const QString& line : v.there)
    {
        const QRect r = InCard(at, y, high);
        ui.fill(QRect(r.x(), y + 16, 12, 12), Ground);
        ui.text(r.adjusted(28, 0, 0, 0), line, UiInks::Soft);
        y += step;
    }
    if (!v.shaking.isEmpty()) ui.text(InCard(at, y + own * std::clamp(room - n * step + Least, Least, Most), high), v.shaking, UiInks::Soft);
}

// A kind in its box: its picture and, caught, the ball; or a "?"
void DrawKind(UiPainter& ui, const QRect& box, const TownMapView::Kind& kind)
{
    ui.fill(box, BoxEdge);
    ui.fill(box.adjusted(4, 4, -4, -4), kind.seen ? Seen : Unseen);
    if (!kind.seen) { ui.text(box.adjusted(0, 0, Dot, 0), "?", UnseenSign, UiType::Large, UiPainter::Centre); return; }
    // (the highest of the game's icons would not fit a low page's box at 4)
    const int high = UiPainter::DrawnOf(kind.picture).height() * Dot;
    ui.standing(QPoint(box.x() + box.width() / 2, box.y() + box.height() - 4), high <= box.height() - 8 ? Dot : 3, kind.picture);
    if (kind.caught) ui.part(QPoint(box.x() + box.width() - 40, box.y() + 8), Dot, "dex.ball");
}

void DrawWild(UiPainter& ui, const TownMapView& v, const Places& at, int y)
{
    const bool some = v.wild == TownMapView::Wild::Some;
    DrawHeading(ui, at, y, "Wild Pokémon", some ? QString("Caught %1 of %2").arg(v.caught).arg(v.all) : QString());
    y += HeadingHigh + 16;
    const int high = UiText::High(UiType::Body);
    if (!some) { ui.text(InCard(at, y, high), v.wild == TownMapView::Wild::None ? "No wild Pokémon live here." : "You haven't been there yet.", UiInks::Soft); return; }
    constexpr int Across = 3, Rows = Kinds / Across, Gap = 12;
    const int room = at.card.y() + at.card.height() - CardEnd - y - high;
    const int boxHigh = std::min(at.low ? 92 : 120, room / Rows - Gap) / 2 * 2, n = std::min(int(v.kinds.size()), Kinds);
    bool unseen = false;
    for (int i = 0; i < n; i++)
    {
        DrawKind(ui, QRect(at.card.x() + Inside + i % Across * 212, y + i / Across * (boxHigh + Gap), 200, boxHigh), v.kinds[i]);
        unseen = unseen || !v.kinds[i].seen;
    }
    const QRect under = InCard(at, y + (n + Across - 1) / Across * (boxHigh + Gap), high);
    if (unseen) ui.text(under, "?  Not seen yet", Remark);
    if (v.all > n) ui.text(under, QString("and %1 more kind%2").arg(v.all - n).arg(v.all - n == 1 ? "" : "s"), Remark, UiType::Body, UiPainter::Right);
}

void DrawCard(UiPainter& ui, const TownMapView& v, const Places& at)
{
    const QRect& r = at.card;
    Cut(ui, r, 4, CardEdge);
    Cut(ui, r.adjusted(4, 4, -4, -4), 2, CardLine);
    Cut(ui, r.adjusted(6, 6, -6, -6), 1, Paper);
    ui.fill(QRect(r.x() + 6, r.y() + 6, r.width() - 12, 68), Band);
    ui.fill(QRect(r.x() + 6, r.y() + 74, r.width() - 12, 4), BandEdge);
    if (v.name.isEmpty()) return;
    ui.text(InCard(at, r.y() + 14, UiText::High(UiType::Large)).adjusted(0, 0, v.canFly ? -72 : 0, 0), v.name, UiInks::Soft, UiType::Large);
    if (v.canFly) UnovaMapLook::DrawSign(ui, QPoint(r.x() + r.width() - 60, r.y() + 42), UnovaMapLook::Sign::Fly, v.map);
    int y = r.y() + 88;
    for (const QString& line : ui.lines(v.words, r.width() - 2 * Inside))
    {
        ui.text(InCard(at, y, UiText::High(UiType::Body)), line, UiInks::Soft);
        y += LineStep;
    }
    if (v.list) DrawThere(ui, v, at, y + 6);
    else DrawWild(ui, v, at, y + 8);
}

// ---- the foot ----------------------------------------------------------------------------------------
void DrawFoot(UiPainter& page, const TownMapView& v, const Places& at)
{
    UiPainter ui = page.at(Dot);
    DrawGround(page, at);
    ui.promptBar(Bar.translated(0, at.foot));
    // a long answer ("No wild Pokémon live in ...") on two lines
    const QRect said = Said.translated(0, at.foot);
    if (ui.width(v.said, UiType::Large) <= said.width()) ui.text(said, v.said, UiInks::Tab(false), UiType::Large);
    else ui.paragraph(said.adjusted(0, 6, 0, 0), v.said, UiInks::Tab(false), UiType::Body, -3);
    auto pill = [&](const QRect& r, const char* words, bool can) { ui.pill(r.translated(0, at.foot), words, can ? UiState::Picked : UiState::Locked); };
    pill(List, v.list ? "CLOSE LIST" : "WHAT'S HERE", v.lists());
    pill(Button, v.flying ? "FLY HERE" : "WILD POKÉMON", v.can);
    ui.part(QPoint(1594, at.foot + 8), Dot, v.closeUp ? "map.minus" : "map.plus");
    ui.part(QPoint(1706, at.foot + 16), Dot, "sign.close");
    ui.part(QPoint(1800, at.foot + 16), Dot, "sign.back");
}
}

// ---- where all of it stands ----------------------------------------------------------------------------
TownMapLook::Places::Places(int high) : low(high < PixelCanvas::High)
{
    window = QRect(Margin, Margin, PixelCanvas::Wide - 2 * Margin, high - 2 * Margin);
    foot = high - 136;
    const int top = low ? 128 : 148, end = foot - 20;
    card = QRect(1130, top, 712, end - top);
    map = QRect(Left, top + 2, 1024, UnovaMap::H * Dot);
    legend = QRect(Left, map.y() + map.height() + 8, 1024, 104);
    if (!low) return;
    // whole pixels of the close-up; what is over goes to the strip
    constexpr int Strip = 72, Close = 2 * Dot;
    const int room = end - 2 - map.y();
    map.setHeight(std::min(map.height(), (room - Strip) / Close * Close));
    legend = QRect(Left, map.y() + map.height(), map.width(), room - map.height());
}

QSize TownMapLook::Places::seen(bool closeUp) const
{
    const int wide = closeUp ? UnovaMapLook::CloseUp.width() : UnovaMapLook::Whole.width();
    return QSize(wide, map.height() * wide / map.width());
}

namespace
{
// further than a tap may move; box: where the map is drawn (1024 of the page's pixels wide)
bool Beyond(QPointF by, qreal slop) { return std::max(std::abs(by.x()), std::abs(by.y())) >= slop; }
}

bool TownMapLook::MapPull::swiped(QPointF from, QPointF to, const QRectF& box) { return Beyond(to - from, box.width() * Slop / 1024); }

void TownMapLook::MapPull::press(QPointF at, const QRectF& box, const QRect& now)
{
    letGo();
    if (now.isEmpty() || now.contains(QRect(0, 0, UnovaMap::W, UnovaMap::H))) return;
    held = true;
    from = at;
    start = now;
    scale = box.width() / now.width();
    slop = box.width() * Slop / 1024;
}

bool TownMapLook::MapPull::drag(QPointF at)
{
    const QPointF by = at - from;
    if (!held || (!moved && !Beyond(by, slop))) return false;
    moved = pulled = free = true;
    // (up to Unova's edge; a view that was past it already may stay there)
    auto along = [&](int start, qreal by, int seen, int all) { return std::clamp(start - qRound(by / scale), std::min(0, start), std::max(all - seen, start)); };
    shown = QRect(QPoint(along(start.x(), by.x(), start.width(), UnovaMap::W), along(start.y(), by.y(), start.height(), UnovaMap::H)), start.size());
    return true;
}

QPoint TownMapLook::ViewAt(const Places& at, bool closeUp, QPoint focus, QPoint picked, const QRectF& area, const MapPull& pull)
{
    const QSize seen = at.seen(closeUp);
    const bool pulled = pull.holds(seen);
    if (pulled && pull.anywhere()) return pull.corner();
    const QPoint from = pulled ? pull.corner() : UnovaMap::closeUpAt(seen, focus, area);
    // what stands on a place, in the map's pixels: the ring round it (it grows with the map); the arrow to its right
    // and the player over it (they don't: 15 and 18 of the page's)
    const int scale = at.map.width() / seen.width();
    const int before = 10, after = std::max(9, 15 * Dot / scale), over = std::max(11, 18 * Dot / scale), under = 9;
    return QPoint(std::clamp(from.x(), picked.x() + after + 1 - seen.width(), picked.x() - before),
                  std::clamp(from.y(), picked.y() + under + 1 - seen.height(), picked.y() - over));
}

void TownMapLook::Paint(UiPage& page, const RomArt& art, const TownMapView& v, const UiPrompts& tips)
{
    const Places at(page.high());
    page.back(UiColours::Shade);
    page.touch("townmap.window", at.window);

    // the window in five pieces: its head, the map's and the legend's, the card's, its foot
    const int top = at.card.y() - 4, beside = 1118, end = at.window.x() + at.window.width();
    page.piece(QRect(Margin, Margin, end - Margin, top - Margin), PictureKey("townmap.head") << v.flying << v.youAre << v.been << tips.key(), [&](UiPainter& ui) {
        DrawGround(ui, at);
        DrawHead(ui, v, at, tips);
    });

    PictureKey map("townmap.map");
    v.map.add(map);
    const QRect legend = at.low ? at.legend : QRect(Margin, at.legend.y(), beside - Margin, at.foot - at.legend.y());
    const int mapEnd = at.low ? at.foot : legend.y();
    page.piece(QRect(Margin, top, beside - Margin, mapEnd - top), map, [&](UiPainter& page) {
        UiPainter ui = page.at(Dot);
        DrawGround(page, at);
        const QRect framed = at.low ? at.map.united(at.legend) : at.map;
        page.fill(framed.adjusted(-4, -4, 4, 4), FrameEdge);
        page.fill(framed.adjusted(-2, -2, 2, 2), Frame);
        page.fill(framed, Strip);   // (no gold under the seam between the map and the legend's strip)
        UnovaMapLook::Draw(ui, art, at.map, v.map);
        DrawMore(ui, at.map, v.map);
    });
    page.touch("townmap.map", at.map);
    page.piece(legend, PictureKey("townmap.legend") << v.map.town.cacheKey() << v.rift, [&](UiPainter& page) {
        UiPainter ui = page.at(Dot);
        if (at.low) page.fill(at.legend, Strip);
        else DrawGround(page, at);
        DrawLegend(ui, v, at);
    });

    PictureKey card("townmap.card");
    card << v.name << v.words << v.canFly << v.map.town.cacheKey() << v.list << v.there.join('\n') << v.shaking << v.wild << v.caught << v.all;
    for (const TownMapView::Kind& kind : v.kinds) card << kind.seen << kind.caught << kind.picture.cacheKey();
    page.piece(QRect(beside, top, end - beside, at.foot - top), card, [&](UiPainter& page) {
        UiPainter ui = page.at(Dot);
        DrawGround(page, at);
        DrawCard(ui, v, at);
    });

    page.piece(QRect(Margin, at.foot, end - Margin, at.window.y() + at.window.height() - at.foot),
               PictureKey("townmap.foot") << v.said << v.flying << v.can << v.closeUp << v.list << v.lists(), [&](UiPainter& ui) { DrawFoot(ui, v, at); });
    for (const auto& [name, r] : {std::pair("townmap.list", List), {v.flying ? "townmap.fly" : "townmap.wild", Button}, {"townmap.zoom", Zoom}, {"townmap.close", Close}, {"townmap.back", Back}})
        page.touch(name, r.translated(0, at.foot));
}
