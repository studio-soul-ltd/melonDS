#include "PlaceLook.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>

#include <QImage>
#include <QPainterPath>
#include <QTransform>

#include "UiPrompts.h"
#include "UiText.h"
#include "UiShape.h"

// The band a name stands on, the chips, and each season's own colours
namespace PlaceColours
{
struct Pair { QRgb high, low; };
constexpr Pair Plate = {0xE6181820, 0xE608080C}, Edge = {0xFF707078, 0xFF303038};
constexpr Pair Land = {0xFF70D860, 0xFF2A7020}, Town = {0xFFF8C040, 0xFF805010}, Sea = {0xFF78B0F8, 0xFF284878};
constexpr QRgb LandChip = 0xFF28803C, TownChip = 0xFFA86810, SeaChip = 0xFF2860A8;
constexpr UiInk LandName = {0xFFFFFFFF, 0xFF205020}, TownName = {0xFFFFFFFF, 0xFF503000}, SeaName = {0xFFFFFFFF, 0xFF183058};
constexpr Pair Woods = {0xFF70D860, 0xFF206830}, Grotto = {0xFFFF90B8, 0xFF702040};
constexpr QRgb DarkChip = 0xFF202028, PartnerChip = 0xFFB02858, ChipShadow = 0xFF101010, White = 0xFFFFFFFF;
constexpr UiInk Quiet = {0xFFB8C0C8, 0xFF202028}, Text = {0xFFF8F8F8, 0xFF303038}, Second = {0xFFC8D0D8, 0xFF303038},
                Changed = {0xFFC0B8A8, 0xFF282420}, Weather = {0xFFC8D0D8, 0xFF283038}, WinterSky = {0xFFA0C8FF, 0xFF102848};

struct Season { QRgb back, rim, high, low; UiInk word; Pair rule, icon; };
constexpr Season Seasons[4] = {
    {0xE6241820, 0xFFF8A0C0, 0xFF38242E, 0xFF281820, {0xFFFFC8DC, 0xFF682040}, {0xFFF8A0C0, 0xFF803858}, {0xFFFFB8CE, 0xFFF8E080}},
    {0xE6141C18, 0xFFA8D048, 0xFF24301C, 0xFF1A2414, {0xFFF0E878, 0xFF485010}, {0xFFA8D048, 0xFF506820}, {0xFFF8D838, 0xFFF8D838}},
    {0xE61C1814, 0xFFE0A020, 0xFF302A20, 0xFF221D14, {0xFFF8C040, 0xFF503000}, {0xFFE0A020, 0xFF805010}, {0xFFE0A020, 0xFF805010}},
    {0xE6121A2A, 0xFF78B0F8, 0xFF1C2638, 0xFF141C2A, {0xFFC8E0FF, 0xFF183058}, {0xFF78B0F8, 0xFF284878}, {0xFFC8E0FF, 0xFFC8E0FF}}};

constexpr Pair Petals[] = {{0xFFFFB8CE, 0xFFF69CBC}, {0xFFF69CBC, 0xFFD87098}, {0xFFFFD8E4, 0xFFFFB8CE}},
               Leaves[] = {{0xFFE07820, 0xFF804010}, {0xFFC84020, 0xFF701C10}, {0xFFD8A028, 0xFF80560C}};
constexpr Pair Fly = {0xFF88A848, 0xFFF4FFC8}, BigFly = {0xFF506828, 0xFFF4FFC8}, Glint = {0xFFCEF278, 0xFFCEF278};
constexpr Pair Snow = {0xFFD8E8FF, 0xFFD8E8FF}, FarSnow = {0xFFA8C0E0, 0xFFA8C0E0}, WhiteSnow = {0xFFFFFFFF, 0xFFFFFFFF}, Ice = {0xFFC8E0FF, 0xFFC8E0FF};
}

