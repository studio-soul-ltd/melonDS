// Duotone: what is pressed in a battle, in the new look (BattlePanelCommandLook.h). GPL-3.0, same as melonDS.
#include "BattlePanelCommandLook.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <optional>
#include <vector>

#include "GameData.h"

namespace CommandColours
{
constexpr QRgb Edge = 0xFF000000, Ground = 0xFF202020, Grid = 0xFF383838, Cell = 0xFF282828, Light = 0xFFF3F3FB, Step = 0xFFA2A2A2;
constexpr QRgb Green = 0xFF71DB30, Gold = 0xFFFBCB28, Blue = 0xFF3A8CFF, Pink = 0xFFFF4A6E, DeepPink = 0xFF9C2440, LitPink = 0xFFA81F42, Amber = 0xFFFBB028;
constexpr QRgb NoteGround = 0xFF101018, NoteRim = 0xFFF8F8F8;
struct Banner { QRgb rim; UiInk ink; };
constexpr QRgb BannerGround = 0xFF181818;
constexpr Banner MegaOn{0xFFE646C8, {0xFFFFF0FA, 0xFF5A1050}}, MegaOff{0xFF8A4A86, {0xFFD0B4CC, 0xFF281028}};
constexpr UiInk FewPp{0xFFF8A020, 0xFF301800}, HalfPp{0xFFF8D838, 0xFF302800}, NoMove{0xFFA8A8B0, 0xFF303030};
struct Fill { QRgb line, cell; };
constexpr Fill Plain{0xFF383838, 0xFF282828}, Nates{0xFF404860, 0xFF303850}, Rosas{0xFF644054, 0xFF523044};
struct Rim { QRgb bright, mid, shade, dark; };
constexpr Rim NormalRim{0xFFE3E3E3, 0xFF797979, 0xFF616161, 0xFF494949}, ElectricRim{0xFFFBC328, 0xFFB28A18, 0xFF8A6918, 0xFF614910}, FireRim{0xFFFB3028, 0xFFBA2018, 0xFF9A2018, 0xFF791810};
constexpr QRgb Types[] = {0, 0xFFF08C46, 0xFF96A0FA, 0xFFB464BE, 0xFFD69C58, 0xFFC4B882, 0xFFA0BE28, 0xFF786EBE, 0xFF96A0B4, 0,
                          0xFF4090F8, 0xFF70D840, 0, 0xFFF86E96, 0xFF58CEF0, 0xFF7864F0, 0xFF96787D, 0xFFF888C8};
}

namespace BattleCommandLook
{
namespace
{
QRgb Shade(QRgb c, double by)
{
    const auto part = [&](int v) { return int(std::lround(v * by)); };
    return qRgb(part(qRed(c)), part(qGreen(c)), part(qBlue(c)));
}

// ---- a shape, row by row, in the game's pixels ---------------------------------------------------------
struct Span
{
    int from = 0, to = -1;   // both in it; none: to < from
    bool there() const { return to >= from; }
};
using Shape = std::vector<Span>;

// `shape` without its outermost pixels. Thick: the ones that touch by a corner go too, so a flat slope loses as much as its top
Shape Inside(const Shape& shape, bool thick)
{
    Shape out(shape.size());
    const int in = thick ? 1 : 0;
    for (size_t y = 1; y + 1 < shape.size(); y++)
    {
        const Span &above = shape[y - 1], &here = shape[y], &below = shape[y + 1];
        if (!above.there() || !here.there() || !below.there()) continue;
        out[y] = {std::max({here.from + 1, above.from + in, below.from + in}), std::min({here.to - 1, above.to - in, below.to - in})};
    }
    return out;
}

// Draws a shape's rows at `at`, k grid pixels to one of the game's
struct Pen
{
    UiPainter& ui;
    QPoint at;
    int k;

