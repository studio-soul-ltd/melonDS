#include "MonShapes.h"

#include <algorithm>
#include <cmath>

// What only a Pokemon's own pages have
namespace MonColours
{
constexpr QRgb BeamEdge = 0x38C8D2FF, BeamIn = 0x17C8D2FF, BeamThin = 0x12C8D2FF;   // light on the dark page
constexpr int Shadow = 97;                     // how dark, of 255
constexpr QRgb PlateStep = 0xFF2C3449;         // the plate's edge over its step
constexpr UiInk OnGrey = {0xFFFBFBFB, 0xFF4D5561};
constexpr QRgb PointLight = 0xFFAEB6BE, PointDark = 0xFF828A92, SheetTop = 0xFFB6BEC7;
struct EvTones { QRgb frame, empty, light, dark, onceLight, onceDark, mark; };
constexpr EvTones Ev = {0xFF303030, 0xFF686870, 0xFFFBE341, 0xFFD8A810, 0xFFC8B478, 0xFFA89050, 0xFFE02828};
const RomArt::Tones HpLogo = {{"edge", 0xFF202020}, {"letter", 0xFFF8D038}, {"soft", 0xFFC8A030}, {"shade", 0xFFA07818}};
}
using namespace MonColours;

namespace
{
constexpr int Dot = 2;                         // these pages' pixel

QRect dots(const QRect& r, int column, int row, int n) { return QRect(r.x() + column * Dot, r.y() + row * Dot, n * Dot, Dot); }

// The outline of `img`, leaning to the left the higher it is
QImage Leaning(const QImage& img)
{
    const auto lean = [&](int row) { return qRound(0.35 * (img.height() - 1 - row)); };
    const int most = lean(0);
    QImage shadow(img.width() + most, img.height(), QImage::Format_ARGB32_Premultiplied);
    shadow.fill(0);
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
            if (qAlpha(img.pixel(x, y)) > 127) shadow.setPixel(x + most - lean(y), y, qRgba(0, 0, 0, Shadow));
    return shadow;
}
}

void MonFigure::add(PictureKey& key) const
{
    key << picture.cacheKey() << at.x() << at.y() << room.x() << room.y() << room.width() << room.height() << wide << high << hop;
}

void MonPlate::add(PictureKey& key) const { key << ball.cacheKey() << name << gender << shiny << before << species << behind << level << rarity; }

void MonShapes::Beams(UiPainter& ui, QPoint by, int foot)
{
    const QRect Box = Units(22, 22, 600, 497).translated(by);
    struct Beam { int from, wide; QRgb edge, inside; };
    for (const Beam& b : {Beam{-60, 84, BeamEdge, BeamIn}, Beam{40, 22, 0, BeamThin}})
        for (int row = 0; row < std::min(Box.height(), foot - Box.y()) / Dot; row++)
        {
            const int from = std::max(0, b.from + row), to = std::min(Box.width() / Dot, b.from + row + b.wide);
            if (from >= to) continue;
            if (b.edge) ui.fill(dots(Box, from, row, to - from), b.edge);
            const int in = b.edge ? 1 : 0;
            if (to - from > 2 * in) ui.fill(dots(Box, from + in, row, to - from - 2 * in), b.inside);
        }
}

void MonShapes::Figure(UiPainter& ui, const MonFigure& f)
{
    constexpr int Middle = 340, Ground = 422, Wide = 524, High = 280, Biggest = 6;
    if (f.picture.isNull() || f.room.isEmpty()) return;
    const int scale = std::clamp(std::min(Wide / f.room.width(), High / f.room.height()), 1, Biggest);
    const bool turns = f.wide != 1 || f.high != 1;
    const QImage img = turns ? f.picture.scaled(std::max(1, qRound(f.picture.width() * f.wide)), std::max(1, qRound(f.picture.height() * f.high)), Qt::IgnoreAspectRatio, Qt::FastTransformation) : f.picture;
    const int middle = f.room.x() + f.room.width() / 2, foot = f.room.y() + f.room.height();
    const int left = Middle + qRound((f.at.x() - middle) * f.wide) * scale;
    const int under = std::min(Ground, Ground + (f.at.y() + f.picture.height() - foot) * scale), top = under - img.height() * scale;
    const QImage shadow = Leaning(img);
    ui.picture(QPoint(left - 20 - (shadow.width() - img.width()) * scale, top - 16), scale, shadow);
    // (no further up than the page's title)
    ui.picture(QPoint(left, std::max(FigureAt.y(), top - f.hop * scale)), scale, img);
}

