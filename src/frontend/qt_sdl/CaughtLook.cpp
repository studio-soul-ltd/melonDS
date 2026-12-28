#include "CaughtLook.h"

#include <algorithm>
#include <cmath>

#include <QTransform>

#include "CardParts.h"

// What only this page has: the game's red registration page
namespace CaughtColours
{
constexpr QRgb Red = 0xFFBA2010, RedLine = 0xFF821808;
struct Header { QRgb ground, light, dark, edge; };
constexpr Header New = {0xFF383028, 0xFFEBC320, 0xFFA28A20, 0xFF794910}, Known = {0xFF282828, 0xFF717171, 0xFF495149, 0xFF101010};
constexpr QRgb BandRim = 0xFF302820, BandEdge = 0xFF494949, BandMark = 0xFF717171, Band = 0xFF929292;
constexpr QRgb Tab = 0xFF181818, TabEnd = 0xFF302820, Stripe = 0xFFFBEB18, StripeEnd = 0xFF9A8218;
constexpr QRgb PlateRim = 0xFFAAAAAA, Plate = 0xFFEBEBEB, PlateDim = 0xFFDBDBDB, Words = 0xFF383838, Foot = 0xFF000000;
// The command bar, from its top row on
constexpr QRgb Bar[] = {0xFF000000, 0xFF616161, 0xFF595959, 0xFF515151, 0xFF494949, 0xFF414141, 0xFF383838,
                        0xFF303030, 0xFF282828, 0xFF202020, 0xFF181818, 0xFF101010, 0xFF101010, 0xFF080808};
constexpr UiInk Card = UiInks::Soft, White = UiInks::Plate, Picked = {0xFFFBFBFB, 0xFF102840},
                Male = {0xFF3080E0, 0xFFA8C0E0}, Female = {0xFFE04070, 0xFFE8B0C0}, Affix = {0xFF2060D0, 0xFFA8BCE0};
// A rarity's word on paper
constexpr UiInk Rarity[] = {Card, {0xFF209040, 0xFFA8D0B0}, Affix, {0xFFD03050, 0xFFF0B0BC}, {0xFFB07000, 0xFFE8D0A0}};
}

