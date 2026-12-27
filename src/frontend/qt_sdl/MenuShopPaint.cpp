/*
    Duotone: the Poke Mart in today's look, its layout and painting (GPL-3.0, same as melonDS; the page:
    MenuShopPage.h).
*/
#include "MenuShopPage.h"

#include <QFontMetricsF>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "PokeSprite.h"

namespace ShopScreen
{
namespace
{
// the shop's frame: the area (its page is inset 20 units); a phone: the safe rect plus those 20, so
// the page lies on the safe rect, clear of the cutout and the corners (2026-12-03)
QRectF ShopArea(const MenuStyle::Canvas& c)
{
    return c.phone ? c.safe.adjusted(-c.u(20), -c.u(20), c.u(20), c.u(20)) : c.area;
}

// An item icon (the game's own, 32 x 32 from item_icons/) centred in `box` by its visible
// pixels (the trimmed bounding box), at the whole-pixel scale a full 32 x 32 icon would get, so
// every icon has the same pixel size and none sits towards a corner.
void drawItemIcon(QPainter& p, int item, const QRectF& box)
{
    const QImage full = GameData::ItemIcon(item);
    const QImage img = full.isNull() ? QImage() : PokeSprite::Trim(full);
    if (img.isNull())
    {
        p.setPen(QPen(Duo::Line, 1, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(box.adjusted(box.width() * 0.15, box.height() * 0.15, -box.width() * 0.15, -box.height() * 0.15));
        return;
    }
    const int sc = std::max(1, int(std::floor(std::min(box.width(), box.height()) / 32.0)));
    const int w = img.width() * sc, h = img.height() * sc;
    const int x = int(std::round(box.center().x() - w / 2.0)), y = int(std::round(box.center().y() - h / 2.0));
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRect(x, y, w, h), img);
    p.restore();
}

QColor mixColour(const QColor& a, const QColor& b, qreal k)
{
    return QColor::fromRgbF(a.redF() * k + b.redF() * (1 - k), a.greenF() * k + b.greenF() * (1 - k), a.blueF() * k + b.blueF() * (1 - k));
}

// a key chip on a filled button: the page's surface, see-through
QColor chipOn(const Theme& t) { QColor c = t.surface; c.setAlphaF(0.35); return c; }

QString fitText(QPainter& p, const QString& s, qreal w)
{
    return QFontMetricsF(p.font()).elidedText(s, Qt::ElideRight, w);
}
}  // namespace

// ---- today's look (MenuShopPaint.cpp) ----------------------------------------
void MenuShop::paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    Hits h;
    if (data.part == PartMenu) paintMenu(p, c, host, h);
    else paintPage(p, c, host, h);
    if (keep) hits = h;
}

// ---- drawing ----
void MenuShop::paintMenu(QPainter& p, const Canvas& c, MenuHost& host, Hits& h)
{
    const Theme& t = host.theme();
    const QRectF A = ShopArea(c);
    const qreal W = A.width() / c.k;
    auto R = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(A.left() + c.u(x), A.top() + c.u(y), c.u(w), c.u(hh)); };
    p.setRenderHint(QPainter::Antialiasing);
    // the money, top left
    Font(p, c, 15);
    const QString m = Money(data.money);
    const qreal mw = QFontMetricsF(p.font()).horizontalAdvance(m) / c.k + 28;
    const QRectF chip = R(20, 20, mw, 34);
    QPainterPath cp;
    cp.addRoundedRect(chip, c.u(8), c.u(8));
    { QColor chipFill = t.surfaceRaised; chipFill.setAlpha(225); p.fillPath(cp, chipFill); }
    Text(p, chip, Qt::AlignCenter, m, Duo::Amber);
    // the three buttons on the right
    const qreal bw = c.phone ? 300 : 224, bh = c.phone ? 72 : 60, gap = c.phone ? 12 : 10;
    const qreal by = c.phone ? 170 : 248;
    static const char* labels[3] = {"Buy", "Sell", "See you!"};
    for (int i = 0; i < 3; i++)
    {
        const QRectF r = R(W - 18 - bw, by + i * (bh + gap), bw, bh);
        h.menu[i] = r;
        bigButton(p, c, r, t, i == 0 ? 0 : i == 1 ? 1 : 2, labels[i], menuFocus == i, c.phone ? 26 : 22);
    }
    // the clerk's line in a strip along the bottom
    const QRectF strip = R(20, 450, W - 40, 106);
    MenuStyle::Panel(p, c, strip, t);
    const QRectF face = R(42, 476, 56, 56);
    p.setPen(QPen(t.textDim, std::max<qreal>(1, c.u(2)), Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(face);
    Font(p, c, 11);
    Text(p, face, Qt::AlignCenter, IsDealer(data.shopId) ? "dealer" : "clerk", t.textDim);
    Font(p, c, 11);
    Text(p, R(111, 474, 400, 18), Qt::AlignLeft | Qt::AlignVCenter, "POKÉ MART CLERK", t.textDim);
    Font(p, c, 18);
    Text(p, R(111, 496, W - 170, 40), Qt::AlignLeft | Qt::AlignVCenter, clerk, t.text);
}

// a big button: 0 the primary (the player's colour), 1 Sell (amber), 2 plain
void MenuShop::bigButton(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, int style, const QString& label, bool focused, qreal font)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal rad = c.u(14);
    QPainterPath edge;
    edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3), rad + c.u(3));
    p.fillPath(edge, Duo::Edge);
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor rim;
    if (style == 0) { g.setColorAt(0, t.you.lighter(115)); g.setColorAt(1, t.youDark); rim = t.youLight; }
    else if (style == 1) { g.setColorAt(0, mixColour(Duo::Amber, t.surfaceRaised, 0.45)); g.setColorAt(1, mixColour(Duo::Amber, t.surface, 0.22)); rim = Duo::Amber; }
    else { g.setColorAt(0, t.surfaceRaised); g.setColorAt(1, t.surface); rim = t.frame; }
    p.fillPath(path, g);
    p.setPen(QPen(rim, std::max<qreal>(1, c.u(3))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    p.restore();
    if (focused)
    {
        QPainterPath f;
        const qreal o = c.u(4);
        f.addRoundedRect(r.adjusted(-o, -o, o, o), rad + o, rad + o);
        DrawSelection(p, f, std::max<qreal>(1.5, c.u(4)), t, true);
    }
    Font(p, c, font);
    Text(p, r, Qt::AlignCenter, label, t.onAccent);
}

// a small key chip ("A", "B") in a button
void MenuShop::keyChip(QPainter& p, const Canvas& c, QPointF centre, const QString& k, const QColor& fill, const QColor& text)
{
    if (c.phone) return;   // (no buttons on a phone)
    const QRectF r(centre.x() - c.u(11), centre.y() - c.u(11), c.u(22), c.u(22));
    QPainterPath path;
    path.addRoundedRect(r, c.u(5), c.u(5));
    p.fillPath(path, fill);
    Font(p, c, 11);
    Text(p, r, Qt::AlignCenter, k, text);
}

void MenuShop::paintPage(QPainter& p, const Canvas& c, MenuHost& host, Hits& h)
{
    const bool dealer = IsDealer(data.shopId) && !selling;
    // the dealer's page in pink (the Rosa tokens), else the player's
    const Theme t = dealer ? MenuStyle::ForPlayer(true) : host.theme();
    const QRectF A = ShopArea(c);
    const qreal W = A.width() / c.k, H = A.height() / c.k;
    auto R = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(A.left() + c.u(x), A.top() + c.u(y), c.u(w), c.u(hh)); };
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Dim(p, c, 0.55);
    const QRectF panel = R(20, 20, W - 40, H - 40);
    MenuStyle::Panel(p, c, panel, t);
    // the header: title in the page's colour, where / when beside it, the money on the right
    const QString title = selling ? "Sell" : dealer ? "Daily dealer" : "Poké Mart";
    const QString place = GameData::Text(DUO_TEXT_ZONE_PLACE, data.zone);
    QString sub;
    if (selling) sub = place.isEmpty() ? "Poké Mart" : "Poké Mart · " + place;
    else if (dealer) sub = dealerDate().toString("dddd") + "'s stock · new stock at midnight";
    else sub = place;
    Font(p, c, c.phone ? 30 : 28);
    const QRectF titleR = R(46, 38, 400, 48);
    Text(p, titleR, Qt::AlignLeft | Qt::AlignVCenter, title, t.title);
    const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(title) / c.k;
    Font(p, c, 15);
    Text(p, R(46 + tw + 14, 42, 460, 44), Qt::AlignLeft | Qt::AlignVCenter, sub, t.textDim);
    const qreal closeW = c.phone ? 56 : 0;
    if (c.phone)
    {
        h.close = R(W - 46 - closeW, 34, closeW, closeW);
        MenuStyle::Flat(p, c, h.close, c.u(14), t);
        p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
        const QRectF x = h.close.adjusted(h.close.width() * 0.32, h.close.height() * 0.32, -h.close.width() * 0.32, -h.close.height() * 0.32);
        p.drawLine(x.topLeft(), x.bottomRight());
        p.drawLine(x.topRight(), x.bottomLeft());
    }
    Font(p, c, c.phone ? 26 : 26);
    Text(p, R(W - 46 - closeW - (c.phone ? 20 : 0) - 300, 38, 300, 48), Qt::AlignRight | Qt::AlignVCenter, Money(data.money), Duo::Amber);

    // the tabs
    const std::vector<Tab> tl = tabList();
    tab = std::clamp(tab, 0, std::max(0, int(tl.size()) - 1));
    const qreal tabH = c.phone ? 52 : 40, tabY = c.phone ? 102 : 90;
    qreal tx = 46;
    h.tabs.clear();
    for (size_t i = 0; i < tl.size(); i++)
    {
        Font(p, c, c.phone ? 18 : 17);
        const qreal nameW = QFontMetricsF(p.font()).horizontalAdvance(tl[i].name) / c.k;
        const QString cnt = c.phone ? QString() : QString::number(tl[i].count);
        Font(p, c, 12);
        const qreal cntW = cnt.isEmpty() ? 0 : QFontMetricsF(p.font()).horizontalAdvance(cnt) / c.k + 8;
        const qreal w = nameW + cntW + 36;
        const QRectF r = R(tx, tabY, w, tabH);
        h.tabs.push_back(r);
        const bool sel = int(i) == tab;
        QPainterPath path;
        path.addRoundedRect(r, c.u(10), c.u(10));
        p.fillPath(path, sel ? MenuStyle::White : t.surface);
        p.setPen(QPen(sel ? MenuStyle::White : t.frame, std::max<qreal>(1, c.u(3))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        if (sel)
        {
            p.save();
            p.setClipPath(path);
            p.fillRect(QRectF(r.left(), r.bottom() - c.u(6), r.width(), c.u(6)), t.you);
            p.restore();
        }
        Font(p, c, c.phone ? 18 : 17);
        Text(p, QRectF(r.left() + c.u(18), r.top(), c.u(nameW + 2), r.height() - c.u(2)), Qt::AlignLeft | Qt::AlignVCenter, tl[i].name,
             sel ? t.surface : t.textDim);
        if (!cnt.isEmpty())
        {
            Font(p, c, 12);
            Text(p, QRectF(r.left() + c.u(18 + nameW + 8), r.top(), c.u(cntW), r.height()), Qt::AlignLeft | Qt::AlignVCenter, cnt,
                 sel ? t.youDark : t.textDim);
        }
        tx += w + 16;
    }
    if (!c.phone && tl.size() > 1)
    {
        Font(p, c, 12);
        Text(p, R(W - 46 - 200, tabY, 200, tabH), Qt::AlignRight | Qt::AlignVCenter, selling ? "L / R pockets" : "L / R tabs", t.textDim);
    }

    // the details panel (or the quantity sheet) on the right; the grid fills the left
    // the clerk's strip along the bottom (desk: 56 high, phone: 64), the grid above it
    const qreal stripH = c.phone ? 64 : 56, stripY = H - 42 - stripH;
    const qreal detW = c.phone ? 420 : 320, detX = W - 42 - detW, detY = c.phone ? 166 : 150, detH = c.phone ? 336 : 312;
    const qreal gridX = 46, gridY = c.phone ? 178 : 154, gridR = detX - 32, gridB = stripY - 8;
    const qreal card = c.phone ? 104 : 88, cgap = c.phone ? 12 : 10;
    gridCols = std::max(1, int((gridR - gridX + cgap) / (card + cgap)));
    const int rowsShown = std::max(1, int((gridB - gridY + cgap) / (card + cgap)));
    const std::vector<Card> cards = cardsNow();
    focus = std::clamp(focus, 0, std::max(0, int(cards.size()) - 1));
    // (the view is never pulled to the focus here: only a focus that moves asks, sc.show)
    const int rows = (int(cards.size()) + gridCols - 1) / gridCols;
    h.grid = R(gridX, gridY, gridR - gridX, gridB - gridY);
    h.cardStep = c.u(card + cgap);
    sc.layout(h.cardStep, rowsShown, rows);
    sc.step();
    h.cards.clear();
    p.save();
    p.setClipRect(h.grid.adjusted(-c.u(8), -c.u(8), c.u(8), 0));   // (cards half scrolled out are cut at the grid's edge)
    for (size_t i = 0; i < cards.size(); i++)
    {
        const int row = int(i) / gridCols - sc.top(), col = int(i) % gridCols;
        if (row < 0 || row >= sc.drawCount()) continue;
        const Card& cd = cards[i];
        const QRectF r = R(gridX + col * (card + cgap), gridY + row * (card + cgap), card, card).translated(0, -sc.offsetPx());
        h.cards.push_back({int(i), r.intersected(h.grid)});
        const bool sel = int(i) == focus;
        p.save();
        if (sheet && !sel) p.setOpacity(0.55);
        MenuStyle::Tile(p, c, r, c.u(12), t, cd.enabled, sel);
        const qreal ic = c.phone ? 44 : 38;
        drawItemIcon(p, cd.item, QRectF(r.center().x() - c.u(ic / 2), r.top() + c.u(c.phone ? 10 : 8), c.u(ic), c.u(ic)));
        if (cd.have > 0 && !dealer)
        {
            Font(p, c, 11);
            Text(p, QRectF(r.left(), r.top() + c.u(4), r.width() - c.u(7), c.u(14)), Qt::AlignRight | Qt::AlignVCenter,
                 QString("×%1").arg(cd.have), t.textDim);
        }
        Font(p, c, c.phone ? 13 : 11);
        Text(p, QRectF(r.left() + c.u(3), r.bottom() - c.u(c.phone ? 44 : 38), r.width() - c.u(6), c.u(18)), Qt::AlignCenter,
             fitText(p, infoName(cd.item), r.width() - c.u(6)), cd.enabled ? t.text : t.textDim);
        const bool cantAfford = !selling && data.money < cd.price;
        Text(p, QRectF(r.left(), r.bottom() - c.u(c.phone ? 24 : 21), r.width(), c.u(16)), Qt::AlignCenter,
             cd.enabled ? Money(cd.price) : QString("—"), cantAfford ? Duo::Pink : Duo::Amber);
        // tags: NEW (none in the Bag), TODAY ONLY (the dealer: not back in the next 7 days)
        if (!selling && !dealer && cd.have == 0) tag(p, c, QPointF(r.right() - c.u(30), r.top()), "NEW", Duo::Green);
        if (dealer && backInDays(cd.item) == 0) tag(p, c, QPointF(r.left() + c.u(34), r.top()), "TODAY", Duo::Amber);
        p.restore();
    }
    p.restore();
    if (cards.empty())
    {
        Font(p, c, 15);
        Text(p, h.grid, Qt::AlignCenter, selling ? "Nothing in this pocket." : "Nothing here.", t.textDim);
    }
    if (rows > rowsShown)   // a thin scroll bar right of the grid
    {
        const QRectF bar = R(gridR + 8, gridY, 4, gridB - gridY);
        h.bar = bar.adjusted(-c.u(12), 0, c.u(14), 0);   // (grab it: wider than it's drawn)
        p.fillRect(bar, t.frame);
        p.fillRect(sc.thumb(bar, c.u(16)), t.you);
    }
    if (padShown && !cards.empty() && !sheet)
        for (const auto& [i, r] : h.cards) if (i == focus) MenuStyle::Focus(p, c, r, c.u(12), t);

    // the clerk's line
    const QRectF strip = R(46, stripY, detX - 16 - 46, stripH);
    QPainterPath sp;
    sp.addRoundedRect(strip, c.u(14), c.u(14));
    p.fillPath(sp, t.surfaceRaised);
    Font(p, c, c.phone ? 17 : 15);
    Text(p, strip.adjusted(c.u(16), c.u(6), -c.u(16), -c.u(6)), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
         flash.isEmpty() ? clerk : flash, flash.isEmpty() || !flashBad ? t.text : Duo::Pink);

    // Close (desk: bottom right, with the hint; phone: the top's ✕)
    if (!c.phone)
    {
        h.close = R(W - 40 - 124, H - 20 - 72, 124, 52);
        MenuStyle::Flat(p, c, h.close, c.u(14), t);
        keyChip(p, c, QPointF(h.close.left() + c.u(30), h.close.center().y()), "B", t.surface, t.text);
        Font(p, c, 18);
        Text(p, h.close.adjusted(c.u(46), 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, "Close", t.text);
        Font(p, c, 12);
        Text(p, R(W - 40 - 124 - 220, H - 20 - 72, 210, 52), Qt::AlignRight | Qt::AlignVCenter,
             sheet ? "↑↓ 1 · ←→ 10" : selling ? "A sell · B close" : "A buy · B close", t.textDim);
    }

    const QRectF det = R(detX, detY, detW, detH);
    if (cards.empty() || focus >= int(cards.size())) { h.action = QRectF(); return; }
    const Card& cd = cards[focus];
    if (!sheet)
    {
        QPainterPath dp;
        dp.addRoundedRect(det, c.u(16), c.u(16));
        p.fillPath(dp, t.surface);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(dp);
        const QRectF big = R(detX + 18, detY + 18, 72, 72);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(t.surfaceRaised);
        p.drawEllipse(big);
        drawItemIcon(p, cd.item, big.adjusted(c.u(4), c.u(4), -c.u(4), -c.u(4)));
        Font(p, c, c.phone ? 22 : 20);
        Text(p, R(detX + 104, detY + 20, detW - 118, 30), Qt::AlignLeft | Qt::AlignVCenter, infoName(cd.item), t.text);
        Font(p, c, c.phone ? 17 : 15);
        const QString priceLine = selling ? Money(cd.price) + " each" : Money(cd.price);
        Text(p, R(detX + 104, detY + 50, detW - 118, 22), Qt::AlignLeft | Qt::AlignVCenter, cd.enabled ? priceLine : QString("Can't be sold"),
             !selling && data.money < cd.price ? Duo::Pink : Duo::Amber);
        Font(p, c, 11);
        if (dealer)
        {
            const int back = backInDays(cd.item);
            if (back == 0) tag(p, c, QPointF(ShopArea(c).left() + c.u(detX + 104 + 42), ShopArea(c).top() + c.u(detY + 76)), "TODAY ONLY", Duo::Amber);
            else Text(p, R(detX + 104, detY + 72, detW - 118, 18), Qt::AlignLeft | Qt::AlignVCenter,
                      QString("BACK IN %1 DAY%2").arg(back).arg(back == 1 ? "" : "S"), t.textDim);
        }
        else Text(p, R(detX + 104, detY + 72, detW - 118, 18), Qt::AlignLeft | Qt::AlignVCenter,
                  QString(selling ? "YOU HAVE ×%1" : "IN BAG ×%1").arg(cd.have), t.textDim);
        Font(p, c, c.phone ? 16 : 14);
        Text(p, R(detX + 18, detY + 104, detW - 36, c.phone ? 110 : 120), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
             GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, cd.item), t.text);
        if (dealer)
        {
            const int back = backInDays(cd.item);
            const QDate when = dealerDate().addDays(back);
            Font(p, c, 11);
            Text(p, R(detX + 18, detY + 214, detW - 36, 18), Qt::AlignLeft | Qt::AlignVCenter,
                 back ? "BACK IN STOCK: " + when.toString("dddd").toUpper() : QString("BACK IN STOCK: NOT IN THE NEXT 7 DAYS"), t.textDim);
        }
        h.action = R(detX + 18, detY + detH - 18 - (c.phone ? 60 : 56), detW - 36, c.phone ? 60 : 56);
        bigButton(p, c, h.action, t, selling ? 1 : 0, "", false, 0);
        keyChip(p, c, QPointF(h.action.center().x() - c.u(32), h.action.center().y()), "A", chipOn(t), t.text);
        Font(p, c, c.phone ? 24 : 22);
        Text(p, h.action.adjusted(c.phone ? 0 : c.u(20), 0, 0, 0), Qt::AlignCenter, selling ? "Sell" : "Buy", t.onAccent);
        h.sheet = h.sheetOk = h.sheetBack = h.minus = h.plus = QRectF();
        return;
    }
    // the quantity sheet: raised over the details
    h.action = QRectF();
    const qreal sx = detX - 8, sy = detY - 8, sw = detW + 16, sh = detH + 16;
    const QRectF sr = R(sx, sy, sw, sh);
    h.sheet = sr;
    for (int i = 4; i >= 1; i--)
    {
        QPainterPath shp;
        const qreal g = c.u(4.0 * i);
        shp.addRoundedRect(sr.adjusted(-g, -g * 0.5, g, g), c.u(18) + g, c.u(18) + g);
        p.fillPath(shp, QColor(0, 0, 0, 22));   // (the sheet's shadow)
    }
    QPainterPath shp;
    shp.addRoundedRect(sr, c.u(18), c.u(18));
    p.fillPath(shp, t.surfaceRaised);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(shp);
    const int max = maxQty(cards);
    setQty(qty, max);
    const u32 total = cd.price * u32(qty);
    Font(p, c, c.phone ? 22 : 20);
    Text(p, R(sx + 20, sy + 18, sw - 40, 32), Qt::AlignLeft | Qt::AlignVCenter, infoName(cd.item), t.text);
    Font(p, c, 15);
    Text(p, R(sx + 20, sy + 18, sw - 40, 32), Qt::AlignRight | Qt::AlignVCenter, Money(cd.price) + " each", Duo::Amber);
    Font(p, c, 11);
    Text(p, R(sx + 20, sy + 56, 200, 16), Qt::AlignLeft | Qt::AlignVCenter, selling ? "HOW MANY TO SELL?" : "HOW MANY?", t.textDim);
    const qreal bs = c.phone ? 64 : 56;
    h.minus = R(sx + 20, sy + 78, bs, bs);
    h.plus = R(sx + 20 + bs + 92, sy + 78, bs, bs);
    MenuStyle::Tile(p, c, h.minus, c.u(14), t, qty > 1, false);
    MenuStyle::Tile(p, c, h.plus, c.u(14), t, qty < max, false);
    if (padShown || true) MenuStyle::Focus(p, c, sheetFocus ? h.plus : h.minus, c.u(14), t);
    p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(3)), Qt::SolidLine, Qt::RoundCap));
    const QPointF mc = h.minus.center(), pc = h.plus.center();
    const qreal arm = c.u(9);
    p.drawLine(QPointF(mc.x() - arm, mc.y()), QPointF(mc.x() + arm, mc.y()));
    p.drawLine(QPointF(pc.x() - arm, pc.y()), QPointF(pc.x() + arm, pc.y()));
    p.drawLine(QPointF(pc.x(), pc.y() - arm), QPointF(pc.x(), pc.y() + arm));
    Font(p, c, 30);
    Text(p, QRectF(h.minus.right(), h.minus.top(), h.plus.left() - h.minus.right(), h.minus.height()), Qt::AlignCenter, QString::number(qty), t.text);
    Font(p, c, 12);
    Text(p, R(sx + 20, sy + 78, sw - 40, bs), Qt::AlignRight | Qt::AlignVCenter, QString("MAX %1").arg(max), t.textDim);
    // the sums
    qreal ry = sy + 78 + bs + 18;
    auto row = [&](const QString& l, const QString& v, const QColor& vc) {
        Font(p, c, 15);
        Text(p, R(sx + 20, ry, sw - 40, 26), Qt::AlignLeft | Qt::AlignVCenter, l, t.textDim);
        Text(p, R(sx + 20, ry, sw - 40, 26), Qt::AlignRight | Qt::AlignVCenter, v, vc);
        ry += 28;
    };
    row(selling ? "You get" : "Total", Money(total), Duo::Amber);
    row("Money after", Money(selling ? std::min<u32>(999999, data.money + total) : (data.money >= total ? data.money - total : 0)), t.text);
    if (!selling && cd.item == ItemPokeBall)
        row("Bonus", qty >= 10 ? QString("+1 Premier Ball") : QString("Buy 10 for a Premier Ball"), qty >= 10 ? Duo::Pink : t.textDim);
    // Buy N / Back
    const qreal bh = c.phone ? 60 : 52;
    h.sheetOk = R(sx + 20, sy + sh - 20 - bh, (sw - 40) * 0.6, bh);
    h.sheetBack = R(sx + 20 + (sw - 40) * 0.6 + 10, sy + sh - 20 - bh, (sw - 40) * 0.4 - 10, bh);
    bigButton(p, c, h.sheetOk, t, selling ? 1 : 0, "", false, 0);
    keyChip(p, c, QPointF(h.sheetOk.left() + c.u(36), h.sheetOk.center().y()), "A", chipOn(t), t.text);
    Font(p, c, c.phone ? 22 : 20);
    Text(p, h.sheetOk.adjusted(c.phone ? 0 : c.u(30), 0, 0, 0), Qt::AlignCenter, QString(selling ? "Sell %1" : "Buy %1").arg(qty), t.onAccent);
    MenuStyle::Flat(p, c, h.sheetBack, c.u(14), t);
    keyChip(p, c, QPointF(h.sheetBack.left() + c.u(24), h.sheetBack.center().y()), "B", t.surface, t.text);
    Font(p, c, c.phone ? 20 : 18);
    Text(p, h.sheetBack.adjusted(c.phone ? 0 : c.u(30), 0, 0, 0), Qt::AlignCenter, "Back", t.text);
}

void MenuShop::tag(QPainter& p, const Canvas& c, QPointF topCentre, const QString& s, const QColor& fill)
{
    Font(p, c, 11);
    const qreal w = QFontMetricsF(p.font()).horizontalAdvance(s) + c.u(14), hh = c.u(18);
    const QRectF r(topCentre.x() - w / 2, topCentre.y() - hh / 2, w, hh);
    QPainterPath path;
    path.addRoundedRect(r, c.u(9), c.u(9));
    p.fillPath(path, fill);
    Text(p, r, Qt::AlignCenter, s, Duo::Edge);
}
}  // namespace ShopScreen
