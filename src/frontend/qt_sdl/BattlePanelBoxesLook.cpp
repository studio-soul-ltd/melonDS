// Duotone: a battle's HP boxes, party balls and field line in the new look (BattlePanelBoxesLook.h). GPL-3.0, same as melonDS.
#include "BattlePanelBoxesLook.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace BoxColours
{
constexpr QRgb Plate = 0x8C101220, Rim = 0xFFFFFFFF, Edge = 0xFF303038, Strip = 0xFFF8F8F8, StripLow = 0xFFC8C8D0, Band = 0xFF202028, BandTop = 0xFF383840, Exp = 0xFF58B0F8;
struct Fill { QRgb light, dark; };
constexpr Fill Low{0xFFF85838, 0xFFB81808}, Middle{0xFFF8E038, 0xFFC8A008}, Well{0xFF70F870, 0xFF18C020}, Lost{0xFFFF8868, 0xFFE02810};
constexpr QRgb YouDeep(bool rosa) { return rosa ? 0xD99C2440 : 0xD91C4F9C; }
constexpr QRgb FieldGround = 0xFF000000;
constexpr UiInk FieldOurs{0xFF78B0FF, 0xFF102040}, FieldTheirs{0xFFFF8070, 0xFF401010};
}

namespace BattleBoxesLook
{
namespace
{
// ---- the shape ----------------------------------------------------------------------------------
// Both ends of the plate lean by about a pixel in three rows. The strip across it ends in a point on one side (ours at
// the right, theirs at the left), a pixel a row, and reaches past the plate on the other
constexpr int StripTop = 15, StripHigh = 9, Tail = 5, Around = 2;   // Around: the two rims
constexpr int PlateHigh(bool ours) { return ours ? 46 : 45; }

// The box's own pixels, from its place's top left corner on
struct Pen
{
    UiPainter& ui;
    QPoint at;
    int k;
    QRect operator()(int x, int y, int wide, int high) const { return QRect(at.x() + x * k, at.y() + y * k, wide * k, high * k); }
    void fill(int x, int y, int wide, int high, QRgb colour) const { ui.fill((*this)(x, y, wide, high), colour); }
    UiType type() const { return {UiType::Body.face, k}; }
};

struct Span { int from, to; };   // to: past the last

int Round(double v) { return int(std::floor(v + 0.5)); }

struct Outline
{
    bool ours;
    int wide;

