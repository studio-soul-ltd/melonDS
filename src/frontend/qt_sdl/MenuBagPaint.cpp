/*
    Duotone: the Bag in today's look, its layout and painting (GPL-3.0, same as melonDS; the page:
    MenuBagPage.h).
*/
#include "MenuBagPage.h"

#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "MenuIcons.h"

namespace BagScreen
{
namespace
{
// The pockets' icons (2026-12-03): our own vector pictures, drawn in code (not copied from any
// game; the game's Bag shows its pockets as sides of the bag drawn from many cells (a/0/8/7), with
// no small icon per pocket to read). Each icon sits in a 24 x 24 grid scaled to the badge: a dark
// outline, a fill in the pocket's colour and a pale highlight, like the game's icon style.
// Items = a satchel in the player's colour, Medicine = a bottle with a cross (Duo Green), TMs & HMs
// = a disc (Duo Blue), Berries = a berry with a leaf (Duo Pink), Key Items = a key (Duo Amber),
// Free Space = a star (Duo Pastel), Materials = a wooden crate (Duo Dim). Unselected pockets draw
// it a little dimmer.
QColor PocketColour(int pocket, const Theme& t)
{
    switch (pocket)
    {
        case 0: return t.you;
        case 1: return Duo::Green;
        case 2: return Duo::Blue;
        case 3: return Duo::Pink;
        case 4: return Duo::Amber;
        case 6: return Duo::Dim;
        default: return Duo::Pastel;
    }
}
void DrawPocketIcon(QPainter& p, const QRectF& box, int pocket, const Theme& t, bool sel)
{
    const QColor fill = PocketColour(pocket, t);
    const QColor light = QColor::fromRgbF(fill.redF() + (1 - fill.redF()) * 0.55, fill.greenF() + (1 - fill.greenF()) * 0.55,
                                          fill.blueF() + (1 - fill.blueF()) * 0.55);
    const QColor ink(Duo::Edge);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(box.topLeft());
    p.scale(box.width() / 24.0, box.height() / 24.0);
    if (!sel) p.setOpacity(p.opacity() * 0.8);
    QPen pen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    auto shape = [&](const QPainterPath& path, const QColor& c) { p.setPen(pen); p.setBrush(c); p.drawPath(path); };
    auto shine = [&](const QPainterPath& path) { p.setPen(Qt::NoPen); p.setBrush(light); p.drawPath(path); };
    QPainterPath a, b, c;
    switch (pocket)
    {
        case 0:   // Items: a satchel with a flap and a clasp
            b.moveTo(8, 8); b.cubicTo(8, 3.5, 16, 3.5, 16, 8);   // the handle
            p.setPen(QPen(ink, 3.6, Qt::SolidLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush); p.drawPath(b);
            p.setPen(QPen(fill, 1.6, Qt::SolidLine, Qt::RoundCap)); p.drawPath(b);
            a.addRoundedRect(QRectF(3.5, 8, 17, 12.5), 3, 3);
            shape(a, fill);
            c.moveTo(3.5, 11); c.lineTo(20.5, 11); c.lineTo(20.5, 13); c.quadTo(12, 16.5, 3.5, 13); c.closeSubpath();
            shape(c, fill.darker(125));
            { QPainterPath k; k.addRoundedRect(QRectF(10.3, 13.2, 3.4, 3.4), 0.8, 0.8); shape(k, light); }
            { QPainterPath h; h.addRoundedRect(QRectF(5.2, 9.0, 6, 1.2), 0.6, 0.6); shine(h); }
            break;
        case 1:   // Medicine: a bottle with a cross
            a.addRoundedRect(QRectF(9, 2.5, 6, 3.5), 1, 1);
            shape(a, light);
            b.moveTo(9.5, 6); b.lineTo(14.5, 6); b.lineTo(14.5, 8); b.quadTo(19.5, 9.5, 19.5, 13);
            b.lineTo(19.5, 19); b.quadTo(19.5, 21.5, 17, 21.5); b.lineTo(7, 21.5); b.quadTo(4.5, 21.5, 4.5, 19);
            b.lineTo(4.5, 13); b.quadTo(4.5, 9.5, 9.5, 8); b.closeSubpath();
            shape(b, fill);
            c.addRect(QRectF(10.6, 11.5, 2.8, 8)); c.addRect(QRectF(8, 14.1, 8, 2.8));
            p.setPen(Qt::NoPen); p.setBrush(QColor(255, 255, 255)); p.drawPath(c.simplified());
            { QPainterPath h; h.addRoundedRect(QRectF(6.2, 12, 1.4, 6.5), 0.7, 0.7); shine(h); }
            break;
        case 2:   // TMs & HMs: a disc with its hole
            a.addEllipse(QPointF(12, 12), 9.5, 9.5);
            shape(a, fill);
            { QPainterPath r; r.addEllipse(QPointF(12, 12), 5.2, 5.2); p.setPen(Qt::NoPen); p.setBrush(fill.darker(120)); p.drawPath(r); }
            b.moveTo(12, 3.8); b.arcTo(QRectF(3.8, 3.8, 16.4, 16.4), 90, 70); b.lineTo(12, 12); b.closeSubpath();
            c.addEllipse(QPointF(12, 12), 5.6, 5.6);
            shine(b.subtracted(c));
            { QPainterPath h; h.addEllipse(QPointF(12, 12), 2.3, 2.3); shape(h, QColor(t.surfaceBand)); }
            break;
        case 3:   // Berries: a round berry with a stalk and a leaf
            a.addEllipse(QRectF(4, 7.5, 16, 14.5));
            shape(a, fill);
            b.moveTo(12, 8); b.quadTo(11.5, 5, 13, 3);
            p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush); p.drawPath(b);
            c.moveTo(12.6, 5.6); c.quadTo(16, 1.8, 20.5, 3.8); c.quadTo(17.5, 8, 12.6, 5.6); c.closeSubpath();
            shape(c, Duo::Green);
            { QPainterPath h; h.addEllipse(QRectF(6.8, 10.5, 3.6, 3)); shine(h); }
            break;
        case 4:   // Key Items: a key
            a.addEllipse(QPointF(8, 9), 5.5, 5.5);
            b.addRect(QRectF(11.5, 7.6, 10, 3.2)); b.addRect(QRectF(16.3, 10.3, 2.4, 3.6)); b.addRect(QRectF(19.4, 10.3, 2.4, 5));
            shape(a.united(b).simplified(), fill);
            { QPainterPath h; h.addEllipse(QPointF(8, 9), 2.2, 2.2); shape(h, QColor(t.surfaceBand)); }
            { QPainterPath h; h.addRoundedRect(QRectF(12.5, 8.4, 7.5, 1), 0.5, 0.5); shine(h); }
            break;
        case 6:   // Materials: a crate, its boards and a cross brace
            a.addRoundedRect(QRectF(3.5, 6, 17, 14.5), 1.5, 1.5);
            shape(a, fill);
            p.setPen(QPen(ink, 1.3, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(3.5, 10.8), QPointF(20.5, 10.8));
            p.drawLine(QPointF(3.5, 15.7), QPointF(20.5, 15.7));
            p.setPen(QPen(fill.darker(140), 2.2, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(5.5, 18.8), QPointF(18.5, 7.7));
            { QPainterPath h; h.addRoundedRect(QRectF(5.2, 7.2, 6, 1.2), 0.6, 0.6); shine(h); }
            break;
        default:  // Free Space: a five-pointed star
            for (int i = 0; i < 10; i++)
            {
                const qreal r = i % 2 ? 4.2 : 9.5, ang = -1.5707963 + i * 0.6283185;
                const QPointF q(12 + r * std::cos(ang), 13 + r * std::sin(ang));
                if (i == 0) a.moveTo(q); else a.lineTo(q);
            }
            a.closeSubpath();
            shape(a, fill);
            break;
    }
    p.restore();
}
}  // namespace

// The page on the 1024 x 576 canvas (a phone: 1280 x 576), from the mock-up
struct MenuBag::Layout
{
    const Canvas* c;
    qreal ox, oy;   // the canvas's origin in window pixels
    bool phone;
    QRectF panel, title, items, details, strip, close, hint, page;
    int cols = 0, rows = 0, listRows = 0;
    qreal E = 0, cardPitch = 0, cardH = 0, listPitch = 0, listH = 0;   // (units: E = height past the 576 design, to more / taller rows)
    QRectF at(qreal x, qreal y, qreal w, qreal h) const { return QRectF(ox + c->u(x), oy + c->u(y), c->u(w), c->u(h)); }
    bool seven = false;   // (the Materials tab shows: seven tabs, closer together)
    QRectF tab(int i) const
    {
        return phone ? (seven ? at(86, 102 + 60 * i, 200, 52) : at(86, 102 + 70 * i, 200, 60))
                     : (seven ? at(42, 86 + 58 * i, 180, 50) : at(42, 86 + 68 * i, 180, 58));
    }
    QRectF card(int col, int row) const { return phone ? at(310 + 122 * col, 102 + cardPitch * row, 112, cardH) : at(238 + 90 * col, 86 + cardPitch * row, 80, cardH); }
    QRectF row(int i) const { return phone ? at(310, 102 + listPitch * i, 590, listH) : at(238, 86 + listPitch * i, 450, listH); }
    qreal actionsY = 0;   // (canvas units: under the details)
    QRectF action(int i) const { return phone ? at(926, actionsY + 52 * i, 300, 44) : at(708, actionsY + 52 * i, 262, 44); }
    qreal rowStep(bool list) const { return c->u(list ? listPitch : cardPitch); }
};

MenuBag::Layout MenuBag::layout(const Canvas& c) const
{
    Layout L;
    L.c = &c;
    L.phone = c.phone;
    L.seven = materialsOn;
    const bool list = listLayout(pocket);
    L.ox = c.area.center().x() - c.u(c.phone ? 640 : 512);
    L.oy = c.top576();
    const qreal E = L.E = c.extraH();
    if (c.phone)
    {
        L.panel = L.at(64, 16, 1200, 544 + E);
        L.title = L.at(84, 40, 1080, 36);
        L.close = L.at(1186, 32, 56, 56);
        L.items = L.at(310, 102, 600, 448 + E);
        // (taller than the desk's: the phone's bigger text gets its description's lines)
        L.details = L.at(926, 102, 316, list ? 186 : 168);
        L.actionsY = 102 + (list ? 186 : 168) + 10;
        L.strip = L.at(310, 496 + E, 590, 48);
        L.page = L.at(926, 510 + E, 120, 30);
        L.cols = 4; L.rows = 3; L.listRows = 7;
    }
    else
    {
        L.panel = L.at(18, 18, 988, 540 + E);
        L.title = L.at(41, 38, 941, 34);
        L.close = L.at(872, 490 + E, 110, 46);
        L.items = L.at(238, 86, 450, 390 + E);
        L.details = L.at(708, 86, 278, list ? 156 : 130);
        L.actionsY = 86 + (list ? 156 : 130) + 10;
        L.strip = L.at(238, 490 + E, 450, 46);
        L.hint = L.at(44, 500 + E, 190, 26);
        L.page = L.at(707, 500 + E, 100, 26);
        L.cols = 5; L.rows = 4; L.listRows = 7;
    }
    // the extra height: whole rows where they fit, the rest spread over the rows (taller cards)
    const qreal gp = c.phone ? 122 : 90, gh = c.phone ? 112 : 80, lp = c.phone ? 56 : 52, lh = c.phone ? 48 : 44;
    const int moreCards = int(E / gp), moreRows = int(E / lp);
    L.rows += moreCards;
    L.listRows += moreRows;
    L.cardPitch = gp + (E - moreCards * gp) / L.rows;
    L.cardH = gh + (L.cardPitch - gp);
    L.listPitch = lp + (E - moreRows * lp) / L.listRows;
    L.listH = lh + (L.listPitch - lp) * 0.5;
    return L;
}

// ---- today's look (MenuBagPaint.cpp) ----------------------------------------
void MenuBag::paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    const Theme& t = h.theme();
    BagDb& db = Db();
    extraU = c.extraH();
    const Layout L = layout(c);
    Hits hits;
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Dim(p, c);
    MenuStyle::Panel(p, c, L.panel, t);

    // header: the title in the player's colour, the pocket (phone), the name and the money
    Font(p, c, 24);
    Text(p, L.title, Qt::AlignLeft | Qt::AlignVCenter, "Bag", t.title);
    Font(p, c, 12);
    const QString money = QString("₽ %L1").arg(data.money);
    if (c.phone) Text(p, L.title.adjusted(c.u(52), 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, QString("%1 · %2").arg(PocketNames[pocket], money), t.textDim);
    else Text(p, L.title, Qt::AlignRight | Qt::AlignVCenter, data.name.isEmpty() ? money : QString("%1 · %2").arg(data.name, money), t.textDim);

    // the pocket rail
    for (int i = 0, at = 0; i < PocketCount; i++)
    {
        if (!pocketShown(i)) continue;
        const QRectF r = L.tab(at++);
        hits.tabs[i] = r;
        const bool sel = i == pocket;
        MenuStyle::Tile(p, c, r, c.u(14), t, true, sel);
        const qreal bs = c.u(c.phone ? 30 : 28);
        const QRectF badge(r.left() + c.u(16), r.center().y() - bs / 2, bs, bs);
        QPainterPath bp;
        bp.addRoundedRect(badge, c.u(5), c.u(5));
        p.fillPath(bp, QColor(0, 0, 0, 70));
        QColor rim = PocketColour(i, t);
        if (!sel) rim.setAlpha(110);
        p.setPen(QPen(rim, std::max<qreal>(1, c.u(sel ? 2 : 1.5))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(bp);
        DrawPocketIcon(p, badge.adjusted(bs * 0.1, bs * 0.1, -bs * 0.1, -bs * 0.1), i, t, sel);
        Font(p, c, c.phone ? 17 : 15);
        Text(p, QRectF(badge.right() + c.u(10), r.top(), r.width(), r.height()), Qt::AlignLeft | Qt::AlignVCenter, PocketNames[i], t.text);
        Font(p, c, 11);
        Text(p, r.adjusted(0, 0, -c.u(14), 0), Qt::AlignRight | Qt::AlignVCenter, QString::number(data.view[i].size()), sel ? t.text : t.textDim);
    }

    // the pocket's items
    const std::vector<Slot>& view = data.view[pocket];
    const bool list = listLayout(pocket);
    const int cols = list ? 1 : L.cols, rows = list ? L.listRows : L.rows;
    MenuScroll& sc = scroll[pocket];
    sc.layout(L.rowStep(list), rows, (int(view.size()) + cols - 1) / cols);
    sc.step();
    const int first = sc.top() * cols;
    if (view.empty())
    {
        Font(p, c, 14);
        const QString empty = pocket == Materials ? QString("No Materials yet. What you find goes here;\nbuilding on your island takes them after its Crates.")
                              : db.expand(135, {}).isEmpty() ? QString("It's empty.") : db.expand(135, {});
        Text(p, L.items, Qt::AlignCenter | Qt::TextWordWrap, empty, t.textDim);
    }
    p.save();
    p.setClipRect(L.items.adjusted(-c.u(6), 0, c.u(6), 0));   // (rows half scrolled out are cut at the edges)
    for (int i = first; i < int(view.size()) && i < first + cols * sc.drawCount(); i++)
    {
        const Slot& s = view[i];
        const QRectF r = (list ? L.row(i - first) : L.card((i - first) % cols, (i - first) / cols)).translated(0, -sc.offsetPx());
        hits.cards.push_back({i, r.intersected(L.items)});
        const bool sel = i == cursor[pocket], carried = moving == i;
        p.save();
        if (moving >= 0 && !carried && !sel) p.setOpacity(0.6);
        MenuStyle::Tile(p, c, r, c.u(list ? 12 : 14), t, true, sel || carried);
        if (list) paintRow(p, c, t, r, s);
        else paintCard(p, c, t, r, s);
        p.restore();
    }
    p.restore();
    // more above / below: the page indicator (a tap = the next page)
    const int pages = std::max(1, (int(view.size()) + cols * rows - 1) / (cols * rows));
    const int page = std::min(pages, sc.top() / std::max(1, rows) + 1 + (sc.top() % std::max(1, rows) ? 1 : 0));
    hits.pageRect = L.page;
    if (pages > 1)
    {
        Font(p, c, 11);
        Text(p, L.page, Qt::AlignLeft | Qt::AlignVCenter, QString("%1 / %2 ▾").arg(page).arg(pages), t.textDim);
    }

    // the selected item: its details and what the game offers for it
    const Slot* s = selected();
    paintDetails(p, c, t, L, s);
    const std::vector<Action> acts = actions();
    for (size_t i = 0; i < acts.size(); i++)
    {
        const QRectF r = L.action(int(i));
        hits.actions.push_back({acts[i].key, r});
        // the first thing the game offers is the primary button (the player's colour), as the mock-up
        const Style style = i == 0 && acts[i].style == StNeutral ? StPrimary : acts[i].style;
        paintButton(p, c, t, r, acts[i].label, style, zone == Actions && int(i) == actionFocus && modal == NoModal);
    }

    // the bottom row: hints, the message, Close (a phone: the X at the top right)
    if (!c.phone)
    {
        Font(p, c, 10);
        const QString hint = moving >= 0 ? "A: put it here · B: cancel"
                             : !canArrange(pocket) ? "L R pocket"
                             : list ? "L R / ◀ ▶ pocket · Select: move · Y: sort" : "L R pocket · Select: move · Y: sort";
        Text(p, L.hint, Qt::AlignLeft | Qt::AlignVCenter, hint, t.textDim);
        MenuStyle::Strip(p, c, L.strip, t, stripText(s));
        paintButton(p, c, t, L.close, "Close", StFlat, false, true);
    }
    else
    {
        if (!message.isEmpty()) MenuStyle::Strip(p, c, L.strip, t, message);
        MenuStyle::Flat(p, c, L.close, c.u(14), t);
        p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
        const QRectF x = L.close.adjusted(L.close.width() * 0.32, L.close.height() * 0.32, -L.close.width() * 0.32, -L.close.height() * 0.32);
        p.drawLine(x.topLeft(), x.bottomRight());
        p.drawLine(x.topRight(), x.bottomLeft());
    }
    hits.close = L.close;
    hits.panel = L.panel;
    hits.items = L.items;
    hits.rowStep = list ? L.rowStep(true) : L.rowStep(false);

    if (modal != NoModal) paintModal(p, c, t, L, s, hits);
    if (keep) lastHits = hits;
}

// a material's picture: the Materials pocket's crate (the store's materials have no game icon)
void MenuBag::paintMaterialIcon(QPainter& p, const Theme& t, const QRectF& box)
{
    const qreal side = std::min(box.width(), box.height()) * 0.8;
    DrawPocketIcon(p, QRectF(box.center().x() - side / 2, box.center().y() - side / 2, side, side), Materials, t, true);
}

void MenuBag::paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Slot& s)
{
    Font(p, c, 9);
    Text(p, r.adjusted(0, c.u(6), -c.u(8), 0), Qt::AlignRight | Qt::AlignTop, QString("×%1").arg(s.count), t.textDim);
    const QRectF pic(r.left(), r.top() + r.height() * 0.14, r.width(), r.height() * 0.52);
    if (s.material >= 0) paintMaterialIcon(p, t, pic);
    else MenuIcons::Draw(p, pic, GameData::ItemIcon(s.item));
    Font(p, c, c.phone ? 11 : 9);
    const QRectF nameBox(r.left() + c.u(3), r.bottom() - r.height() * 0.30, r.width() - c.u(6), r.height() * 0.26);
    Text(p, nameBox, Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextWordWrap, p.fontMetrics().elidedText(nameOf(s), Qt::ElideRight, int(nameBox.width() * 1.9)), t.text);
    if (s.registered) paintY(p, c, t, QRectF(r.left() + c.u(6), r.top() + c.u(6), c.u(14), c.u(14)));
}

void MenuBag::paintRow(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Slot& s)
{
    BagDb& db = Db();
    const QString name = db.name(s.item);
    qreal x = r.left() + c.u(14);
    if (s.pocket == PocketTMs && !s.inFree)
    {
        // TM number, the move's type (the game's own type icon), the move, its PP
        Font(p, c, 12);
        Text(p, QRectF(x, r.top(), c.u(56), r.height()), Qt::AlignLeft | Qt::AlignVCenter, name, t.textDim);
        x += c.u(62);
        GameData::MoveInfo mv;
        if (tmMove(s.item, mv))
        {
            MenuIcons::Draw(p, QRectF(x, r.top() + c.u(6), c.u(76), r.height() - c.u(12)), GameData::TypeIcon(mv.type));
            x += c.u(86);
            Font(p, c, 16);
            Text(p, QRectF(x, r.top(), r.right() - x - c.u(70), r.height()), Qt::AlignLeft | Qt::AlignVCenter, mv.name, t.text);
            Font(p, c, 10);
            Text(p, r.adjusted(0, 0, -c.u(16), 0), Qt::AlignRight | Qt::AlignVCenter, QString("PP %1").arg(mv.pp), t.textDim);
        }
        return;
    }
    // a key item (or a Free Space row): icon, name, the Y mark / the count
    MenuIcons::Draw(p, QRectF(x, r.top() + c.u(4), c.u(36), r.height() - c.u(8)), GameData::ItemIcon(s.item));
    x += c.u(46);
    Font(p, c, 16);
    Text(p, QRectF(x, r.top(), r.right() - x - c.u(60), r.height()), Qt::AlignLeft | Qt::AlignVCenter, name, t.text);
    if (s.registered) paintY(p, c, t, QRectF(r.right() - c.u(38), r.center().y() - c.u(11), c.u(22), c.u(22)));
    else if (canRegister(s))
    {
        // the game's empty checkbox: can be registered
        QPainterPath box;
        box.addRoundedRect(QRectF(r.right() - c.u(38), r.center().y() - c.u(11), c.u(22), c.u(22)), c.u(5), c.u(5));
        p.setPen(QPen(t.textDim, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(box);
    }
    else if (s.count > 1)
    {
        Font(p, c, 10);
        Text(p, r.adjusted(0, 0, -c.u(16), 0), Qt::AlignRight | Qt::AlignVCenter, QString("×%1").arg(s.count), t.textDim);
    }
}

// the "registered to Y" chip
void MenuBag::paintY(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r)
{
    QPainterPath path;
    path.addRoundedRect(r, c.u(5), c.u(5));
    p.fillPath(path, t.you);
    Font(p, c, r.height() / c.k * 0.62);
    Text(p, r, Qt::AlignCenter, "Y", t.onAccent);
}

void MenuBag::paintDetails(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, const Slot* s)
{
    BagDb& db = Db();
    const QRectF r = L.details;
    QPainterPath path;
    path.addRoundedRect(r, c.u(14), c.u(14));
    p.fillPath(path, t.surfaceBand);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    if (!s) return;
    const qreal pad = c.u(14);
    GameData::MoveInfo mv;
    if (s->pocket == PocketTMs && tmMove(s->item, mv))
    {
        // a TM: the move's type and name, its numbers, what it does, who in the party can learn it
        MenuIcons::Draw(p, QRectF(r.left() + pad, r.top() + c.u(8), c.u(66), c.u(34)), GameData::TypeIcon(mv.type));
        Font(p, c, 17);
        Text(p, QRectF(r.left() + pad + c.u(76), r.top() + c.u(10), r.width() - 2 * pad - c.u(76), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, mv.name, t.text);
        Font(p, c, 10);
        const QString nums = QString("POW %1    ACC %2    PP %3").arg(mv.power ? QString::number(mv.power) : QString("—"),
                                                                     mv.accuracy ? QString::number(mv.accuracy) : QString("—")).arg(mv.pp);
        Text(p, QRectF(r.left() + pad, r.top() + c.u(44), r.width() - 2 * pad, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, nums, t.textDim);
        const QString cat = mv.category.isEmpty() ? QString() : mv.category.left(1).toUpper() + mv.category.mid(1) + ". ";
        Text(p, QRectF(r.left() + pad, r.top() + c.u(64), r.width() - 2 * pad, r.height() - c.u(64 + 30)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, cat + mv.description, t.textDim);
        const QStringList who = learners(s->item);
        Text(p, QRectF(r.left() + pad, r.bottom() - c.u(26), r.width() - 2 * pad, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
             who.isEmpty() ? QString("Nobody in the party can learn it.") : "Can learn: " + who.join(", "), who.isEmpty() ? t.textDim : Duo::Green);
        return;
    }
    // an item (a material): its picture, name, how many, what it is
    const QRectF pic(r.left() + pad, r.top() + c.u(12), c.u(56), c.u(56));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 60));
    p.drawEllipse(pic);
    const bool material = s->material >= 0;
    if (material) paintMaterialIcon(p, t, pic);
    else MenuIcons::Draw(p, pic.adjusted(c.u(4), c.u(4), -c.u(4), -c.u(4)), GameData::ItemIcon(s->item));
    Font(p, c, 16);
    Text(p, QRectF(pic.right() + c.u(12), r.top() + c.u(16), r.right() - pic.right() - c.u(20), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, material ? s->name : db.name(s->item), t.text);
    Font(p, c, 10);
    Text(p, QRectF(pic.right() + c.u(12), r.top() + c.u(42), r.right() - pic.right() - c.u(20), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
         material ? QString("×%1 of %2 in the Bag").arg(s->count).arg(materialsMost) : QString("×%1 in the Bag").arg(s->count), t.textDim);
    const QString desc = material ? QString("A material for building on your island. Put it in your island's Crates at the Crate Terminal; "
                                            "building takes from the Crates first, then from here.")
                                  : GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, s->item);
    if (!desc.isEmpty())
        Text(p, QRectF(r.left() + pad, pic.bottom() + c.u(6), r.width() - 2 * pad, r.bottom() - pic.bottom() - c.u(12)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, desc, t.textDim);
}

void MenuBag::paintButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, Style style, bool focused, bool centre)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal rad = c.u(12);
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    QPainterPath edge;
    edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3), rad + c.u(3));
    p.fillPath(edge, t.edge);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor rim = t.frame.lighter(135);   // (a button's rim reads a little brighter than a card's)
    if ((focused && style != StDanger) || style == StPrimary) { g = MenuStyle::SelectionFill(r, t); rim = t.you; }
    else if (style == StDanger) { g.setColorAt(0, QColor(0x4a, 0x12, 0x18)); g.setColorAt(1, QColor(0x2e, 0x0a, 0x0e)); rim = QColor(0xff, 0x3b, 0x30); }   // (darker than the player's coral, with a trash can: Rosa's #ff4a63 Give and Trash looked the same)
    else if (style == StGrey) { g.setColorAt(0, QColor(0x6a, 0x6c, 0x74)); g.setColorAt(1, QColor(0x45, 0x47, 0x4f)); rim = MenuStyle::Grey; }
    else if (style == StFlat) { g.setColorAt(0, t.surfaceRaised); g.setColorAt(1, t.surfaceBand); rim = t.frame; }
    else { g.setColorAt(0, t.surfaceHigh); g.setColorAt(1, t.surfaceRaised); }
    p.fillPath(path, g);
    if (focused) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
    else { p.setPen(QPen(rim, std::max<qreal>(1, c.u(style == StFlat ? 2 : 3)))); p.setBrush(Qt::NoBrush); p.drawPath(path); }
    Font(p, c, 15);
    QRectF textR = centre ? r : r.adjusted(c.u(18), 0, -c.u(10), 0);
    if (style == StDanger)
    {
        // a small trash can before the word, drawn (no picture needed)
        const qreal ic = std::min(c.u(18), r.height() * 0.5);
        QFontMetricsF fm(p.font());
        const qreal tw = fm.horizontalAdvance(label);
        const qreal gap = c.u(8);
        const qreal x0 = centre ? r.center().x() - (ic * 0.8 + gap + tw) / 2 : r.left() + c.u(14);
        const QRectF can(x0, r.center().y() - ic / 2, ic * 0.8, ic);
        p.setPen(QPen(QColor(0xff, 0x8a, 0x80), std::max<qreal>(1.5, c.u(2)), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(can.left() - ic * 0.05, can.top() + ic * 0.2), QPointF(can.right() + ic * 0.05, can.top() + ic * 0.2));
        p.drawLine(QPointF(can.center().x() - ic * 0.15, can.top()), QPointF(can.center().x() + ic * 0.15, can.top()));
        p.drawLine(QPointF(can.center().x() - ic * 0.15, can.top()), QPointF(can.center().x() - ic * 0.15, can.top() + ic * 0.2));
        p.drawLine(QPointF(can.center().x() + ic * 0.15, can.top()), QPointF(can.center().x() + ic * 0.15, can.top() + ic * 0.2));
        QPainterPath body;
        body.moveTo(can.left() + ic * 0.08, can.top() + ic * 0.3);
        body.lineTo(can.left() + ic * 0.16, can.bottom());
        body.lineTo(can.right() - ic * 0.16, can.bottom());
        body.lineTo(can.right() - ic * 0.08, can.top() + ic * 0.3);
        p.drawPath(body);
        textR = QRectF(can.right() + gap, r.top(), r.right() - can.right() - gap - c.u(6), r.height());
        Text(p, textR, Qt::AlignLeft | Qt::AlignVCenter, label, QColor(0xff, 0xd8, 0xd4));
    }
    else
        Text(p, textR, (centre ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter, label, t.text);
    p.restore();
}

void MenuBag::paintModal(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, const Slot* s, Hits& hits)
{
    Layout M = L;
    M.oy += c.u(L.E / 2);   // (the box in the middle of a taller page)
    const BagDb& db = Db();
    MenuStyle::Shade(p, L.panel.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), 0.5);
    const qreal cx = c.phone ? 640 : 512;
    if (modal == SortMenu)
    {
        static const int lines[SortCount] = {152, 153, 154, 155, 156};   // By Type ... By Number
        static const char* own[SortCount] = {"By Type", "By Name", "From Most", "From Fewest", "By Number"};
        const QRectF box = M.at(cx - 170, 110, 340, 356);
        hits.modalBox = box;
        MenuStyle::Panel(p, c, box, t);
        Font(p, c, 15);
        const QString title = db.expand(151, {});
        Text(p, M.at(cx - 150, 124, 300, 30), Qt::AlignLeft | Qt::AlignVCenter, title.isEmpty() ? QString("How do you want to sort items?") : title, t.text);
        for (int i = 0; i < SortCount; i++)
        {
            const QRectF r = M.at(cx - 150, 164 + 50 * i, 300, 42);
            const QString label = db.expand(lines[i], {});
            paintButton(p, c, t, r, label.isEmpty() ? QString(own[i]) : label, StNeutral, i == sortFocus);
            hits.modal.push_back({QString("sort%1").arg(i), r});
        }
        const QRectF cancel = M.at(cx - 150, 164 + 50 * SortCount, 300, 42);
        paintButton(p, c, t, cancel, "Cancel", StFlat, false);
        hits.modal.push_back({"cancel", cancel});
        return;
    }
    if (!s) return;
    const QRectF box = M.at(cx - 209, 170, 418, 236);
    hits.modalBox = box;
    MenuStyle::Panel(p, c, box, t);
    const QString plural = Plural(db.name(s->item), modal == TossCount ? 2 : tossCount);
    Font(p, c, 15);
    const QString title = modal == TossCount ? QString("Trash how many %1?").arg(plural)
                                             : db.expand(55, {plural, QString::number(tossCount)});
    Text(p, M.at(cx - 187, 188, 374, 34), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, title, t.text);
    Font(p, c, 10);
    Text(p, M.at(cx - 187, 220, 374, 18), Qt::AlignLeft | Qt::AlignVCenter, QString("You have ×%1.").arg(s->count), t.textDim);
    const QRectF minus = M.at(cx - 156, 258, 56, 56), count = M.at(cx - 88, 256, 124, 60), plus = M.at(cx + 48, 258, 56, 56);
    if (modal == TossCount)
    {
        paintButton(p, c, t, minus, "–", StFlat, false, true);
        paintButton(p, c, t, plus, "+", StFlat, false, true);
        hits.modal.push_back({"minus", minus});
        hits.modal.push_back({"plus", plus});
        Font(p, c, 9);
        Text(p, M.at(cx + 114, 262, 80, 48), Qt::AlignLeft | Qt::AlignVCenter, "▲▼ ±1\n◀▶ ±10", t.textDim);
    }
    paintButton(p, c, t, count, QString("×%1").arg(tossCount), StFlat, modal == TossCount, true);
    const QRectF ok = M.at(cx - 187, 334, 180, 46), cancel = M.at(cx + 7, 334, 180, 46);
    paintButton(p, c, t, ok, "Trash", StDanger, false, true);
    paintButton(p, c, t, cancel, "Cancel", StFlat, false, true);
    if (modal == TossConfirm)
    {
        QPainterPath f;
        const QRectF on = confirmYes ? ok : cancel;
        f.addRoundedRect(on, c.u(12), c.u(12));
        MenuStyle::DrawSelection(p, f, std::max<qreal>(1, c.u(3)), t, true);
    }
    hits.modal.push_back({"ok", ok});
    hits.modal.push_back({"cancel", cancel});
}
}  // namespace BagScreen
