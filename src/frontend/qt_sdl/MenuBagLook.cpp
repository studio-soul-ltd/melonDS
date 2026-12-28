#include "MenuBagLook.h"

#include <algorithm>
#include <cmath>

using namespace BagShapes;

namespace
{
void DrawPage(UiPainter& ui, const RomArt& art, bool rosa, const BagView& v, const Places& at)
{
    Page(ui, rosa, "Bag", v.name, v.money, at.window);
    const bool materials = std::any_of(v.pockets.begin(), v.pockets.end(), [](const BagView::Side& s) { return s.pocket == BagPocket::Materials; });
    Pockets(ui, art, rosa, v.pocket, at.pockets, materials, v.all == 0);
    ui.plate(at.plate, v.pocketName, true);
}

void DrawBox(UiPainter& ui, bool rosa, const BagView& v, const QRect& r)
{
    ui.itemBox(r, v.title, v.isMove);
    if (!v.title.isEmpty()) ui.icon(UiPainter::Well(r), 2, v.icon);
    ui.paragraph(UiPainter::BoxWords(r), v.words, UiInks::InBox(rosa), UiType::Note, UiPainter::BoxGap);
    if (v.isMove) MoveFacts(ui, rosa, r, v.move);
}

void DrawFoot(UiPainter& ui, const BagView& v, const Places& at)
{
    Said(ui, v.said, v.names, at.message);
    ui.octagon(at.close, 9, v.moving ? UiState::Locked : UiState::Plain, "sign.close");
    ui.octagon(at.back, 9, UiState::Plain, "sign.back");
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

void DrawScroll(UiPainter& ui, const BagView& v, const Places& at)
{
    constexpr int Fine = 100;   // (a list on its way stands between two rows; behind a question the rows stand whole)
    ui.scrollBar(at.bar, qRound((v.ask ? v.top : v.top + v.pushed) * Fine), at.rows * Fine, std::max(v.all, at.rows) * Fine);
}
}

BagShapes::Places BagLook::PlacesOf(const UiPage& page, const BagView& v) { return FilterLook::PlacesOf(page, v.all, !v.filters.row.empty()); }

void BagLook::Paint(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const BagView& v, const UiPrompts& tips)
{
    const Places at = PlacesOf(page, v);
    page.back(UiColours::Shade);
    const bool types = !v.filters.types.empty();
    auto drawTips = [&] {
        const QRect r = TipsAt(art, "Bag", at.tips);
        if (!tips.empty()) page.piece(r, PictureKey("bag.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, r); });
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
        page.piece(at.window, whole, [&](UiPainter& ui) {
            DrawPage(ui, art, rosa, v, at);
            FilterLook::DrawRow(ui, v.filters, at);
            for (size_t i = 0; !types && i < v.rows.size() && i < size_t(at.rows * Columns); i++) Row(ui, at.rowAt(int(i)), v.rows[i], false);
            if (!at.bar.isEmpty()) DrawScroll(ui, v, at);
            DrawBox(ui, rosa, v, at.box);
            Dim(ui, at.window);
        });
        if (!types && v.picked >= 0 && v.picked < int(v.rows.size()))   // (the types stand where the list is)
        {
            PictureKey one("bag.row");
            const BagRow& row = v.rows[v.picked];
            row.add(one);
            const QRect r = at.rowAt(v.picked);
            page.piece(r, one << true, [&](UiPainter& ui) { Row(ui, r, row, true); });
        }
        if (types) FilterLook::PaintTypes(page, v.filters, at);
        drawTips();
        Ask(page, art, v.ask, at.raised);
        return;
    }

    PictureKey frame("bag.page"), box("bag.box");
    AddPage(frame, v);
    AddBox(box, v);
    page.piece(at.window, frame, [&](UiPainter& ui) { DrawPage(ui, art, rosa, v, at); });
    drawTips();
    page.touch("bag.window", at.window);
    for (const BagView::Side& s : v.pockets) page.touch("bag.pocket." + s.key, PocketAt(s.pocket, at.pockets));
    page.touch("bag.prev", at.plateLeft());
    page.touch("bag.next", at.plateRight());
    FilterLook::Paint(page, v.filters, at);

    // the rows, each a piece of its own that the list moves: cut off at its ends while it is on its way
    const QPointF up(0, -v.pushed * at.step);
    p.save();
    if (v.pushed > 0) p.setClipRect(page.toWindow(at.list), Qt::IntersectClip);
    const QRectF seen = page.toWindow(at.list);
    for (size_t i = 0; i < v.rows.size(); i++)
    {
        const QRect r = at.rowAt(int(i));
        const bool picked = int(i) == v.picked;
        PictureKey one("bag.row");
        v.rows[i].add(one);
        page.piece(r, one << picked, [&](UiPainter& ui) { Row(ui, r, v.rows[i], picked); }, UiPage::Middle, up);
        const QRectF shown = page.toWindow(r).translated(up * page.unit()) & seen;
        if (shown.height() > page.unit() * at.step / 4) page.touch(v.rows[i].target, r, UiPage::Middle, up);
    }
    p.restore();
    if (v.moving && v.picked >= 0)
    {
        const QRect r = at.rowAt(v.picked);
        page.piece(QRect(r.x() + 272, r.y() - 18, 40, 116), PictureKey("bag.carried"), [&](UiPainter& ui) { DrawCarried(ui, r); }, UiPage::Middle, up);
    }
    if (!page.onPhone()) page.piece(at.bar.adjusted(-4, 0, 4, 0), PictureKey("bag.scroll") << v.top << v.pushed << v.all << at.rows, [&](UiPainter& ui) { DrawScroll(ui, v, at); });
    page.piece(at.box, box, [&](UiPainter& ui) { DrawBox(ui, rosa, v, at.box); });
    page.piece(at.message.adjusted(0, 0, 0, 4) | at.close | at.back, PictureKey("bag.foot") << v.said << v.names << v.moving, [&](UiPainter& ui) { DrawFoot(ui, v, at); });
    page.touch("bag.close", at.close);
    page.touch("bag.back", at.back);
}
