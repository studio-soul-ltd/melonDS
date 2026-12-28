#include "MenuPokedexLook.h"

#include <algorithm>

#include "MenuPokedexShapes.h"
#include "PageFoot.h"

using namespace PokedexColours;
using namespace PokedexShapes;

namespace PokedexLook
{
Rows::Rows(int high, bool phone) : foot(FootTop - (PixelCanvas::High - high + Dot - 1) / Dot), low(high < PixelCanvas::High), phone(phone) {}

// As approved seven rows, 24 apart; on a low page closer, as many as there is room for
List::List(int high, bool phone) : Rows(high, phone), top(low ? 51 : 53), step(24), rows(7)
{
    if (!low) return;
    constexpr int Least = 23;
    rows = std::min(7, (foot - top + 2) / Least);
    step = std::min(24, (foot - top + 2) / rows);
}
}
using namespace PokedexLook;

namespace
{
// ---- the list ------------------------------------------------------------------------------------------
constexpr Stage ListStage = {0xFF694908, 0xFFE39A00, 0xFF494949, 0xFF414141, 0xFF414141, 0xFF383838, 8, false};
constexpr QRgb Grid = 0xFF202020, GridLine = 0xFF101010, Under = 0xFF9A1810;

// The left side: the picture on the stage, the card under it. On a low page a card of two lines
struct Stand
{
    explicit Stand(const List& l) : low(l.low), stage(low ? 48 : 64), end(low ? l.foot - 53 : 131), card(low ? l.foot - 48 : 148), high(low ? 40 : 66) {}
    QRect room() const { return QRect(20, low ? 52 : 56, 178, (low ? end - 3 : 119) - (low ? 52 : 56)); }
    bool low;
    int stage, end, card, high;        // the card's tab begins there
};

void DrawListGround(UiDots& d, const List& l, const Stand& s)
{
    d.each(0, 48, Wide, s.stage, [&](int x, int y) { return x % 8 == 6 || (y - 55) % 8 == 0 ? GridLine : Grid; });
    grid(d, 0, s.end, Wide, l.foot + 1, Red);
    d.rect(0, s.end + 3, Wide, s.end + 6, Red.line);
    d.each(0, s.end + 6, Wide, s.end + 7, [](int x, int) { return x % 8 == 6 ? Red.line : Under; });
    stage(d, s.stage, s.end, ListStage);
    plate(d, 14, s.card, 188, s.high, 34, 4);
    d.rect(16, s.card + 9, 200, s.card + (s.low ? 25 : 27), CardSoft);
    if (s.low) rail(d, 20, 196, s.card + 33);
    else for (int k = 0; k < 2; k++) rail(d, 20, 196, s.card + 35 + 18 * k);
}

constexpr UiInk Opens = {0xFFFBCB38, 0xFF826118};   // as the brackets round the picture

void DrawListRow(UiPainter& ui, const QRect& at, const PokedexListView::Row& r)
{
    using Tones = RomArt::Tones;
    static const Tones Plain;
    static const Tones Caught = {{"face", 0xFF513020}, {"shade", 0xFFE3AA51}, {"gold", 0xFFEBD39A}, {"light", 0xFFFBF3DB}, {"ring", 0xFF926920}, {"ring2", 0xFFC3A208},
                                 {"red", 0xFFFB6161}, {"red2", 0xFFBA5959}, {"white", 0xFFA2A2A2}, {"white2", 0xFF797979}};
    static const Tones Seen = {{"face", 0xFF513020}, {"shade", 0xFFE3AA51}, {"gold", 0xFFEBD39A}, {"light", 0xFFFBF3DB}, {"ring", 0xFF926920}, {"ring2", 0xFFC3A208}};
    static const Tones Unseen = {{"face", 0xFF513020}, {"shade", 0xFFE3AA51}, {"gold", 0xFFEBD39A}, {"light", 0xFFFBF3DB}, {"ring", 0xFF795120}, {"ring2", 0xFFA28A08}};
    const bool known = !r.name.isEmpty();
    const UiInk ink = r.picked ? OnPicked : OnRow;
    // (its outline's first column is left of the row)
    ui.part(D::At(at.x() - 1, at.y(), at.width() + 1, at.height()), !known ? "dex.entry.unseen" : r.caught ? "dex.entry.caught" : "dex.entry.seen",
            !r.picked ? Plain : !known ? Unseen : r.caught ? Caught : Seen);
    // the picture stands in its frame, which cuts its feet
    if (known && !r.picture.isNull()) ui.picture(D::At(at.x() + 4, at.y() - 10), Dot, r.picture, QRect(3, 0, 27, 29));
    large(ui, at.x() + 55, at.y() + 5, 26, r.number, ink);
    const int types = int(r.types.size());
    fitted(ui, at.x() + 83, at.y() + 5, (types ? 214 - 38 * types - 3 : 214) - 83, known ? r.name : QString("?????"), ink);
    for (int k = 0; k < types; k++) sign(ui, at.x() + 214 - 38 * (types - k), at.y() + 5, r.types[k]);
}
}