namespace PlaceLook
{
namespace
{
constexpr int Dot = 3;
constexpr UiType Words = UiType::Body;
constexpr int BandHigh = 84 * Dot, ChipHigh = 15 * Dot, PlaceTop = 236 * Dot, DungeonTop = 44 * Dot, PhoneTop = 132;
constexpr int Side = 86 * Dot, PhoneSide = 300;   // from the page's edge to the words; a phone: clear of L, R and fast forward
constexpr int SkyWide = 140 * Dot;
constexpr UiPlace TopLeft{UiPlace::Left, UiPlace::Top}, TopRight{UiPlace::Right, UiPlace::Top},
                  FootLeft{UiPlace::Left, UiPlace::Foot}, FootRight{UiPlace::Right, UiPlace::Foot};

// ---- pixel art of ours: '#' the first colour, 'o' the second ----
using Rows = std::vector<const char*>;
const Rows Leaf = {"....#....", "...###...", ".#.###.#.", "#########", ".#######.", "..#####..", ".###.###.", "....o....", "....o...."},
           SmallLeaf = {"...#...", ".#.#.#.", "#######", ".#####.", "..###..", ".##.##.", "...o..."},
           LeafSide = {".....##", "...####", "..####.", ".####..", ".###...", "o#.....", "o......"},
           LeafSide2 = {"##.....", "####...", ".####..", "..####.", "...###.", ".....#o", "......o"},
           Flake = {"....#....", ".#..#..#.", "..#.#.#..", "...###...", "#########", "...###...", "..#.#.#..", ".#..#..#.", "....#...."},
           Star = {"..#..", "#.#.#", ".###.", "#.#.#", "..#.."}, Dot1 = {"#"}, Dot2 = {"##", "##"}, Dot3 = {".#.", "###", ".#."},
           Petal = {".##.", "####", "####", ".##.", ".#.."}, PetalSide = {"...#", ".###", "###.", "#..."},
           Blossom = {"...###...", "...###...", "###.#.###", "####o####", ".##ooo##.", "...#o#...", "..##.##..", ".###.###.", ".##...##."},
           Sun = {"....#....", ".#.....#.", "...###...", "..#####..", "#.#####.#", "..#####..", "...###...", ".#.....#.", "....#...."},
           Firefly = {".#.", "#o#", ".#."}, BigFirefly = {"..#..", ".###.", "##o##", ".###.", "..#.."};
const Rows* const Icons[4] = {&Blossom, &Sun, &Leaf, &Flake};
constexpr int IconSide = 9;

QImage Picture(const Rows& rows, PlaceColours::Pair ink, int quarters)
{
    QImage img(int(qstrlen(rows[0])), int(rows.size()), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++) img.setPixel(x, y, rows[y][x] == '#' ? ink.high : rows[y][x] == 'o' ? ink.low : 0);
    return quarters ? img.transformed(QTransform().rotate(90 * quarters)) : img;
}

// ---- the parts every one of them has ----
void Rule(UiPage& page, int y, PlaceColours::Pair ink, UiPlace place, QPointF shift)
{
    page.band(y, Dot, ink.high, place, shift);
    page.band(y + Dot, Dot, ink.low, place, shift);
}

// The dark band across the window, a black line over and under it
void Band(UiPage& page, int y, UiPlace place, QPointF shift)
{
    const int half = BandHigh / 2;
    page.band(y, Dot, UiColours::Black, place, shift);
    page.band(y + Dot, half - Dot, PlaceColours::Plate.high, place, shift);
    page.band(y + half, half - Dot, PlaceColours::Plate.low, place, shift);
    page.band(y + BandHigh - Dot, Dot, UiColours::Black, place, shift);
}

int ChipWide(const UiPainter& ui, const QString& words) { return (ui.width(words, Words) + 10 * Dot + Dot - 1) / Dot * Dot; }

// A chip with its top left at `at`; gives back where it ends
int Chip(UiPainter& ui, QPoint at, const QString& words, QRgb ground, QRgb letter, int most)
{
    const QRect r(at, QSize(std::min(ChipWide(ui, words), most), ChipHigh));
    ui.fill(r, UiColours::Black);
    ui.fill(r.adjusted(Dot, Dot, -Dot, -Dot), ground);
    ui.text(r.adjusted(5 * Dot, 0, -4 * Dot, 0), UiLine{{words, {letter, PlaceColours::ChipShadow}, true}}, Words);
    return r.x() + r.width();
}

QRgb Deep(bool rosa) { return UiColours::StripeOf(rosa, false).dark; }

// The largest letters the name fits in, at most the pictures' 7
UiType NameType(const UiPainter& ui, const QString& name, int wide)
{
    UiType type{UiType::Body.face, 7};
    while (type.scale > UiType::Body.scale && ui.width(name, type) > wide) type.scale--;
    return type;
}

struct ToneLook { PlaceColours::Pair rule; QRgb chip; UiInk name; };
ToneLook LookOf(Tone tone)
{
    if (tone == Tone::Town) return {PlaceColours::Town, PlaceColours::TownChip, PlaceColours::TownName};
    if (tone == Tone::Sea) return {PlaceColours::Sea, PlaceColours::SeaChip, PlaceColours::SeaName};
    return {PlaceColours::Land, PlaceColours::LandChip, PlaceColours::LandName};
}

QString SkyWord(const Sky& sky)
{
    static const char* const Seasons[4] = {"Spring", "Summer", "Autumn", "Winter"};
    return sky.weather.isEmpty() ? QString(Seasons[sky.season & 3]) : sky.weather;
}
UiInk SkyInk(const Sky& sky)
{
    if (!sky.weather.isEmpty()) return PlaceColours::Weather;
    return (sky.season & 3) == 3 ? PlaceColours::WinterSky : PlaceColours::Seasons[sky.season & 3].word;
}

// The sign and the word, ending at r's right edge. The weather has no sign of its own
void DrawSky(UiPainter& ui, const QRect& r, const Sky& sky)
{
    constexpr int Scale = 2 * Dot, Gap = 6 * Dot;
    const UiInk ink = SkyInk(sky);
    const int wide = ui.text(r, SkyWord(sky), ink, UiType{UiType::Body.face, 5}, UiPainter::Right);
    if (!sky.weather.isEmpty()) return;
    const int season = sky.season & 3;
    const PlaceColours::Pair icon = season == 3 ? PlaceColours::Pair{ink.letter, ink.letter} : PlaceColours::Seasons[season].icon;
    ui.pixels(QPoint(r.x() + r.width() - wide - Gap - IconSide * Scale, r.y() + (r.height() - IconSide * Scale) / 2), Scale, *Icons[season], {{'#', icon.high}, {'o', icon.low}});
}

// ---- the leaves, petals, flakes and fireflies ----
struct Kinds { std::vector<QImage> small, big; int smallCount, bigCount; };

const Kinds& KindsOf(int season)
{
    static const std::array<Kinds, 4> all = [] {
        using namespace PlaceColours;
        std::array<Kinds, 4> k;
        for (const Pair& ink : Petals)
        {
            for (int turn : {0, 1, 2}) k[0].small.push_back(Picture(Petal, ink, turn));
            for (int turn : {0, 1}) k[0].big.push_back(Picture(Petal, ink, turn));
            k[0].small.push_back(Picture(PetalSide, ink, 0));
            k[0].big.push_back(Picture(PetalSide, ink, 0));
        }
        k[1].small = {Picture(Firefly, Fly, 0), Picture(Dot1, Glint, 0), Picture(Dot2, Glint, 0)};
        k[1].big = {Picture(Firefly, Fly, 0), Picture(BigFirefly, BigFly, 0)};
        for (const Pair& ink : Leaves)
        {
            for (int turn : {0, 1}) k[2].small.push_back(Picture(SmallLeaf, ink, turn));
            for (const Rows* side : {&LeafSide, &LeafSide2}) k[2].small.push_back(Picture(*side, ink, 0));
            for (int turn : {0, 1, 3}) k[2].big.push_back(Picture(Leaf, ink, turn));
        }
        k[3].small = {Picture(Dot1, Snow, 0), Picture(Dot1, FarSnow, 0), Picture(Dot2, Snow, 0), Picture(Dot3, WhiteSnow, 0), Picture(Star, Snow, 0)};
        k[3].big = {Picture(Flake, WhiteSnow, 0), Picture(Flake, Ice, 0), Picture(Dot3, WhiteSnow, 0), Picture(Dot2, WhiteSnow, 0)};
        const int counts[4][2] = {{50, 14}, {40, 14}, {40, 14}, {110, 32}};
        for (int i = 0; i < 4; i++) { k[i].smallCount = counts[i][0]; k[i].bigCount = counts[i][1]; }
        return k;
    }();
    return all[season & 3];
}

qreal Around(qreal v, qreal size) { return v - std::floor(v / size) * size; }

// One layer of them over `window` (window units, `unit` for a grid pixel): each has a home in a cell of its own, so they
// never clump, and moves from there in whole steps of the game's pixels
int DrawBits(QPainter& p, const QRectF& window, qreal unit, int season, bool big, qreal seconds)
{
    const Kinds& kinds = KindsOf(season);
    const std::vector<QImage>& pictures = big ? kinds.big : kinds.small;
    const int count = big ? kinds.bigCount : kinds.smallCount, scale = big ? 2 * Dot : Dot;
    const int columns = int(std::ceil(std::sqrt(count * 16 / 9.0))), rows = int(std::ceil(qreal(count) / columns));
    const qreal wide = window.width() / unit, high = window.height() / unit;
    const bool flies = (season & 3) == 1;
    std::minstd_rand shuffle(4711 + (season & 3) * 2 + big);   // (the same each time)
    const auto part = [&] { return qreal(shuffle() - shuffle.min()) / qreal(shuffle.max() - shuffle.min()); };
    int drawn = 0;
    for (int row = 0; row < rows; row++)
        for (int column = 0; column < columns; column++)
        {
            const QImage& picture = pictures[std::min(size_t(part() * pictures.size()), pictures.size() - 1)];
            qreal x = (column + 0.1 + 0.7 * part()) * wide / columns, y = (row + 0.1 + 0.7 * part()) * high / rows;
            const qreal phase = part() * 2 * M_PI, pace = 0.7 + 0.6 * part();
            const qreal w = picture.width() * scale, h = picture.height() * scale;
            const auto sway = [&](qreal reach, qreal speed) { return reach * (std::sin(seconds * speed * pace + phase) - std::sin(phase)); };   // (none at the start)
            if (flies)
            {
                if (std::sin(seconds * 2.2 * pace + phase) < -0.75 && seconds > 0) continue;   // (it blinks)
                x += sway(30, 0.9);
                y += sway(21, 1.3);
            }
            else
            {
                x += sway(big ? 36 : 24, 1.1);
                y = Around(y + h + seconds * (big ? 130 : 80) * pace, high + h) - h;
            }
            const QPointF at(std::round(x / Dot) * Dot, std::round(y / Dot) * Dot);
            p.drawImage(QRectF(window.topLeft() + at * unit, QSizeF(w, h) * unit), picture);
            drawn++;
        }
    return drawn;
}
}

Drawn PaintPlace(UiPage& page, const RomArt& art, const Place& v, const Hint& hint, bool rosa, QPointF shift)
{
    const bool phone = page.onPhone();
    const int top = phone ? PhoneTop : PlaceTop, side = phone ? PhoneSide : Side;
    const UiPlace left = phone ? TopLeft : FootLeft, right = phone ? TopRight : FootRight;
    const QRect sky(PixelCanvas::Wide - (phone ? PhoneSide : 85 * Dot) - SkyWide, top + 24 * Dot, SkyWide, 30 * Dot);
    const int room = sky.x() - side;
    const QRect words(side, top + 7 * Dot, room, 73 * Dot);
    const ToneLook look = LookOf(v.tone);
    Band(page, top, left, shift);
    Rule(page, top + 2 * Dot, PlaceColours::Edge, left, shift);

    const UiPrompts dex(hint, {{{KeyBindings::Buttons + HK_RouteDex}, QString()}});
    const bool telling = v.fresh > 0 || !v.stats.isEmpty();
    PictureKey key("place");
    key << v.name << v.kind << v.tone << v.fresh << v.stats.join('\n') << dex.key() << phone;
    const int line = top + 62 * Dot;
    const auto stats = [&](UiPainter ui, bool draw) {
        const QRect at(side, line, room, ChipHigh);
        int x = side;
        const auto say = [&](const QString& s, UiInk ink) {
            if (draw) ui.text(QRect(x, at.y(), at.right() + 1 - x, at.height()), s, ink, Words);
            x += ui.width(s, Words);
        };
        if (v.fresh > 0)
        {
            const QString fresh = QString("NEW %1").arg(v.fresh);
            if (draw) Chip(ui, at.topLeft(), fresh, Deep(rosa), PlaceColours::White, room);
            x += ChipWide(ui, fresh) + 7 * Dot;
        }
        for (const QString& s : v.stats) { say(s, PlaceColours::Text); x += 7 * Dot; }
        x += 9 * Dot;
        if (!dex.empty())
        {
            const int wide = dex.width(ui);
            if (draw) dex.draw(ui, QRect(x, at.y() + (at.height() - UiPrompts::High) / 2, wide, UiPrompts::High));
            x += wide + 5 * Dot;
        }
        say(phone ? "Tap: Route Pokédex" : "Route Pokédex", PlaceColours::Quiet);
        return x;
    };
    page.piece(words, key, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        int x = side;
        if (!v.kind.isEmpty()) x = Chip(ui, words.topLeft(), v.kind, look.chip, PlaceColours::White, room) + 5 * Dot;
        ui.text(QRect(x, words.y(), 60 * Dot, ChipHigh), "Unova", PlaceColours::Quiet, Words);
        const QRect name(side, top + 19 * Dot, room, 37 * Dot);
        ui.text(name, UiLine{{v.name, look.name, true}}, NameType(ui, v.name, room));
        ui.fill(QRect(side, top + 55 * Dot, 210 * Dot, Dot), look.rule.high);
        ui.fill(QRect(side, top + 56 * Dot, 210 * Dot, Dot), look.rule.low);
        if (telling) stats(ui, true);
    }, left, shift);
    page.piece(sky, PictureKey("place.sky") << v.sky.season << v.sky.weather, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        DrawSky(ui, sky, v.sky);
    }, right, shift);

    Drawn out;
    const QPointF by = shift * page.unit();
    out.band = page.toWindow(words, left).translated(by);
    out.sky = page.toWindow(sky, right).translated(by);
    if (telling)
    {
        // (measured without drawing: the piece above is a kept picture most of the time)
        QImage none(1, 1, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&none);
        const int end = std::min(stats(UiPainter(p, art, rosa, Dot), false), side + room);
        const int finger = phone ? std::max(ChipHigh, page.finger()) : ChipHigh;
        const QRect target(side, line + (ChipHigh - finger) / 2, end - side, finger);
        out.dex = page.toWindow(target, left).translated(by);
    }
    return out;
}

