#include "MenuBagLook.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "MenuBagArt.h"

using namespace BagShapes;

namespace
{
// ---- the pockets, as the game has them on its Bag's left side -------------------------------------
// In the game's pixels from the group's origin, drawn at 4. `from`: the first column that shows (the main
// bag starts left of the window). felt: where a finger opens it; none lies over another
constexpr int Dot = 4;
constexpr QPoint Group(40, 500);
struct Side { BagView::Pocket pocket; const char* part; QPoint nate, nateOpen, rosa, rosaOpen; QRect felt; };
constexpr Side Sides[] = {   // from the back to the front
    {BagView::Pocket::Free, "bag.free", {52, -57}, {52, -64}, {52, -52}, {49, -50}, {52, -57, 39, 50}},
    {BagView::Pocket::Items, "bag.items", {-6, -38}, {-6, -40}, {-2, -55}, {-2, -52}, {0, -38, 52, 56}},
    {BagView::Pocket::Key, "bag.key", {65, -6}, {64, -18}, {65, -7}, {64, -19}, {65, -6, 43, 31}},
    {BagView::Pocket::Medicine, "bag.medicine", {0, 18}, {0, 14}, {0, 18}, {0, 14}, {0, 18, 33, 44}},
    {BagView::Pocket::Tms, "bag.tms", {33, 34}, {30, 31}, {33, 34}, {30, 31}, {33, 34, 34, 38}},
    {BagView::Pocket::Berries, "bag.berries", {68, 24}, {67, 26}, {68, 22}, {67, 25}, {68, 26, 36, 34}},
};
constexpr QPoint CrateShut(484, 484), CrateOpen(484, 456);
constexpr QRect CrateFelt(484, 484, 180, 160);

QRect FeltAt(BagView::Pocket pocket)
{
    for (const Side& s : Sides)
        if (s.pocket == pocket) return QRect(Group + s.felt.topLeft() * Dot, s.felt.size() * Dot);
    return CrateFelt;
}

void DrawPockets(UiPainter& ui, const RomArt& art, bool rosa, const BagView& v)
{
    using Crate = BagArt::Crate;
    const bool materials = v.pocket == BagView::Pocket::Materials;
    if (std::any_of(v.pockets.begin(), v.pockets.end(), [](const BagView::Side& s) { return s.pocket == BagView::Pocket::Materials; }))
        ui.picture(materials ? CrateOpen : CrateShut, Dot, BagArt::MaterialCrate(!materials ? Crate::Shut : v.all ? Crate::Open : Crate::Empty, rosa));
    for (const Side& s : Sides)
    {
        const bool open = s.pocket == v.pocket;
        const QPoint at = rosa ? open ? s.rosaOpen : s.rosa : open ? s.nateOpen : s.nate;
        const QImage picture = art.part((std::string(s.part) + (open ? ".open" : "") + (rosa ? ".rosa" : ".nate")).c_str());
        const int cut = std::max(0, -at.x());
        ui.picture(Group + QPoint(at.x() + cut, at.y()) * Dot, Dot, picture, QRect(cut, 0, picture.width() - cut, picture.height()));
    }
}

// ---- the rest of the page ------------------------------------------------------------------------
void DrawPage(UiPainter& ui, const RomArt& art, bool rosa, const BagView& v)
{
    Page(ui, rosa, "Bag", v.name, v.money);
    DrawPockets(ui, art, rosa, v);
    ui.plate(Plate, v.pocketName, true);
}

void DrawBox(UiPainter& ui, bool rosa, const BagView& v)
{
    ui.itemBox(Box, v.title, v.isMove);
    if (!v.title.isEmpty()) ui.icon(UiPainter::Well(Box), 2, v.icon);
    ui.paragraph(UiPainter::BoxWords(Box), v.words, UiInks::InBox(rosa), UiType::Note, UiPainter::BoxGap);
    if (v.isMove) MoveFacts(ui, rosa, Box, v.move);
}

void DrawFoot(UiPainter& ui, const BagView& v)
{
    Said(ui, v.said, v.names);
    ui.octagon(Close, 9, v.moving ? UiState::Locked : UiState::Plain, "sign.close");
    ui.octagon(Back, 9, UiState::Plain, "sign.back");
}

void AddPage(PictureKey& key, const BagView& v) { key << v.pocket << v.pocketName << v.pockets.size() << (v.all > 0) << v.name << v.money; }
void AddBox(PictureKey& key, const BagView& v)
{
    key << v.title << v.words << v.icon.cacheKey() << v.isMove;
    if (v.isMove) v.move.add(key);
}

// Over and under the plate that is carried
void DrawCarried(UiPainter& ui, const QRect& plate)
{
    const int middle = plate.x() + 292;
    for (int k = 0; k < 5; k++)
        for (int y : {plate.y() - 18 + 4 * k, plate.y() + 94 - 4 * k}) ui.fill(QRect(middle - 4 - 4 * k, y, 8 + 8 * k, 4), UiColours::Box);
}

void DrawScroll(UiPainter& ui, const BagView& v)
{
    constexpr int Fine = 100;   // (a list on its way stands between two rows)
    ui.scrollBar(Bar, qRound((v.top + v.pushed) * Fine), Rows * Fine, std::max(v.all, Rows) * Fine);
}
}

