/*
    Duotone: the PC page's windows (GPL-3.0, same as melonDS): MenuPCWindows.h.
*/
#include "MenuPCWindows.h"

#include <QJsonArray>
#include <QLinearGradient>
#include <algorithm>

#include "AffixScreens.h"
#include "MenuGadgets.h"
#include "MenuIcons.h"
#include "MenuPCDraw.h"
#include "PanelStyle.h"

using namespace MenuStyle;
using namespace MenuGadgets;
using namespace IronMailbox::Menu;   // the PC page's commands (IRONMENU_reader.h)

namespace PcPage
{
// Rename's keyboard, row by row (its keys' ids: 300 + row * 10 + key)
const QString KeyRows[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM .'"};
// a box's name, at most (the game's)
constexpr int BoxNameMax = 8;
// Search's name, at most
constexpr int SearchTextMax = 12;

// ---- about the picked Pokemon ---------------------------------------------------------------------
PcWindow::Size DetailsWindow::size() const
{
    const Mon* m = view.picked();
    return m && m->prefixes.size() + m->suffixes.size() > 4 ? Size::Page : Size::Full;
}
void DetailsWindow::paint(WinPaint& w)
{
    const Mon* m = view.picked();
    if (!m) return;
    if (m->pid != about) { about = m->pid; asked.reset(); }
    asked.setHeld(view.affixKey().held);
    const QRectF above = w.in.adjusted(0, 0, 0, -w.buttonH - w.c.u(10));
    const std::vector<QRectF> at = PaintMonLong(w.p, w.c, w.t, above, *m, lines.of(m->record), asked, view.affixKey());
    if (w.keep) { places = at; room = above; }
    w.bottom({{1, "Back"}}, 1);
}
void DetailsWindow::hit(int id)
{
    if (id == 1) view.closeWindow();
}
bool DetailsWindow::hold(QPointF at)
{
    for (size_t i = 0; i < places.size(); i++)
        if (places[i].contains(at)) { asked.press(int(i), AffixLines::NowMs()); return true; }
    return false;
}
QJsonObject DetailsWindow::affixes() const
{
    const Mon* m = view.picked();
    if (!m) return {};
    QJsonArray all;
    for (const AffixLines::Line& l : AffixRead::Of(m->record))
    {
        QJsonObject o = AffixLines::Json(l.shown(asked.numbers(int(all.size()))));
        if (all.size() < int(places.size())) o["rect"] = RectJson(places[size_t(all.size())]);
        all.append(o);
    }
    return {{"lines", all}, {"rect", RectJson(room)}, {"help", AffixLines::HelpFor(view.affixKey(), "an affix").full}};
}

void ReleaseWindow::paint(WinPaint& w)
{
    const Mon* m = view.picked();
    if (!m) return;
    Font(w.p, w.c, 18);
    Text(w.p, QRectF(w.in.left(), w.in.top(), w.in.width(), w.c.u(60)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
         QString("Release %1? It won't come back.%2").arg(monName(*m)).arg(m->item ? QString(" Its %1 goes into the Bag.").arg(Db().itemName(m->item)) : QString()),
         w.t.text);
    w.bottom({{1, "Keep it"}, {2, "Release"}}, 1);
}
void ReleaseWindow::hit(int id)
{
    const Mon* m = view.picked();
    if (id == 2 && m) view.command(CmdPcRelease, 0, 0, QString("%1 was released. Bye-bye, %1!").arg(monName(*m)));
    if (id == 1 || id == 2) view.closeWindow();
}

void MarksWindow::paint(WinPaint& w)
{
    const Mon* m = view.picked();
    if (!m) return;
    QPainter& p = w.p;
    const Canvas& c = w.c;
    Font(p, c, 20);
    Text(p, QRectF(w.in.left(), w.in.top(), w.in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, QString("Markings for %1").arg(monName(*m)), w.t.title);
    const qreal s = c.u(c.phone ? 76 : 64);
    const qreal x0 = w.in.center().x() - (6 * s + 5 * c.u(10)) / 2;
    for (int i = 0; i < 6; i++)
    {
        const QRectF r(x0 + i * (s + c.u(10)), w.in.top() + c.u(60), s, s);
        const bool on = draft & (1 << i);
        Tile(p, c, r, c.u(12), w.t, true, w.focused(10 + i));
        Font(p, c, 28);
        Text(p, r, Qt::AlignCenter, MarkSymbols[i], on ? w.t.you : w.t.textDim);
        w.tappable(10 + i, r);
    }
    w.bottom({{1, "Cancel"}, {2, "OK"}}, 2);
}
void MarksWindow::hit(int id)
{
    if (id >= 10 && id < 16) draft ^= 1 << (id - 10);
    if (id == 2 && view.picked()) view.command(CmdPcMark, u32(draft), 0, "Markings changed.");
    if (id == 1 || id == 2) view.closeWindow();
}

void ItemWindow::paint(WinPaint& w)
{
    const Mon* m = view.picked();
    if (!m) return;
    QPainter& p = w.p;
    const Canvas& c = w.c;
    const Theme& t = w.t;
    const QRectF& in = w.in;
    cols = c.phone ? 5 : 6;
    Font(p, c, 20);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter,
         m->item ? QString("%1 holds the %2.").arg(monName(*m)).arg(Db().itemName(m->item)) : QString("%1 holds nothing. Give it:").arg(monName(*m)), t.title);
    const QRectF list(in.left(), in.top() + c.u(40), in.width(), in.height() - c.u(40) - w.buttonH - c.u(12));
    Card(p, c, list, t);
    const qreal cw = (list.width() - c.u(16)) / cols, ch = c.u(c.phone ? 58 : 48);
    const int rows = std::max(1, int((list.height() - c.u(16)) / ch));
    const int n = int(bag.size());
    // (MenuScroll: the items follow the finger; docs/MENUS.md "Scrolling")
    scroll.layout(ch, rows, (n + cols - 1) / cols);
    scroll.step();
    listRect = list;
    const int itemTop = scroll.top();
    p.save();
    p.setClipRect(list);
    for (int k = itemTop * cols; k < n && k < (itemTop + scroll.drawCount()) * cols; k++)
    {
        const int row = k / cols - itemTop, col = k % cols;
        const QRectF r(list.left() + c.u(8) + col * cw + c.u(3), list.top() + c.u(8) + row * ch + c.u(3) - scroll.offsetPx(), cw - c.u(6), ch - c.u(6));
        Tile(p, c, r, c.u(10), t, true, w.focused(100 + k));
        const QImage& ic = Db().itemIcon(bag[k].first);
        if (!ic.isNull()) MenuIcons::Draw(p, QRectF(r.left() + c.u(2), r.top(), r.height(), r.height()), ic);
        Font(p, c, 11);
        Text(p, QRectF(r.left() + r.height(), r.top() + c.u(2), r.width() - r.height() - c.u(4), r.height() * 0.55), Qt::AlignLeft | Qt::AlignVCenter,
             Db().itemName(bag[k].first), t.text);
        Text(p, QRectF(r.left() + r.height(), r.center().y(), r.width() - r.height() - c.u(4), r.height() * 0.45), Qt::AlignLeft | Qt::AlignVCenter,
             QString("×%1").arg(bag[k].second), t.textDim);
        w.tappable(100 + k, r.intersected(list));
    }
    if (n == 0) { Font(p, c, 14); Text(p, list, Qt::AlignCenter, "Nothing in the Bag a Pokemon can hold.", t.textDim); }
    p.restore();
    std::vector<std::pair<int, QString>> bs;
    if (n > cols * rows) { bs.push_back({3, "▲"}); bs.push_back({4, "▼"}); }
    if (m->item) bs.push_back({2, "Take"});
    bs.push_back({1, "Back"});
    w.bottom(bs, m->item ? 2 : 1);
}
void ItemWindow::hit(int id)
{
    const Mon* m = view.picked();
    if (id == 1) view.closeWindow();
    if (id == 2 && m && m->item) { view.command(CmdPcTake, 0, 0, QString("Took the %1 from %2.").arg(Db().itemName(m->item)).arg(monName(*m))); view.closeWindow(); }
    if (id == 3) scroll.wheel(-1);
    if (id == 4) scroll.wheel(1);
    if (id >= 100 && id - 100 < int(bag.size()) && m)
    {
        const int item = bag[id - 100].first;
        view.give(item, false, QString("Gave %1 the %2.").arg(monName(*m)).arg(Db().itemName(item)));
        view.closeWindow();
    }
}
ShownList ItemWindow::list(int focus)
{
    return {&scroll, listRect, focus >= 100 ? (focus - 100) / cols : -1};
}

void SwapItemWindow::paint(WinPaint& w)
{
    const Mon* m = view.picked();
    if (!m) return;
    Font(w.p, w.c, 18);
    Text(w.p, QRectF(w.in.left(), w.in.top(), w.in.width(), w.c.u(80)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
         QString("%1 is holding the %2. Swap it for the %3?").arg(monName(*m)).arg(Db().itemName(m->item)).arg(Db().itemName(item)), w.t.text);
    w.bottom({{1, "No"}, {2, "Swap"}}, 2);
}
void SwapItemWindow::hit(int id)
{
    const Mon* m = view.picked();
    if (id == 2 && m) view.give(item, true, QString("Gave %1 the %2.").arg(monName(*m)).arg(Db().itemName(item)));
    if (id == 1 || id == 2) view.closeWindow();
}

// ---- the game's boxes: Jump / Rename / Wallpaper ------------------------------------------------
int OptionsWindow::open(bool jump)
{
    if (jump) { tab = TabJump; return 200 + boxes.box(); }
    if (tab == TabRename) nameDraft = game.names[boxes.box()].left(BoxNameMax);
    return 20 + tab;
}
void OptionsWindow::setTab(int t)
{
    tab = std::clamp(t, int(TabJump), int(TabWallpaper));
}
void OptionsWindow::rename(const QString& name)
{
    nameDraft = name;
    saveName();
}
void OptionsWindow::saveName()
{
    const QString n = nameDraft.trimmed().left(BoxNameMax);
    if (n.isEmpty()) { view.say("A box needs a name."); return; }
    view.renameBox(boxes.box(), n);
}
bool OptionsWindow::type(QChar ch)
{
    if (nameDraft.size() >= BoxNameMax) return false;
    nameDraft += ch;
    return true;
}
void OptionsWindow::paint(WinPaint& w)
{
    QPainter& p = w.p;
    const Canvas& c = w.c;
    const Theme& t = w.t;
    const QRectF& in = w.in;
    const qreal bh = w.buttonH;
    const char* tabs[3] = {"Jump", "Rename", "Wallpaper"};
    const qreal tw = c.u(c.phone ? 150 : 130);
    for (int i = 0; i < 3; i++)
    {
        const QRectF r(in.left() + i * (tw + c.u(8)), in.top(), tw, bh);
        Button(p, c, r, t, tabs[i], true, w.focused(20 + i) || tab == i, tab == i, c.phone ? 16 : 14);
        w.tappable(20 + i, r);
    }
    const QRectF body(in.left(), in.top() + bh + c.u(12), in.width(), in.height() - 2 * bh - c.u(24));
    if (tab == TabJump)
    {
        const int cols = 6;
        const qreal cw = body.width() / cols, ch = std::min(c.u(c.phone ? 70 : 60), body.height() / 4);
        const int curBox = boxes.box();
        for (int b = 0; b < game.boxCount; b++)
        {
            const QRectF r(body.left() + (b % cols) * cw + c.u(3), body.top() + (b / cols) * ch + c.u(3), cw - c.u(6), ch - c.u(6));
            const Wall& wall = Walls[game.walls[b]];
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, wall.top); g.setColorAt(1, wall.bottom);
            p.fillPath(RoundPath(r, c.u(10)), g);
            p.setPen(QPen(b == curBox ? t.you : t.frame, c.u(b == curBox ? 2.5 : 1.5)));
            p.drawPath(RoundPath(r, c.u(10)));
            p.restore();
            Font(p, c, 12);
            Text(p, QRectF(r.left() + c.u(6), r.top() + c.u(2), r.width() - c.u(12), r.height() * 0.55), Qt::AlignLeft | Qt::AlignVCenter, game.names[b], White);
            Font(p, c, 11);
            Text(p, QRectF(r.left() + c.u(6), r.center().y(), r.width() - c.u(12), r.height() * 0.45), Qt::AlignLeft | Qt::AlignVCenter,
                 QString("%1/30").arg(game.monsIn(b)), QColor(230, 230, 230));
            if (filters.any())
            {
                int n = 0;
                for (const Mon& m : game.boxes[b]) n += filters.matches(m) ? 1 : 0;
                if (n)
                {
                    const QRectF chip(r.right() - c.u(30), r.top() + c.u(4), c.u(26), c.u(18));
                    Chip(p, c, chip, QString::number(n), t.you, t.onAccent);
                }
            }
            if (w.focused(200 + b)) Focus(p, c, r, c.u(10), t);
            w.tappable(200 + b, r);
        }
    }
    else if (tab == TabRename)
    {
        const QRectF field(body.left(), body.top(), body.width(), c.u(40));
        Card(p, c, field, t);
        Font(p, c, 20);
        Text(p, field.adjusted(c.u(12), 0, -c.u(12), 0), Qt::AlignLeft | Qt::AlignVCenter, nameDraft + "_", t.text);
        Font(p, c, 11);
        Text(p, field.adjusted(c.u(12), 0, -c.u(12), 0), Qt::AlignRight | Qt::AlignVCenter, QString("%1/%2").arg(nameDraft.size()).arg(BoxNameMax), t.textDim);
        const qreal kh = std::min(c.u(c.phone ? 46 : 38), (body.height() - c.u(52)) / 4 - c.u(4));
        const qreal kw = body.width() / 10;
        for (int rr = 0; rr < 4; rr++)
            for (int k = 0; k < 10; k++)
            {
                QChar ch = KeyRows[rr][k];
                if (lower && ch.isLetter()) ch = ch.toLower();
                const QRectF r(body.left() + k * kw + c.u(2), body.top() + c.u(50) + rr * (kh + c.u(4)), kw - c.u(4), kh);
                const int id = 300 + rr * 10 + k;
                Button(p, c, r, t, ch == ' ' ? QString("␣") : QString(ch), true, w.focused(id), false, 15);
                w.tappable(id, r);
            }
    }
    else
    {
        const int cols = 8;
        const qreal cw = body.width() / cols, ch = std::min(c.u(c.phone ? 90 : 80), body.height() / 2);
        for (int wp = 0; wp < Wallpapers; wp++)
        {
            const QRectF r(body.left() + (wp % cols) * cw + c.u(4), body.top() + (wp / cols) * ch + c.u(4), cw - c.u(8), ch - c.u(8));
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, Walls[wp].top); g.setColorAt(1, Walls[wp].bottom);
            p.fillPath(RoundPath(r, c.u(10)), g);
            const int shown = game.walls[boxes.box()];
            p.setPen(QPen(wp == shown ? t.you : t.frame, c.u(wp == shown ? 3 : 1.5)));
            p.drawPath(RoundPath(r, c.u(10)));
            p.restore();
            Font(p, c, 11);
            Text(p, QRectF(r.left(), r.bottom() - c.u(20), r.width(), c.u(18)), Qt::AlignCenter, Walls[wp].name, White);
            if (w.focused(400 + wp)) Focus(p, c, r, c.u(10), t);
            w.tappable(400 + wp, r);
        }
    }
    std::vector<std::pair<int, QString>> bs;
    if (tab == TabRename) { bs.push_back({5, lower ? "ABC" : "abc"}); bs.push_back({6, "Delete"}); bs.push_back({7, "Save name"}); }
    bs.push_back({1, "Done"});
    w.bottom(bs, tab == TabRename ? 7 : 1);
}
void OptionsWindow::hit(int id)
{
    if (id == 1) view.closeWindow();
    const int curBox = boxes.box();
    if (id >= 20 && id < 23) { tab = id - 20; if (tab == TabRename) nameDraft = game.names[curBox].left(BoxNameMax); }
    if (id >= 200 && id < 200 + game.boxCount) { view.goToPage(id - 200); view.closeWindow(); }
    if (id >= 400 && id < 400 + Wallpapers) view.setWallpaper(curBox, id - 400);
    if (id >= 300 && id < 340)
    {
        QChar ch = KeyRows[(id - 300) / 10][(id - 300) % 10];
        if (lower && ch.isLetter()) ch = ch.toLower();
        type(ch);
    }
    if (id == 5) lower = !lower;
    if (id == 6) nameDraft.chop(1);
    if (id == 7) saveName();
}

// ---- the store's Sort ---------------------------------------------------------------------------
void SortWindow::paint(WinPaint& w)
{
    QPainter& p = w.p;
    const Canvas& c = w.c;
    const Theme& t = w.t;
    const QRectF& in = w.in;
    const qreal bh = w.buttonH;
    Font(p, c, 20);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, "Show each Place by", t.title);
    const qreal ow = (in.width() - 4 * c.u(8)) / 5;
    for (int o = 0; o < int(PcStore::Order::Count); o++)
    {
        const QRectF r(in.left() + o * (ow + c.u(8)), in.top() + c.u(40), ow, bh);
        const bool now = int(store.order()) == o;
        Button(p, c, r, t, PcStore::OrderNames[o], true, w.focused(500 + o) || now, now, c.phone ? 16 : 14);
        w.tappable(500 + o, r);
    }
    Font(p, c, 12);
    Text(p, QRectF(in.left(), in.top() + c.u(48) + bh, in.width(), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
         "Only how they're shown: nobody moves.", t.textDim);
    // the pages, to jump to
    const QRectF body(in.left(), in.top() + c.u(80) + bh, in.width(), in.height() - c.u(90) - 2 * bh);
    const int cols = 6;
    const qreal cw = body.width() / cols, ch = std::min(c.u(c.phone ? 60 : 50), body.height() / 4);
    for (int i = 0; i < store.pageCount() && i < 24; i++)
    {
        const QRectF r(body.left() + (i % cols) * cw + c.u(3), body.top() + (i / cols) * ch + c.u(3), cw - c.u(6), ch - c.u(6));
        Button(p, c, r, t, store.pageLabel(i), true, w.focused(600 + i) || i == store.page(), false, 12);
        w.tappable(600 + i, r);
    }
    w.bottom({{1, "Done"}}, 1);
}
void SortWindow::hit(int id)
{
    if (id == 1) view.closeWindow();
    if (id >= 500 && id < 500 + int(PcStore::Order::Count)) { view.setOrder(PcStore::Order(id - 500)); view.closeWindow(); }
    if (id >= 600 && id < 600 + store.pageCount()) { view.goToPage(id - 600); view.closeWindow(); }
}

// ---- Search's filters -----------------------------------------------------------------------------
void SearchWindow::paint(WinPaint& w)
{
    QPainter& p = w.p;
    const Canvas& c = w.c;
    const Theme& t = w.t;
    const QRectF& in = w.in;
    Font(p, c, 20);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, view.grid().searchTitle(), t.title);
    const int total = filters.any() ? int(view.grid().find([this](const Mon& m) { return filters.matches(m); }).size()) : 0;
    Font(p, c, 13);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignRight | Qt::AlignVCenter,
         filters.any() ? QString("%1 found").arg(total) : QString(), t.textDim);
    qreal y = in.top() + c.u(40);
    if (!c.phone)
    {
        const QRectF field(in.left(), y, in.width(), c.u(36));
        Card(p, c, field, t);
        Font(p, c, 16);
        Text(p, field.adjusted(c.u(12), 0, -c.u(12), 0), Qt::AlignLeft | Qt::AlignVCenter,
             filters.text.isEmpty() ? QString("Type a name…") : filters.text + "_", filters.text.isEmpty() ? t.textDim : t.text);
        y += c.u(46);
    }
    Caption(p, c, QRectF(in.left(), y, in.width(), c.u(18)), t, "RARITY");
    y += c.u(22);
    const qreal chw = c.u(c.phone ? 118 : 104), chh = c.u(c.phone ? 44 : 34);
    for (int k = 0; k < 5; k++)
    {
        const QRectF r(in.left() + k * (chw + c.u(8)), y, chw, chh);
        const bool on = filters.tier == (k == 0 ? -1 : k);
        Button(p, c, r, t, k == 0 ? QString("Any") : AffixScreens::TierName(k), true, w.focused(30 + k), on, 13,
               k > 0 && on ? AffixScreens::TierColor(k).darker(260) : QColor());
        w.tappable(30 + k, r);
    }
    y += chh + c.u(14);
    Caption(p, c, QRectF(in.left(), y, in.width(), c.u(18)), t, "TYPE");
    y += c.u(22);
    const int tcols = 9;
    const qreal tw = (in.width() + c.u(6)) / tcols, th = c.u(c.phone ? 40 : 32);
    for (int ty = 0; ty < 18; ty++)
    {
        const QRectF r(in.left() + (ty % tcols) * tw, y + (ty / tcols) * (th + c.u(6)), tw - c.u(6), th);
        const bool on = filters.type == ty;
        Button(p, c, r, t, Db().typeNamed(ty).left(c.phone ? 4 : 5), true, w.focused(40 + ty), false, 11,
               on ? PanelStyle::TypeColour(ty).darker(200) : QColor());
        w.tappable(40 + ty, r);
    }
    w.bottom({{3, "Clear"}, {1, w.over ? "Show them" : "Done"}}, 1);
}
void SearchWindow::hit(int id)
{
    if (id == 1) view.closeToFresh();
    if (id == 3) filters.clear();
    if (id >= 30 && id < 35) filters.tier = id == 30 ? -1 : id - 30;
    if (id >= 40 && id < 58) filters.type = filters.type == id - 40 ? -1 : id - 40;
}
bool SearchWindow::type(QChar ch)
{
    if (filters.text.size() >= SearchTextMax) return false;
    filters.text += ch;
    return true;
}
}  // namespace PcPage
