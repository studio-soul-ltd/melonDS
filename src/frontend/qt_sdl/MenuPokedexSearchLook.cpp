#include "MenuPokedexLook.h"

#include <algorithm>
#include <cmath>

#include "MenuPokedexShapes.h"
#include "PageFoot.h"

using namespace PokedexColours;
using namespace PokedexShapes;
using namespace PokedexLook;

// On a phone each has the room of a finger: the rows and the choices fill the page down to its foot, and the types stand
// three beside each other. On a low page a shape is no higher than the others
PokedexLook::Search::Search(int high, bool phone) : Rows(high, phone), results(phone ? std::min(6, (foot - 77) / 24) : 2), step(low ? std::clamp((foot - 74) / 5, 18, 22) : 24) {}
int PokedexLook::Search::apart(int rows, int most) const { return phone || low ? std::min(most, (foot - 48) / rows) : most; }
QRect PokedexLook::Search::row(int i) const
{
    if (low) return QRect(4, 49 + step * i, 252, i == PokedexSearchView::Shape ? step + 3 : step - 1);
    return i == PokedexSearchView::Shape ? QRect(4, 145, 252, 38) : QRect(4, 49 + step * i, 252, 22);
}
QRect PokedexLook::Search::order(int i) const { const int by = apart(6, 24); return QRect(266, 49 + by * i, 184, by - (low ? 1 : 2)); }
QRect PokedexLook::Search::type(int i) const
{
    if (!phone && !low) return QRect(266 + 94 * (i % 2), 49 + 19 * (i / 2), 90, 18);
    const int by = apart(6, 24);
    return QRect(266 + 62 * (i % 3), 49 + by * (i / 3), 60, by - 1);
}
QRect PokedexLook::Search::color(int i) const { const int by = apart(5, 24); return QRect(266 + 94 * (i % 2), 49 + by * (i / 2), 90, by - 2); }
QRect PokedexLook::Search::shape(int i) const
{
    if (!low) return QRect(266 + 63 * (i % 3), 49 + 35 * (i / 3), 58, 33);
    const int by = apart(4, 35);
    return QRect(266 + 46 * (i % 4), 49 + by * (i / 4), 45, by - 1);
}
QRect PokedexLook::Search::letter(int i) const { return QRect(266 + (i % 7 * 53 + 1) / 2, 77 + 22 * (i / 7), 25, 20); }
QRect PokedexLook::Search::erase() const { return QRect(399, 143, 51, 20); }
QRect PokedexLook::Search::result(int i) const { return QRect(266, (phone ? 77 : 167) + 24 * i, 184, 22); }