Drawn PaintDungeon(UiPage& page, const Dungeon& v, bool rosa, QPointF shift)
{
    const bool phone = page.onPhone();
    const int top = phone ? PhoneTop : DungeonTop, side = phone ? PhoneSide : 16 * Dot;
    const PlaceColours::Pair tone = v.pink ? PlaceColours::Grotto : PlaceColours::Woods;
    Band(page, top, UiPage::Top, shift);
    Rule(page, top + 2 * Dot, tone, UiPage::Top, shift);
    Rule(page, top + 80 * Dot, tone, UiPage::Top, shift);
    const QRect words(side, top + 6 * Dot, PixelCanvas::Wide - 2 * side, 72 * Dot);
    PictureKey key("dungeon");
    key << v.name << v.pink << v.sky.season << v.sky.weather << v.levels.join('\n') << v.fresh << v.partner;
    page.piece(words, key, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        ui.text(QRect(words.x(), top + 12 * Dot, words.width(), 37 * Dot), UiLine{{v.name, {PlaceColours::White, tone.low}, true}}, NameType(ui, v.name, words.width()), UiPainter::Centre);
        struct Part { QString words; QRgb ground, letter; };
        std::vector<Part> chips{{SkyWord(v.sky), PlaceColours::DarkChip, SkyInk(v.sky).letter}};
        for (const QString& level : v.levels) chips.push_back({level, PlaceColours::DarkChip, tone.high});
        if (v.fresh > 0) chips.push_back({QString("%1 new Pokémon").arg(v.fresh), Deep(rosa), PlaceColours::White});
        if (!v.partner.isEmpty()) chips.push_back({v.partner, PlaceColours::PartnerChip, PlaceColours::White});
        constexpr int Gap = 5 * Dot;
        int wide = -Gap;
        for (const Part& c : chips) wide += ChipWide(ui, c.words) + Gap;
        const int end = words.x() + words.width();
        int x = words.x() + std::max(0, (words.width() - wide) / 2);
        for (const Part& c : chips) x = Chip(ui, QPoint(x, top + 53 * Dot), c.words, c.ground, c.letter, end - x) + Gap;
    }, UiPage::Top, shift);
    Drawn out;
    out.band = page.toWindow(words, UiPage::Top).translated(shift * page.unit());
    return out;
}