void MonShapes::PlateShape(UiPainter& ui, const QRect& r)
{
    // its left end steps in, a column a row, where the name's line ends
    constexpr int Step = 30, Tab = 6, In = Tab - 1;
    const int wide = r.width() / Dot, high = r.height() / Dot;
    const auto edge = [&](int row) { return row < Step ? 0 : std::min(row - Step + 1, In); };
    for (int layer = 0; layer < 3; layer++)
        for (int row = layer; row < high - layer; row++) ui.fill(dots(r, edge(row) + layer, row, wide - layer - edge(row) - layer), UiColours::Frame[layer]);
    ui.fill(QRect(r.x(), r.y(), Dot, Step * Dot), PlateStep);
    ui.fill(r.adjusted((Tab + 2) * Dot, 3 * Dot, -3 * Dot, -3 * Dot), UiGround::Paper());
}

void MonShapes::Plate(UiPainter& ui, const MonPlate& m)
{
    PlateShape(ui, PlateAt);
    ui.icon(QPoint(112, 474), 2, m.ball);
    const QString sign = m.gender == 0 ? "♂" : m.gender == 1 ? "♀" : "";
    QRect end = Units(200, 229, 94, 15);
    if (!sign.isEmpty()) end.setWidth(end.width() - ui.text(end, sign, m.gender == 1 ? UiInks::Red : UiInks::Name, UiType::Note, UiPainter::Right) - 12);
    if (m.shiny) end.setWidth(end.width() - ui.text(end, "★ Shiny", UiInks::Red, UiType::Note, UiPainter::Right) - 12);
    ui.text(QRect(138, 450, end.x() + end.width() - 138, 44), UiLine{{m.name, UiInks::Ink, true}});
    ui.fill(Units(47, 251, 251, 1), UiColours::PaperLight);
    ui.fill(Units(47, 271, 251, 1), UiColours::PaperLight);
    UiLine full;
    if (!m.before.isEmpty()) full.push_back({m.before + " ", UiInks::Name});
    full.push_back({m.species, UiInks::Soft});
    if (!m.behind.isEmpty()) full.push_back({" " + m.behind, UiInks::Red});
    Fitting(ui, Units(50, 254, 246, 15), full);
    ui.text(Units(50, 274, 80, 15), QString("Lv. %1").arg(m.level), UiInks::Soft, UiType::Note);
    ui.band(Units(150, 271, 148, 20));
    if (m.rarity >= 0) ui.rarity(Units(170, 274, 120, 15), m.rarity, RarityWord(m.rarity), UiPainter::Right, UiInks::RarityOn::Band, UiType::Note);
}

int MonShapes::BlockUnder(UiPainter& ui, QPoint at, const Block& b, int step, int least)
{
    // the label on grey, pointed at its left and into a light ">"; the name on paper, a short point at its end
    constexpr int High = 17, Label = 92, Point = 4;
    const QRect head(at, QSize(BlockWide, High * Dot));
    const int wide = BlockWide / Dot;
    for (int row = 0; row < High; row++)
    {
        const int in = std::abs(row - High / 2) / 2, out = std::min(row, High - 1 - row) / 2;
        ui.fill(dots(head, in, row, Label - 2 * in), UiColours::Frame[1]);
        ui.fill(dots(head, Label - in, row, 1), PointLight);
        ui.fill(dots(head, Label + 1 - in, row, 1), PointDark);
        ui.fill(dots(head, Label + 2 - in, row, wide - Point + out - (Label + 2 - in)), UiGround::Paper().base);   // (its two points)
    }
    ui.fill(head.adjusted((Label + 2) * Dot, 0, -Point * Dot, 0), UiGround::Paper());
    ui.text(QRect(at.x() + 28, at.y() + 2, 2 * (Label - 20), Line), b.label, OnGrey, UiType::Note);
    int from = 2 * (Label + 10);
    if (!b.icon.isNull())
    {
        ui.icon(at + QPoint(216, 10), 2, b.icon);
        from = 242;
    }
    ui.text(QRect(at.x() + from, at.y() + 2, BlockWide - from - 24, Line), b.name, UiInks::Soft, UiType::Note);

    const int lines = std::max(least, int(b.lines.size())), words = Line + (lines - 1) * step;
    const QRect sheet(at.x() + 12, at.y() + (High + 1) * Dot, BlockWide - 12 - Point * Dot, words + (step >= 40 ? 22 : 10));
    ui.fill(sheet, UiGround::Paper());
    ui.fill(QRect(sheet.topLeft(), QSize(sheet.width(), Dot)), SheetTop);
    ui.fill(QRect(sheet.topLeft(), QSize(Dot, sheet.height())), PointLight);
    Lines(ui, QRect(sheet.x() + 20, sheet.y() + (sheet.height() - words) / 2 / Dot * Dot, sheet.width() - 32, words), b.lines, UiInks::Soft, step);
    return sheet.y() + sheet.height();
}

