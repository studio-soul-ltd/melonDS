#include "UnovaMapLook.h"

#include <cmath>

namespace UnovaMapColours
{
constexpr QRgb Nothing = 0xFF202028, Picked = 0xFFFF2040, Line = 0xFFFB497D, Spot = 0xFFEB385A, SpotEdge = 0xFFA22038;
// our dungeons' mark: the game's square for a place in a green of its own, in a dotted diamond; the Rift's tear
constexpr QRgb Edge = 0xFF181818, Light = 0xFFB6FF7A, Green = 0xFF2FAE4A, Diamond = 0xFF8CF05A;
constexpr QRgb Tear = 0xFFC88CFF, TearIn = 0xFF3A1060;
}
using namespace UnovaMapColours;

namespace
{
constexpr int Dot = 4;

const std::vector<const char*> Dungeon = {
    "......a......",
    ".....a.a.....",
    "....a...a....",
    "...abbbbba...",
    "..abcccccba..",
    ".a.bcdddcb.a.",
    "a..bcdddcb..a",
    ".a.bcdddcb.a.",
    "..abcccccba..",
    "...abbbbba...",
    "....a...a....",
    ".....a.a.....",
    "......a......"};
const std::vector<const char*> Rift = {
    "....t",
    "...tt",
    "..tkt",
    ".tkt.",
    ".tkt.",
    "tkkt.",
    "tkt..",
    "tt...",
    "t...."};
constexpr QPoint DungeonFrom(-6, -6), RiftFrom(4, -11), RiftHalf(2, 4);

// A part of the map's and where it begins from its place's point, the map's pixels
struct Stamp { const char* part = nullptr; QPoint from; };

// What the game puts on a place's own mark: where it can be flown to, and on the picked one. A place that comes to be
// later in the story (N's Castle) has no mark on the game's roads, so all of it is a stamp
Stamp StampOf(const GameMapView::Mark& m, bool picked)
{
    if (m.ours || m.kind == UnovaMap::Route) return {};
    if (m.kind == UnovaMap::Tower) return {picked ? "map.tower.picked" : m.fly ? "map.tower.fly" : "map.tower", QPoint(-4, -4)};
    if (m.kind == UnovaMap::PlaceKind || m.kind == UnovaMap::Hidden)
        return {picked ? "map.square.picked" : m.kind == UnovaMap::Hidden ? "map.square" : nullptr, QPoint(-3, -3)};
    if (!picked && !m.fly) return {};
    if (m.kind == UnovaMap::Facility) return {picked ? "map.spot.picked" : "map.spot.fly", QPoint(-2, -2)};
    return {picked ? "map.town.picked" : "map.town.fly", QPoint(-4, -4)};
}

void DrawDungeon(UiPainter& ui, QPoint at, int scale) { ui.pixels(at + DungeonFrom * scale, scale, Dungeon, {{'a', Diamond}, {'b', Edge}, {'c', Light}, {'d', Green}}); }
// A picked place that has no mark of the game's to turn red
void DrawSpot(UiPainter& ui, QPoint at, int scale)
{
    for (int y = -4; y <= 4; y++)
        for (int x = -4; x <= 4; x++)
            if (const double from = std::hypot(x, y); from < 4.4) ui.fill(QRect(at + QPoint(x, y) * scale, QSize(scale, scale)), from < 3.4 ? Spot : SpotEdge);
}
void DrawRift(UiPainter& ui, QPoint at, int scale) { ui.pixels(at, scale, Rift, {{'t', Tear}, {'k', TearIn}}); }
}

void GameMapView::add(PictureKey& key) const
{
    key << map.cacheKey() << town.cacheKey() << red << line.cacheKey() << shown.x() << shown.y() << shown.width() << shown.height() << picked << youThere << you.x() << you.y();
    for (const Mark& m : marks) key << m.at.x() << m.at.y() << m.kind << m.ours << m.fly << m.rift;
}

void UnovaMapLook::Draw(UiPainter& ui, const RomArt& art, const QRect& at, const GameMapView& v)
{
    QImage img(at.size(), QImage::Format_RGB32);
    img.fill(Nothing);
    QPainter p(&img);
    UiPainter own(p, art, false, Dot);
    const int scale = at.width() / v.shown.width();
    auto on = [&](QPoint place) { return (place - v.shown.topLeft()) * scale; };
    own.picture(QPoint(), scale, v.map, v.shown);
    if (v.red && !v.line.isNull()) own.picture(QPoint(), scale, v.line, v.shown);
    for (int i = 0; i < int(v.marks.size()); i++)
    {
        const GameMapView::Mark& m = v.marks[i];
        if (m.ours) DrawDungeon(own, on(m.at), scale);
        if (const Stamp s = StampOf(m, i == v.picked); s.part) own.part(on(m.at) + s.from * scale, scale, s.part);
        if (m.rift) DrawRift(own, on(m.at) + RiftFrom * scale, scale);
    }
    const bool any = v.picked >= 0 && v.picked < int(v.marks.size()), picked = any && !v.red;
    if (any && v.red && (v.marks[v.picked].ours || (v.marks[v.picked].kind == UnovaMap::Route && v.line.isNull()))) DrawSpot(own, on(v.marks[v.picked].at), scale);
    if (picked)
    {
        const QPoint place = on(v.marks[v.picked].at);
        if (v.marks[v.picked].ours) own.fill(QRect(place - QPoint(scale, scale), QSize(3, 3) * scale), Picked);
        own.part(place + QPoint(-10, -10) * scale, scale, "map.ring");
    }
    if (v.youThere) own.part(on(v.you) + QPoint(-5, -18) * Dot, Dot, "map.you");
    if (picked) own.part(on(v.marks[v.picked].at) + QPoint(-1, -14) * Dot, Dot, "map.arrow");
    p.end();
    ui.picture(at.topLeft(), 1, img);
}

const QImage& UnovaMapLook::LineOf(UnovaMap& map, int place) { return map.lineOf(place, Line); }

void UnovaMapLook::DrawSign(UiPainter& ui, QPoint middle, Sign sign, const GameMapView& v)
{
    switch (sign)
    {
    case Sign::You: ui.part(middle + QPoint(-4, -8) * Dot, Dot, "map.you"); return;
    case Sign::Fly:
        ui.picture(middle + QPoint(-8, -8) * Dot, Dot, v.town);
        ui.part(middle + QPoint(-4, -4) * Dot, Dot, "map.town.fly");
        return;
    case Sign::Place: ui.part(middle + QPoint(-3, -3) * Dot, Dot, "map.square"); return;
    case Sign::Dungeon: DrawDungeon(ui, middle, Dot); return;
    case Sign::Rift: DrawRift(ui, middle - RiftHalf * Dot, Dot);
    }
}
