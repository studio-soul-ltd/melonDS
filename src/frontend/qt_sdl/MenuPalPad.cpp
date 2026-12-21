/*
    Duotone: the Pal Pad in the Duotone look (GPL-3.0, same as melonDS). Screen 91 on the menu
    framework (MenuScreens.h, docs/MENUS.md "The gadgets"), from mock-up B (build/mockups/B/
    pal-pad.html). The game's Pal Pad is the Friend Roster of Nintendo WFC (Friend Codes), which is
    gone; ours lists the people this save has played co-op with (MenuGadgets::Coop().partners: name,
    last played, sessions, battles together) and is a door to co-op: "Open Co-op" leaves for the
    map the game's own way and opens Duotone's co-op page there. The game's own Friend Roster
    (still in the save, unused) is one button away ("The game's Pal Pad").

    The game's side (src/code/menu/gadget_screens.h): the Pal Pad's proc is ours while this page is
    up (the map is closed, as under the game's Pal Pad). Its data (the mailbox's +0x40 block):
      +0 part (1), +4 GameData, +8 the player's info (+0 name, +0x10 u16 ID, +0x1D sex).
    Commands: 90 Back (to the Bag / the map, as the game's own Back), 91 Leave (close everything),
    93 Game (the game's own screen runs from here).
*/
#include "MenuGadgets.h"

#include <QJsonArray>
#include <QPainterPath>

#include "PanelStyle.h"
#include "MenuScroll.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace MenuGadgets;

namespace
{
const int MaxRows = 4;

class MenuPalPad : public Menu
{
public:
    bool read(const MenuReader& r) override
    {
        if (!MenuGadgetsWanted() || r.d8(GadgetData::OffPart) != 1) return false;
        const u32 info = r.d32(GadgetData::OffPlayerInfo);
        if (!MenuReader::ram(info)) return false;
        const QString n = r.name(info);
        const int i = r.rd16(info + 0x10);
        if (n != name || i != id) { name = n; id = i; changed = true; }
        const CoopFacts f = MenuGadgets::Coop();
        if (f.partners.size() != coop.partners.size() || f.phase != coop.phase || f.peers != coop.peers) changed = true;
        coop = f;
        return true;
    }
    void tick(MenuHost& host) override { if (changed) { changed = false; host.redraw(); } }
    void opened() override { focus = 0; sc.reset(); padShown = false; message.clear(); }