namespace
{
constexpr Stage SearchStage = {0xFF382808, 0xFF796108, 0xFF383838, 0xFF494949, 0xFF303030, 0xFF414141, 1, true};
constexpr Paper Deep = {0xFF610808, 0xFF380000, 0, 0}, Floor = {0xFF452424, 0xFF342020, 0, 0};
constexpr UiInk OnMetal = {0xFFDBDBDB, 0xFF202020};
constexpr QRgb Seam = 0xFF9E5D0C, SeamDark = 0xFF753C0C, Night = 0xFF181818, NightLine = 0xFF080808;

// What a value or a button on this page is made of: its dark lines, the light one between them, that one where it steps, the
// shade beside it, its face
struct Metal { QRgb line, light, step, shade, face; };
constexpr Metal Plain = {0xFF282828, 0xFFCBCBCB, 0xFF8A8A8A, 0xFF303030, 0xFF202020}, Picked = {0xFF797979, 0xFFFBFBFB, 0xFFBABABA, 0xFF595959, 0xFF494949};
struct Edge { int x; bool step; };

// Rows y to y + high of it. left, right: its first and its last pixel on a row; shaded: how far the shade reaches in from either side.
// At the window's edge (`open`) the right side is straight and has no line outside its light one
template <typename Left, typename Right> void metal(UiDots& d, int y, int high, const Metal& m, int shaded, int shadedRight, bool open, Left&& left, Right&& right)
{
    for (int k = 0; k < high; k++)
    {
        const Edge a = left(k), b = right(k);
        const int row = y + k, end = std::min(k, high - 1 - k), last = b.x + 1;
        d.rect(a.x, row, last, row + 1, m.line);
        if (end == 0) continue;
        if (end == 1) d.rect(a.x + 1, row, open ? last : last - 1, row + 1, m.light);
        d.rect(a.x + 1, row, a.x + 2, row + 1, a.step ? m.step : m.light);
        if (end == 1) continue;
        if (a.step) d.rect(a.x + 2, row, a.x + 3, row + 1, m.step);
        if (open) { if (end > 2) d.rect(b.x, row, last, row + 1, m.light); }
        else d.rect(b.x - (b.step ? 2 : 1), row, b.x, row + 1, b.step ? m.step : m.light);
        if (end == 2) continue;
        const int in = a.x + (a.step ? 4 : 3), out = open ? b.x - 1 : b.x - (b.step ? 3 : 2);
        d.rect(in, row, open ? b.x : out, row + 1, m.face);
        d.rect(in, row, in + shaded, row + 1, m.shade);
        d.rect(out - shadedRight, row, out, row + 1, m.shade);
    }
}

// How far row k of `high` is from its middle one
int away(int k, int high) { return (std::abs(2 * k - (high - 1)) - 1) / 2; }

struct Buttons
{
    explicit Buttons(const Search& s) : y(s.low ? s.foot - 19 : 192), high(s.low ? 19 : 23) {}
    int y, high;
};

void DrawSearch(UiDots& d, const Search& s, const Buttons& b, int picked)
{
    const int top = s.low ? 56 : 64, foot = s.low ? 108 : 131, floor = b.y - 3, dip = b.y + (b.high + 1) / 2;
    d.each(0, 48, Wide, top, [](int x, int y) { return x % 8 == 6 || y % 8 == 7 ? NightLine : Night; });
    const auto tiles = [](const Paper& c) { return [&c](int x, int y) { return x % 8 == 6 || y % 8 == 0 ? c.line : c.face; }; };
    d.each(0, foot + 3, Wide, dip, tiles(Deep));
    d.each(0, dip, Wide, s.foot + 1, tiles(Floor));
    stage(d, top, foot, SearchStage);
    // the floor's gold seam: over RESET, down between the two buttons, and over START
    d.rect(0, b.y, 49, b.y + 1, Seam);
    for (int y = b.y + 1; y < dip; y++)
    {
        const int k = y - b.y - 1, x = 48 + (k + 1) / 2;
        d.each(0, y, x, y + 1, tiles(Floor));
        d.rect(x, y, x + (k % 2 ? 1 : 2), y + 1, k % 2 ? Seam : SeamDark);
    }
    d.rect(117, floor, Wide, floor + 1, Seam);
    for (int y = floor + 1; y < dip; y++)
    {
        const int k = y - floor - 1, x = 116 - k / 3;
        d.each(x + 1, y, Wide, y + 1, tiles(Floor));
        d.rect(x, y, x + (k % 3 ? 1 : 2), y + 1, k % 3 ? Seam : SeamDark);
    }
    d.rect(48 + (dip - b.y) / 2, dip, 117 - (dip - floor - 1) / 3, dip + 1, Seam);

    for (int i = 0; i < PokedexSearchView::Rows; i++)
    {
        const QRect r = s.row(i);
        // the label's light bar fades in from the left
        const int bar = std::min(20, r.height() - 2), y0 = r.y() + (r.height() - bar) / 2;
        d.over(r.x(), y0, r.x() + 136, y0 + bar, [&](int x, int y, QRgb now) {
            constexpr double Shares[] = {.26, .34, .44, .53};
            constexpr int Light = 0x75;
            const double share = (x - r.x() < 8 ? Shares[(x - r.x()) / 2] : .61) * (y == y0 || y == y0 + bar - 1 ? .5 : 1);
            const auto one = [&](int c) { return int(std::lround(c * (1 - share) + Light * share)); };
            return qRgb(one(qRed(now)), one(qGreen(now)), one(qBlue(now)));
        });
        const int dot = r.y() + r.height() / 2 - 2;
        d.rect(12, dot, 14, dot + 4, 0xFFAA9241);
        d.rect(11, dot + 1, 15, dot + 3, 0xFFAA9241);
        d.rect(12, dot + 1, 14, dot + 3, 0xFFFBE38A);
        const int high = r.height(), by = high > 30 ? 3 : 2, tip = by == 3 ? 130 : 131;   // (a taller one's point is steeper)
        metal(d, r.y(), high, i == picked ? Picked : Plain, 4, 0, true, [&](int k) { const int n = away(k, high); return Edge{std::min(tip + n / by, 136), n % by == by - 1}; }, [](int) { return Edge{255, false}; });
    }
    const int low = b.high - 5;
    metal(d, b.y + 3, low, Plain, 3, 4, false, [](int) { return Edge{2, false}; }, [&](int k) { const int n = std::min(k, low - 1 - k); return Edge{46 + n / 2, n > 0 && n % 2 == 0}; });
    metal(d, b.y, b.high, Plain, 5, 3, true, [](int k) { return Edge{k ? 119 - (k - 1) / 3 : 120, k % 3 == 1}; }, [](int) { return Edge{255, false}; });
}

// A box of the choices; the one the D-pad is on is lit
void DrawChoice(UiPainter& ui, const QRect& at, bool on)
{
    const QRect r = D::At(at.x(), at.y(), at.width(), at.height());
    ui.fill(r.adjusted(Dot, 0, -Dot, 0), on ? 0xFF797979 : 0xFF494949);
    ui.fill(r.adjusted(0, Dot, 0, -Dot), on ? 0xFF797979 : 0xFF494949);
    ui.fill(r.adjusted(Dot, Dot, -Dot, -Dot), on ? 0xFF515151 : 0xFF383838);
    ui.fill(r.adjusted(2 * Dot, 2 * Dot, -2 * Dot, -2 * Dot), on ? 0xFF494949 : 0xFF282828);
    if (!on) for (int y = 3; y < at.height() - 2; y += 2) ui.fill(D::At(at.x() + 2, at.y() + y, at.width() - 4, 1), 0xFF202020);
}

void DrawCheck(UiPainter& ui, int x, int y, bool on, bool ticked)
{
    const QRgb light = on ? 0xFFFBFBFB : 0xFFCBCBCB, soft = on ? 0xFFAAAAAA : 0xFF515151, in = on ? 0xFF494949 : 0xFF202020;
    ui.fill(D::At(x, y + 1, 12, 15), soft);
    ui.fill(D::At(x + 1, y + 2, 10, 13), light);
    ui.fill(D::At(x + 2, y + 3, 8, 11), soft);
    ui.fill(D::At(x + 3, y + 4, 6, 9), in);
    if (ticked) ui.part(D::At(x, y + 4), Dot, "dex.tick");
}

void DrawShape(UiPainter& ui, const QRect& in, int shape, int scale)
{
    const auto at = std::find(std::begin(Shapes), std::end(Shapes), shape);
    if (at == std::end(Shapes)) return;
    const QImage img = ui.part(qPrintable(QString("dex.shape.%1").arg(at - std::begin(Shapes))));
    const QRect r = D::At(in.x(), in.y(), in.width(), in.height());
    ui.picture(r.center() - QPoint(img.width(), img.height()) * scale / 2 + QPoint(1, 1), scale, img);
}

// The choices of the picked row: what a tap on one is called, where it is, whether it is chosen, what stands on it
struct Choice { QString target; QRect at; bool chosen = false, checks = true; std::function<void(UiPainter&, bool on)> draw; };

std::vector<Choice> choicesOf(const PokedexSearchView& v, const Search& s)
{
    std::vector<Choice> out;
    const auto words = [](const QRect& at, const QString& says, int from) {
        return [=](UiPainter& ui, bool) { fitted(ui, at.x() + from, at.y() + (at.height() - 8) / 2, at.width() - from - 4, says, OnChoice, UiPainter::Centre); };
    };
    switch (v.row)
    {
    case PokedexSearchView::Order:
        for (int i = 0; i < int(std::size(Orders)); i++) out.push_back({QString("order:%1").arg(i), s.order(i), i == v.order, true, words(s.order(i), Orders[i], 16)});
        break;
    case PokedexSearchView::Name:
        if (v.keys)
        {
            for (int i = 0; i < 26; i++)
            {
                const QRect at = s.letter(i);
                const QString sign(QChar('A' + i));
                out.push_back({"key:" + sign, at, false, false, [=](UiPainter& ui, bool on) { large(ui, at.x(), at.y() + 6, at.width(), sign, on ? OnPicked : OnChoice, UiPainter::Centre); }});
            }
            const QRect at = s.erase();
            out.push_back({"erase", at, false, false, [=](UiPainter& ui, bool on) { large(ui, at.x(), at.y() + 6, at.width(), "DELETE", on ? OnPicked : OnChoice, UiPainter::Centre); }});
        }
        for (int i = 0; i < std::min(int(v.first.size()), s.results); i++)
        {
            const QRect at = s.result(i);
            const PokedexSearchView::Found f = v.first[i];
            out.push_back({f.target, at, false, false, [=](UiPainter& ui, bool on) {
                if (!f.picture.isNull()) ui.picture(D::At(at.x() + 8, at.y() - 4), Dot, f.picture, QRect(0, 4, 32, 25));
                fitted(ui, at.x() + 50, at.y() + 7, at.width() - 56, f.name, on ? OnPicked : OnChoice);
            }});
        }
        break;
    case PokedexSearchView::Type:
        for (int i = 0; i < 18; i++)
        {
            const QRect at = s.type(i);
            out.push_back({QString("type:%1").arg(i), at, std::find(v.types.begin(), v.types.end(), i) != v.types.end(), true, [=](UiPainter& ui, bool) { sign(ui, at.x() + (at.width() > 60 ? 34 : 19), at.y() + (at.height() - 12) / 2, i); }});
        }
        break;
    case PokedexSearchView::Color:
        for (int i = 0; i < int(std::size(Colors)); i++) out.push_back({QString("color:%1").arg(i), s.color(i), i == v.color, true, words(s.color(i), Colors[i], 16)});
        break;
    default:
        for (int i = 0; i < int(std::size(Shapes)); i++)
        {
            const QRect at = s.shape(i);
            const bool low = s.low;
            const int shape = Shapes[i];
            out.push_back({QString("shape:%1").arg(shape), at, shape == v.shape, true, [=](UiPainter& ui, bool) { DrawShape(ui, at.adjusted(low ? 14 : 18, 0, low ? 0 : -2, 0), shape, low ? 3 : Dot); }});
        }
    }
    return out;
}
}