Drawn PaintSeason(QPainter& p, UiPage& page, const Season& v, const Hint& hint, QPointF shift)
{
    constexpr QRect Card(160 * Dot, 96 * Dot, 320 * Dot, 168 * Dot);
    const int season = v.season & 3;
    const PlaceColours::Season& look = PlaceColours::Seasons[season];
    Drawn out;
    p.fillRect(v.window, QColor::fromRgba(look.back));
    out.bits = DrawBits(p, v.window, page.unit(), season, false, v.seconds);

    const UiPrompts next(hint, {{{UiButton::A}, QString()}});
    const QString dexKey = [&] {   // (a controller's button is a picture: not in a line of words)
        const KeyBindings::Hint h = hint ? hint(KeyBindings::Buttons + HK_RouteDex) : KeyBindings::Hint();
        return h.pictures.empty() && !h.name.isEmpty() && !page.onPhone() ? " (" + h.name + ")" : QString();
    }();
    page.piece(Card, PictureKey("season") << season << dexKey << next.key(), [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        ui.octagon(Card, 10, UiColours::Octagon{{UiColours::Black, look.rim, look.high, look.high}});
        // the lower half, inside the rim: its corners are cut as the card's are
        const QRegion inside = UiShape::Stepped(Card, Dot, 10).smaller().smaller().region();
        for (const QRect& row : inside.intersected(QRect(Card.x(), Card.y() + Card.height() / 2, Card.width(), Card.height() / 2))) ui.fill(row, look.low);
        ui.pixels(QPoint(Card.x() + (Card.width() - IconSide * 6) / 2, Card.y() + 14 * Dot), 6, *Icons[season], {{'#', look.icon.high}, {'o', look.icon.low}});
        const auto line = [&](int middle, int high) { return QRect(Card.x() + 4 * Dot, Card.y() + middle - high / 2, Card.width() - 8 * Dot, high); };
        ui.text(line(138, 48), "The season has changed", PlaceColours::Changed, Words, UiPainter::Centre);
        ui.text(line(230, 111), SkyWord({season, QString()}), look.word, UiType{UiType::Body.face, 7}, UiPainter::Centre);
        const QRect rule(Card.x() + 60 * Dot, Card.y() + 292, 200 * Dot, Dot);
        ui.fill(rule, look.rule.high);
        ui.fill(rule.translated(0, Dot), look.rule.low);
        ui.text(line(341, 48), "Some wild Pokémon change with the season.", PlaceColours::Text, Words, UiPainter::Centre);
        ui.text(line(401, 48), "The Route Pokédex" + dexKey + " shows what lives where now.", PlaceColours::Second, Words, UiPainter::Centre);
        const QRect foot = line(461, UiPrompts::High);
        const QString go = next.empty() ? "Tap to continue" : "Continue";
        const int button = next.empty() ? 0 : next.width(ui) + 4 * Dot;
        const int x = foot.x() + (foot.width() - button - ui.width(go, Words)) / 2;
        if (button) next.draw(ui, QRect(x, foot.y(), button, foot.height()));
        ui.text(QRect(x + button, foot.y(), foot.right() + 1 - x - button, foot.height()), go, PlaceColours::Second, Words);
    }, UiPage::Middle, shift);

    // the large ones go before the card's edge, never before its words
    QPainterPath open;
    open.addRect(v.window);
    open.addRect(page.toWindow(Card.adjusted(7 * Dot, 7 * Dot, -7 * Dot, -4 * Dot)).translated(shift * page.unit()));
    p.save();
    p.setClipPath(open, Qt::IntersectClip);
    out.bits += DrawBits(p, v.window, page.unit(), season, true, v.seconds);
    p.restore();
    out.band = page.toWindow(Card).translated(shift * page.unit());
    return out;
}