void PokedexLook::PaintList(QPainter& p, UiPage& page, const PokedexListView& v, const UiPrompts& says, const UiPrompts& opens)
{
    const List at(page.high(), page.onPhone());
    const Stand s(at);
    begin(page);
    const QRect head(34, 34, 1852, 198);
    ground(page, head, PictureKey("pokedex.list.head") << v.title << v.said << v.seen << v.caught, Red.face, listHead, [&](UiPainter& ui) {
        ui.part(D::At(366, 0), Dot, "dex.title.slant");
        large(ui, 8, 7, 340, v.title, Head);
        fitted(ui, 8, 30, 200, v.said, Dark);
        large(ui, 212, 30, 40, "SEEN", Dark);
        large(ui, 256, 30, 40, QString::number(v.seen), Dark);
        large(ui, 320, 30, 66, "OBTAINED", Dark);
        large(ui, 390, 30, 40, QString::number(v.caught), Dark);
    });
    page.touch("mode", D::At(0, 0, 200, 24));

    PictureKey card("pokedex.list.ground");
    card << v.known << s.low << v.category << v.height << v.weight << v.empty << opens.key();
    ground(page, piece(0, 48, Wide, at.foot - 48), card, Red.face, [&](UiDots& d) { DrawListGround(d, at, s); }, [&](UiPainter& ui) {
        const bool any = !v.rows.empty();
        if (v.known)
        {
            ui.at(Dot).part(D::At(66, s.stage - (s.low ? 0 : 16), 84, s.low ? s.end - s.stage + 3 : 97), "dex.corners");
            opens.draw(ui, D::At(78, s.end + 2, 60, 13), UiPainter::Centre, Opens);
        }
        if (!v.known && any) large(ui, 0, (s.stage + s.end) / 2 - 3, 218, "Undiscovered", Undiscovered, UiPainter::Centre);
        if (!any) block(ui, 226, 96, 200, 34, v.empty, Words);
        fitted(ui, 18, s.card + 13, 180, v.known ? v.category : QString("?????"), OnCard, UiPainter::Centre);
        const QString height = v.known ? v.height : QString("???"), weight = v.known ? v.weight : QString("???");
        const int y = s.card + (s.low ? 30 : 32);
        large(ui, 26, y, 20, "HT", OnCard);
        large(ui, 46, y, s.low ? 44 : 144, height, OnCard, s.low ? UiPainter::Left : UiPainter::Right);
        large(ui, s.low ? 102 : 26, s.low ? y : y + 18, 20, "WT", OnCard);
        large(ui, s.low ? 122 : 46, s.low ? y : y + 18, s.low ? 68 : 144, weight, OnCard, UiPainter::Right);
    });
    if (v.known)
    {
        sprite(page, v.sprite, s.room(), 109, true);
        page.touch("picture", D::At(66, s.stage, 84, s.end - s.stage));
    }

    if (!at.phone) page.piece(D::At(449, 54, 7, 166), PictureKey("pokedex.list.bar") << v.first << v.pushed << v.all, [&](UiPainter& ui) {
        const QRect groove = D::At(451, 54, 3, 166);
        ui.fill(groove, HandleEdge);
        ui.fill(groove.adjusted(Dot, 0, -Dot, 0), Groove);
        if (v.all <= at.rows) return;
        const Hold h = holdOf(166, v.first + v.pushed, at.rows, v.all);
        ui.fill(D::At(450, 54 + h.from, 5, h.high), HandleEdge);
        ui.fill(D::At(451, 54 + h.from, 3, h.high - 1), Handle);
    });
    const int up = int(v.pushed * at.step * Dot + .5);
    moving(p, page, at.view(), v.pushed, [&] {
        for (int i = 0; i < int(v.rows.size()); i++)
        {
            const PokedexListView::Row& r = v.rows[i];
            const QRect row = at.row(i);
            PictureKey key("pokedex.row");
            key << r.number << r.name << r.picture.cacheKey() << r.caught << r.picked;
            for (int type : r.types) key << type;
            page.piece(D::At(row.x(), row.y() - 10, row.width(), row.height() + 10), key, [&](UiPainter& fine) { UiPainter ui = fine.at(Dot); DrawListRow(ui, row, r); }, UiPage::Middle, QPointF(0, -v.pushed * at.step * Dot));
        }
    });
    for (int i = 0; i < int(v.rows.size()); i++) touchMoving(page, v.rows[i].target, at.row(i), up, at.view());

    // the foot: SEARCH, a page up and down; on a phone the other list has a button (no L and R there)
    const bool other = page.onPhone() && !v.other.isEmpty();
    const QRect button = D::At(9, FootTop + 2, 78, 20), second = D::At(92, FootTop, 84, 24);
    page.piece(QRect(34, 944, 1852, 102), PictureKey("pokedex.list.foot") << (other ? v.other : QString()), [&](UiPainter& fine) {
        bar(fine, page.high());
        UiPainter ui = fine.at(Dot);
        ui.part(button, "dex.find");
        large(ui, 33, 233, 50, "SEARCH", OnButton);
        if (other)
        {
            ui.part(second, "dex.tab");
            ui.text(QRect(second.x(), second.y() + 32, second.width(), 30), v.other, OnButton, UiType::Note, UiPainter::Centre);
        }
        ui.part(D::At(355, 230), Dot, "sign.left");
        ui.part(D::At(379, 230), Dot, "sign.right");
    }, FootOf(page));
    page.touch("search", D::At(9, FootTop, 78, 24), FootOf(page));
    if (other) page.touch("mode.other", second, FootOf(page));
    page.touch("page:-1", D::At(352, FootTop, 24, 24), FootOf(page));
    page.touch("page:1", D::At(376, FootTop, 24, 24), FootOf(page));
    tips(page, says, 432, 1440);
    signs(page);
}