    void pad(MenuHost& host, const MenuPad& pd) override
    {
        if (pd.b) { host.answer(CmdGadgetBack); return; }
        if (pd.x || pd.start) { host.answer(CmdGadgetBack); return; }
        const int n = int(coop.partners.size());
        if (pd.dx || pd.dy)
        {
            if (!padShown) padShown = true;
            else if (focus < n && pd.dy && !sc.visible(focus)) { focus = std::clamp(sc.nearestVisible(focus), 0, n - 1); sc.show(focus); }   // (a drag left it out of view)
            else if (focus < n && pd.dy)   // the list: one row at a time, scrolling
            {
                if (pd.dy < 0 && focus > 0) focus--;
                else if (pd.dy > 0 && focus + 1 < n) focus++;
                else if (pd.dy > 0) focus = n + 1;   // below the list: the game's Pal Pad
                if (focus < n) sc.show(focus);
            }
            else if (focus < n && pd.dx > 0) focus = n;   // -> Open Co-op
            else
            {
                const std::vector<QRectF> R = buttons(lastCanvas);
                const int at = Navigate(R, focus - n, pd.dx, pd.dy);
                if (at != focus - n) focus = n + at;
                else if (n > 0 && (pd.dx < 0 || pd.dy < 0)) focus = std::min(n - 1, sc.visibleFirst());
            }
            host.redraw();
        }
        if (pd.a) { padShown = true; activate(host, focus); }
    }

    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override
    {
        const Theme& t = host.theme();
        const Frame f = MakeFrame(c);
        const int n = int(coop.partners.size());
        const std::vector<QRectF> B = buttons(c);
        auto sel = [&](int i) { return padShown && focus == i; };
        PaintFrame(p, c, t, f, "Pal Pad", t.title, "friends", hint(), c.phone ? QString() : "↑↓ choose · A open · B close", sel(n + 2));
        const QRectF list = listRect(c);
        Caption(p, c, QRectF(list.left(), f.body.top(), list.width(), c.u(18)), t, "PARTNERS (DUOTONE CO-OP)");
        std::vector<QRectF> rows;
        const qreal rh = rowHeight(c), gap = c.u(8);
        if (n == 0)
        {
            Card(p, c, QRectF(list.left(), list.top(), list.width(), rh * 1.6), t);
            Font(p, c, 15);
            Text(p, QRectF(list.left() + c.u(20), list.top(), list.width() - c.u(40), rh * 1.6), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                 "Nobody yet. People you play co-op with are listed here.", t.textDim);
        }
        // the partners (MenuScroll: they follow the finger past MaxRows)
        const QRectF rowsArea(list.left(), list.top(), list.width(), MaxRows * (rh + gap) - gap);
        sc.layout(rh + gap, MaxRows, n);
        sc.step();
        const int top = sc.top();
        p.save();
        p.setClipRect(rowsArea.adjusted(-c.u(6), 0, c.u(6), 0));
        for (int i = top; i < n && i < top + sc.drawCount(); i++)
        {
            const Partner& pt = coop.partners[i];
            const QRectF r = QRectF(list.left(), list.top() + (i - top) * (rh + gap), list.width(), rh).translated(0, -sc.offsetPx());
            rows.push_back(r.intersected(rowsArea));
            const bool here = coop.phase == 2 && coop.peers.contains(pt.name);
            MenuStyle::Tile(p, c, r, c.u(14), t, true, sel(i));
            // a round badge with the first letter (co-op sends no picture of the partner)
            const QRectF face(r.left() + c.u(14), r.center().y() - rh * 0.34, rh * 0.68, rh * 0.68);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(here ? t.accent(AccentOptions) : t.frame, std::max<qreal>(1, c.u(2))));
            p.setBrush(t.surfaceBand);
            p.drawEllipse(face);
            p.restore();
            Font(p, c, 18);
            Text(p, face, Qt::AlignCenter, pt.name.left(1).toUpper(), t.youLight);
            const qreal tx = face.right() + c.u(14);
            Font(p, c, 18);
            Text(p, QRectF(tx, r.top() + rh * 0.12, r.width() * 0.5, rh * 0.42), Qt::AlignLeft | Qt::AlignVCenter, pt.name, t.text);
            Font(p, c, 12);
            Text(p, QRectF(tx, r.top() + rh * 0.52, r.width() * 0.6, rh * 0.36), Qt::AlignLeft | Qt::AlignVCenter,
                 here ? QString("co-op partner · playing with you now") : QString("co-op partner · last played %1").arg(Ago(pt.last)), sel(i) ? t.text : t.textDim);
            Font(p, c, 14);
            Text(p, r.adjusted(0, 0, -c.u(18), 0), Qt::AlignRight | Qt::AlignVCenter,
                 QString("Sessions %1 · Battles %2").arg(pt.sessions).arg(pt.battles), sel(i) ? t.text : t.textDim);
        }
        p.restore();
        if (n > MaxRows)
        {
            Font(p, c, 11);
            Text(p, QRectF(list.left(), list.top() + MaxRows * (rh + gap) - c.u(4), list.width(), c.u(16)), Qt::AlignRight | Qt::AlignVCenter,
                 QString("%1–%2 of %3").arg(top + 1).arg(std::min(n, top + MaxRows)).arg(n), t.textDim);
        }
        // the game's own roster: what it was, and the way to it
        const QRectF note(list.left(), B[1].top() - c.u(10), list.width(), B[1].height() + c.u(20));
        Card(p, c, note, t);
        Font(p, c, 12);
        Text(p, QRectF(note.left() + c.u(18), note.top(), B[1].left() - note.left() - c.u(30), note.height()), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
             "The game's Friend Roster and Friend Codes were for Nintendo WFC, which is gone: kept in the save, not shown here.", t.textDim);
        Button(p, c, B[1], t, "The game's Pal Pad", true, sel(n + 1), false, 14);
        // you
        const QRectF you = youRect(c);
        Card(p, c, you, t);
        const qreal yx = you.left() + c.u(18), yw = you.width() - c.u(36);
        qreal y = you.top() + c.u(14);
        Caption(p, c, QRectF(yx, y, yw, c.u(18)), t, "YOU");
        y += c.u(26);
        Font(p, c, 24);
        Text(p, QRectF(yx, y, yw, c.u(34)), Qt::AlignLeft | Qt::AlignVCenter, name, t.text);
        y += c.u(46);
        int sessions = 0, battles = 0;
        for (const Partner& pt : coop.partners) { sessions += pt.sessions; battles += pt.battles; }
        const qreal rh2 = c.u(c.phone ? 34 : 30);
        Row(p, c, QRectF(yx, y, yw, rh2), t, "ID NO.", QString("%1").arg(id, 5, 10, QChar('0')), true); y += rh2;
        Row(p, c, QRectF(yx, y, yw, rh2), t, "PARTNERS", QString::number(n), true); y += rh2;
        Row(p, c, QRectF(yx, y, yw, rh2), t, "CO-OP SESSIONS", QString::number(sessions), true); y += rh2;
        Row(p, c, QRectF(yx, y, yw, rh2), t, "BATTLES TOGETHER", QString::number(battles), true); y += rh2;
        Row(p, c, QRectF(yx, y, yw, rh2), t, "CO-OP NOW", coop.phase == 2 ? (coop.peers.isEmpty() ? QString("in a room") : "with " + coop.peers.join(", ")) : QString("off"), true);
        Button(p, c, B[0], t, "Open Co-op", coop.available, sel(n) || (!padShown && coop.available), true, 18);
        if (keep) { lastCanvas = c; keptRows = rows; keptButtons = B; keptTop = top; keptList = rowsArea; }
    }