    void run(int from, int to, int y, QRgb colour) const { ui.fill(QRect(at.x() + from * k, at.y() + y * k, (to + 1 - from) * k, k), colour); }
    void shape(const Shape& s, QRgb colour) const
    {
        for (int y = 0; y < int(s.size()); y++)
            if (s[y].there()) run(s[y].from, s[y].to, y, colour);
    }
    // the battle's own ground: cells of two pixels between lines of one
    void grid(const Shape& s, const CommandColours::Fill& fill) const
    {
        shape(s, fill.line);
        for (int y = 0; y < int(s.size()); y++)
            for (int x = s[y].from; y % 3 && x <= s[y].to; x++)
                if (x % 3) run(x, x, y, fill.cell);
    }
};

// ---- a greyed button: the same picture, without its colours and darker ----------------------------------
void Greyed(UiPainter& ui, const RomArt& art, const QRect& r, const std::function<void(UiPainter&)>& draw, qreal light = 0.55)
{
    QImage img(r.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.translate(-r.topLeft());
    UiPainter own(p, art, false);
    draw(own);
    p.end();
    for (int y = 0; y < img.height(); y++)
        for (QRgb *c = reinterpret_cast<QRgb*>(img.scanLine(y)), *end = c + img.width(); c != end; c++)
        {
            const int grey = int(std::lround((0.2126 * qRed(*c) + 0.7152 * qGreen(*c) + 0.0722 * qBlue(*c)) * light));
            *c = qRgba(grey, grey, grey, qAlpha(*c));
        }
    ui.picture(r.topLeft(), 1, img);
}

// One button: its picture kept, greyed or between its brackets
QRect Button(const Desk& desk, const QRect& r, int bracket, UiPlace place, PictureKey key, Use use, const std::function<void(UiPainter&)>& draw)
{
    key << r.x() << r.y() << r.width() << r.height() << use;
    const int over = BattleLook::BracketsOver(bracket);
    desk.page.piece(r.adjusted(-over, -over, over, over), key, [&](UiPainter& ui)
    {
        if (use == Use::Greyed || use == Use::GreyedPicked) Greyed(ui, desk.art, r, draw);
        else draw(ui);
        if (use == Use::Picked || use == Use::GreyedPicked) BattleLook::Brackets(ui, r, bracket, desk.rosa);
    }, place);
    return r;
}

constexpr int OnComputer = 2, OnPhone = 3;   // grid pixels to one of the game's: the brackets and the small words round Fight's shape; a phone's names in it

// ---- Fight's shape: the game's button, its two halves alike -------------------------------------------
namespace Octagon
{
constexpr int Wide = 94, High = 92, Dot = 4;
constexpr QRect At(1508, 705, Wide * Dot, High * Dot);

Shape Spans()
{
    Shape s(High);
    constexpr int Roof = 9, Flank = 32;   // four in for each row up to Roof, then one in for every two
    for (int y = 1; y < High / 2; y++)
    {
        const int in = y < Roof ? 42 - 4 * (y - 1) : y < 11 ? 22 - y : y < Flank ? 11 - (y - 11) / 2 : 1;
        s[y] = s[High - 1 - y] = {in, Wide - 1 - in};
    }
    return s;
}

void Ground(const Pen& pen)
{
    Shape s = Spans();
    for (const QRgb colour : {CommandColours::Edge, CommandColours::Light, CommandColours::Step, CommandColours::Ground})
    {
        pen.shape(s, colour);
        s = Inside(s, false);
    }
}

// FIGHT!'s banner in another colour, for a word of ours: two chevrons and a band whose ends lean with them
void Banner(const Pen& pen, const CommandColours::Banner& tone, const QString& word)
{
    constexpr int Top = 38, Rows = 16;
    for (int i = 0; i < Rows; i++)
    {
        const int y = Top + i, lean = i < Rows / 2 ? (i + 1) / 2 : (Rows - i) / 2, from = 8 - lean;
        for (const Span& s : {Span{from, from + 2}, Span{from + 4, Wide - 5 - from}, Span{Wide - 3 - from, Wide - 1 - from}}) pen.run(s.from, s.to, y, tone.rim);
        if (i > 0 && i < Rows - 1) pen.run(from + 10, Wide - 11 - from, y, CommandColours::BannerGround);
    }
    pen.ui.text(QRect(pen.at.x(), pen.at.y() + Top * pen.k, Wide * pen.k, Rows * pen.k), word, tone.ink, {UiType::Body.face, pen.k}, UiPainter::Centre);
}
}

// ---- the game's strip with its label, standing out of a grid with cut corners ---------------------------
struct Tab
{
    Shape shape;
    int wide, first, last;   // the strip's rows, their black edges too
    int bright;              // its point's bright pixels
    bool both;               // a point at the right as well
};

void DrawTab(const Pen& pen, const Tab& tab, QRgb colour, QRgb strip)
{
    const QRgb dull = Shade(colour, 0.65), slope = Shade(colour, 0.5), side = Shade(colour, 0.6);
    const Shape rim = Inside(tab.shape, true), line = Inside(rim, true), ground = Inside(line, true);
    pen.shape(tab.shape, CommandColours::Edge);
    pen.shape(rim, dull);
    for (int y = 1; y + 1 < int(rim.size()); y++)   // the rim's outermost pixel, where its slope steps
        if (rim[y].there() && line[y].there() && rim[y].from < line[y].from - 1 && (rim[y - 1].from != rim[y].from || rim[y + 1].from != rim[y].from))
        {
            pen.run(rim[y].from, rim[y].from, y, slope);
            if (tab.both) pen.run(rim[y].to, rim[y].to, y, slope);
        }
    pen.shape(line, CommandColours::Edge);
    pen.grid(ground, {CommandColours::Grid, CommandColours::Cell});
    for (int y = tab.first; y <= tab.last; y++)
    {
        const int deep = std::min(y - tab.first, tab.last - y), from = tab.shape[y].from, to = tab.shape[y].to;
        pen.run(from, to, y, CommandColours::Edge);
        if (deep == 0) continue;
        if (deep == 1)
        {
            pen.run(from + 1, tab.both ? to - 1 : to, y, colour);
            continue;
        }
        const int point = tab.bright + 2;   // side, bright, side
        const auto end = [&](int x)
        {
            pen.run(x, x + point - 1, y, side);
            pen.run(x + 1, x + point - 2, y, colour);
        };
        end(from + 1);
        if (tab.both) end(to - point);
        if (deep > 2) pen.run(from + point + 2, tab.both ? to - point - 2 : tab.wide - 1, y, strip);
    }
}

// ---- the pointed signs ----------------------------------------------------------------------------------
struct SignShape
{
    int wide, high, first, last;   // the hexagon; the strip's rows. The strip's points stand Out further out
    QPoint middle;                 // on a computer
    QRgb colour;
    static constexpr int Out = 3, Dot = 3;
    int whole() const { return wide + 2 * Out; }
    QRect at() const { return QRect(middle.x() - (whole() * Dot + 1) / 2, middle.y() - high * Dot / 2, whole() * Dot, high * Dot); }
};
SignShape ShapeOf(Sign sign)
{
    switch (sign)
    {
    case Sign::Run: return {39, 34, 9, 24, {1840, 760}, CommandColours::Blue};
    case Sign::Back: return {39, 34, 8, 25, {1840, 760}, CommandColours::Blue};
    case Sign::Shift: return {45, 34, 9, 24, {1834, 650}, CommandColours::Amber};
    case Sign::Fast: break;
    }
    return {37, 32, 8, 23, {1840, 1016}, CommandColours::Pink};
}

struct Letter { const char* part; int x; };
void Label(UiPainter& ui, QPoint at, int k, std::initializer_list<Letter> letters)
{
    for (const Letter& l : letters) ui.part(at + QPoint(l.x * k, 0), k, l.part);
}
constexpr std::initializer_list<Letter> RunLabel = {{"battle.run.r", 0}, {"battle.run.u", 9}, {"battle.run.n", 18}};
constexpr std::initializer_list<Letter> BagLabel = {{"battle.bag.b", 0}, {"battle.bag.a", 9}, {"battle.bag.g", 19}};
constexpr std::initializer_list<Letter> PokemonLabel = {{"battle.pokemon", 0}};

void SignWords(const Pen& pen, Sign sign, const SignShape& shape, const QString& speed)
{
    const auto spot = [&](int wide, int y) { return pen.at + QPoint((shape.whole() - wide) / 2, y) * pen.k; };
    switch (sign)
    {
    case Sign::Run: return Label(pen.ui, spot(25, 13), pen.k, RunLabel);
    case Sign::Back: return pen.ui.part(spot(16, 9), pen.k, "sign.back");
    case Sign::Shift:
        return pen.ui.pixels(spot(26, 13), pen.k,
                             {"####.##.##.##.#####.######", "##...##.##.##.##....######", "##...##.##.##.##......##..", "####.#####.##.####....##..",
                              "####.#####.##.####....##..", "..##.##.##.##.##......##..", "..##.##.##.##.##......##..", "####.##.##.##.##......##.."},
                             {{'#', CommandColours::Amber}});
    case Sign::Fast: break;
    }
    if (speed.isEmpty())
        pen.ui.pixels(spot(11, 12), pen.k, {"o##..o##...", ".o##..o##..", "..o##..o##.", "...o##..o##", "...o##..o##", "..o##..o##.", ".o##..o##..", "o##..o##..."},
                      {{'#', CommandColours::Pink}, {'o', CommandColours::DeepPink}});
    else
        pen.ui.text(QRect(pen.at.x(), pen.at.y() + 9 * pen.k, shape.whole() * pen.k, 14 * pen.k), speed, BattleLook::White, {UiType::Body.face, pen.k}, UiPainter::Centre);
}

// ---- the moves' plate -----------------------------------------------------------------------------------
CommandColours::Rim RimOf(int type)
{
    constexpr int Normal = 0, Fire = 9, Electric = 12;
    if (type == Fire) return CommandColours::FireRim;
    if (type == Electric) return CommandColours::ElectricRim;
    if (type <= Normal || type >= int(std::size(CommandColours::Types))) return CommandColours::NormalRim;
    const QRgb c = CommandColours::Types[type];
    return {c, Shade(c, 0.72), Shade(c, 0.58), Shade(c, 0.44)};
}

void Plate(const Pen& pen, int wide, int type, const CommandColours::Fill& fill)
{
    constexpr int High = Row::High;
    const CommandColours::Rim rim = RimOf(type);
    const auto in = [](int y) { return y < 10 ? 12 - y : y < 14 ? 2 : 2 + (y - 12) / 2; };   // "<", its point high up; ">" is the same, turned round
    const QRgb end[] = {CommandColours::Edge, rim.dark, rim.mid, CommandColours::Edge, rim.mid, rim.bright, rim.bright, rim.shade, CommandColours::Edge};
    const QRgb top[] = {CommandColours::Edge, CommandColours::Edge, rim.mid, CommandColours::Edge};
    Shape whole(High);
    for (int y = 0; y < High; y++) whole[y] = {in(y), wide - 1 - in(High - 1 - y)};
    pen.grid(whole, fill);
    for (int y = 0; y < High; y++)
    {
        const Span s = whole[y];
        for (int i = 0; i < int(std::size(end)); i++)
            for (const int x : {s.from + i, s.to - i}) pen.run(x, x, y, end[i]);
        if (const int deep = std::min(y, High - 1 - y); deep < int(std::size(top))) pen.run(s.from + 3, s.to - 3, y, top[deep]);
    }
}

void ChoiceWords(const Pen& pen, const Row& plate, const Choice& choice)
{
    const int k = pen.k, wide = plate.wide;
    const UiType type{UiType::Body.face, k};
    const auto row = [&](int y, int high) { return QRect(pen.at.x(), pen.at.y() + y * k, wide * k, high * k); };
    if (!choice.most && choice.note.isEmpty() && !choice.reach.any())
    {
        pen.ui.text(row(0, Row::High), choice.words, BattleLook::White, type, UiPainter::Centre);
        return;
    }
    constexpr int Gap = 7, IconWide = 32, IconTop = 18, IconHigh = 16;
    pen.ui.text(row(3, 16), choice.words, BattleLook::White, type, UiPainter::Centre);
    if (!choice.note.isEmpty())
    {
        pen.ui.text(row(IconTop, IconHigh), choice.note, BattleLook::White, type, UiPainter::Centre);
        return;
    }
    if (choice.reach.any())
    {
        constexpr auto Style = BattleLook::ReachStyle::Plain;
        const BattleLook::Reach reach = BattleLook::FitReach(pen.ui, choice.reach, plate.inside() * k, Style, k);
        const QRect line = row(IconTop, IconHigh);
        const int reachWide = BattleLook::ReachWidth(pen.ui, reach, Style, k);
        BattleLook::DrawReach(pen.ui, QRect(line.x() + (line.width() - reachWide) / 2, line.y(), reachWide, line.height()), reach, Style, k);
        return;
    }
    const QString pp = QStringLiteral("PP"), left = QStringLiteral("%1/%2").arg(choice.pp).arg(choice.most);
    const int ppWide = pen.ui.width(pp, type), all = (IconWide + 2 * Gap) * k + ppWide + pen.ui.width(left, type);
    int x = pen.at.x() + (wide * k - all) / 2;
    if (const QImage icon = GameData::TypeIcon(choice.type); !icon.isNull()) pen.ui.picture(QPoint(x, pen.at.y() + IconTop * k), k, icon);
    x += (IconWide + Gap) * k;
    const auto at = [&](int from) { return QRect(from, pen.at.y() + IconTop * k, pen.at.x() + wide * k - from, IconHigh * k); };
    pen.ui.text(at(x), pp, BattleLook::White, type);
    pen.ui.text(at(x + ppWide + Gap * k), left, choice.pp * 4 <= choice.most ? CommandColours::FewPp : choice.pp * 2 <= choice.most ? CommandColours::HalfPp : BattleLook::White, type);
}
}

QRect PaintBig(const Desk& desk, const Big& big, Use use)
{
    const QRect r = BigPlace(desk);
    PictureKey key("battle.big");
    const bool phone = desk.page.onPhone();
    key << big.kind << big.name << big.on << big.picture.cacheKey() << phone;
    return Button(desk, r, OnComputer, desk.place, key, use, [&](UiPainter& ui)
    {
        const Pen pen{ui, r.topLeft(), Octagon::Dot};
        const int middle = r.x() + r.width() / 2;
        const auto name = [&](int y, int k) { ui.text(QRect(r.x(), r.y() + y, r.width(), 14 * k), big.name, BattleLook::White, {UiType::Body.face, k}, UiPainter::Centre); };
        Octagon::Ground(pen);
        switch (big.kind)
        {
        case Big::Fight: ui.part(r.topLeft() + QPoint(3, 38) * pen.k, pen.k, "battle.fight"); break;
        case Big::Who:
            ui.icon(QPoint(middle, r.y() + 156), 5, big.picture);
            phone ? name(219, OnPhone) : name(224, OnComputer);
            break;
        case Big::What:
            ui.icon(QPoint(middle, r.y() + (phone ? 163 : 168)), 3, big.picture);
            phone ? name(191, OnPhone) : name(196, OnComputer);
            break;
        case Big::Mega:
            ui.icon(QPoint(middle, r.y() + 92), 5, big.picture, big.on ? 1 : 0.4);
            Octagon::Banner(pen, big.on ? CommandColours::MegaOn : CommandColours::MegaOff, big.on ? QStringLiteral("MEGA ON") : QStringLiteral("MEGA"));
            name(248, OnComputer);
            break;
        case Big::GiveUp: Label(ui, QPoint(middle - 25 * 6 / 2, r.y() + 160), 6, RunLabel); break;
        }
    });
}

QRect BigPlace(const Desk& desk) { return Octagon::At.translated(desk.by); }

QPolygonF BigShape(const QRectF& r)
{
    QPolygonF shape;
    const Shape rows = Octagon::Spans();
    const auto at = [&](int x, int y) { return QPointF(r.x() + r.width() * x / Octagon::Wide, r.y() + r.height() * y / Octagon::High); };
    for (int y = 1; y < Octagon::High - 1; y++) shape << at(rows[y].from, y);
    for (int y = Octagon::High - 2; y > 0; y--) shape << at(rows[y].to + 1, y);
    return shape;
}

QRect PaintStrip(const Desk& desk, Strip strip, Use use)
{
    constexpr int High = 51, First = 7, Last = 43, Cut = 3, Bright = 3, Dot = 2, LabelDot = 4;
    constexpr int UnderFight = 1644, Free = 1514, Point = 7 * Dot, Air = 57;   // where it ends; how far its label may go; round its label
    const bool bag = strip == Strip::Bag;
    const int label = (bag ? 26 : 55) * LabelDot, left = (Free - label - 2 * Air - Point) / 2 * 2;
    const QRect r = QRect(left, bag ? 898 : 776, UnderFight - left, High * Dot).translated(desk.by);
    PictureKey key("battle.strip");
    key << strip;
    return Button(desk, r, OnComputer, desk.place, key, use, [&](UiPainter& ui)
    {
        const int wide = r.width() / Dot;
        Shape shape(High);
        for (int y = 0; y < High; y++) shape[y] = {std::abs(y - High / 2) + (y >= First && y <= Last ? 0 : Cut), wide - 1};
        DrawTab({ui, r.topLeft(), Dot}, {shape, wide, First, Last, Bright, false}, bag ? CommandColours::Gold : CommandColours::Green, CommandColours::Ground);
        const int x = r.x() + Point + (Free - left - Point - label) / 2;
        if (bag) Label(ui, QPoint(x, r.y() + 35), LabelDot, BagLabel);
        else Label(ui, QPoint(x, r.y() + 23), LabelDot, PokemonLabel);   // (its accent stands above the line)
    });
}

QRect PaintSign(const Desk& desk, Sign sign, Use use, const QString& speed)
{
    const SignShape shape = ShapeOf(sign);
    const QRect r = shape.at().translated(desk.by);
    PictureKey key("battle.sign");
    key << sign << speed;
    return Button(desk, r, OnComputer, desk.place, key, use, [&](UiPainter& ui)
    {
        const Pen pen{ui, r.topLeft(), SignShape::Dot};
        Shape rows(shape.high);
        for (int y = 0; y < shape.high; y++)
        {
            const int off = std::abs(2 * y - (shape.high - 1)), in = y >= shape.first && y <= shape.last ? off / 2 : SignShape::Out + off / 4;
            rows[y] = {in, shape.whole() - 1 - in};
        }
        DrawTab(pen, {rows, shape.whole(), shape.first, shape.last, 2, true}, shape.colour, speed.isEmpty() ? CommandColours::Ground : CommandColours::LitPink);
        SignWords(pen, sign, shape, speed);
    });
}

QRect PaintChoice(const Desk& desk, const Row& row, const Choice& choice, Use use)
{
    const QRect r(row.at, QSize(row.wide, Row::High) * row.k);
    PictureKey key("battle.choice");
    key << row.k << choice.words << choice.type << choice.pp << choice.most << choice.note << choice.reach.words << choice.reach.times4 << choice.reach.ally;
    return Button(desk, r, row.k, row.place, key, use, [&](UiPainter& ui)
    {
        const Pen pen{ui, r.topLeft(), row.k};
        Plate(pen, row.wide, choice.type, use != Use::Picked && use != Use::Held ? CommandColours::Plain : desk.rosa ? CommandColours::Rosas : CommandColours::Nates);
        ChoiceWords(pen, row, choice);
    });
}

QRect PaintNoMove(const Desk& desk, const Row& row)
{
    constexpr qreal Light = 0.5, Solid = 0.6;   // (as drawn: the ground shows through an empty place)
    const QRect r(row.at, QSize(row.wide, Row::High) * row.k);
    PictureKey key("battle.no-move");
    key << r.x() << r.y() << r.width() << row.k;
    const qreal before = desk.p.opacity();
    desk.p.setOpacity(before * Solid);
    desk.page.piece(r, key, [&](UiPainter& ui)
    {
        Greyed(ui, desk.art, r, [&](UiPainter& own) { Plate({own, r.topLeft(), row.k}, row.wide, 0, CommandColours::Plain); }, Light);
        ui.text(r, QStringLiteral("-"), CommandColours::NoMove, {UiType::Body.face, row.k}, UiPainter::Centre);
    }, row.place);
    desk.p.setOpacity(before);
    return r;
}

QRect PaintNote(const Desk& desk, QPoint end, int k, const QString& words, UiPlace place)
{
    const UiType type{UiType::Body.face, k};
    const int wide = UiText::Width(desk.art, words, type) + 12 * k;
    const QRect r(end.x() - wide, end.y(), wide, 19 * k);
    PictureKey key("battle.note");
    key << r.x() << r.y() << k << words;
    desk.page.piece(r.adjusted(-k, -k, k, k), key, [&](UiPainter& ui)
    {
        ui.fill(r.adjusted(-k, -k, k, k), CommandColours::Edge);
        ui.fill(r, CommandColours::NoteRim);
        ui.fill(r.adjusted(k, k, -k, -k), CommandColours::NoteGround);
        ui.text(r, words, BattleLook::White, type, UiPainter::Centre);
    }, place);
    return r;
}
}
