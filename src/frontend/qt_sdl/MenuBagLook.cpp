#include "MenuBagLook.h"

#include <algorithm>
#include <cmath>

using namespace BagShapes;

namespace
{
void DrawPage(UiPainter& ui, const RomArt& art, bool rosa, const BagView& v)
{
    Page(ui, rosa, "Bag", v.name, v.money);
    const bool materials = std::any_of(v.pockets.begin(), v.pockets.end(), [](const BagView::Side& s) { return s.pocket == BagPocket::Materials; });
    Pockets(ui, art, rosa, v.pocket, materials, v.all == 0);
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
    const bool filters = !v.filters.row.empty();
    const int rows = FilterLook::RowsOf(filters);
    ui.scrollBar(FilterLook::BarAt(filters), qRound((v.top + v.pushed) * Fine), rows * Fine, std::max(v.all, rows) * Fine);
}
}

void BagLook::Paint(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const BagView& v, const UiPrompts& tips)
{
    page.back(UiColours::Shade);
    const bool filters = !v.filters.row.empty(), types = !v.filters.types.empty();
    auto place = [&](size_t i) { return FilterLook::RowAt(filters, int(i)); };
    auto drawTips = [&] {
        const QRect at = TipsAt(art, "Bag");
        if (!tips.empty()) page.piece(at, PictureKey("bag.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, at); });
    };

    if (v.ask)
    {
        // all of it in one piece, dimmed: what is asked lies over it
        PictureKey whole("bag.asks");
        AddPage(whole, v);
        AddBox(whole, v);
        whole << v.top << v.all << types;
        for (const BagRow& row : v.rows) row.add(whole);
        v.filters.add(whole);
        page.piece(Window, whole, [&](UiPainter& ui) {
            DrawPage(ui, art, rosa, v);
            FilterLook::DrawRow(ui, v.filters);
            for (size_t i = 0; !types && i < v.rows.size() && i < size_t(FilterLook::RowsOf(filters) * Columns); i++) Row(ui, place(i), v.rows[i], false);
            DrawScroll(ui, v);
            DrawBox(ui, rosa, v);
            Dim(ui);
        });
        if (!types && v.picked >= 0 && v.picked < int(v.rows.size()))   // (the types stand where the list is)
        {
            PictureKey one("bag.row");
            const BagRow& row = v.rows[v.picked];
            row.add(one);
            page.piece(place(v.picked), one << true, [&](UiPainter& ui) { Row(ui, place(v.picked), row, true); });
        }
        if (types) FilterLook::PaintTypes(page, v.filters);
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
    for (const BagView::Side& s : v.pockets) page.touch("bag.pocket." + s.key, PocketAt(s.pocket));
    page.touch("bag.prev", PlateLeft);
    page.touch("bag.next", PlateRight);
    FilterLook::Paint(page, v.filters);

    // the rows, each a piece of its own that the list moves: cut off at its ends while it is on its way
    const QPointF up(0, -v.pushed * RowStep);
    p.save();
    if (v.pushed > 0) p.setClipRect(page.toWindow(FilterLook::ListAt(filters)), Qt::IntersectClip);
    const QRectF seen = page.toWindow(FilterLook::ListAt(filters));
    for (size_t i = 0; i < v.rows.size(); i++)
    {
        const QRect r = place(i);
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
        const QRect r = place(v.picked);
        page.piece(QRect(r.x() + 272, r.y() - 18, 40, 116), PictureKey("bag.carried"), [&](UiPainter& ui) { DrawCarried(ui, r); }, UiPage::Middle, up);
    }
    page.piece(FilterLook::BarAt(filters).adjusted(-4, 0, 4, 0), PictureKey("bag.scroll") << v.top << v.pushed << v.all << filters, [&](UiPainter& ui) { DrawScroll(ui, v); });
    page.piece(Box, box, [&](UiPainter& ui) { DrawBox(ui, rosa, v); });
    page.piece(Message | Close | Back | Message.adjusted(0, 0, 0, 4), PictureKey("bag.foot") << v.said << v.names << v.moving, [&](UiPainter& ui) { DrawFoot(ui, v); });
    page.touch("bag.close", Close);
    page.touch("bag.back", Back);
}