    double left(int y) const { return (ours ? 0 : -8) + (y + 0.5) * 0.32; }
    double right(int y) const { return wide - (ours ? 12 : 14) + (y + 0.5) * 0.32; }
    Span plate(int y) const { return {Round(left(y)), Round(right(y))}; }
    // in: so many pixels smaller at both ends
    Span strip(int y, int in) const
    {
        const double point = std::abs(y + 0.5 - (StripTop + StripHigh / 2.0));
        return ours ? Span{Round(left(y) - Tail + in), Round(wide + 1 - (in + point))} : Span{Round(-8 + point + in), Round(right(y) + Tail - in)};
    }
    Span all(int y) const
    {
        const Span a = plate(y);
        if (y < StripTop - 1 || y > StripTop + StripHigh + 1) return a;
        const Span b = strip(y, 0);
        return {std::min(a.from, b.from), std::max(a.to, b.to)};
    }
};

// The two rims round it: the pixels next to the shape, and those next to them
void Rims(const Pen& pen, const Outline& shape, QRgb inner)
{
    const int high = PlateHigh(shape.ours);
    std::vector<Span> now;   // the shape's rows, from -Around on, each round one row more at both ends
    for (int y = -Around; y < high + Around; y++) now.push_back(y >= 0 && y < high ? shape.all(y) : Span{0, 0});
    for (const QRgb colour : {inner, BoxColours::Edge})
    {
        std::vector<Span> grown = now;
        for (int i = 0; i < int(now.size()); i++)
        {
            Span& g = grown[i];
            for (int j = std::max(0, i - 1); j <= std::min(int(now.size()) - 1, i + 1); j++)
                if (now[j].to > now[j].from) g = g.to > g.from ? Span{std::min(g.from, now[j].from - 1), std::max(g.to, now[j].to + 1)} : Span{now[j].from - 1, now[j].to + 1};
            const int y = i - Around;
            if (now[i].to <= now[i].from) pen.fill(g.from, y, g.to - g.from, 1, colour);
            else
            {
                pen.fill(g.from, y, now[i].from - g.from, 1, colour);
                pen.fill(now[i].to, y, g.to - now[i].to, 1, colour);
            }
        }
        now = grown;
    }
}

// ---- what stands in it --------------------------------------------------------------------------
void Gauge(const Pen& pen, const QRect& r, const Box& box)
{
    const auto at = [&](int x, int y, int w, int h, QRgb c) { pen.fill(r.x() + x, r.y() + y, w, h, c); };
    at(1, 0, r.width() - 2, r.height(), BoxColours::Edge);
    at(0, 1, r.width(), r.height() - 2, BoxColours::Edge);
    const int inside = r.width() - 2, low = r.height() - 3;
    const double left = std::clamp(double(box.hp) / std::max(1, box.most), 0.0, 1.0);
    const auto fill = [&](int from, int to, const BoxColours::Fill& c)
    {
        if (to <= from) return;
        at(1 + from, 1, to - from, 1, c.light);
        at(1 + from, 2, to - from, low, c.dark);
    };
    const int now = box.hp > 0 ? std::max(1, Round(inside * left)) : 0;
    fill(0, now, left <= 0.2 ? BoxColours::Low : left <= 0.5 ? BoxColours::Middle : BoxColours::Well);
    if (box.hit.most > 0) fill(std::min(now, Round(inside * std::max(0.0, left - box.hit.most))), now, BoxColours::Lost);
}

// Where a level's figures stand, `wide` as they are (grid pixels)
QRect LevelRect(QPoint at, const Size& size, int wide) { return QRect(at.x() + (size.wide - 14) * size.k - wide, at.y() + size.k, wide, 13 * size.k); }

void NameRow(const Pen& pen, const Box& box, const Size& size)
{
    UiPainter& ui = pen.ui;
    const int k = pen.k, x = pen(box.ours ? 20 : 6, 0, 0, 0).x(), gap = 2 * k;
    const UiType type = pen.type();
    const auto row = [&](int from, int to) { return QRect(from, pen.at.y() + k, to - from, 13 * k); };
    const QString level = QString::number(box.level), lv = QStringLiteral("Lv");
    const QRect figures = LevelRect(pen.at, size, ui.width(level, type));
    int right = figures.x();
    ui.text(figures, level, box.synced ? BattleLook::Blue : BattleLook::White, type);
    const int shape = size.shapeBelow ? 0 : 14 * k + gap, sign = box.gender < 2 && size.genders ? ui.width(QStringLiteral("♂"), type) + gap : 0;
    const int wide = ui.width(box.name, type), word = ui.width(lv, type) + gap;
    // (a narrow box: the name whole goes before the word "Lv")
    if (!size.shapeBelow || x + wide + sign + gap + word <= right)
    {
        right -= word;
        ui.text(row(right, right + word), lv, BattleLook::Yellow, type);
    }
    if (shape)
    {
        right -= shape;
        ui.at(k).rarity(row(right, right + shape), box.rarity, QString());
    }
    const int name = std::min(wide, right - gap - sign - x);
    ui.text(row(x, x + name), UiLine{{box.name, BattleLook::White, true}}, type);
    if (sign) ui.text(row(x + name + gap, right), box.gender == 0 ? QStringLiteral("♂") : QStringLiteral("♀"), box.gender == 0 ? BattleColours::Male : BattleColours::Female, type);
}

// What is said at the right of the second row: our HP in figures; while a move looks for its target what it does
void SecondRow(const Pen& pen, const Box& box, const Size& size)
{
    UiPainter& ui = pen.ui;
    const QRect row = pen(RowFrom(box.ours), box.ours ? 27 : 28, RowWide(size, box.ours), box.ours ? 14 : 13);
    const int k = pen.k, y = row.y(), high = row.height(), gap = 2 * k, shape = size.shapeBelow ? 14 * k : 0;
    const UiType type = pen.type();
    int x = row.x(), right = x + row.width();
    bool shapeToo = shape > 0;
    const auto say = [&](const QString& words, UiInk ink)
    {
        const int from = right - ui.width(words, type);
        ui.text(QRect(from, y, right - from, high), words, ink, type);
        right = from - gap;
    };

    if (box.role == Box::Role::User) say(QStringLiteral("the user"), BattleLook::Grey);
    else if (box.role == Box::Role::Far) say(QStringLiteral("out of reach"), BattleLook::Grey);
    else if (box.ours && !box.choosing()) say(QStringLiteral("%1/%2").arg(box.hp).arg(box.most), BattleLook::White);
    else
    {
        constexpr auto Style = BattleLook::ReachStyle::Tags;
        const BattleLook::Reach all{box.hit.words, box.hit.times4, box.ours};
        BattleLook::Reach reach = BattleLook::FitReach(ui, all, right - x - shape, Style, k);
        if (reach.times4 != all.times4)   // (the rarity's shape goes before the times do)
        {
            reach = BattleLook::FitReach(ui, all, right - x, Style, k);
            shapeToo = false;
        }
        const int wide = BattleLook::ReachWidth(ui, reach, Style, k);
        BattleLook::DrawReach(ui, QRect(right - wide, y, wide, high), reach, Style, k);
        if (wide) right -= wide + gap;
    }
    if (shapeToo)
    {
        ui.at(k).rarity(QRect(x, y, 12 * k, high), box.rarity, QString());
        x += shape;
    }
    for (const BattleLook::Tag& tag : box.tags)
    {
        if (x + BattleLook::TagWidth(ui, tag, k) > right) break;   // (no room: the last ones are left out, as ever)
        x += BattleLook::DrawTag(ui, QPoint(x, y + (high - BattleLook::Tag::High * k) / 2), tag, k) + gap;
    }
}

void Draw(const Pen& pen, const Box& box, const Size& size, bool rosa)
{
    using Role = Box::Role;
    const int high = PlateHigh(box.ours);
    const Outline shape{box.ours, size.wide};
    const auto rows = [&](int from, int to, const auto& span, QRgb colour)
    {
        for (int y = from; y < to; y++) pen.fill(span(y).from, y, span(y).to - span(y).from, 1, colour);
    };
    const auto plate = [&](int y) { return shape.plate(y); };
    const auto whole = [&](int y) { return shape.strip(y, 0); };
    const auto inner = [&](int y) { return shape.strip(y, 1); };
    constexpr int StripEnd = StripTop + StripHigh;
    rows(0, high, plate, BoxColours::Plate);
    if (box.role == Role::Commanded || box.role == Role::Aimed) rows(0, StripTop - 1, plate, BoxColours::YouDeep(rosa));
    rows(StripTop - 1, StripEnd + 2, whole, BoxColours::Edge);
    rows(StripTop, StripEnd, inner, BoxColours::Strip);
    rows(StripTop + (StripHigh + 1) / 2, StripEnd, inner, BoxColours::StripLow);
    if (box.ours)
    {
        const auto band = [&](int y) { return Span{Round(shape.left(y) + 2), Round(shape.right(y) - 1)}; };
        rows(StripEnd + 3, StripEnd + 17, band, BoxColours::Band);
        rows(StripEnd + 3, StripEnd + 4, band, BoxColours::BandTop);
    }
    const int gauge = box.ours ? 36 : 30;
    pen.ui.part(pen(gauge - 16, StripTop + 1, 0, 0).topLeft(), pen.k, "hp.logo");
    Gauge(pen, QRect(gauge, StripTop + 2, size.wide - gauge - (box.ours ? 12 : 14), StripHigh - 4), box);
    if (box.ours)
    {
        const int x = 20, y = StripEnd + 19, wide = size.wide - x - 2;
        pen.fill(x, y, wide, 3, BoxColours::Edge);
        pen.fill(x + 1, y + 1, wide - 2, 1, BoxColours::Strip);
        pen.fill(x + 1, y + 1, Round((wide - 2) * std::clamp(box.exp, 0, 100) / 100.0), 1, BoxColours::Exp);
    }
    if (box.caught) pen.ui.part(CaughtPlace(pen.at, size).topLeft(), pen.k, "hp.caught");
    NameRow(pen, box, size);
    SecondRow(pen, box, size);
    const bool yours = box.role == Role::Target || box.role == Role::Aimed || (box.role == Role::Commanded && box.lit && !box.open);
    Rims(pen, shape, yours ? BattleLook::You(rosa) : BoxColours::Rim);
    if (box.open || box.role == Role::Aimed) BattleLook::Brackets(pen.ui, box.ours ? pen(-4, -1, size.wide + 8, 48) : pen(-10, -1, size.wide + 8, 47), pen.k, rosa);
}
}

QRect LevelPlace(const RomArt& art, QPoint at, const Size& size, const Box& box)
{
    return LevelRect(at, size, UiText::Width(art, QString::number(box.level), {UiType::Body.face, size.k}));
}

void PaintBox(QPainter& p, UiPage& page, QPoint at, const Size& size, const Box& box, bool rosa, UiPlace place)
{
    PictureKey key("battle.box");
    key << at.x() << at.y() << size.wide << size.k << size.genders << size.shapeBelow << box.ours << box.name << box.gender << box.rarity << box.level << box.synced << box.hp << box.most << box.exp
        << int(box.role) << box.open << (box.lit && !box.open) << box.hit.words << box.hit.times4 << box.hit.most << box.caught;
    for (const BattleLook::Tag& tag : box.tags) key << int(tag.kind) << tag.words;
    const bool faint = box.role == Box::Role::User || box.role == Box::Role::Far;
    const qreal before = p.opacity();
    if (faint) p.setOpacity(before * 0.5);
    // (the shape leans past its place, and the brackets go round it)
    page.piece(QRect(at.x() - 18 * size.k, at.y() - 6 * size.k, (size.wide + 30) * size.k, (Size::High + 10) * size.k), key,
               [&](UiPainter& ui) { Draw({ui, at, size.k}, box, size, rosa); }, place);
    p.setOpacity(before);
}

void PaintBalls(UiPage& page, QPoint at, int k, const std::vector<Ball>& balls, UiPlace place)
{
    static constexpr const char* Parts[] = {"ball.empty", "ball.able", "ball.status", "ball.fainted"};
    constexpr int Step = 15 + 3;
    PictureKey key("battle.balls");
    key << at.x() << at.y() << k;
    for (const Ball b : balls) key << int(b);
    page.piece(QRect(at, QSize(BallsWide(k), 15 * k)), key, [&](UiPainter& ui)
    {
        for (int i = 0; i < int(balls.size()) && i < 6; i++) ui.part(at + QPoint(i * Step * k, 0), k, Parts[int(balls[i])]);
    }, place);
}

QRect PaintField(UiPage& page, const RomArt& art, QPoint at, int k, const Field& field, UiPlace place)
{
    if (!field.any()) return QRect();
    constexpr int High = 15, Pad = 5, Gap = 7;
    const UiType type{UiType::Body.face, k};
    UiLine line;
    for (const auto& [words, ink] : {std::pair(field.ours, BoxColours::FieldOurs), std::pair(field.all, BattleLook::White), std::pair(field.theirs, BoxColours::FieldTheirs)})
    {
        if (words.isEmpty()) continue;
        if (!line.empty()) line.back().words += QStringLiteral("  ");
        line.push_back({words, ink});
    }
    int wide = 2 * Pad * k;
    for (const UiRun& run : line) wide += UiText::Width(art, run.words, type);
    const QRect r(at, QSize(std::min(wide, 1920 - at.x() - Gap * k) / k * k, High * k));
    PictureKey key("battle.field");
    key << at.x() << at.y() << k << field.ours << field.all << field.theirs;
    page.piece(r, key, [&](UiPainter& ui)
    {
        ui.fill(r, BoxColours::Edge);
        ui.fill(r.adjusted(k, k, -k, -k), BoxColours::FieldGround);
        ui.text(r.adjusted(Pad * k, 0, -k, 0), line, type);
    }, place);
    return r;
}
}