void MonShapes::RowName(UiPainter& ui, const QRect& row, const QString& name, UiInk ink, const QString& sign, bool phone)
{
    const int middle = row.y() + row.height() / 2;
    ui.fill(QRect(row.x() + 12, middle - 2, 6, 6), UiColours::Frame[2]);
    const QRect at(row.x() + 28, middle - Line / 2, 168, Line);
    const int wide = ui.text(at, name, ink, UiType::Note);
    if (!sign.isEmpty()) ui.text(phone ? QRect(at.x() + wide + 6, at.y(), 24, Line) : QRect(at.x() + wide + 6, at.y() + 4, 24, 18), sign, ink, FineOn(phone));
}

void MonShapes::RowLine(UiPainter& ui, int x, int y, int wide) { ui.fill(QRect(x, y, wide, Dot), UiColours::Divider); }

void MonShapes::EvBar(UiPainter& ui, const QRect& r, int now, int once, int may)
{
    constexpr int Most = 252, Edge = 4;
    const QRect in = r.adjusted(Edge, Edge, -Edge, -Edge);
    ui.fill(r, Ev.frame);
    ui.fill(in, Ev.empty);
    const auto part = [&](int evs) { return in.width() * std::min(evs, Most) / Most / Edge * Edge; };
    const auto fill = [&](int evs, QRgb light, QRgb dark) {
        if (evs <= 0) return;
        const int wide = std::max(Edge, part(evs)), half = in.height() / 2;   // (more than nothing always shows)
        ui.fill(QRect(in.x(), in.y(), wide, half), light);
        ui.fill(QRect(in.x(), in.y() + half, wide, in.height() - half), dark);
    };
    if (once > now) fill(once, Ev.onceLight, Ev.onceDark);
    fill(now, Ev.light, Ev.dark);
    if (may >= Most) return;
    const int x = in.x() + part(may);
    ui.fill(QRect(x, r.y() - 8, 4, r.height() + 16), Ev.mark);
    ui.fill(QRect(x - 4, r.y() - 12, 12, 4), Ev.mark);
}

void MonShapes::HpBar(UiPainter& ui, QPoint at, int wide, int now, int most)
{
    constexpr int Scale = 3, Logo = 15 * Scale;
    ui.at(Scale).bar(QRect(at.x() + Logo, at.y() + 9, (wide - Logo) / Scale * Scale, 12), now, most, UiColours::Hp(now, most));
    ui.part(at, Scale, "hp.logo", HpLogo);
}

void MonShapes::Fitting(UiPainter& ui, const QRect& r, const UiLine& line, UiPainter::Align align)
{
    QString words;
    for (const UiRun& run : line) words += run.words;
    ui.text(r, line, ui.width(words, UiType::Note) <= r.width() ? UiType::Note : Fine, align);
}

void MonShapes::Lines(UiPainter& ui, const QRect& r, QStringList lines, UiInk ink, int step, UiType type)
{
    const int high = UiText::High(type), room = std::max(1, (r.height() - high) / step + 1);
    if (lines.size() > room)
    {
        lines = lines.mid(0, room);
        lines.last() += "…";
    }
    for (int i = 0; i < lines.size(); i++) ui.text(QRect(r.x(), r.y() + i * step, r.width(), high), lines[i], ink, type);
}
