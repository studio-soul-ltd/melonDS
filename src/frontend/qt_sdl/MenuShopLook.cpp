#include "MenuShopLook.h"

#include <algorithm>

#include <QPainterPath>

using namespace BagShapes;

// What only the Shop has
namespace ShopColours
{
constexpr QRgb View = 0xFF101018, ViewRim = 0xFF383838, ViewLine = 0xFFFBFBFB;   // the frame round the counter
constexpr UiInk Place = {0xFFFBFBFB, 0xFF505050}, Bonus = {0xFFF8D038, 0xFF503800};
constexpr QRgb Asking = 0x80080818;                                               // as BagShapes::Dim, over the map
}
using namespace ShopColours;

namespace
{
using Side = ShopView::Side;
constexpr int Large = 4;

// ---- where things stand ----------------------------------------------------------------------------
constexpr QRect ViewFrame(78, 154, 608, 740), ViewHole(86, 162, 592, 652), ViewPlace(86, 838, 592, 30);
constexpr int KindsAt = 154, KindHigh = 60, KindGap = 20, KindGapNarrow = 12, KindWide = 272, KindsHigh = 84;   // KindsHigh: the list begins so much lower
constexpr int BoxAsking = 598, BoxAskingFive = 602;   // the item's box while a number is asked for, clear of the last row

constexpr QRect Answers(1418, 48, 432, 288), Speech(12, 776, 1896, 292), ClerkTips(40, 711, 1100, UiPrompts::High), ClerkMoney(40, 48, 608, 96);
constexpr int SpeechTail = 1268;                      // the clerk is up to the left of it

int Down(Side side) { return side == Side::Counter ? KindsHigh : 0; }
QRect RowPlace(Side side, int i) { return RowAt(i).translated(0, Down(side)); }
QRect BarOf(Side side) { return Bar.adjusted(0, Down(side), 0, side == Side::Counter ? -8 : 0); }

std::vector<QRect> KindsPlace(int count)
{
    // (four and fewer as in the approved picture; five share the row)
    const int gap = count > 4 ? KindGapNarrow : KindGap, wide = count > 4 ? (Box.width() - (count - 1) * gap) / count / 2 * 2 : KindWide;
    std::vector<QRect> at;
    for (int i = 0; i < count; i++) at.emplace_back(Box.x() + i * (wide + gap), KindsAt, wide, KindHigh);
    return at;
}

// ---- the page --------------------------------------------------------------------------------------
void DrawPage(UiPainter& ui, const RomArt& art, bool rosa, const ShopView& v)
{
    const bool counter = v.side == Side::Counter;
    Page(ui, rosa, v.title, v.right, counter ? QString() : v.money);
    if (!counter)
    {
        Pockets(ui, art, rosa, v.pocket);
        if (v.ask) MoneyPlate(ui, Plate, v.money);
        else ui.plate(Plate, v.pocketName, true);
        return;
    }
    ui.window(ViewFrame, UiGround::Flat(View), ViewRim);
    ui.fill(QRect(ViewHole.x(), ViewHole.y() + ViewHole.height(), ViewHole.width(), 2), ViewLine);
    ui.text(ViewPlace, v.place, ShopColours::Place, UiType::Note, UiPainter::Centre);
    MoneyPlate(ui, Plate, v.money);
    const std::vector<QRect> at = KindsPlace(int(v.kinds.size()));
    for (size_t i = 0; i < at.size(); i++) ui.toggle(at[i], v.kinds[i].words, v.kinds[i].on, false, v.kinds[i].icon);
}

void AddPage(PictureKey& key, const ShopView& v)
{
    key << v.side << v.title << v.right << v.money << v.place << v.pocket << v.pocketName << bool(v.ask) << v.kinds.size();
    for (const ShopView::Kind& k : v.kinds) key << k.words << k.icon.cacheKey() << k.on;
}

// "In Bag 10 > 21"
void DrawSum(UiPainter& ui, QPoint at, UiInk ink, const QString& what, const QString& now, const QString& then)
{
    constexpr int Gap = 16, High = 30, Wide = 420;
    int x = at.x();
    auto word = [&](const QString& words) { x += ui.text(QRect(x, at.y(), at.x() + Wide - x, High), words, ink, UiType::Note) + Gap; };
    word(what);
    word(now);
    ui.pixels(QPoint(x, at.y() + 8), 2, {"##...", ".##..", "..##.", "...##", "..##.", ".##..", "##..."}, {{'#', ink.letter}});
    x += 5 * 2 + Gap;
    word(then);
}

void DrawBox(UiPainter& ui, bool rosa, const QRect& r, const ShopView& v)
{
    const UiInk ink = UiInks::InBox(rosa);
    ui.itemBox(r, v.name);
    if (!v.name.isEmpty()) ui.icon(UiPainter::Well(r), 2, v.icon);
    const QRect line(r.x() + 42, r.y() + 16, r.width() - 84, 30);
    ui.text(line, v.left, ink, UiType::Note);
    ui.text(line, v.corner, ink, UiType::Note, UiPainter::Right);
    if (!v.ask)
    {
        ui.paragraph(UiPainter::BoxWords(r), v.words, ink, UiType::Note, UiPainter::BoxGap);
        return;
    }
    DrawSum(ui, r.topLeft() + QPoint(38, 150), ink, "In Bag", v.sums.bagNow, v.sums.bagThen);
    DrawSum(ui, r.topLeft() + QPoint(438, 150), ink, "Money", v.sums.moneyNow, v.sums.moneyThen);
    ui.text(QRect(r.x() + 38, r.y() + 190, 600, 30), v.sums.bonus, Bonus, UiType::Note);
    ui.text(QRect(r.x() + 658, r.y() + 190, r.width() - 700, 30), v.sums.most, ink, UiType::Note, UiPainter::Right);
}

void AddBox(PictureKey& key, const ShopView& v)
{
    key << v.name << v.words << v.left << v.corner << v.icon.cacheKey() << bool(v.ask) << v.sums.bagNow << v.sums.bagThen << v.sums.moneyNow << v.sums.moneyThen << v.sums.bonus << v.sums.most;
}

void DrawScroll(UiPainter& ui, const ShopView& v)
{
    constexpr int Fine = 100;   // (a list on its way stands between two rows)
    const int rows = ShopLook::RowsOf(v.side);
    ui.scrollBar(BarOf(v.side), qRound((v.top + v.pushed) * Fine), rows * Fine, std::max(v.all, rows) * Fine);
}
}

