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
// The frame round the counter goes from the head down to the money; under the hole in it the place's name
QRect ViewFrame(const Places& at) { return QRect(at.plate.x(), at.top, at.plate.width(), at.plate.y() - 16 - at.top); }
QRect ViewHole(const Places& at) { return ViewFrame(at).adjusted(8, 8, -8, -80); }
constexpr int KindHigh = 60, KindGap = 20, KindGapNarrow = 12, KindWide = 272, KindsHigh = 84;   // KindsHigh: the list begins so much lower

// The item's box while a number is asked for: clear of the last row. On a low page the question lies over its lower part, so
// what is in it stands higher there, on both sides of the picture
QRect BoxAsking(const Places& at) { return QRect(at.box.x(), at.list.y() + at.list.height() + (at.rows == 5 ? 0 : 4), at.box.width(), at.box.height()); }
struct SumsAt { int line, money, foot; };
SumsAt SumsOf(const Places& at) { return at.low ? SumsAt{76, 658, 118} : SumsAt{150, 438, 190}; }

constexpr QRect Answers(1418, 48, 432, 288), Speech(12, 776, 1896, 292), ClerkTips(40, 711, 1100, UiPrompts::High), ClerkMoney(40, 48, 608, 96);
constexpr int SpeechTail = 1268;                      // the clerk is up to the left of it

std::vector<QRect> KindsPlace(int count, int y)
{
    // (four and fewer as in the approved picture; five share the row)
    const int gap = count > 4 ? KindGapNarrow : KindGap, wide = count > 4 ? (Box.width() - (count - 1) * gap) / count / 2 * 2 : KindWide;
    std::vector<QRect> at;
    for (int i = 0; i < count; i++) at.emplace_back(Box.x() + i * (wide + gap), y, wide, KindHigh);
    return at;
}

// ---- the page --------------------------------------------------------------------------------------
void DrawPage(UiPainter& ui, const RomArt& art, bool rosa, const ShopView& v, const Places& at)
{
    const bool counter = v.side == Side::Counter;
    Page(ui, rosa, v.title, v.right, counter ? QString() : v.money, at.window);
    if (!counter)
    {
        Pockets(ui, art, rosa, v.pocket, at.pockets);
        if (v.ask) MoneyPlate(ui, at.plate, v.money);
        else ui.plate(at.plate, v.pocketName, true);
        return;
    }
    const QRect hole = ViewHole(at);
    const int foot = hole.y() + hole.height();
    ui.window(ViewFrame(at), UiGround::Flat(View), ViewRim);
    ui.fill(QRect(hole.x(), foot, hole.width(), 2), ViewLine);
    ui.text(QRect(hole.x(), foot + 24, hole.width(), 30), v.place, ShopColours::Place, UiType::Note, UiPainter::Centre);
    MoneyPlate(ui, at.plate, v.money);
    const std::vector<QRect> kinds = KindsPlace(int(v.kinds.size()), at.top);
    for (size_t i = 0; i < kinds.size(); i++) ui.toggle(kinds[i], v.kinds[i].words, v.kinds[i].on, false, v.kinds[i].icon);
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
    Arrow(ui, QPoint(x, at.y()), ink.letter);
    x += ArrowWide + Gap;
    word(then);
}

void DrawBox(UiPainter& ui, bool rosa, const QRect& r, const ShopView& v, const SumsAt& at)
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
    DrawSum(ui, r.topLeft() + QPoint(38, at.line), ink, "In Bag", v.sums.bagNow, v.sums.bagThen);
    DrawSum(ui, r.topLeft() + QPoint(at.money, at.line), ink, "Money", v.sums.moneyNow, v.sums.moneyThen);
    ui.text(QRect(r.x() + 38, r.y() + at.foot, 470, 30), v.sums.bonus, Bonus, UiType::Note);
    ui.text(QRect(r.x() + 658, r.y() + at.foot, r.width() - 700, 30), v.sums.most, ink, UiType::Note, UiPainter::Right);
}

void AddBox(PictureKey& key, const ShopView& v)
{
    key << v.name << v.words << v.left << v.corner << v.icon.cacheKey() << bool(v.ask) << v.sums.bagNow << v.sums.bagThen << v.sums.moneyNow << v.sums.moneyThen << v.sums.bonus << v.sums.most;
}

void DrawScroll(UiPainter& ui, const ShopView& v, const Places& at)
{
    constexpr int Fine = 100;   // (a list on its way stands between two rows; behind a question the rows stand whole)
    ui.scrollBar(at.bar, qRound((v.ask ? v.top : v.top + v.pushed) * Fine), at.rows * Fine, std::max(v.all, at.rows) * Fine);
}
}

