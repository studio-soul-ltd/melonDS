#include "CoopGearLook.h"

#include <algorithm>
#include <cmath>
#include <iterator>

// What only this page has: the C-Gear's own colours, and those of what is made after it
namespace CoopGearColours
{
struct Hex { QRgb dark, edge, fill, inner; int thick; };   // outside to inside; inner 0: no second line
constexpr QRgb Black = 0xFF101010;
constexpr Hex Way = {0xFF085159, 0xFF28C3D3, Black, 0xFF383838, 5}, WayOn = {0xFF28C3D3, 0xFFCBFBFB, 0xFF18719A, 0xFF2A86B0, 5};
constexpr Hex Nate = {0xFF1C4F9C, 0xFF58A8FF, 0xFF103A6B, 0, 5}, Rosa = {0xFF9C2440, 0xFFFF7890, 0xFF6B1428, 0, 5}, Nobody = {0xFF282830, 0xFF4A4A55, 0xFF181818, 0, 5},
              Someone = {0xFF085159, 0xFF28C3D3, 0xFF103840, 0, 5};
constexpr Hex Set = {0xFF085159, 0xFF28C3D3, Black, 0, 3}, SetOn = {0xFF28C3D3, 0xFFCBFBFB, 0xFF18719A, 0, 3}, SetRosa = {0xFFFF7890, 0xFFFFC3D3, 0xFFB61C49, 0, 3},
              SetOff = {0xFF282830, 0xFF4A4A55, Black, 0, 3}, SetOffOn = {0xFF282830, 0xFFCBFBFB, Black, 0, 3},
              Go = {0xFF58D868, 0xFFA8F8B0, 0xFF187838, 0, 3}, GoOn = {0xFF58D868, 0xFFFBFBFB, 0xFF28A050, 0, 3},
              No = {0xFFF87878, 0xFFFFC0C0, 0xFF982838, 0, 3}, NoOn = {0xFFF87878, 0xFFFBFBFB, 0xFFC83848, 0, 3};
constexpr Hex Key = {0xFF102851, 0xFF18719A, 0xFF101820, 0, 1}, KeyOn = {0xFF28C3D3, 0xFFCBFBFB, 0xFF18719A, 0, 1},
              Typed = {0xFF8A8A92, 0xFFF3F3F3, 0xFFF3F3F3, 0, 1}, Next = {0xFF085159, 0xFF28C3D3, 0xFFC3F3FB, 0, 1}, Empty = {0xFF102851, 0xFF18719A, 0xFF101820, 0, 1};
// the casing: its layers from the edge in, each so many pixels further; its rings, their middle and what is round them
struct Layer { int in; QRgb colour; };
constexpr Layer Casing[] = {{0, 0xFF101018}, {1, 0xFF696979}, {2, 0xFF494959}, {4, 0xFF101818}};
struct Halo { double more; QRgb colour; };
constexpr Halo Halos[] = {{0, 0xFF18719A}, {1, 0xFF102851}, {2, 0xFF202830}, {4, 0xFF202028}};
// the bar in the middle
constexpr QRgb BarEdge = 0xFF102851, BarLine = 0xFF185179, BarFace = 0xFF18719A, BarTooth = 0xFF202020;
constexpr QRgb Disc = 0xFF189292, DiscOn = 0xFF28C3D3, Sign = 0xFFFBFBFB, Icon = 0xFF69F3FB, IconOn = 0xFFFBFBFB;
constexpr QRgb Light = 0xFF28C3D3, Mid = 0xFF189292, Deep = 0xFF085951, LightOn = 0xFFCBFBFB, MidOn = 0xFF69D3DB;   // the game's round buttons and its name
constexpr QRgb SignalBack = 0xFF000000, SignalOn = 0xFF58D868, SignalOff = 0xFF303030;
constexpr QRgb Paper = 0xFFF3F3F3, PaperLine = 0xFF28C3D3, Caret = 0xFF18719A, CopyRow = 0xFF18719A;
constexpr QRgb Plates[] = {0xFFFBB230, 0xFF38C3FB, 0xFFFB6179, 0xFF5A5A66, 0xFF58D868};   // as Plate
// by Tint
constexpr UiInk Inks[] = {{0xFFFBFBFB, 0xFF102028}, {0xFFA8D8F0, 0xFF08182C}, {0xFF69F3FB, 0xFF085159}, {0xFF8A8A96, 0xFF101010}, {0xFFFF90A0, 0xFF401018}, {0xFFFBB230, 0xFF402808}};
constexpr UiInk OnPaper = {0xFF282830, 0xFFB8B8C0}, OnPaperDim = {0xFF9A9AA2, 0xFFDBDBE0};
}