namespace CaughtLook
{
namespace
{
namespace Colours = CaughtColours;

// Everything here is laid out in the game's pixels, `Dot` of the grid's each
constexpr int Dot = 4;
constexpr UiType Type = UiType::Large;
constexpr int Line = 15, WordsLine = 16, CloseLine = 14;    // a line's rows, and the step between two of the words'
constexpr int HeaderHigh = 24, BandHigh = 101, TabHigh = 6, CardWide = 196;
constexpr int ComputerRows = 270, LowRows = UiPage::Low / Dot;

constexpr QRect Grid(int x, int y, int w, int h) { return QRect(x * Dot, y * Dot, w * Dot, h * Dot); }
constexpr QRect Grid(const QRect& r) { return Grid(r.x(), r.y(), r.width(), r.height()); }
constexpr int Mod(int a, int n) { return (a % n + n) % n; }

// Where everything stands. The approved page has 270 rows; a phone's clear area has fewer: the card's rows and the
// words stand closer there and the buttons are high enough for a finger
struct Places
{
    int left, card, cut;
    int button[3][2];                 // x, width
    int top, head, band, plate, plateHigh;   // top: the page's first row; plate: the card's top, its tab included
    int number, kind, types, size, rarity, affix;   // from there down
    int foot;                         // the small plate
    int strip, bar, buttons, buttonsHigh;
    int words;                        // the first of them, from the strip's tab down
};

Places PlacesOn(const UiPage& page)
{
    // (a window taller than 16:9: the heading at its top, the words and the buttons at its foot, the card between)
    const int rows = page.all().height() / Dot, more = std::max(0, rows - ComputerRows), middle = more / 2;
    const int top = int(std::ceil(page.all().y() / qreal(Dot)));
    if (!page.onPhone())
        return {12, 268, 7, {{12, 256}, {276, 86}, {370, 94}}, top, top + 6, top + 32 + middle, top + 28 + middle, 122, 10, 28, 46, 67, 85, 103, 42,
                top + 160 + more, top + 232 + more, top + 237 + more, 27, 11};
    const int e = std::clamp(rows - LowRows, 0, ComputerRows - LowRows), bar = 182 + e * 3 / 4 + more;
    return {2, 282, 9, {{0, 290}, {300, 94}, {404, 76}}, top, top + 4, top + 27 + e / 12 + middle, top + 12 + e / 4 + middle, 113, 9, 25, 41, 60, 77, 94, 36,
            top + 130 + e / 2 + more, top + bar, top + bar + 2, rows - 2 - bar - 2, 6};
}

// ---- the ground, pixel for pixel after the game's -------------------------------------------------

QRgb GridAt(int x, int y) { return Mod(x, 8) == 6 || Mod(y, 8) == 0 ? Colours::RedLine : Colours::Red; }

// The band with the page's heading. x: from the window's left edge on; end: where its right end leans, `EndAt` in the game
constexpr int EndAt = 230;
QRgb HeaderAt(int x, int y, int end, const Colours::Header& tone)
{
    const int row = Mod(y, 2), k = (y - row) / 2;
    if (y <= 20)   // the three slanted marks
        for (int at = (row ? 4 : 5) - k, i = 0; i < 3; i++, at += 6)
            if (x >= at && x < at + 3) return (row ? x == at : x == at + 2) ? tone.dark : tone.light;
    const int sx = EndAt + x - end;
    if (y < 2) return tone.ground;
    if (y == 2) return sx < 242 ? tone.ground : tone.light;
    if (y == 22) return sx < 234 ? tone.light : sx < 236 ? tone.edge : GridAt(x, y);
    if (y == 23) return sx < 235 ? tone.edge : GridAt(x, y);
    const int in = sx - (row ? 242 : 243) + k;
    if (in < 0) return tone.ground;
    if (row) return in == 0 || in == 2 ? tone.dark : in == 1 ? tone.light : in == 3 || y == 3 ? tone.edge : GridAt(x, y);
    return in < 2 ? tone.light : in < 4 ? tone.edge : GridAt(x, y);
}

// The grey band the Pokemon stands on, as the game has it: rows 8 to 88 of its picture. Clear where the red shows
constexpr QRgb Clear = 0;
QRgb BandTop(int x, int row)
{
    if (row == 8) return x < 70 ? Colours::BandRim : x == 70 ? Colours::RedLine : Clear;
    if (row == 18) return x < 74 ? Colours::Band : Colours::BandRim;
    if (row == 9) return x < 69 ? Colours::Band : x == 69 ? Colours::BandEdge : x == 70 ? Colours::BandRim : x == 71 ? Colours::RedLine : Clear;
    const int odd = row % 2, k = (row - 10) / 2, in = x - 65 - k;   // in: along the slant
    if (in == 1 || in == 2) return Colours::BandEdge;
    if (odd ? in == 3 && row != 17 : in == 0 && k > 0) return Colours::BandMark;
    if (odd && in == 5) return Colours::BandEdge;
    const int rim = odd ? 6 : 5;
    return in < rim ? Colours::Band : in == rim ? Colours::BandRim : in == rim + 1 ? Colours::RedLine : Clear;
}

QRgb BandFoot(int x, int row)
{
    if (row == 88) return Colours::RedLine;
    if (row == 87) return x < 26 ? Clear : Colours::BandRim;
    if (row == 77) return x < 22 ? Colours::BandRim : Colours::Band;
    const int odd = row % 2, in = x - 21 - (row - 78) / 2;
    if (in < odd) return row == 78 || (row == 79 && in == 0) ? Colours::RedLine : Clear;
    if (in == odd) return Colours::BandRim;
    if (!odd && in == 1) return Colours::BandEdge;
    if (odd ? in == 6 && row != 85 : in == 3 && row > 78 && row != 86) return Colours::BandMark;
    return (in == 4 || in == 5) && row != 86 ? Colours::BandEdge : Colours::Band;
}

// x: from the window's left edge on; card: where the card begins there; i: a row of the page's 101
QRgb BandAt(int x, int i, int card)
{
    const int row = 8 + (i < 40 ? i : i < 60 ? 40 : i - 20), end = card - 60;
    // the left end, its middle again and again, the slanted corner, and on
    const int sx = x < 32 ? x : x < end ? 32 + (x - 32) % 8 : x < end + 14 ? 64 + x - end : 80 + (x - end - 8) % 8;
    if (row <= 18) return BandTop(sx, row);
    if (row >= 77) return BandFoot(sx, row);
    const bool eighth = sx % 8 == 2, fourth = sx % 4 == 2;
    const bool ruler = row == 20 || row == 23 || row == 72 || row == 75 ? eighth : row == 21 || row == 74 ? fourth : (row == 22 || row == 73) && fourth && sx >= 6;
    const bool side = row >= 13 && row <= 73 && (row - 13) % 3 == 0 && ((row - 16) % 9 == 0 ? sx >= 1 && sx <= 4 : sx == 2 || sx == 3);
    return ruler || side ? Colours::BandMark : Colours::Band;
}

// `at` in the game's pixels, a colour each
template <typename F> void Pixels(UiPainter& ui, const QRect& at, const F& colour)
{
    QImage out(at.size(), QImage::Format_RGB32);
    for (int y = 0; y < at.height(); y++)
    {
        QRgb* to = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < at.width(); x++) to[x] = colour(at.x() + x, at.y() + y);
    }
    ui.picture(Grid(at).topLeft(), Dot, out);
}

// ---- the plates -----------------------------------------------------------------------------------

// The black tab over a plate and over the words: its yellow stripes end where it leans
void PaintTab(UiPainter& ui, int x, int y, int wide, int stripes)
{
    for (int k = 0; k < TabHigh; k++)
    {
        ui.fill(Grid(x, y + k, wide + k, 1), Colours::Tab);
        ui.fill(Grid(x + wide + k, y + k, 1, 1), Colours::TabEnd);
        if (k < 1 || k > 4) continue;
        for (int s = 0; s < stripes; s++)
        {
            const int at = x + wide - 3 - 3 * (stripes - s) + k;
            ui.fill(Grid(at, y + k, 2, 1), Colours::Stripe);
            ui.fill(Grid(at + 2, y + k, 1, 1), Colours::StripeEnd);
        }
    }
}

void PaintPlate(UiPainter& ui, const QRect& r, int tab, int stripes)
{
    PaintTab(ui, r.x(), r.y(), tab, stripes);
    const QRect body = Grid(r.adjusted(0, TabHigh, 0, 0));
    ui.fill(body, Colours::Tab);
    ui.fill(CardParts::Inset(body, 1, Dot), Colours::PlateRim);
    ui.fill(CardParts::Inset(body, 2, Dot), Colours::Plate);
}

void PaintDots(UiPainter& ui, const QRect& r)
{
    for (int y = 1; y < r.height(); y += 4)
        for (int x = 1; x < r.width(); x += 4) ui.fill(Grid(QRect(r.x() + x, r.y() + y, 3, 3) & r), Colours::PlateDim);
}

// The card, the small plate with its footprint and the ball's sign
void PaintCard(UiPainter& ui, const View& v, const Places& at)
{
    const int x = at.card, y = at.plate, left = x + 10, right = x + CardWide - 7;
    PaintPlate(ui, QRect(x, y, CardWide, at.plateHigh), 40, 4);
    ui.fill(Grid(x + 2, y + at.number - 2, CardWide - 4, 18), Colours::PlateDim);
    PaintDots(ui, QRect(x + 2, y + at.types - 3, CardWide - 4, 21));
    for (int row : {at.size, at.rarity, at.affix})
        for (int k = 0; k < 4; k++)
        {
            const int in = k == 0 || k == 3 ? 7 : 6;
            ui.fill(Grid(x + in, y + row + 5 + k, CardWide - 2 * in, 1), Colours::PlateDim);
        }
    const QRect small(x - 34, y + at.foot, 41, 37);
    PaintPlate(ui, small, 16, 2);
    PaintDots(ui, QRect(small.x() + 2, small.y() + 8, 37, 27));
    if (!v.foot.isNull()) ui.icon(Grid(small.x(), small.y() + TabHigh, small.width(), small.height() - TabHigh).center(), Dot, v.foot);
    ui.part(Grid(x - 27, at.band + 3, 1, 1).topLeft(), Dot, "dex.sign");

    const auto row = [&](int from, int down) { return Grid(from, y + down, right - from, Line); };
    ui.text(row(left - 3, at.number), v.number, Colours::Card, Type);
    UiLine name = {{v.name, Colours::Card}};
    if (v.gender < 2) name.push_back({v.gender == 0 ? "♂" : "♀", v.gender == 0 ? Colours::Male : Colours::Female});
    ui.text(row(left + 34, at.number), name, Type);
    ui.text(row(left, at.number), v.level, Colours::Card, Type, UiPainter::Right);
    ui.text(Grid(x + 4, y + at.kind, CardWide - 8, Line), v.kind, Colours::Card, Type, UiPainter::Centre);
    constexpr int TypeWide = 32, TypeGap = 3;
    int across = x + (CardWide - int(v.types.size()) * (TypeWide + TypeGap) + TypeGap) / 2;
    for (const QImage& type : v.types)
    {
        ui.picture(Grid(across, y + at.types, 1, 1).topLeft(), Dot, type);
        across += TypeWide + TypeGap;
    }
    ui.text(row(left + 2, at.size), "HT", Colours::Card, Type);
    ui.text(row(left + 26, at.size), v.tall, Colours::Card, Type);
    ui.text(row(left + 88, at.size), "WT", Colours::Card, Type);
    ui.text(row(left, at.size), v.heavy, Colours::Card, Type, UiPainter::Right);
    if (v.rarity < 0) return;
    ui.text(row(left + 2, at.rarity), "RARITY", Colours::Card, Type);
    const int word = ui.text(row(left, at.rarity), v.rarityWord, Colours::Rarity[std::clamp(v.rarity, 0, 4)], Type, UiPainter::Right);
    ui.rarity(row(left, at.rarity).adjusted(0, 0, -word, 0), v.rarity, QString(), UiPainter::Right);
    ui.text(row(left + 2, at.affix), "AFFIX", Colours::Card, Type);
    ui.text(row(left + 46, at.affix), v.affix, v.anyAffix ? Colours::Affix : Colours::Card, Type, UiPainter::Right);
}

// ---- the Pokemon ----------------------------------------------------------------------------------

// Turned to the card, `light` of its colours out of the black
QImage Turned(const QImage& figure, int light)
{
    QImage out = figure.transformed(QTransform::fromScale(-1, 1)).convertToFormat(QImage::Format_ARGB32);
    if (light >= View::LightMost) return out;
    for (int y = 0; y < out.height(); y++)
    {
        QRgb* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); x++)
            row[x] = qRgba(qRed(row[x]) * light / View::LightMost, qGreen(row[x]) * light / View::LightMost, qBlue(row[x]) * light / View::LightMost, qAlpha(row[x]));
    }
    return out;
}