void PokedexLook::PaintSearch(UiPage& page, const PokedexSearchView& v, const UiPrompts& says)
{
    static constexpr const char* Labels[] = {"ORDER", "NAME", "TYPE", "COLOR", "FORM"};
    const Search s(page.high(), page.onPhone());
    const Buttons b(s);
    begin(page);
    ground(page, QRect(34, 34, 1852, 198), PictureKey("pokedex.search.head") << v.title << v.asks << v.found, Red.face, listHead, [&](UiPainter& ui) {
        ui.part(D::At(366, 0), Dot, "dex.title.slant");
        large(ui, 8, 7, 340, v.title, Head);
        large(ui, 8, 30, 340, v.asks, Dark);
        large(ui, 360, 30, 90, QString("Found %1").arg(v.found), Dark, UiPainter::Right);
    });

    PictureKey key("pokedex.search");
    key << int(v.row) << v.order << v.name << v.color << v.shape;
    for (int type : v.types) key << type;
    ground(page, piece(0, 48, Wide, s.foot - 48), key, Red.face, [&](UiDots& d) { DrawSearch(d, s, b, v.row); }, [&](UiPainter& ui) {
        const auto value = [&](PokedexSearchView::Row i, const QString& says) { fitted(ui, 144, s.row(i).center().y() - 4, 106, says, Words, UiPainter::Centre); };
        for (int i = 0; i < PokedexSearchView::Rows; i++) large(ui, 22, s.row(i).center().y() - 4, 84, Labels[i], Words, UiPainter::Centre);
        value(PokedexSearchView::Order, Orders[v.order]);
        value(PokedexSearchView::Name, v.name.isEmpty() ? QString("--") : v.name);
        const int types = int(v.types.size());
        for (int k = 0; k < types; k++) sign(ui, 196 - 19 * types + 1 + 38 * k, s.row(PokedexSearchView::Type).center().y() - 5, v.types[k]);
        if (!types) value(PokedexSearchView::Type, "-");
        value(PokedexSearchView::Color, v.color < 0 ? QString("-") : Colors[v.color]);
        if (v.shape >= 0) DrawShape(ui, s.row(PokedexSearchView::Shape).adjusted(140, 0, 0, 0), v.shape, s.low ? 3 : Dot);
        else if (s.low) value(PokedexSearchView::Shape, "-");
        ui.text(D::At(5, b.y + b.high / 2 - 4, 42, 10), "RESET", OnMetal, UiType::Body, UiPainter::Centre);
        large(ui, 129, b.y + b.high / 2 - 4, 126, "START", Words, UiPainter::Centre);
    });
    for (int i = 0; i < PokedexSearchView::Rows; i++) { const QRect r = s.row(i); page.touch(QString("row:%1").arg(i), D::At(r.x(), r.y(), r.width(), r.height())); }
    page.touch("reset", D::At(0, b.y, 60, b.high));
    page.touch("show", D::At(112, b.y, 144, b.high));

    if (v.row == PokedexSearchView::Name)
    {
        const QRect at = s.field(), r = D::At(at.x(), at.y(), at.width(), at.height());
        page.piece(r, PictureKey("pokedex.search.field") << v.name << v.typing << v.keys, [&](UiPainter& ui) {
            DrawChoice(ui, at, true);
            if (v.name.isEmpty() && !v.keys) { large(ui, at.x() + 9, at.y() + 8, 166, "Tap here to type.", OnChoice); return; }
            const int end = large(ui, at.x() + 9, at.y() + 8, 166, v.name, Words) / Dot;
            if (v.typing) ui.fill(D::At(at.x() + 11 + end, at.y() + 5, 1, 14), 0xFFFBEB18);
        });
        page.touch("field", r);
    }
    // (the choices are one piece: they change together, and a page keeps only so many)
    const std::vector<Choice> choices = choicesOf(v, s);
    for (const Choice& w : choices) page.touch(w.target, D::At(w.at.x(), w.at.y(), w.at.width(), w.at.height()));
    PictureKey all("pokedex.search.choices");
    all << int(v.row) << v.focus << v.order << v.color << v.shape << v.keys;
    for (int type : v.types) all << type;
    for (const PokedexSearchView::Found& f : v.first) all << f.target << f.name << f.picture.cacheKey();
    page.piece(D::At(266, v.row == PokedexSearchView::Name ? 75 : 49, 184, s.foot - (v.row == PokedexSearchView::Name ? 75 : 49)), all, [&](UiPainter& fine) {
        UiPainter ui = fine.at(Dot);
        for (const Choice& w : choices)
        {
            const bool on = w.target == v.focus;
            DrawChoice(ui, w.at, on);
            if (w.checks) DrawCheck(ui, w.at.x() + 2, w.at.y() + (w.at.height() - 17) / 2, on, w.chosen);
            w.draw(ui, on);
        }
    });

    page.piece(QRect(34, 944, 1852, 102), PictureKey("pokedex.search.foot"), [&](UiPainter& fine) { bar(fine, page.high()); }, FootOf(page));
    tips(page, says, 80, 1660);
    signs(page);
}