    // the partners follow the finger (MenuScroll: docs/MENUS.md "Scrolling")
    void press(MenuHost& host, QPointF at) override { if (sc.press(at, keptList)) host.redraw(); }
    void drag(MenuHost& host, QPointF, QPointF to) override { if (sc.drag(to)) host.redraw(); }
    void wheel(MenuHost& host, int steps) override { sc.wheel(steps); host.redraw(); }
    bool animating() override { return sc.moving(); }

    void lift(MenuHost& host, QPointF from, QPointF to) override
    {
        if (sc.lift(to)) { host.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
        const int n = int(coop.partners.size());
        auto hit = [&](QPointF pt) {
            for (int i = 0; i < int(keptRows.size()); i++) if (keptRows[i].contains(pt)) return keptTop + i;
            for (int i = 0; i < int(keptButtons.size()); i++) if (keptButtons[i].contains(pt)) return n + i;
            return -1;
        };
        const int a = hit(from);
        if (a < 0 || a != hit(to)) return;
        padShown = false;
        focus = a;
        activate(host, a);
    }
    bool key(MenuHost& host, int qtKey, const QString&) override
    {
        if (qtKey == Qt::Key_Escape) { host.answer(CmdGadgetBack); return true; }
        return false;
    }
    void refused(int why) override { message = QString("The game didn't take that (reason %1).").arg(why); }

    QJsonObject state() const override
    {
        QJsonArray partners;
        for (size_t i = 0; i < coop.partners.size(); i++)
        {
            const Partner& pt = coop.partners[i];
            QJsonObject o{{"name", pt.name}, {"last", double(pt.last)}, {"sessions", pt.sessions}, {"battles", pt.battles}};
            if (int(i) >= keptTop && int(i) - keptTop < int(keptRows.size())) o["rect"] = RectJson(keptRows[i - keptTop]);
            partners.append(o);
        }
        QJsonObject o{{"name", name}, {"id", id}, {"partners", partners}, {"focus", focus}, {"pad_shown", padShown}, {"message", message},
                      {"coop_phase", coop.phase}, {"scroller", sc.json()}, {"scroll_list", RectJson(keptList)}};
        static const char* keys[3] = {"coop", "game", "close"};
        for (int i = 0; i < 3 && i < int(keptButtons.size()); i++) o[keys[i]] = RectJson(keptButtons[i]);
        return o;
    }
    // menu_act: {"act": "press", "item": "coop" | "game" | "close"}
    QString act(MenuHost& host, const QJsonObject& a) override
    {
        if (a["act"].toString() != "press") return "unknown act (press)";
        const QString item = a["item"].toString();
        const int n = int(coop.partners.size());
        const int i = item == "coop" ? 0 : item == "game" ? 1 : item == "close" ? 2 : -1;
        if (i < 0) return "no such item (coop, game, close)";
        activate(host, n + i);
        return {};
    }

private:
    QRectF listRect(const Canvas& c) const
    {
        const Frame f = MakeFrame(c);
        const qreal rightW = f.body.width() * 0.32;
        return QRectF(f.body.left(), f.body.top() + c.u(26), f.body.width() - rightW - c.u(20), f.body.height() - c.u(26));
    }
    QRectF youRect(const Canvas& c) const
    {
        const Frame f = MakeFrame(c);
        const qreal rightW = f.body.width() * 0.32;
        return QRectF(f.body.right() - rightW, f.body.top(), rightW, f.body.height());
    }
    qreal rowHeight(const Canvas& c) const { return c.u(c.phone ? 60 : 62); }
    // 0 Open Co-op, 1 the game's Pal Pad, 2 Close
    std::vector<QRectF> buttons(const Canvas& c) const
    {
        const Frame f = MakeFrame(c);
        const QRectF you = youRect(c), list = listRect(c);
        const qreal bh = c.u(c.phone ? 52 : 48);
        std::vector<QRectF> B(3);
        B[0] = QRectF(you.left() + c.u(16), you.bottom() - c.u(16) - bh, you.width() - c.u(32), bh);
        const qreal gw = c.u(c.phone ? 210 : 190), gh = c.u(c.phone ? 46 : 40);
        B[1] = QRectF(list.right() - c.u(14) - gw, list.bottom() - c.u(10) - gh, gw, gh);
        B[2] = f.close;
        return B;
    }
    QString hint() const
    {
        if (!message.isEmpty()) return message;
        const int n = int(coop.partners.size());
        if (padShown && focus < n) return QString("%1: %2 co-op session%3, %4 battle%5 together.").arg(coop.partners[focus].name)
            .arg(coop.partners[focus].sessions).arg(coop.partners[focus].sessions == 1 ? "" : "s")
            .arg(coop.partners[focus].battles).arg(coop.partners[focus].battles == 1 ? "" : "s");
        if (padShown && focus == n + 1) return "The game's own Pal Pad: its Friend Roster and Friend Codes.";
        if (padShown && focus == n + 2) return "Back.";
        if (padShown && focus == n) return "Co-op: host on this Wi-Fi, join a game nearby, or use a room code.";
        return "People you've played with.";
    }
    void activate(MenuHost& host, int i)
    {
        const int n = int(coop.partners.size());
        message.clear();
        if (i < n) { host.redraw(); return; }   // (a partner: the strip says more)
        if (i == n)
        {
            if (!coop.available) { message = "Co-op isn't in this build."; host.redraw(); return; }
            host.openDuotonePage(ShellPage::Coop);   // the co-op page, once the game is back on the map
            host.answer(CmdGadgetLeave);
        }
        else if (i == n + 1) { host.showGameScreen(); host.answer(CmdGadgetGame); }
        else host.answer(CmdGadgetBack);
    }

    QString name, message;
    int id = 0, focus = 0, keptTop = 0;
    MenuScroll sc;   // the partners' scroll (rows)
    QRectF keptList;
    bool padShown = false, changed = false;
    CoopFacts coop;
    Canvas lastCanvas = MakeCanvas(1024, 576, false);
    std::vector<QRectF> keptRows, keptButtons;
};
}  // namespace

DUO_MENU_SCREEN(ScreenPalPad, "palpad", MenuPalPad);