void PaintFigure(UiPage& page, const View& v, const Places& at)
{
    if (v.figure.isNull()) return;
    constexpr int UnderHeader = 2, OverWords = 2;
    const int under = at.top + HeaderHigh + UnderHeader, over = at.strip - OverWords, free = over - under, across = at.card - 34 - at.left;
    const int scale = v.room.height() > free || v.room.width() > across ? Dot - 1 : Dot;
    const int high = (v.room.height() * scale + Dot - 1) / Dot;
    const int foot = std::min(std::max(at.plate + 84, under + high), over);
    const QPoint feet(at.left * Dot + across * Dot / 2, foot * Dot);
    const auto placed = [&](const QRect& r) { return QRect(feet.x() - (r.x() + r.width()) * scale, feet.y() + r.y() * scale - std::max(0, r.y() + r.height()) * scale, r.width() * scale, r.height() * scale); };
    const QRect r = placed(QRect(v.at, v.figure.size()));
    PictureKey key(Figure);
    key << v.figure.cacheKey() << v.light << scale;
    page.piece(r, key, [&](UiPainter& ui) { ui.picture(r.topLeft(), scale, Turned(v.figure, v.light)); });
    page.moves(placed(v.room));
}

// ---- the words and the buttons --------------------------------------------------------------------