Places ShopLook::PlacesOf(const UiPage& page, ShopView::Side side, int all) { return side == Side::Counter ? Places(page, all, 4, KindsHigh) : Places(page, all); }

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
    const Places at = PlacesOf(page, v.side, v.all);
    const int seen = std::min(at.rows * Columns, int(v.rows.size()));   // (without the one more of a list on its way)
    const QRect hole = ViewHole(at);
    PictureKey frame(v.ask ? "shop.asks" : "shop.page"), box("shop.box");
    AddPage(frame, v);
    AddBox(box, v);
    auto row = [&](int i, bool picked, QPointF up = {}) {
        PictureKey one("bag.row");
        v.rows[i].add(one);
        const QRect r = at.rowAt(i);
        page.piece(r, one << picked, [&](UiPainter& ui) { Row(ui, r, v.rows[i], picked); }, UiPage::Middle, up);
    };

    // the page and what is behind it leave the view of the map open
    p.save();
    if (counter)
    {
        QPainterPath open;
        open.addRect(page.toWindow(page.all()).adjusted(-9999, -9999, 9999, 9999));
        open.addRect(page.toWindow(hole));
        p.setClipPath(open, Qt::IntersectClip);
    }
    page.back(UiColours::Shade);
    if (v.ask)
    {
        // all of it in one piece, dimmed: what is asked lies over it
        frame << v.top << v.all;
        for (const BagRow& r : v.rows) r.add(frame);
    }
    page.piece(at.window, frame, [&](UiPainter& ui) {
        DrawPage(ui, art, rosa, v, at);
        if (!v.ask) return;
        for (int i = 0; i < seen; i++) Row(ui, at.rowAt(i), v.rows[i], false);
        if (!at.bar.isEmpty()) DrawScroll(ui, v, at);
        Dim(ui, at.window);
        MoneyPlate(ui, at.plate, v.money);
    });
    p.restore();
    if (!tips.empty()) page.piece(at.tips, PictureKey("bag.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, at.tips); });

    if (v.ask)
    {
        if (counter) page.piece(hole, PictureKey("shop.dimmed"), [&](UiPainter& ui) { ui.fill(hole, Asking); });
        if (v.picked >= 0 && v.picked < seen) row(v.picked, true);
        const QRect r = BoxAsking(at);
        page.piece(r, box, [&](UiPainter& ui) { DrawBox(ui, rosa, r, v, SumsOf(at)); });
        Ask(page, art, v.ask, at.raised);
        return;
    }

    page.touch("shop.window", at.window);
    if (counter)
    {
        const std::vector<QRect> kinds = KindsPlace(int(v.kinds.size()), at.top);
        for (size_t i = 0; i < kinds.size(); i++) page.touch(v.kinds[i].target, kinds[i]);
    }
    else
    {
        for (const auto& [target, pocket] : v.pockets) page.touch(target, PocketAt(pocket, at.pockets));
        page.touch("shop.prev", at.plateLeft());
        page.touch("shop.next", at.plateRight());
    }

    // the rows, each a piece of its own that the list moves: cut off at its ends while it is on its way
    const QPointF up(0, -v.pushed * at.step);
    const QRectF list = page.toWindow(at.list);
    p.save();
    if (v.pushed > 0) p.setClipRect(list, Qt::IntersectClip);
    for (int i = 0; i < int(v.rows.size()); i++)
    {
        row(i, i == v.picked, up);
        const QRect r = at.rowAt(i);
        const QRectF shown = page.toWindow(r).translated(up * page.unit()) & list;
        if (shown.height() > page.unit() * at.step / 4) page.touch(v.rows[i].target, r, UiPage::Middle, up);
    }
    p.restore();
    if (!page.onPhone()) page.piece(at.bar.adjusted(-4, 0, 4, 0), PictureKey("shop.scroll") << v.top << v.pushed << v.all << v.side, [&](UiPainter& ui) { DrawScroll(ui, v, at); });
    page.piece(at.box, box, [&](UiPainter& ui) { DrawBox(ui, rosa, at.box, v, SumsOf(at)); });
    page.piece(at.message.adjusted(0, 0, 0, 4) | at.close | at.back, PictureKey("shop.foot") << v.said, [&](UiPainter& ui) {
        Said(ui, v.said, QString(), at.message);
        ui.octagon(at.close, 9, UiState::Plain, "sign.close");
        ui.octagon(at.back, 9, UiState::Plain, "sign.back");
    });
    page.touch("shop.close", at.close);
    page.touch("shop.back", at.back);
}