QRect ShopLook::ListOf(ShopView::Side side) { return QRect(List.x(), List.y() + Down(side), List.width(), RowsOf(side) * RowStep - RowStep + RowAt(0).height()); }
QRect ShopLook::BarFeltOf(ShopView::Side side) { return BarOf(side).adjusted(BarFelt.x() - Bar.x(), -10, BarFelt.x() + BarFelt.width() - Bar.x() - Bar.width(), 10); }

void ShopLook::PaintClerk(QPainter&, UiPage& page, const RomArt& art, const ClerkView& v, const UiPrompts& tips)
{
    constexpr UiPlace Corner = {UiPlace::Right, UiPlace::Top}, Money = {UiPlace::Left, UiPlace::Top};
    page.piece(ClerkMoney, PictureKey("shop.money") << v.money, [&](UiPainter& ui) { MoneyPlate(ui, ClerkMoney, v.money); }, Money);
    if (!tips.empty()) page.piece(ClerkTips, PictureKey("shop.clerktips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, ClerkTips, UiPainter::Left, true); }, UiPage::Foot);
    constexpr int Over = UiPainter::Tail::Over * Large, LineStep = 100;
    page.piece(Speech.adjusted(0, -Over, 0, 0), PictureKey("shop.speech") << v.words, [&](UiPainter& ui) {
        ui.at(Large).speech(Speech, {UiPainter::Tail::ToLeft, SpeechTail});
        const QStringList lines = UiText::Wrap(art, v.words, Speech.width() - 104, UiType::Speech);
        for (int i = 0; i < std::min(2, int(lines.size())); i++)
            ui.text(QRect(Speech.x() + 52, Speech.y() + 44 + i * LineStep, Speech.width() - 104, UiText::High(UiType::Speech)), lines[i], UiInks::Speech, UiType::Speech);
    }, UiPage::Foot);
    struct Answer { const char *target, *words; };
    constexpr Answer All[] = {{"shop.menu.buy", "BUY"}, {"shop.menu.sell", "SELL"}, {"shop.menu.bye", "NO THANKS!"}};
    const std::vector<QRect> at = UiPainter::Stack(QPoint(Answers.x() + Answers.width(), Answers.y() + Answers.height()), 3, QSize(Answers.width(), Answers.height() / 3));
    for (int i = 0; i < 3; i++)
    {
        const bool picked = i == v.picked;
        page.piece(at[i], PictureKey("shop.answer") << i << picked, [&](UiPainter& ui) { ui.at(Large).pill(at[i], All[i].words, picked ? UiState::Picked : UiState::Plain, UiPainter::Left); }, Corner);
        page.touch(All[i].target, at[i], Corner);
    }
}

void ShopLook::Paint(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const ShopView& v, const UiPrompts& tips)
{
    const bool counter = v.side == Side::Counter;
    const int seen = RowsOf(v.side) * Columns;
    PictureKey frame(v.ask ? "shop.asks" : "shop.page"), box("shop.box");
    AddPage(frame, v);
    AddBox(box, v);
    auto row = [&](int i, bool picked, QPointF up = {}) {
        PictureKey one("bag.row");
        v.rows[i].add(one);
        const QRect r = RowPlace(v.side, i);
        page.piece(r, one << picked, [&](UiPainter& ui) { Row(ui, r, v.rows[i], picked); }, UiPage::Middle, up);
    };

    // the page and what is behind it leave the view of the map open
    p.save();
    if (counter)
    {
        QPainterPath open;
        open.addRect(page.toWindow(page.all()).adjusted(-9999, -9999, 9999, 9999));
        open.addRect(page.toWindow(ViewHole));
        p.setClipPath(open, Qt::IntersectClip);
    }
    page.back(UiColours::Shade);
    if (v.ask)
    {
        // all of it in one piece, dimmed: what is asked lies over it
        frame << v.top << v.all;
        for (const BagRow& r : v.rows) r.add(frame);
    }
    page.piece(Window, frame, [&](UiPainter& ui) {
        DrawPage(ui, art, rosa, v);
        if (!v.ask) return;
        for (int i = 0; i < std::min(seen, int(v.rows.size())); i++) Row(ui, RowPlace(v.side, i), v.rows[i], false);
        DrawScroll(ui, v);
        Dim(ui);
        MoneyPlate(ui, Plate, v.money);
    });
    p.restore();
    if (!tips.empty()) page.piece(Tips, PictureKey("bag.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips); });

    if (v.ask)
    {
        if (counter) page.piece(ViewHole, PictureKey("shop.dimmed"), [&](UiPainter& ui) { ui.fill(ViewHole, Asking); });
        if (v.picked >= 0 && v.picked < std::min(seen, int(v.rows.size()))) row(v.picked, true);
        const QRect at(Box.x(), counter ? BoxAsking : BoxAskingFive, Box.width(), Box.height());
        page.piece(at, box, [&](UiPainter& ui) { DrawBox(ui, rosa, at, v); });
        Ask(page, art, v.ask);
        return;
    }

    page.touch("shop.window", Window);
    if (counter)
    {
        const std::vector<QRect> at = KindsPlace(int(v.kinds.size()));
        for (size_t i = 0; i < at.size(); i++) page.touch(v.kinds[i].target, at[i]);
    }
    else
    {
        for (const auto& [target, pocket] : v.pockets) page.touch(target, PocketAt(pocket));
        page.touch("shop.prev", PlateLeft);
        page.touch("shop.next", PlateRight);
    }

    // the rows, each a piece of its own that the list moves: cut off at its ends while it is on its way
    const QPointF up(0, -v.pushed * RowStep);
    const QRectF list = page.toWindow(ListOf(v.side));
    p.save();
    if (v.pushed > 0) p.setClipRect(list, Qt::IntersectClip);
    for (int i = 0; i < int(v.rows.size()); i++)
    {
        row(i, i == v.picked, up);
        const QRect r = RowPlace(v.side, i);
        const QRectF at = page.toWindow(r).translated(up * page.unit()) & list;
        if (at.height() > page.unit() * RowStep / 4) page.touch(v.rows[i].target, r, UiPage::Middle, up);
    }
    p.restore();
    page.piece(BarOf(v.side).adjusted(-4, 0, 4, 0), PictureKey("shop.scroll") << v.top << v.pushed << v.all << v.side, [&](UiPainter& ui) { DrawScroll(ui, v); });
    page.piece(Box, box, [&](UiPainter& ui) { DrawBox(ui, rosa, Box, v); });
    page.piece(Message | Close | Back | Message.adjusted(0, 0, 0, 4), PictureKey("shop.foot") << v.said, [&](UiPainter& ui) {
        Said(ui, v.said);
        ui.octagon(Close, 9, UiState::Plain, "sign.close");
        ui.octagon(Back, 9, UiState::Plain, "sign.back");
    });
    page.touch("shop.close", Close);
    page.touch("shop.back", Back);
}