namespace CoopGearLook
{
using namespace CoopGearColours;
namespace
{
// ---- where things are: the approved picture's numbers, in the game's pixels, 480 x 270 of them ----
constexpr int Dot = 4;
constexpr QRect At(int x, int y, int w, int h) { return QRect(x * Dot, y * Dot, w * Dot, h * Dot); }
constexpr QRect Round(int cx, int cy, int across, int down) { return At(cx - across, cy - down, 2 * across, 2 * down); }   // (what a finger taps of a cell)
constexpr UiType Small = UiType::Note, Middle = UiType::Body, Tall = {0, 4}, Huge = {0, 6};

constexpr QRect Device = At(30, 17, 420, 236), SmallDevice = At(105, 69, 270, 132);
constexpr QRect Tips(360, 1020, 1200, UiPrompts::High);
constexpr QPoint HelpAt(50, 226), PowerAt(430, 226), CloseAt(392, 226), AddressAt(50, 188);
constexpr int WayWide = 46, PlayerWide = 50, CellWide = 38, KeyWide = 19, TypedWide = 23, NumberWide = 26;

struct WayPlace { const char *name, *words; Plate plate; QPoint at, alone; };   // alone: without a relay there are three
constexpr WayPlace Ways[] = {{"coop.host", "HOST A GAME", Plate::Amber, {92, 90}, {92, 134}}, {"coop.nearby", "GAMES NEARBY", Plate::Amber, {92, 178}, {388, 134}},
                             {"coop.create", "CREATE A ROOM", Plate::Blue, {388, 90}, {}}, {"coop.join", "JOIN A ROOM", Plate::Blue, {388, 178}, {}},
                             {"coop.address", "BY ADDRESS", Plate::Pink, {240, 204}, {240, 204}}};
// their signs, and the cross on CLOSE: ours
const std::vector<const char*> Signs[] = {{"..#####..", ".#.....#.", "#..###..#", "..#...#..", "....#....", "...###...", "....#...."},
                                          {".####....", "#....#...", "#....#...", "#....#...", ".####....", ".....##..", "......##."},
                                          {"...##...", "...##...", "...##...", "########", "########", "...##...", "...##...", "...##..."},
                                          {"...#####", "...#...#", ".#.#...#", ".##....#", "####...#", ".##....#", ".#.#...#", "...#...#", "...#####"},
                                          {"..#..#..", "..#..#..", "########", "..#..#..", "..#..#..", "########", "..#..#..", "..#..#.."}};
const std::vector<const char*> Cross = {"#.....#", "##...##", ".##.##.", "..###..", ".##.##.", "##...##", "#.....#"};

constexpr QPoint RoomYou(88, 96), RoomOther(392, 96), LinkYou(128, 107), LinkOther(352, 107);
constexpr QRect WayBar(154, 90, 172, 58), RoomBar(154, 58, 172, 74), GameBar(70, 198, 230, 48), LinkBar(125, 198, 230, 48), WaitBar(125, 147, 230, 48);
constexpr QPoint SettingAt(int i) { return QPoint(104 + 68 * i, i % 2 ? 210 : 178); }
constexpr QPoint Accept(196, 188), Decline(284, 188);
constexpr QPoint TypedAt(int i) { return QPoint(164 + 44 * i, 73); }
constexpr QPoint CodeKeyAt(int i) { return QPoint(62 + 36 * (i % 8) + (i / 8 % 2 ? 18 : 0), 119 + 31 * (i / 8)); }
constexpr QPoint NumberAt(int i) { return QPoint(92 + 48 * (i % 4) + (i / 4 % 2 ? 24 : 0), 105 + 41 * (i / 4)); }
constexpr QPoint CodeGo(396, 102), CodeDelete(396, 172), AddressGo(394, 153), AddressPaste(332, 118), AddressDelete(332, 188);
constexpr QRect Field(480, 196, 960, 96);
constexpr QRect RowOfCopy(int i) { return QRect(640, 304 + 48 * i, 640, 44); }

// Where the games are: up to three on the rings round you, as in the approved picture; four and five closer together
struct Radar { QPoint you; int wide; std::vector<QPoint> games; };
Radar radar(int n)
{
    if (n <= 3) return {{240, 122}, PlayerWide, {{108, 92}, {372, 92}, {354, 186}}};
    return {{240, 84}, CellWide, {{108, 84}, {372, 84}, {108, 154}, {372, 154}, {240, 154}}};
}

// ---- the shapes ----------------------------------------------------------------------------------
// A cell of the honeycomb, `wide` from its middle to its corners; flat: a side on top, else a corner
void hexagon(UiPainter& ui, QPoint at, int wide, bool flat, QRgb colour)
{
    constexpr double Slope = 1.7320508;
    const double high = flat ? wide * Slope / 2 : wide;
    for (int y = -int(high + 0.5); y <= int(high + 0.5); y++)
    {
        const double in = flat ? wide - std::abs(y) / Slope : std::min(wide * Slope / 2, (wide - std::abs(y)) * Slope);
        const int half = int(std::max(0.0, in) + 0.5);
        ui.fill(At(at.x() - half, at.y() + y, 2 * half + 1, 1), colour);
    }
}
void cell(UiPainter& ui, QPoint at, int wide, const Hex& h, bool flat = true)
{
    hexagon(ui, at, wide, flat, h.dark);
    hexagon(ui, at, wide - 1, flat, h.edge);
    hexagon(ui, at, wide - 1 - h.thick, flat, h.fill == CoopGearColours::Black ? h.dark : h.edge);
    hexagon(ui, at, wide - 2 - h.thick, flat, h.fill);
    if (h.inner == 0) return;
    hexagon(ui, at, wide - 6 - h.thick, flat, h.inner);
    hexagon(ui, at, wide - 8 - h.thick, flat, h.fill);
}
// a corner over its rows and its line: a cell's own rectangle
constexpr QRect Around(QPoint at, int wide) { return At(at.x() - wide - 1, at.y() - wide - 1, 2 * wide + 3, 2 * wide + 3); }

void disc(UiPainter& ui, QPointF middle, double wide, QRgb colour)
{
    for (int y = int(middle.y() - wide); y <= int(middle.y() + wide); y++)
    {
        const double d = y - middle.y(), half = d * d > wide * wide ? -1 : std::sqrt(wide * wide - d * d);
        if (half < 0) continue;
        const int from = int(std::ceil(middle.x() - half)), to = int(std::floor(middle.x() + half));
        ui.fill(At(from, y, to - from + 1, 1), colour);
    }
}

// The device: Black 2's rings in a rounded casing, `size` large, their middle at `middle` in it
QImage casing(QSize size, int round, QPointF middle)
{
    QImage out(size, QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    // in the rounded rectangle that is `in` pixels smaller on each side
    const auto inside = [&](int x, int y, int in) {
        const double r = std::max(round - in, 1), px = x + 0.5, py = y + 0.5;
        const double dx = std::max({in + r - px, px - (size.width() - in - r), 0.0}), dy = std::max({in + r - py, py - (size.height() - in - r), 0.0});
        return px > in && py > in && px < size.width() - in && py < size.height() - in && dx * dx + dy * dy <= r * r;
    };
    struct Ring { int at, wide; };
    constexpr Ring Rings[] = {{44, 1}, {74, 1}, {106, 1}, {140, 2}, {178, 3}, {214, 3}};
    for (int y = 0; y < size.height(); y++)
        for (int x = 0; x < size.width(); x++)
        {
            QRgb colour = 0;
            for (const Layer& l : Casing) if (inside(x, y, l.in)) colour = l.colour;
            if (inside(x, y, 5))
            {
                colour = CoopGearColours::Black;
                const double from = std::hypot(x - middle.x(), y - middle.y());
                for (const Ring& ring : Rings)
                    for (auto h = std::rbegin(Halos); h != std::rend(Halos); ++h)
                        if (std::abs(from - ring.at) < ring.wide / 2.0 + h->more) colour = h->colour;
            }
            out.setPixel(x, y, colour);
        }
    return out;
}

// The bar: lit at its top, the C-Gear's row of points over its foot
void drawBar(UiPainter& ui, const QRect& r)
{
    const auto rounded = [&](const QRect& b, int corner, QRgb colour) {
        for (int y = 0; y < b.height(); y++)
        {
            const int in = std::max({0, corner - 1 - y, corner - 1 - (b.height() - 1 - y)});
            ui.fill(At(b.x() + in, b.y() + y, b.width() - 2 * in, 1), colour);
        }
    };
    rounded(r, 3, BarEdge);
    rounded(r.adjusted(1, 1, -1, -1), 3, BarLine);
    rounded(r.adjusted(2, 2, -2, -3), 2, BarFace);
    ui.fill(At(r.x(), r.y() + 17, r.width(), r.height() - 21), BarEdge);
    for (int x = 5; x < r.width() - 6; x += 8)
        for (int y = 0; y < 7; y++)
        {
            const int wide = std::min({y, 6 - y, 2});
            ui.fill(At(r.x() + x + 2 - wide, r.y() + r.height() - 14 + y, 2 + 2 * wide, 1), BarTooth);
        }
}

// ---- words ---------------------------------------------------------------------------------------
constexpr UiInk Of(Tint t) { return Inks[int(t)]; }
// One line with its middle on (x, y), at most `wide`: all grid pixels
void middle(UiPainter& ui, int x, int y, int wide, const UiRun& run, UiType type)
{
    ui.text(QRect(x - wide / 2, y - UiText::High(type) / 2, wide, UiText::High(type)), UiLine{run}, type, UiPainter::Centre);
}
void middle(UiPainter& ui, QPoint at, int wide, const QString& words, Tint tint, UiType type, bool theirs = false)   // the game's pixels
{
    middle(ui, at.x() * Dot + Dot / 2, at.y() * Dot + Dot / 2, wide * Dot, {words, Of(tint), theirs}, type);
}
UiLine line(const Line& runs)
{
    UiLine out;
    for (const Run& r : runs) out.push_back({r.words, Of(r.tint), r.theirs});
    return out;
}
// dark words on a coloured plate, the C-Gear's way
void plate(UiPainter& ui, QPoint at, int most, const QString& words, Plate colour, UiType type = Small, bool theirs = false)
{
    constexpr int Side = 12;
    const UiInk ink = {CoopGearColours::Black, Plates[int(colour)]};
    const int wide = std::min(ui.width(words, type), most * Dot - Side), high = UiText::High(type) + (type.scale > 2 ? 6 : 4);
    const QRect r(at.x() * Dot + Dot / 2 - (wide + Side) / 2, at.y() * Dot + Dot / 2 - high / 2, wide + Side, high);
    ui.fill(r.adjusted(-2, -2, 2, 2), CoopGearColours::Black);
    ui.fill(r, Plates[int(colour)]);
    ui.text(r.adjusted(Side / 2, 0, -Side / 2, 0), UiLine{{words, ink, theirs}}, type, UiPainter::Centre);
}

// ---- pieces the pages share -----------------------------------------------------------------------
Hex coloursOf(Who w, bool there) { return !there ? Nobody : w == Who::Nate ? Nate : w == Who::Rosa ? Rosa : Someone; }
Plate plateOf(Who w) { return w == Who::Nate ? Plate::Blue : w == Who::Rosa ? Plate::Pink : Plate::Amber; }

PictureKey& operator<<(PictureKey& k, const Player& p) { return k << p.who << p.name << p.place << p.there; }
PictureKey& operator<<(PictureKey& k, const Bar& b)
{
    k << b.title.words << int(b.lines.size());
    for (const Line& l : b.lines)
    {
        k << int(l.size());
        for (const Run& r : l) k << r.words << r.tint;
    }
    return k;
}

// Someone as the map shows them, facing you: the second of the running pictures, which stand side by side in their part
void figure(UiPainter& ui, const RomArt& art, QPoint at, int scale, Who who)
{
    constexpr int Side = 32;
    if (who == Who::None) return;
    const QPoint corner(at.x() * Dot - Side * scale / 2, at.y() * Dot - Side * scale / 2);
    ui.picture(corner, scale, art.part(who == Who::Rosa ? "figure.rosa" : "figure.nate"), QRect(Side, 0, Side, Side));
}

// Who is where: their figure from the map over the name, where it is known who they are
void player(const UiCentred& page, const RomArt& art, const char* key, QPoint at, int wide, const Player& p, bool room)
{
    page.piece(Around(at, wide), PictureKey(key) << at.x() << at.y() << wide << room << p, [&](UiPainter& ui) {
        Hex h = coloursOf(p.who, p.there);
        if (wide == CellWide) h.thick = 4;
        cell(ui, at, wide, h);
        const int most = wide * 3 / 2;
        // (a small cell's figure is a little smaller than in the approved picture: that one's isn't in whole pixels)
        if (p.there) figure(ui, art, at - QPoint(0, room ? 14 : wide == PlayerWide ? 8 : 6), wide == PlayerWide ? 6 : 4, p.who);
        if (!p.there) middle(ui, at - QPoint(0, 10), 40, "?", Tint::Off, Huge);
        const int y = room && p.there ? 11 : p.there && wide == PlayerWide ? 20 : p.there ? 19 : 16;
        if (!p.name.isEmpty()) plate(ui, at + QPoint(0, y), most, p.name, p.there ? plateOf(p.who) : Plate::Grey, Small, true);
        if (room) middle(ui, at + QPoint(0, 26), 68, p.place, p.there ? Tint::Plain : Tint::Off, Small, true);
    });
}

// Black 2's round buttons, and those made after them: a sign, and what it does under it
void button(const UiCentred& page, const char* key, QPoint at, const char* part, const std::vector<const char*>& sign, const QString& words, bool lit)
{
    page.piece(At(at.x() - 24, at.y() - 10, 48, 31), PictureKey(key) << at.x() << words << lit, [&](UiPainter& ui) {
        if (part) ui.part(At(at.x() - 9, at.y() - 9, 1, 1).topLeft(), Dot, part, {{"light", lit ? LightOn : Light}, {"mid", lit ? MidOn : Mid}, {"dark", Deep}});
        else
        {
            disc(ui, at, 9.4, lit ? DiscOn : Disc);
            const int wide = int(qstrlen(sign[0])) * 6, high = int(sign.size()) * 6;
            ui.pixels(QPoint(at.x() * Dot + Dot / 2 - wide / 2, at.y() * Dot + Dot / 2 - high / 2), 6, sign, {{'#', Sign}});
        }
        middle(ui, at + QPoint(0, 15), 47, words, lit ? Tint::Plain : Tint::Cue, Small);
    });
}

void bar(const UiCentred& page, const QRect& r, const Bar& b, UiPainter::Align align, const std::vector<Copy>& copies = {}, bool join = false, bool lit = false, const QString& copy = {})
{
    PictureKey key("coop.bar");
    key << r.x() << r.y() << r.width() << r.height() << b << join << lit << copy << int(copies.size());
    for (const Copy& c : copies) key << c.label << c.address << c.copied << c.name;
    page.piece(At(r.x(), r.y(), r.width(), r.height()), key, [&](UiPainter& ui) {
        drawBar(ui, r);
        const int left = r.x() * Dot + (align == UiPainter::Left ? 28 : 36), wide = (r.width() - 16) * Dot;
        const UiRun title{b.title.words, Of(Tint::Plain), b.title.theirs};
        if (align == UiPainter::Centre) middle(ui, r.x() * Dot + r.width() * Dot / 2, r.y() * Dot + 38, (r.width() - 12) * Dot, title, Middle);
        else ui.text(QRect(r.x() * Dot + 28, r.y() * Dot + 20, (join ? 170 : 216) * Dot, UiText::High(Middle)), UiLine{title}, Middle);
        if (join)
        {
            const QPoint at(268, r.y() + 11);
            if (lit) ui.fill(At(at.x() - 18, at.y() - 6, 36, 13), LightOn);
            plate(ui, at, 34, "JOIN", Plate::Green);
        }
        const int step = r.height() == RoomBar.height() ? 44 : 40;
        int y = r.y() * Dot + (align == UiPainter::Left ? 96 : r.height() == RoomBar.height() ? 80 : r.height() == WayBar.height() ? 80 : 88);
        for (int i = 0; i < int(copies.size()); i++, y += 48)
        {
            const Copy& c = copies[i];
            const QRect row = RowOfCopy(i);
            if (!c.name.isEmpty() && (c.copied || c.name == copy)) ui.fill(row, CopyRow);
            const auto word = [&](int x, int most, const QString& words, Tint tint) { ui.text(QRect(x, row.y() + 8, most, UiText::High(Small)), UiLine{{words, Of(tint), true}}, Small); };
            word(652, 150, c.label, Tint::Soft);
            word(812, 320, c.address, c.name.isEmpty() ? Tint::Off : Tint::Plain);
            if (!c.name.isEmpty()) word(1136, 140, c.copied ? "Copied" : "Copy", Tint::Cue);
        }
        for (const Line& l : b.lines)
        {
            const bool centred = align == UiPainter::Centre && r.height() == LinkBar.height();
            ui.text(QRect(left, y, wide, UiText::High(Small)), line(l), Small, centred ? UiPainter::Centre : UiPainter::Left);
            y += step;
        }
    });
}

// Twelve points that follow each other round (Duotone's two colours)
void turning(const UiCentred& page, QPoint at, int step)
{
    constexpr int Far = 15;
    const int moved = step % Steps;
    page.piece(At(at.x() - Far - 2, at.y() - Far - 2, 2 * Far + 4, 2 * Far + 4), PictureKey("coop.turning") << at.x() << at.y() << moved, [&](UiPainter& ui) {
        for (int k = 0; k < Steps; k++)
        {
            const double a = k * 3.14159265 / 6;
            QColor c = QColor::fromRgba(k % 2 ? UiColours::RingPink : UiColours::RingBlue);
            c.setAlphaF(1 - ((k - moved) % Steps + Steps) % Steps * 0.075);
            ui.fill(QRect(at.x() * Dot + qRound(Far * Dot * std::sin(a)) - 8, at.y() * Dot - qRound(Far * Dot * std::cos(a)) - 8, 16, 16), c.rgba());
        }
    });
}

void setting(const UiCentred& page, const char* key, QPoint at, const Setting& s, const Hex& hex)
{
    page.piece(Around(at, CellWide), PictureKey(key) << at.x() << at.y() << s.title << s.about << s.value << s.plate << s.off << hex.edge << hex.fill, [&](UiPainter& ui) {
        cell(ui, at, CellWide, hex);
        const bool dark = s.off;
        middle(ui, at - QPoint(0, 16), 60, s.title, dark ? Tint::Off : Tint::Plain, Small);
        middle(ui, at - QPoint(0, 3), 66, s.about, dark ? Tint::Off : hex.fill == CoopGearColours::Black ? Tint::Soft : Tint::Plain, Small);
        if (!s.value.isEmpty()) plate(ui, at + QPoint(0, 14), 60, s.value, dark ? Plate::Grey : s.plate);
    });
}
// a cell with one word
void word(const UiCentred& page, const char* key, QPoint at, const QString& words, const Hex& hex, bool off = false)
{
    page.piece(Around(at, CellWide), PictureKey(key) << words << hex.edge << hex.fill << off, [&](UiPainter& ui) {
        cell(ui, at, CellWide, hex);
        middle(ui, at, 70, words, off ? Tint::Off : Tint::Plain, Middle);
    });
}

// ---- the pages ------------------------------------------------------------------------------------
void ways(const UiCentred& page, const View& v)
{
    for (int i = 0; i < int(std::size(Ways)); i++)
    {
        const WayPlace& w = Ways[i];
        const QPoint at = v.relay ? w.at : w.alone;
        if (at.isNull()) continue;
        const bool on = v.lit == w.name;
        page.piece(Around(at, WayWide), PictureKey("coop.way") << i << at.x() << at.y() << on, [&](UiPainter& ui) {
            cell(ui, at, WayWide, on ? WayOn : Way);
            const auto& sign = Signs[i];
            const int wide = int(qstrlen(sign[0])) * 6, high = int(sign.size()) * 6;
            ui.pixels(QPoint(at.x() * Dot + 2 - wide / 2, (at.y() - 11) * Dot + 2 - high / 2), 6, sign, {{'#', on ? IconOn : Icon}});
            plate(ui, at + QPoint(0, 11), 82, w.words, w.plate, Middle);
        });
    }
    bar(page, WayBar, v.bar, UiPainter::Centre);
}

void room(const UiCentred& page, const RomArt& art, const View& v)
{
    player(page, art, "coop.you", RoomYou, PlayerWide, v.you, true);
    player(page, art, "coop.other", RoomOther, PlayerWide, v.other, v.other.there);
    bar(page, RoomBar, v.bar, UiPainter::Centre, v.addresses ? v.copies : std::vector<Copy>(), false, false, v.lit.startsWith("coop.copy.") ? v.lit : QString());
    if (v.page == Page::Asked)
    {
        word(page, "coop.accept", Accept, "ACCEPT", v.lit == "coop.accept" ? GoOn : Go);
        word(page, "coop.decline", Decline, "DECLINE", v.lit == "coop.decline" ? NoOn : No);
        return;
    }
    const Hex on = v.you.who == Who::Rosa ? SetRosa : SetOn;
    for (int i = 0; i < int(v.settings.size()); i++)
    {
        const Setting& s = v.settings[i];
        const bool lit = !s.name.isEmpty() && v.lit == s.name;
        setting(page, "coop.setting", SettingAt(i), s, s.off ? (lit ? SetOffOn : SetOff) : lit ? on : Set);
    }
}

void link(const UiCentred& page, const RomArt& art, const View& v)
{
    constexpr QRect Points(748, 408, 216, 32);
    player(page, art, "coop.you", LinkYou, PlayerWide, v.you, false);
    player(page, art, "coop.other", LinkOther, PlayerWide, v.other, false);
    const int lit = v.moved % 8;   // (one more point at each step, then from the start)
    page.piece(Points, PictureKey("coop.link") << lit, [&](UiPainter& ui) {
        for (int k = 0; k < 7; k++)
        {
            QColor c = QColor::fromRgba(k < 4 ? UiColours::RingBlue : UiColours::RingPink);
            if (k >= lit) c.setAlphaF(0.3);
            ui.fill(QRect(756 + 32 * k, 416, 12, 12), c.rgba());
        }
    });
    bar(page, LinkBar, v.bar, UiPainter::Centre);
}

void keys(const UiCentred& page, const View& v)
{
    const bool code = v.page == Page::Code;
    const char* const all = code ? CodeKeys : AddressKeys;
    const int wide = code ? KeyWide : NumberWide, many = int(qstrlen(all));
    const auto at = [&](int i) { return code ? CodeKeyAt(i) : NumberAt(i); };
    const auto key = [&](UiPainter& ui, int i, bool on) {
        cell(ui, at(i), wide, on ? KeyOn : Key, false);
        middle(ui, at(i), 20, QString(QChar(all[i])), v.typing ? Tint::Plain : Tint::Off, Tall);
    };
    const QRect everywhere = Around(at(0), wide) | Around(at(many - 1), wide) | Around(at(code ? 24 : 7), wide) | Around(at(code ? 15 : 8), wide);
    page.piece(everywhere, PictureKey("coop.keys") << code << v.typing, [&](UiPainter& ui) { for (int i = 0; i < many; i++) key(ui, i, false); });
    for (int i = 0; i < many; i++)
        if (v.lit == "coop.key." + QString(QChar(all[i])))
            page.piece(Around(at(i), wide), PictureKey("coop.key") << code << v.typing << i, [&](UiPainter& ui) { key(ui, i, true); });
    if (code)
        page.piece(Around(TypedAt(0), TypedWide) | Around(TypedAt(CodeLong - 1), TypedWide), PictureKey("coop.code") << v.typed, [&](UiPainter& ui) {
            for (int i = 0; i < CodeLong; i++)
            {
                const bool there = i < v.typed.size();
                cell(ui, TypedAt(i), TypedWide, there ? Typed : i == v.typed.size() ? Next : Empty, false);
                if (there) middle(ui, TypedAt(i).x() * Dot + 2, TypedAt(i).y() * Dot + 2, 100, {QString(v.typed[i]), OnPaper, true}, Tall);
            }
        });
    else
        page.piece(Field, PictureKey("coop.field") << v.typed, [&](UiPainter& ui) {
            ui.fill(Field.adjusted(4, 0, -4, 0), PaperLine);
            ui.fill(Field.adjusted(0, 4, 0, -4), PaperLine);
            ui.fill(Field.adjusted(4, 4, -4, -4), Paper);
            const QRect in(Field.x() + 36, Field.y() + (Field.height() - UiText::High(Tall)) / 2, Field.width() - 72, UiText::High(Tall));
            if (v.typed.isEmpty()) { ui.text(in, UiLine{{"192.168.1.20", OnPaperDim}}, Tall); return; }
            const int end = ui.text(in, UiLine{{v.typed, OnPaper, true}}, Tall);
            ui.fill(QRect(in.x() + end + 4, Field.y() + 20, 6, 56), Caret);
        });
    const auto lit = [&](const char* name) { return v.lit == name; };
    word(page, "coop.go", code ? CodeGo : AddressGo, v.go, v.goes ? (lit("coop.go") ? GoOn : Go) : lit("coop.go") ? SetOffOn : SetOff, !v.goes);
    word(page, "coop.delete", code ? CodeDelete : AddressDelete, "DELETE", v.deletes ? (lit("coop.delete") ? SetOn : Set) : lit("coop.delete") ? SetOffOn : SetOff, !v.deletes);
    if (!code) word(page, "coop.paste", AddressPaste, "PASTE", lit("coop.paste") ? SetOn : Set);
}

void games(const UiCentred& page, const RomArt& art, const View& v)
{
    const int n = std::min(int(v.games.size()), MostGames);
    const Radar r = radar(n);
    player(page, art, "coop.you", r.you, r.wide, v.you, false);
    if (n == 0)
    {
        turning(page, {108, 122}, v.moved);
        turning(page, {372, 122}, v.moved);
    }
    for (int i = 0; i < n; i++)
    {
        const Game& g = v.games[i];
        const bool on = v.lit == QString("coop.game.%1").arg(i);
        page.piece(Around(r.games[i], r.wide), PictureKey("coop.game") << i << r.wide << g.name << g.note << g.open << on, [&](UiPainter& ui) {
            Hex h = g.open ? Someone : Nobody;
            if (r.wide == CellWide) h.thick = 4;
            if (on) { h.edge = SetOn.edge; if (g.open) h.fill = SetOn.fill; }
            cell(ui, r.games[i], r.wide, h);
            middle(ui, r.games[i] - QPoint(0, 10), r.wide * 3 / 2, g.name, g.open ? Tint::Plain : Tint::Off, Middle, true);
            plate(ui, r.games[i] + QPoint(0, 12), r.wide * 3 / 2, g.note, g.open ? Plate::Green : Plate::Grey);
        });
    }
    const bool picked = v.lit.startsWith("coop.game.") || v.lit == "coop.bar";
    const int row = v.lit.startsWith("coop.game.") ? v.lit.mid(10).toInt() : -1;
    bar(page, n ? GameBar : LinkBar, v.bar, n ? UiPainter::Left : UiPainter::Centre, {}, picked && (row < 0 || (row < n && v.games[row].open)), v.lit == "coop.bar");
    button(page, "coop.by", AddressAt, nullptr, Signs[4], "ADDRESS", v.lit == "coop.address");
}

void help(const UiCentred& page, const View& v)
{
    struct Step { const char *first, *second; };
    struct Way { const char* title; Plate plate; Step steps[3]; };
    static constexpr Way Wifi = {"WI-FI", Plate::Amber, {{"You pick", "Host a game"}, {"They pick", "Games nearby"}, {"They join", "your game"}}},
                         Online = {"ONLINE", Plate::Blue, {{"You pick", "Create a room"}, {"Send them", "the code"}, {"They pick", "Join a room"}}},
                         Address = {"ADDRESS", Plate::Pink, {{"You pick", "Host a game"}, {"Send them", "your address"}, {"They pick", "By address"}}};
    constexpr QRect All = At(40, 56, 372, 150);
    page.piece(All, PictureKey("coop.steps") << v.relay, [&](UiPainter& ui) {
        int y = 90;
        for (const Way* w : {&Wifi, v.relay ? &Online : &Address})
        {
            plate(ui, {70, y}, 60, w->title, w->plate, Middle);
            for (int k = 0; k < 3; k++)
            {
                const QPoint at(172 + 92 * k, y);
                cell(ui, at, CellWide, Set);
                middle(ui, at - QPoint(0, 17), 30, QString::number(k + 1), Tint::Cue, Middle);
                middle(ui, at, 72, w->steps[k].first, Tint::Plain, Small);
                middle(ui, at + QPoint(0, 11), 66, w->steps[k].second, Tint::Plain, Small);
                if (k > 0) ui.fill(QRect(at.x() * Dot - 196, y * Dot - 8, 24, 16), Icon);
            }
            y += 80;
        }
    });
}

void corners(const UiCentred& page, const View& v)
{
    page.piece(At(36, 23, 33, 33), PictureKey("coop.clock") << v.clock, [&](UiPainter& ui) {
        disc(ui, {52, 39}, 16.4, Disc);
        middle(ui, {52, 39}, 33, v.clock, Tint::Cue, Middle);
    });
    page.piece(At(411, 23, 33, 33), PictureKey("coop.signal") << v.here << v.of << v.strength, [&](UiPainter& ui) {
        disc(ui, {427, 39}, 16.4, Disc);
        if (v.here > 0)
        {
            ui.fill(QRect(1672, 112, 76, 52), SignalBack);
            for (int k = 0; k < 4; k++) ui.fill(QRect(1680 + 16 * k, 148 - 10 * k, 12, 10 + 10 * k), k < v.strength ? SignalOn : SignalOff);
        }
        else ui.part(QPoint(1678, 108), Dot, "coop.signal");
        middle(ui, {427, 48}, 30, v.here > 0 ? QString("%1/%2").arg(v.here).arg(v.of) : QString("OFF"), Tint::Cue, Small);
    });
}

// Over the page: what to type, or on the ways what went wrong, in as many lines as it takes
void caption(const UiCentred& page, const RomArt& art, const View& v)
{
    if (v.caption.isEmpty()) return;
    const bool narrow = v.page == Page::Ways;
    const QRect r = narrow ? At(142, 46, 196, 44) : At(72, 36, 336, 11);
    page.piece(r, PictureKey("coop.caption") << narrow << v.caption << v.warns, [&](UiPainter& ui) {
        const int high = UiText::High(Small);
        const QStringList lines = narrow ? UiText::Wrap(art, v.caption, r.width(), Small) : QStringList{v.caption};
        const int most = std::min(int(lines.size()), r.height() / high);
        int y = r.y() + (r.height() - most * high) / 2;
        for (int i = 0; i < most; i++, y += high)
            ui.text(QRect(r.x(), y, r.width(), high), UiLine{{lines[i], Of(v.warns ? Tint::Warn : Tint::Cue), true}}, Small, UiPainter::Centre);
    });
}
}

std::vector<Spot> Spots(const View& v)
{
    std::vector<Spot> out;
    const auto add = [&](const QString& name, const QRect& r) { out.push_back({name, r}); };
    const auto cellAt = [&](const QString& name, QPoint at) { add(name, Round(at.x(), at.y(), 30, 33)); };
    const auto buttonAt = [&](const QString& name, QPoint at) { add(name, At(at.x() - 13, at.y() - 11, 26, 28)); };
    if (v.page == Page::Ways)
        for (const WayPlace& w : Ways)
        {
            const QPoint at = v.relay ? w.at : w.alone;
            if (!at.isNull()) add(w.name, Round(at.x(), at.y(), 40, 35));
        }
    else if (v.page == Page::Room)
    {
        for (int i = 0; i < int(v.settings.size()); i++)
            if (!v.settings[i].name.isEmpty()) cellAt(v.settings[i].name, SettingAt(i));
        for (int i = 0; i < int(v.copies.size()); i++)   // (taller than their rows: a finger's)
            if (!v.copies[i].name.isEmpty()) add(v.copies[i].name, QRect(640, 268 + 84 * i, 640, 84));
    }
    else if (v.page == Page::Asked)
    {
        cellAt("coop.accept", Accept);
        cellAt("coop.decline", Decline);
    }
    else if (v.page == Page::Code || v.page == Page::Address)
    {
        const bool code = v.page == Page::Code;
        const char* const all = code ? CodeKeys : AddressKeys;
        for (int i = 0; all[i]; i++)
        {
            const QPoint at = code ? CodeKeyAt(i) : NumberAt(i);
            add("coop.key." + QString(QChar(all[i])), code ? Round(at.x(), at.y(), 17, 15) : Round(at.x(), at.y(), 22, 19));
        }
        cellAt("coop.go", code ? CodeGo : AddressGo);
        cellAt("coop.delete", code ? CodeDelete : AddressDelete);
        if (!code) cellAt("coop.paste", AddressPaste);
    }
    else if (v.page == Page::Games)
    {
        const int n = std::min(int(v.games.size()), MostGames);
        const Radar r = radar(n);
        for (int i = 0; i < n; i++) add(QString("coop.game.%1").arg(i), Round(r.games[i].x(), r.games[i].y(), r.wide * 4 / 5, r.wide * 4 / 5));
        buttonAt("coop.address", AddressAt);
        if (n) add("coop.bar", At(GameBar.x(), GameBar.y(), GameBar.width(), GameBar.height()));
    }
    buttonAt("coop.power", PowerAt);
    if (!v.close.isEmpty()) buttonAt("coop.close", CloseAt);
    buttonAt("coop.help", HelpAt);
    return out;
}

void Paint(UiPage& whole, const RomArt& art, const View& v, const UiPrompts& tips)
{
    whole.back(UiColours::Shade);
    const UiCentred page(whole);
    page.touch("coop.page", Device);
    page.piece(Device, PictureKey("coop.device"), [&](UiPainter& ui) {
        ui.picture(Device.topLeft(), Dot, casing({420, 236}, 22, {209.5, 117.5}));
        ui.part(QPoint(848, 92), Dot, "coop.logo", {{"link", Light}, {"link_mid", Mid}, {"link_dark", Deep}});
    });
    corners(page, v);
    caption(page, art, v);
    if (v.page == Page::Ways) ways(page, v);
    else if (v.page == Page::Link) link(page, art, v);
    else if (v.page == Page::Room || v.page == Page::Asked) room(page, art, v);
    else if (v.page == Page::Code || v.page == Page::Address) keys(page, v);
    else if (v.page == Page::Games) games(page, art, v);
    else help(page, v);
    button(page, "coop.help", HelpAt, "coop.help", {}, "HELP", v.lit == "coop.help");
    button(page, "coop.power", PowerAt, "coop.power", {}, v.power, v.lit == "coop.power");
    if (!v.close.isEmpty()) button(page, "coop.close", CloseAt, nullptr, Cross, v.close, v.lit == "coop.close");
    for (const Spot& s : Spots(v))
        if (v.addresses || !s.name.startsWith("coop.copy.")) page.touch(s.name, s.at);   // (the cursor finds them while the bar says something else; a finger doesn't)
    // (a phone's page is the device alone: what B does stands on the buttons too)
    if (!tips.empty() && !whole.onPhone()) page.piece(Tips, PictureKey("coop.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips, UiPainter::Centre, true); });
}

void PaintWait(UiPage& whole, const RomArt& art, const Wait& w)
{
    const UiCentred page(whole);
    page.piece(SmallDevice, PictureKey("coop.wait"), [&](UiPainter& ui) { ui.picture(SmallDevice.topLeft(), Dot, casing({270, 132}, 14, {135.5, 44.5})); });
    player(page, art, "coop.wait.you", {160, 110}, CellWide, w.you, false);
    player(page, art, "coop.wait.other", {320, 110}, CellWide, w.other, false);
    turning(page, {240, 110}, w.moved);
    bar(page, WaitBar, {{w.line, Tint::Plain, true}, {{{"The battle starts when you’re both in.", Tint::Soft}}}}, UiPainter::Centre);
}
}