void PaintWords(UiPage& page, const View& v, const Places& at)
{
    constexpr int TabWide = 50, WordsWide = PixelCanvas::Wide / Dot - 12;
    const int from = at.strip + at.words, high = at.bar - 4 - from;
    const QRect box = Grid(at.left + 6, from, WordsWide - at.left, high);
    page.piece(box, PictureKey(Words) << v.words << v.goes, [&](UiPainter& ui) {
        QStringList lines = ui.lines(v.words, box.width(), Type);
        const int entry = int(lines.size());
        if (!v.goes.isEmpty()) lines += ui.lines(v.goes, box.width(), Type);
        const int count = int(lines.size()), step = page.onPhone() || count > 3 ? CloseLine : WordsLine;
        if (count * step > high) RomArt::Mistake(QString("\"%1\" and where it goes don't fit into %2 rows").arg(v.words).arg(high));
        const int spare = std::max(0, high - 5 - count * step), first = from + (page.onPhone() ? spare / 3 : spare / 2);
        for (int i = 0; i < count; i++)
            ui.text(Grid(at.left + 6, first + i * step, WordsWide - at.left, Line), UiLine{{lines[i], i < entry ? Colours::White : UiInks::Gold, true}}, Type);
    });
    page.touch(Words, box);
    const int left = page.onPhone() ? at.left - 8 : 0;
    const int edge = page.all().x() / Dot;
    const QRect tab = Grid(edge, at.strip, left + TabWide + TabHigh - edge + 1, TabHigh);
    page.piece(tab, PictureKey("caught.tab") << edge, [&](UiPainter& ui) {
        PaintTab(ui, left, at.strip, TabWide, 4);
        ui.fill(Grid(edge, at.strip, left - edge, TabHigh), Colours::Tab);
    });
}