// ---- INFO ------------------------------------------------------------------------------------------------
namespace
{
constexpr QRgb Road = 0xFF929292, Tick = 0xFF717171, Notch = 0xFF494949;

// On a low page the picture's road begins at once under the bar, the looks stand on it, and the card has its lines
// closer together, height and weight on one
struct Info
{
    explicit Info(const Rows& r) : low(r.low), road(low ? 26 : 34), card(low ? 26 : 30), cardHigh(low ? 78 : 118), words(low ? r.foot - 57 : 164), foot(r.foot) {}
    QRect room() const { return low ? QRect(72, 28, 172, 68) : QRect(4, 26, 242, 71); }
    int middle() const { return low ? 158 : 125; }
    QRect look(int i) const { return low ? QRect(12 + 29 * (i % 2), 42 + 29 * (i / 2), 24, 24) : QRect(70 + 29 * i, 126, 24, 24); }
    bool low;
    int road, card, cardHigh, words, foot;
};

// The grey road and its rulers; it narrows by ten rows at both ends, the upper one at the right
void DrawRoad(UiDots& d, int top)
{
    d.rect(0, top + 1, Wide, top + 79, Road);
    d.each(0, top + 14, Wide, top + 18, [&](int x, int y) { return x % 8 == 2 || (x % 4 == 2 && (y == top + 14 + 1 || y == top + 14 + 2)) ? Tick : Road; });
    d.each(0, top + 64, Wide, top + 68, [&](int x, int y) { return x % 8 == 2 || (x % 4 == 2 && (y == top + 65 || y == top + 66)) ? Tick : Road; });
    for (int y = top + 5; y < top + 69; y += 3) d.rect(2, y, (y - top - 8) % 9 == 0 ? 5 : 4, y + 1, Tick);
    // what isn't road: over it at the right, under it at the left
    d.each(207, top, Wide, top + 10, [&](int x, int y) { return x - 207 < (y - top) / 2 ? Road : x % 8 == 6 || y % 8 == 0 ? Red.line : Red.face; });
    d.each(0, top + 70, 32, top + 80, [&](int x, int y) { return x - 22 >= (y - top - 70 + 1) / 2 ? Road : x % 8 == 6 || y % 8 == 0 ? Red.line : Red.face; });
    d.rect(0, top, 206, top + 1, Edge);
    d.rect(210, top + 10, Wide, top + 11, Edge);
    d.rect(0, top + 69, 22, top + 70, Edge);
    d.rect(27, top + 79, Wide, top + 80, Edge);
    for (int k = 1; k < 10; k++) d.rect(206 + k / 2, top + k, 207 + k / 2, top + k + 1, Edge);
    for (int k = 0; k < 10; k++) d.rect(22 + k / 2, top + 70 + k, 23 + k / 2, top + 71 + k, Edge);
    for (int k = 2; k < 10; k++)
    {
        d.rect(202 + k / 2, top + k, 204 + k / 2, top + k + 1, Notch);
        d.rect(25 + k / 2, top + 69 + k, 27 + k / 2, top + 70 + k, Notch);
    }
}

void DrawInfo(UiDots& d, const Info& at)
{
    grid(d, 0, HeadHigh, Wide, at.foot + 1, Red);
    DrawRoad(d, at.road);
    plate(d, 284, at.card, 166, at.cardHigh, 40, 4);
    const int y = at.card + 8;
    d.rect(286, y, 448, y + 18, CardSoft);
    if (at.low) { raster(d, 286, y + 32, 448, y + 45); for (int k = 0; k < 2; k++) rail(d, 290, 444, y + 50 + 13 * k); }
    else { raster(d, 286, y + 36, 448, y + 57); for (int k = 0; k < 3; k++) rail(d, 290, 444, y + 64 + 17 * k); }
    plate(d, 250, at.road + 36, 41, 37, 16, 2);
    raster(d, 252, at.road + 44, 289, at.road + 77);
    panel(d, at.words, at.foot);
}
}