void PaintPartner(UiPage& page, const QString& name, const QString& place, bool rosa, bool under, QPointF shift)
{
    const bool phone = page.onPhone();
    constexpr int High = 24 * Dot, Most = 300 * Dot;
    const int top = phone ? PhoneTop + (under ? BandHigh + 8 * Dot : 0) : 8 * Dot;
    const QRect room((phone ? (PixelCanvas::Wide - Most) / 2 : PixelCanvas::Wide - 8 * Dot - Most), top, Most, High);
    const UiColours::Stripe theirs = UiColours::StripeOf(!rosa, true);
    page.piece(room, PictureKey("partner") << name << place << phone, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        const UiLine line{{name, {theirs.light, PlaceColours::ChipShadow}, true}, {QString::fromUtf8("  →  "), PlaceColours::Quiet}, {place, PlaceColours::Text, true}};
        const int wide = std::min(Most, (ui.width(name, Words) + ui.width(line[1].words, Words) + ui.width(place, Words) + 20 * Dot) / Dot * Dot);
        const QRect r(phone ? room.x() + (Most - wide) / 2 / Dot * Dot : room.x() + Most - wide, room.y(), wide, High);
        const int half = High / 2;
        ui.fill(r, UiColours::Black);
        ui.fill(QRect(r.x() + Dot, r.y() + Dot, wide - 2 * Dot, half - Dot), PlaceColours::Plate.high | 0xFF000000);
        ui.fill(QRect(r.x() + Dot, r.y() + half, wide - 2 * Dot, half - Dot), PlaceColours::Plate.low | 0xFF000000);
        ui.fill(QRect(r.x() + Dot, r.y() + Dot, wide - 2 * Dot, Dot), theirs.light);
        ui.fill(QRect(r.x() + Dot, r.y() + 2 * Dot, wide - 2 * Dot, Dot), theirs.dark);
        ui.text(r.adjusted(9 * Dot, 2 * Dot, -9 * Dot, 0), line, Words);
    }, phone ? UiPage::Top : TopRight, shift);
}
}