void PaintButtons(UiPage& page, const View& v, const Places& at, bool rosa)
{
    const QString* labels[] = {&v.nickname, &v.details, &v.done};
    for (int i = 0; i < 3; i++)
    {
        const QRect r = Grid(at.button[i][0], at.buttons, at.button[i][1], at.buttonsHigh);
        const bool picked = !v.waits && i == v.picked;
        page.piece(r, PictureKey(Buttons[i]) << *labels[i] << picked << v.waits, [&](UiPainter& ui) {
            const UiState state = v.waits ? UiState::Locked : picked ? UiState::Picked : UiState::Plain;
            CardParts::PointedPlate(ui, r, Dot, at.cut, picked || v.waits ? UiColours::OctagonOf(state, rosa) : CardParts::Grey);
            ui.text(QRect(r.x(), r.y() + (r.height() - Line * Dot) / 2, r.width(), Line * Dot), *labels[i], picked ? Colours::Picked : UiInks::On(state), Type, UiPainter::Centre);
        });
        if (picked && !page.onPhone()) CardParts::Cursor(page, "caught.cursor", r, Dot, rosa);
        if (!v.waits) page.touch(Buttons[i], r);
    }
}
}

void Paint(UiPage& page, const QRectF& window, const View& v, bool rosa)
{
    const Places at = PlacesOn(page);
    // the window in the game's pixels: more than the page on a phone
    const QPointF origin = page.toWindow(QRect(0, 0, 1, 1)).topLeft();
    const QRectF seen = QRectF((window.topLeft() - origin) / page.unit(), window.size() / page.unit()).united(page.all());
    const int left = int(std::floor(seen.left() / Dot)), right = int(std::ceil(seen.right() / Dot));
    const int top = int(std::floor(seen.top() / Dot)), bottom = int(std::ceil(seen.bottom() / Dot));

    const QRect header(left, top, right - left, at.top + HeaderHigh - top);
    page.piece(Grid(header), PictureKey("caught.header") << v.head << v.lit, [&](UiPainter& ui) {
        const Colours::Header& tone = v.lit ? Colours::New : Colours::Known;
        Pixels(ui, header, [&](int x, int y) { return HeaderAt(x - left, y - at.top, at.card - 26 - left, tone); });
        ui.text(Grid(at.left, at.head, at.card - 20 - at.left, Line), UiLine{{v.head, Colours::White}}, Type, UiPainter::Centre);
    });
    const QRect ground(left, at.top + HeaderHigh, right - left, at.strip + TabHigh - at.top - HeaderHigh);
    page.piece(Grid(ground), PictureKey("caught.ground"), [&](UiPainter& ui) {
        Pixels(ui, ground, [&](int x, int y) {
            const int row = y - at.band;
            const QRgb band = row >= 0 && row < BandHigh ? BandAt(x - left, row, at.card - left) : Clear;
            return band ? band : GridAt(x - left, y - at.top);
        });
    });

    page.band((at.strip + TabHigh) * Dot, (at.bar - at.strip - TabHigh - 3) * Dot, Colours::Tab);
    page.band((at.strip + TabHigh + 1) * Dot, (at.bar - at.strip - TabHigh - 5) * Dot, Colours::Words);
    const QRect gap(left, at.bar - 3, right - left, 3);
    page.piece(Grid(gap), PictureKey("caught.gap"), [&](UiPainter& ui) { Pixels(ui, gap, [&](int x, int y) { return GridAt(x - left, y - at.top); }); });
    // (each to the window's end: no seam between two)
    for (int i = 0, rows = bottom - at.bar; i < int(std::size(Colours::Bar)); i++)
    {
        const int down = i * std::max(24, rows) / 24;
        page.band((at.bar + down) * Dot, (rows - down) * Dot, Colours::Bar[i]);
    }
    page.band(bottom * Dot, Dot, UiColours::Black);

    PaintFigure(page, v, at);
    const QRect card = Grid(at.card - 34, std::min(at.plate, at.band + 3), CardWide + 34, at.plateHigh + std::max(0, at.plate - at.band - 3));
    PictureKey key(Card);
    key << v.number << v.name << v.kind << v.gender << v.level << v.tall << v.heavy << v.rarity << v.rarityWord << v.affix << v.anyAffix << v.foot.cacheKey();
    for (const QImage& type : v.types) key << type.cacheKey();
    page.piece(card, key, [&](UiPainter& ui) { PaintCard(ui, v, at); });
    page.touch(Card, Grid(at.card, at.plate, CardWide, at.plateHigh));
    PaintWords(page, v, at);
    PaintButtons(page, v, at, rosa);
}
}
