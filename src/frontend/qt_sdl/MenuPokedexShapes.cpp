#include "MenuPokedexShapes.h"

#include <algorithm>
#include <cmath>

#include "MenuBagShapes.h"
#include "PageFoot.h"

using namespace PokedexColours;

namespace
{
constexpr QRect FootPiece(34, 944, 1852, 102), Foot(40, 944, 1840, 96), Close(1668, 948, 88, 88), Back(1760, 948, 108, 88);

QRect WindowOf(int high) { return QRect(34, 34, 1852, high - 68); }
// ... for a piece at the foot, which FootOf moves
QRect WindowAtFoot(int high) { return WindowOf(high).translated(0, PixelCanvas::High - high); }

QRgb mix(QRgb a, QRgb b, double share)
{
    auto one = [&](int x, int y) { return int(std::lround(x * (1 - share) + y * share)); };
    return qRgb(one(qRed(a), qRed(b)), one(qGreen(a), qGreen(b)), one(qBlue(a), qBlue(b)));
}
}

namespace PokedexShapes
{
int large(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiPainter::Align align) { return ui.text(QRect(D::At(x, y) - QPoint(0, 10), QSize(wide * Dot, 60)), words, ink, UiType::Large, align); }
int note(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiPainter::Align align) { return ui.text(QRect(D::At(x, y) - QPoint(0, 4), QSize(wide * Dot, 30)), words, ink, UiType::Note, align); }

void fitted(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiPainter::Align align)
{
    const QRect r(D::At(x, y) - QPoint(0, 10), QSize(wide * Dot, 60));
    for (UiType type : {UiType::Large, UiType::Body})
        if (ui.width(words, type) <= r.width()) { ui.text(r, words, ink, type, align); return; }
    ui.text(r, words, ink, UiType::Note, align);
}

void block(UiPainter& ui, int x, int y, int wide, int high, const QString& words, UiInk ink)
{
    const QRect r(D::At(x, y) - QPoint(0, 10), QSize(wide * Dot, high * Dot + 10));
    for (UiType type : {UiType::Large, UiType::Body, UiType::Note})
    {
        const int gap = type.scale == UiType::Large.scale ? 4 : 0, lines = int(ui.lines(words, r.width(), type).size());
        if (lines * UiText::High(type) + (lines - 1) * gap > r.height() && type.scale != UiType::Note.scale) continue;
        ui.paragraph(r, words, ink, type, gap);
        return;
    }
}

void sign(UiPainter& ui, int x, int y, int type) { ui.picture(D::At(x, y), Dot, BagShapes::TypeSign(type)); }

// ---- grounds -------------------------------------------------------------------------------------------
void grid(UiDots& d, int x0, int y0, int x1, int y1, const Paper& c)
{
    d.each(x0, y0, x1, y1, [&](int x, int y) { return x % 8 == 6 || y % 8 == 0 ? c.line : c.face; });
}

// A rim, a dark line in it, then what is behind it at 30 %, lit along the top; two bright dots at its left
void box(UiDots& d, int x0, int y0, int x1, int y1, bool gold, double strength)
{
    constexpr QRgb Shade = 0xFF181C22, Line = 0xFF181818, Glass = 0xFF2E3535, White = 0xFFFFFFFF;
    const auto cut = [&](int x, int y, int k) { return std::min(x - x0, x1 - 1 - x) + std::min(y - y0, y1 - 1 - y) - 2 * k < 3 - k; };
    d.over(x0, y0, x1, y1, [&](int x, int y, QRgb now) {
        if (cut(x, y, 0)) return now;
        const int in = std::min({x - x0, x1 - 1 - x, y - y0, y1 - 1 - y});
        if (in == 0 || cut(x, y, 1)) return gold ? BoxRim : mix(now, Shade, .75);
        if (in == 1) return mix(now, Line, .8);
        QRgb c = mix(now, Glass, strength);
        if (in == 2) c = mix(c, White, .14);
        return y - y0 < 4 ? mix(c, White, .22) : c;
    });
    d.rect(x0 + 4, y0 + 3, x0 + 6, y0 + 5, BoxLight);
}

void plate(UiDots& d, int x, int y, int wide, int high, int tab, int stripes)
{
    for (int k = 0; k < 6; k++)
    {
        d.rect(x, y + k, x + tab + k, y + k + 1, Black);
        d.rect(x + tab + k, y + k, x + tab + k + 1, y + k + 1, Edge);
    }
    for (int s = 0; s < stripes; s++)
        for (int k = 1; k < 5; k++)
        {
            const int at = x + tab - 3 - 3 * (stripes - s) + k;
            d.rect(at, y + k, at + 2, y + k + 1, Stripe);
            d.rect(at + 2, y + k, at + 3, y + k + 1, StripeSoft);
        }
    y += 6;
    d.rect(x, y, x + wide, y + high, Black);
    d.rect(x + 1, y + 1, x + wide - 1, y + high - 1, CardLine);
    d.rect(x + 2, y + 2, x + wide - 2, y + high - 2, Card);
}

void rail(UiDots& d, int x0, int x1, int y)
{
    d.rect(x0 + 1, y, x1 - 1, y + 4, CardSoft);
    d.rect(x0, y + 1, x1, y + 3, CardSoft);
}

void raster(UiDots& d, int x0, int y0, int x1, int y1)
{
    d.over(x0, y0, x1, y1, [&](int x, int y, QRgb now) { return (x - x0) % 4 && (y - y0) % 4 ? CardSoft : now; });
}

void panel(UiDots& d, int top, int foot)
{
    for (int k = 0; k < 6; k++)
    {
        d.rect(0, top + k, 50 + k, top + k + 1, Black);
        d.rect(50 + k, top + k, 51 + k, top + k + 1, Edge);
    }
    for (int s = 0; s < 4; s++)
        for (int k = 1; k < 5; k++)
        {
            const int at = 39 + 3 * s + k;
            d.rect(at, top + k, at + 2, top + k + 1, Stripe);
            d.rect(at + 2, top + k, at + 3, top + k + 1, StripeSoft);
        }
    d.rect(0, top + 6, Wide, foot - 3, Black);
    d.rect(0, top + 7, Wide, foot - 4, Panel);
}

void stage(UiDots& d, int top, int foot, const Stage& c)
{
    const int middle = (top + foot + 3) / 2;
    d.each(0, top + 3, Wide, foot, [&](int x, int y) {
        const int left = c.from + (std::abs(y - middle) + 1) / 2, in = ((x - left) % 64 + 64) % 64;
        const bool dot = y % 2 == 1 && (x + (y - top - 3) / 2) % 2 == 0;
        if (c.narrow ? in < 31 : in >= 32) return dot ? c.lightDot : c.light;
        return dot ? c.darkDot : c.dark;
    });
    for (int y : {top, foot})
        for (int k = 0; k < 3; k++) d.rect(0, y + k, Wide, y + k + 1, k == 1 ? c.line : c.edge);
}

void listHead(UiDots& d)
{
    constexpr QRgb Bands[] = {0xFF696969, 0xFF929292, 0xFF929292, 0xFFBABABA};   // under the gold line, down to the white
    constexpr int Slant = 366, Right = Slant + 24;
    d.rect(0, 0, Wide, 48, Black);
    for (int side = 0; side < 2; side++)
    {
        const int x0 = side ? Right : 0, x1 = side ? Wide : Slant, line = side ? 6 : 22;
        d.rect(x0, line, x1, line + 1, GoldLine);
        for (int k = 0; k < 4; k++) d.rect(x0, line + 2 + k, x1, line + 3 + k, Bands[k]);
        d.rect(x0, line + 6, x1, 47, CardSoft);
    }
    d.rect(Slant, 28, Right, 47, CardSoft);
    d.rect(0, 47, Wide, 48, Bands[1]);
    d.rect(3, 7, 5, 17, 0xFF9A7110);
    d.rect(3, 8, 5, 16, GoldLine);
}

// ---- a page's pieces -----------------------------------------------------------------------------------
QRect piece(int x, int y, int wide, int high)
{
    // (at the page's left and right end it has the window's edge too)
    const int left = x == 0 ? 6 : 0, right = x + wide == Wide ? 6 : 0;
    return D::At(x, y, wide, high).adjusted(-left, 0, right, 0);
}

void ground(UiPage& page, const QRect& r, const PictureKey& key, QRgb face, const std::function<void(UiDots&)>& draw, const std::function<void(UiPainter&)>& over)
{
    const QRect window = WindowOf(page.high());
    page.piece(r, key, [&, window](UiPainter& ui) {
        ui.window(window, UiGround::Flat(face), Rim);
        UiDots d(r & QRect(40, 40, 1840, page.high() - 80));
        draw(d);
        d.onto(ui);
        if (over) over(ui);
    });
}

const Paper& paperOf(PokedexPage page)
{
    static constexpr const Paper* Papers[] = {&Red, &Orange, &Purple, &Blue, &Pink};
    return *Papers[int(page)];
}

void entryHead(UiPage& page, const PokedexEntryView& e)
{
    static constexpr const char* Names[] = {"INFO", "AREA", "CRY", "FORMS", "MEGA"};
    const Paper& c = paperOf(e.page);
    const QRect r(34, 34, 1852, 102);
    ground(page, r, PictureKey("pokedex.head") << int(e.page) << e.said, c.face, [&](UiDots& d) {
        grid(d, 0, 0, Wide, HeadHigh, c);
        d.rect(0, 0, 356, HeadHigh, Black);
        d.rect(0, 22, 356, 23, Yellow);
        d.rect(404, 0, Wide, 4, Black);
        d.rect(404, 2, Wide, 3, Yellow);
    }, [&](UiPainter& ui) {
        ui.part(D::At(356, 0), Dot, "dex.head.slant");
        ui.part(D::At(0, 0), Dot, "dex.head.stripes", {{"stripe", c.stripe}, {"shade", c.shade}});
        const int from = 17 + large(ui, 17, 7, 80, Names[int(e.page)], PageName) / Dot + 12;
        if (!e.said.isEmpty()) fitted(ui, from, 7, 352 - from, e.said, OnPicked);
    });
}

void bar(UiPainter& page, int high)
{
    page.window(WindowAtFoot(high), UiGround::Flat(Black), Rim);
    UiPainter ui = page.at(Dot);
    ui.promptBar(Foot);
    ui.part(QPoint(1688, 960), Dot, "sign.close");
    ui.part(QPoint(1784, 960), Dot, "sign.back");
}

void entryFoot(UiPage& page, const PokedexEntryView& e, const UiPrompts& says)
{
    struct Tab { PokedexPage page; const char *name, *target; };
    static constexpr Tab Tabs[] = {{PokedexPage::Info, "dex.tab.info", "tab:0"}, {PokedexPage::Area, "dex.tab.area", "tab:1"}, {PokedexPage::Cry, "dex.tab.cry", "tab:3"},
                                   {PokedexPage::Forms, "dex.tab.forms", "tab:2"}, {PokedexPage::Mega, "dex.tab", "tab:4"}};
    // the word on MEGA's, in the letters of the game's four
    static const std::vector<const char*> Mega = {"X...X.XXXX..XXX..XX.", "XX.XX.X....X....X..X", "X.X.X.XXX..X.XX.XXXX", "X...X.X....X..X.X..X", "X...X.X....X..X.X..X", "X...X.XXXX..XXX.X..X"};
    page.piece(FootPiece, PictureKey("pokedex.foot") << int(e.page) << e.mega, [&](UiPainter& fine) {
        bar(fine, page.high());
        UiPainter ui = fine.at(Dot);
        ui.part(D::At(4, 229), Dot, "sign.up");
        ui.part(D::At(28, 229), Dot, "sign.down");
        for (int i = 0; i < (e.mega ? 5 : 4); i++)
        {
            const bool on = Tabs[i].page == e.page;
            ui.part(D::At(48 + 32 * i, FootTop, 32, 24), qPrintable(QString(Tabs[i].name) + (on ? ".on" : "")));
            if (Tabs[i].page == PokedexPage::Mega) ui.pixels(D::At(48 + 32 * i + 6, FootTop + 9), Dot, Mega, {{'X', on ? 0xFFFBFBFB : 0xFFB2B2B2}});
        }
    }, FootOf(page));
    page.touch("up", D::At(0, FootTop, 24, 24), FootOf(page));
    page.touch("down", D::At(24, FootTop, 24, 24), FootOf(page));
    for (int i = 0; i < (e.mega ? 5 : 4); i++) page.touch(Tabs[i].target, D::At(48 + 32 * i, FootTop, 32, 24), FootOf(page));
    tips(page, says, D::At(e.mega ? 212 : 190, 0).x(), Close.x() - 4);
    signs(page);
}

void tips(UiPage& page, const UiPrompts& says, int from, int to)
{
    if (says.empty()) return;
    const QRect r(from, 968, to - from, UiPrompts::High);
    page.piece(r, PictureKey("pokedex.tips") << says.key(), [&](UiPainter& ui) { says.draw(ui, r); }, FootOf(page));
}

void begin(UiPage& page)
{
    page.back(UiColours::Shade);
    page.touch("window", WindowOf(page.high()));   // (first: what stands on it is felt before it)
}

void signs(UiPage& page)
{
    page.touch("close", Close, FootOf(page));
    page.touch("back", Back, FootOf(page));
}

void pill(UiPainter& ui, int x, int y, const char* part, const QString& words)
{
    ui.part(D::At(x, y), Dot, part);
    large(ui, x + 22, y + 3, 38, words, OnPill);
}

void sprite(UiPage& page, const PokedexSprite& s, const QRect& room, int middle, bool turned)
{
    if (s.image.isNull()) return;
    // as large as it has room, in whole pixels
    const QSize own = s.from.size();
    const int scale = std::clamp(std::min(room.width() * Dot / std::max(1, own.width()), room.height() * Dot / std::max(1, own.height())), 1, Dot);
    const QRect r = D::At(room.x(), room.y(), room.width(), room.height());
    page.piece(r, PictureKey("pokedex.sprite") << s.image.cacheKey() << s.from.x() << s.from.y() << own.width() << own.height() << turned << middle, [&](UiPainter& ui) {
        const QImage part = s.image.copy(s.from);
        ui.picture(QPoint(D::At(middle, 0).x() - own.width() * scale / 2, r.y() + r.height() - own.height() * scale), scale, turned ? part.transformed(QTransform::fromScale(-1, 1)) : part);
    });
}

void moving(QPainter& p, UiPage& page, const QRect& view, double pushed, const std::function<void()>& draw)
{
    p.save();
    if (pushed > 0) p.setClipRect(page.toWindow(D::At(view.x(), view.y(), view.width(), view.height())), Qt::IntersectClip);
    draw();
    p.restore();
}

void touchMoving(UiPage& page, const QString& name, const QRect& row, int up, const QRect& view)
{
    if (name.isEmpty()) return;
    const QRect r = D::At(row.x(), row.y(), row.width(), row.height()).translated(0, -up) & D::At(view.x(), view.y(), view.width(), view.height());
    if (!r.isEmpty()) page.touch(name, r);
}

Hold holdOf(int rows, double first, int seen, int all)
{
    const int high = std::max(8, rows * seen / std::max(1, all));
    return {all > seen ? int(std::lround((rows - high) * std::clamp(first / (all - seen), 0.0, 1.0))) : 0, high};
}
}