void PokedexLook::PaintInfo(UiPage& page, const PokedexEntryView& e, const PokedexInfoView& v, const UiPrompts& says)
{
    const Info at(Rows(page.high(), page.onPhone()));
    begin(page);
    entryHead(page, e);
    PictureKey key("pokedex.info");
    key << v.number << e.name << v.category << v.height << v.weight << v.seen << v.words << v.artists << v.caught << v.footprint.cacheKey();
    for (int type : v.types) key << type;
    ground(page, piece(0, HeadHigh, Wide, at.foot - HeadHigh), key, Red.face, [&](UiDots& d) { DrawInfo(d, at); }, [&](UiPainter& ui) {
        if (v.caught) ui.part(D::At(257, at.road + 2), Dot, "dex.badge");
        const int y = at.card + 11;
        large(ui, 294, y, 34, v.number, OnCard);
        fitted(ui, 334, y, 110, e.name, OnCard);
        fitted(ui, 288, y + (at.low ? 17 : 18), 158, v.category, OnCard, UiPainter::Centre);
        const int types = int(v.types.size());
        for (int k = 0; k < types; k++) sign(ui, 367 - 19 * types + 1 + 38 * k, y + (at.low ? 30 : 38), v.types[k]);
        const int line = y + (at.low ? 45 : 56), step = at.low ? 13 : 17;
        large(ui, 298, line, 20, "HT", OnCard);
        large(ui, 318, line, at.low ? 40 : 122, v.height, OnCard, at.low ? UiPainter::Left : UiPainter::Right);
        large(ui, at.low ? 366 : 298, at.low ? line : line + step, 20, "WT", OnCard);
        large(ui, at.low ? 380 : 318, at.low ? line : line + step, at.low ? 60 : 122, v.weight, OnCard, UiPainter::Right);
        const int seen = line + (at.low ? 1 : 2) * step;
        large(ui, 298, seen, 40, "SEEN", OnCard);
        large(ui, 340, seen, 100, v.seen, OnCard, UiPainter::Right);
        if (!v.footprint.isNull()) ui.icon(D::At(270, at.road + 60) + QPoint(Dot / 2, Dot / 2), Dot, v.footprint);
        block(ui, 18, at.words + (at.low ? 9 : 12), 424, at.low ? 30 : 32, v.words, Words);
        note(ui, 18, at.words + (at.low ? 43 : 45), 424, v.artists, Artists);
    });
    sprite(page, e.sprite, at.room(), at.middle(), true);
    page.touch("picture", D::At(at.room().x(), at.room().y(), at.room().width(), at.room().height()));
    for (int i = 0; i < int(v.looks.size()); i++)
    {
        const PokedexInfoView::Look& w = v.looks[i];
        const QRect r = D::At(at.look(i).x(), at.look(i).y(), 24, 24);
        page.piece(r, PictureKey("pokedex.look") << w.words << w.there << w.on, [&](UiPainter& ui) {
            const UiState state = w.on ? UiState::Picked : w.there ? UiState::Plain : UiState::Locked;
            ui.octagon(r, 11, state);
            ui.text(r, w.words, UiInks::On(state), w.words.size() > 1 ? UiType::Note : UiType::Large, UiPainter::Centre);
        });
        if (w.there) page.touch(w.target, r);
    }
    entryFoot(page, e, says);
}