void BagLook::Paint(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const BagView& v, const UiPrompts& tips)
{
    page.back(UiColours::Shade);
    auto drawTips = [&] {
        if (!tips.empty()) page.piece(Tips, PictureKey("bag.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips); });
    };

    if (v.ask)
    {
        // all of it in one piece, dimmed: what is asked lies over it
        PictureKey whole("bag.asks");
        AddPage(whole, v);
        AddBox(whole, v);
        whole << v.top << v.all;
        for (const BagRow& row : v.rows) row.add(whole);
        page.piece(Window, whole, [&](UiPainter& ui) {
            DrawPage(ui, art, rosa, v);
            for (size_t i = 0; i < v.rows.size() && i < size_t(Rows * Columns); i++) Row(ui, RowAt(int(i)), v.rows[i], false);
            DrawScroll(ui, v);
            DrawBox(ui, rosa, v);
            Dim(ui);
        });
        if (v.picked >= 0 && v.picked < int(v.rows.size()))
        {
            PictureKey one("bag.row");
            const BagRow& row = v.rows[v.picked];
            row.add(one);
            page.piece(RowAt(v.picked), one << true, [&](UiPainter& ui) { Row(ui, RowAt(v.picked), row, true); });
        }
        drawTips();
        Ask(page, art, v.ask);
        return;
    }

    PictureKey frame("bag.page"), box("bag.box");
    AddPage(frame, v);
    AddBox(box, v);
    page.piece(Window, frame, [&](UiPainter& ui) { DrawPage(ui, art, rosa, v); });
    drawTips();
    page.touch("bag.window", Window);
    for (const BagView::Side& s : v.pockets) page.touch("bag.pocket." + s.key, FeltAt(s.pocket));
    page.touch("bag.prev", QRect(Plate.x(), Plate.y(), 200, Plate.height()));
    page.touch("bag.next", QRect(Plate.x() + Plate.width() - 200, Plate.y(), 200, Plate.height()));

    // the rows, each a piece of its own that the list moves: cut off at its ends while it is on its way
    const QPointF up(0, -v.pushed * RowStep);
    p.save();
    if (v.pushed > 0) p.setClipRect(page.toWindow(List), Qt::IntersectClip);
    const QRectF seen = page.toWindow(List);
    for (size_t i = 0; i < v.rows.size(); i++)
    {
        const QRect r = RowAt(int(i));
        const bool picked = int(i) == v.picked;
        PictureKey one("bag.row");
        v.rows[i].add(one);
        page.piece(r, one << picked, [&](UiPainter& ui) { Row(ui, r, v.rows[i], picked); }, UiPage::Middle, up);
        const QRectF at = page.toWindow(r).translated(up * page.unit()) & seen;
        if (at.height() > page.unit() * RowStep / 4) page.touch(v.rows[i].target, r, UiPage::Middle, up);
    }
    p.restore();
    if (v.moving && v.picked >= 0)
    {
        const QRect r = RowAt(v.picked);
        page.piece(QRect(r.x() + 272, r.y() - 18, 40, 116), PictureKey("bag.carried"), [&](UiPainter& ui) { DrawCarried(ui, r); }, UiPage::Middle, up);
    }
    page.piece(Bar.adjusted(-4, 0, 4, 0), PictureKey("bag.scroll") << v.top << v.pushed << v.all, [&](UiPainter& ui) { DrawScroll(ui, v); });
    page.piece(Box, box, [&](UiPainter& ui) { DrawBox(ui, rosa, v); });
    page.piece(Message | Close | Back | Message.adjusted(0, 0, 0, 4), PictureKey("bag.foot") << v.said << v.names << v.moving, [&](UiPainter& ui) { DrawFoot(ui, v); });
    page.touch("bag.close", Close);
    page.touch("bag.back", Back);
}
