/*
    Duotone: the Medal Box in the Duotone look (GPL-3.0, same as melonDS). Screen 93 on the menu
    framework (MenuScreens.h, docs/MENUS.md "The gadgets"), from mock-up B (build/mockups/B/
    medal-box.html): the 255 medals of Mr. Medal's rally by kind, each as the save has it, the
    chosen one's name, how it is earned (or its hint), the date and its status, and the rank.
    Read only: medals are earned by playing and handed out by Mr. Medal in a Pokemon Center.

    The save (block 68, found by the game's side: src/code/menu/gadget_screens.h; ARM9 0x200F8F4-
    0x200FB58): 255 medals x 4 bytes: u16 date (bits 0-6 the year after 2000, 7-10 the month,
    11-15 the day), u16 +2: bits 0-2 the state, bit 3 "new". States: 0 nothing; 1 Mr. Medal has its
    HINT for you; 2 its Hint Medal is in the box (date = received); 3 EARNED, waiting at Mr. Medal
    (the date stays that of its Hint Medal, if it had one); 4 in the box (date = obtained).
    +0x3FC the favourite (0xFF none), +0x3FD the rank (0 Trainee .. 4 Legend; the next at 50 / 100
    / 150 / 200 medals: ARM9 0x200FA90), +0x3FE the box has been given.
    The game counts (ARM9 0x200FAC8): "Medals Collected" = state 4; "Hint Medals" = state 2, and
    state 3 with a date.

    Text from the ROM the emulator runs, read in place (as MenuBag's): system text 83 the names
    (line 255 "Hint Medal"), 80 what each is for, 81 the hints, 84 the ranks. The kinds are the
    text's own order: Special 0-6, Adventure 7-104, Battle 105-160, Entertainment 161-235,
    Challenge 236-254 (each kind ends with the medal for collecting all of it: 104, 160, 235, 254).

    The game's data (the mailbox's +0x40 block): +0 part (1), +4 GameData, +8 the player's info,
    +0xC the medal block. Commands: 90 Back, 93 Game (the game's own Medal Box).
*/
#include "MenuGadgets.h"
#include "MenuScroll.h"

#include <QJsonArray>
#include <QPainterPath>
#include <array>

#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PokeSprite.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace MenuGadgets;

namespace
{
const int MedalCount = 255;
enum Kind { Special = 0, Adventure, Battle, Entertainment, Challenge, KindCount };
const char* KindNames[KindCount] = {"Special", "Adventure", "Battle", "Entertainment", "Challenge"};
const int KindFirst[KindCount + 1] = {0, 7, 105, 161, 236, 255};
int kindOf(int medal) { for (int k = 0; k < KindCount; k++) if (medal < KindFirst[k + 1]) return k; return Challenge; }
const unsigned KindColour[KindCount] = {0xffd621, 0x18de7b, 0xff5a4a, 0xde7bff, 0x4aa5ff};
QColor hex(unsigned v) { return QColor((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF); }

enum State { None = 0, HintWaiting = 1, HintMedal = 2, Earned = 3, Collected = 4 };
struct Medal { int state = 0; bool fresh = false; int year = 0, month = 0, day = 0; bool dated() const { return year || month || day; } };

// one of the ROM's text files (system text, a/0/0/2): its lines, the game's control codes dropped
std::vector<QString> loadText(PokeSprite& ps, const u8* narc, u32 n, int file)
{
    std::vector<QString> out;
    (void)ps;
    const std::vector<u8> t = PokeSprite::NarcMember(narc, n, file);
    if (t.size() <= 16) return out;
    auto u16at = [&](size_t o) { return o + 1 < t.size() ? u16(t[o] | t[o + 1] << 8) : u16(0); };
    auto u32at = [&](size_t o) { return u32(u16at(o)) | u32(u16at(o + 2)) << 16; };
    const int lines = u16at(2);
    const size_t base = u32at(12);
    for (int i = 0; i < lines; i++)
    {
        const size_t off = base + u32at(base + 4 + 8 * i);
        const int units = u16at(base + 4 + 8 * i + 4);
        u16 key = u16(0x7C89 + i * 0x2983);
        QString s;
        for (int k = 0; k < units && off + 2 * k + 1 < t.size(); k++)
        {
            const u16 ch = u16at(off + 2 * k) ^ key;
            key = u16(key << 3 | key >> 13);
            if (ch == 0xFFFF) break;
            if (ch == 0xFFFE) { s += ' '; continue; }   // a new line: our box wraps by itself
            s += GameData::Glyph(ch);
        }
        out.push_back(s);
    }
    return out;
}

class MenuMedals : public Menu
{
public:
    bool read(const MenuReader& r) override
    {
        if (!MenuGadgetsWanted() || r.d8(GadgetData::OffPart) != 1) return false;
        const u32 block = r.d32(GadgetData::OffSave);
        if (!MenuReader::ram(block)) return false;
        if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr) loadRom(cart->GetROM(), cart->GetROMLength());
        std::array<u8, MedalCount * 4 + 4> raw{};
        r.read(block, raw.data(), MedalCount * 4);
        r.read(block + 0x3FC, raw.data() + MedalCount * 4, 4);
        if (raw != last)
        {
            last = raw;
            for (int i = 0; i < MedalCount; i++)
            {
                const u16 date = raw[i * 4] | raw[i * 4 + 1] << 8, flags = raw[i * 4 + 2] | raw[i * 4 + 3] << 8;
                Medal& m = medals[i];
                m.year = date & 0x7F;
                m.month = (date >> 7) & 0xF;
                m.day = (date >> 11) & 0x1F;
                m.state = flags & 7;
                m.fresh = flags & 8;
            }
            favourite = raw[MedalCount * 4];
            rank = std::min<int>(raw[MedalCount * 4 + 1], 4);
            given = raw[MedalCount * 4 + 2] != 0;
            changed = true;
        }
        return true;
    }
    void tick(MenuHost& host) override { if (changed) { changed = false; host.redraw(); } }
    void opened() override { padShown = false; message.clear(); }

    void pad(MenuHost& host, const MenuPad& pd) override
    {
        if (pd.b || pd.x || pd.start) { host.answer(CmdGadgetBack); return; }
        if (pd.select) { host.showGameScreen(); host.answer(CmdGadgetGame); return; }
        const std::vector<int> list = shownList();
        const int n = int(list.size()), cols = columns(lastCanvas);
        if (pd.l || pd.r) { setTab((tab + (pd.r ? 1 : KindCount)) % (KindCount + 1)); host.redraw(); return; }
        if (pd.y) { mine = !mine; focus = 0; sc.reset(); host.redraw(); return; }
        if (pd.dx || pd.dy)
        {
            if (n > 0 && !sc.visible(std::clamp(focus, 0, n - 1) / cols))   // (a focus a drag left out of view: the nearest row in view)
            {
                padShown = true;
                focus = std::clamp(sc.nearestVisible(std::clamp(focus, 0, n - 1) / cols) * cols + focus % cols, 0, n - 1);
                follow(lastCanvas, n);
            }
            else if (!padShown) padShown = true;
            else if (n > 0)
            {
                int f = std::clamp(focus, 0, n - 1);
                if (pd.dx < 0 && f % cols > 0) f--;
                else if (pd.dx > 0 && f % cols < cols - 1 && f + 1 < n) f++;
                else if (pd.dy < 0 && f - cols >= 0) f -= cols;
                else if (pd.dy > 0) f = f + cols < n ? f + cols : (f / cols < (n - 1) / cols ? n - 1 : f);
                focus = f;
                follow(lastCanvas, n);
            }
            host.redraw();
        }
        if (pd.a) { padShown = true; host.redraw(); }
    }

    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override
    {
        const Theme& t = host.theme();
        const Frame f = MakeFrame(c);
        const QColor gold = t.accent(AccentTrainer);
        const std::vector<int> list = shownList();
        const int n = int(list.size()), cols = columns(c);
        int collected = 0, hints = 0, waiting = 0;
        counts(collected, hints, waiting);
        const QString rankName = rank < int(ranks.size()) ? ranks[rank] : QString::number(rank);
        PaintFrame(p, c, t, f, "Medal Box", gold, QString("%1 of %2 · %3 Hint Medal%4 · Rank: %5").arg(collected).arg(MedalCount).arg(hints).arg(hints == 1 ? "" : "s").arg(rankName), hint(collected, waiting),
                   c.phone ? QString() : "↑↓←→ choose · L/R kind · Y mine / all · SELECT the game's box · B close", false);
        // the kinds
        const std::vector<QRectF> T = tabRects(c);
        for (int i = 0; i <= KindCount; i++)
        {
            const bool on = tab == i;
            MenuStyle::Flat(p, c, T[i], c.u(10), t, on);
            if (on) p.fillRect(QRectF(T[i].left() + c.u(8), T[i].bottom() - c.u(4), T[i].width() - c.u(16), c.u(3)), i == 0 ? gold : hex(KindColour[i - 1]));
            Font(p, c, c.phone ? 14 : 13);
            Text(p, T[i], Qt::AlignCenter, i == 0 ? QString("All") : QString(KindNames[i - 1]), on ? t.text : t.textDim);
        }
        Font(p, c, 12);
        Text(p, QRectF(T[KindCount].right() + c.u(10), T[0].top(), gridRect(c).right() - T[KindCount].right() - c.u(10), T[0].height()),
             Qt::AlignRight | Qt::AlignVCenter, mine ? "in your box" : "all 255", t.textDim);
        // the grid
        const QRectF grid = gridRect(c);
        Card(p, c, grid, t);
        const qreal cell = cellSize(c), pad = c.u(8);
        const int rows = visibleRows(c);
        sc.layout(cell, rows, (n + cols - 1) / cols);
        sc.step();
        const int top = sc.top();
        std::vector<std::pair<int, QRectF>> cells;
        p.save();
        p.setClipRect(grid.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)));
        for (int k = top * cols; k < n && k < (top + sc.drawCount()) * cols; k++)
        {
            const int medal = list[k];
            const Medal& m = medals[medal];
            const QRectF r(grid.left() + pad + (k % cols) * cell, grid.top() + pad + (k / cols - top) * cell - sc.offsetPx(), cell - c.u(8), cell - c.u(8));
            cells.push_back({medal, r.intersected(grid)});
            const bool on = k == std::clamp(focus, 0, std::max(0, n - 1));
            MenuStyle::Tile(p, c, r, c.u(10), t, m.state != None, on);
            drawMedal(p, c, t, QRectF(r.center().x() - r.width() * 0.30, r.center().y() - r.height() * 0.34, r.width() * 0.60, r.width() * 0.60), medal, m);
            if (m.state == HintMedal || (m.state == Earned && m.dated()) || m.state == HintWaiting)
            {
                Font(p, c, 9);
                Text(p, QRectF(r.left(), r.bottom() - c.u(16), r.width(), c.u(14)), Qt::AlignCenter, m.state == HintWaiting ? "?" : "HINT", gold);
            }
            if (medal == favourite)
            {
                Font(p, c, 12);
                Text(p, QRectF(r.right() - c.u(18), r.top() + c.u(2), c.u(16), c.u(16)), Qt::AlignCenter, "★", gold);
            }
            if (m.fresh && m.state != None)
            {
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(Qt::NoPen);
                p.setBrush(t.accent(AccentPokedex));
                p.drawEllipse(QPointF(r.left() + c.u(9), r.top() + c.u(9)), c.u(4), c.u(4));
            }
        }
        p.restore();
        if (n == 0)
        {
            Font(p, c, 15);
            Text(p, grid.adjusted(c.u(20), 0, -c.u(20), 0), Qt::AlignCenter | Qt::TextWordWrap,
                 given ? "No medals of this kind in your box yet." : "No medals yet. Mr. Medal hands them out in Pokémon Centers.", t.textDim);
        }
        // the page buttons (touch) and where the view is
        const std::vector<QRectF> P = pageRects(c);
        const int totalRows = (n + cols - 1) / cols;
        Button(p, c, P[0], t, "▲", top > 0, false, false, 14);
        Button(p, c, P[1], t, "▼", top + rows < totalRows, false, false, 14);
        QRectF bar;
        if (totalRows > rows)
        {
            const QRectF track(P[0].left() + P[0].width() / 2 - c.u(3), P[0].bottom() + c.u(8), c.u(6), P[1].top() - P[0].bottom() - c.u(16));
            bar = QRectF(P[0].left(), track.top(), P[0].width(), track.height());   // (grab it: as wide as the buttons)
            p.fillRect(track, t.surface);
            p.fillRect(sc.thumb(track, c.u(18)), t.frame);
        }
        // the one chosen
        const QRectF card = cardRect(c);
        Card(p, c, card, t);
        const qreal cx = card.left() + c.u(16), cw = card.width() - c.u(32);
        qreal y = card.top() + c.u(16);
        const std::vector<QRectF> G = buttonRects(c);
        if (n > 0)
        {
            const int medal = list[std::clamp(focus, 0, n - 1)];
            const Medal& m = medals[medal];
            const bool inBox = m.state == Collected;
            const bool hintOnly = m.state == HintMedal || (m.state == Earned && m.dated());
            const qreal d = c.u(c.phone ? 60 : 66);
            drawMedal(p, c, t, QRectF(cx, y, d, d), medal, m);
            Font(p, c, 18);
            const QString nm = inBox ? line(names, medal) : hintOnly ? QString("Hint Medal") : QString("?????");
            Text(p, QRectF(cx + d + c.u(12), y, cw - d - c.u(12), d * 0.62), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, nm, t.text);
            Font(p, c, 12);
            Text(p, QRectF(cx + d + c.u(12), y + d * 0.62, cw - d - c.u(12), d * 0.38), Qt::AlignLeft | Qt::AlignVCenter,
                 QString("No. %1 · %2").arg(medal + 1).arg(KindNames[kindOf(medal)]), hex(KindColour[kindOf(medal)]));
            y += d + c.u(12);
            const QRectF box(cx, y, cw, c.u(c.phone ? 96 : 104));
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath bp;
            bp.addRoundedRect(box, c.u(12), c.u(12));
            p.fillPath(bp, t.surface);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.drawPath(bp);
            p.restore();
            QString what;
            if (inBox) what = line(descriptions, medal);
            else if (hintOnly) { what = line(hintsText, medal); if (what == "None" || what.isEmpty()) what = "This medal has no hint."; }
            else if (m.state == Earned) what = "You have earned this one. Mr. Medal is waiting to hand it over.";
            else if (m.state == HintWaiting) what = "Mr. Medal has a Hint Medal for this one.";
            else what = "Not found yet.";
            Font(p, c, 13);
            Text(p, box.adjusted(c.u(12), c.u(8), -c.u(12), -c.u(8)), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, what, t.text);
            y += box.height() + c.u(10);
            const qreal rh = c.u(28);
            const QString date = m.dated() ? QString("%1/%2/20%3").arg(m.month).arg(m.day).arg(m.year, 2, 10, QChar('0')) : QString("—");
            Row(p, c, QRectF(cx, y, cw, rh), t, inBox ? "DATE OBTAINED" : "DATE RECEIVED", inBox || hintOnly ? date : QString("—"), true);
            y += rh;
            Row(p, c, QRectF(cx, y, cw, rh), t, "STATUS", QString(), true);
            const QString chip = inBox ? "COLLECTED" : m.state == Earned ? "AT MR. MEDAL" : hintOnly ? "HINT MEDAL" : m.state == HintWaiting ? "HINT WAITING" : "NOT YET";
            const QColor fill = inBox ? t.accent(AccentOptions) : m.state == Earned || m.state == HintWaiting ? gold : t.surfaceHigh;
            const qreal chw = c.u(118);
            Chip(p, c, QRectF(cx + cw - chw, y + rh / 2 - c.u(11), chw, c.u(22)), chip, fill, inBox || m.state == Earned || m.state == HintWaiting ? t.edge : t.textDim);
            y += rh;
            if (medal == favourite) { Row(p, c, QRectF(cx, y, cw, rh), t, "FAVORITE MEDAL", "★", true); y += rh; }
        }
        Button(p, c, G[0], t, "The game's Medal Box", true, false, false, 14);
        Button(p, c, G[1], t, mine ? "Show all 255" : "Only my box", true, false, false, 14);
        if (keep) { lastCanvas = c; keptCells = cells; keptTabs = T; keptPages = P; keptButtons = G; keptClose = f.close; keptGrid = grid; keptBar = bar; }
    }

    // the grid follows the finger (MenuScroll: docs/MENUS.md "Scrolling")
    void press(MenuHost& host, QPointF at) override { if (sc.press(at, keptGrid, keptBar)) host.redraw(); }
    void drag(MenuHost& host, QPointF, QPointF to) override { if (sc.drag(to)) host.redraw(); }
    void wheel(MenuHost& host, int steps) override { sc.wheel(steps); host.redraw(); }
    bool animating() override { return sc.moving(); }

    void lift(MenuHost& host, QPointF from, QPointF to) override
    {
        auto hit = [&](QPointF pt) {
            for (size_t i = 0; i < keptCells.size(); i++) if (keptCells[i].second.contains(pt)) return 1000 + int(i);
            for (size_t i = 0; i < keptTabs.size(); i++) if (keptTabs[i].contains(pt)) return 100 + int(i);
            for (size_t i = 0; i < keptPages.size(); i++) if (keptPages[i].contains(pt)) return 200 + int(i);
            for (size_t i = 0; i < keptButtons.size(); i++) if (keptButtons[i].contains(pt)) return 300 + int(i);
            if (keptClose.contains(pt)) return 400;
            return -1;
        };
        if (sc.lift(to)) { host.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
        const int a = hit(from);
        if (a < 0 || a != hit(to)) return;
        padShown = false;
        if (a >= 1000)
        {
            const std::vector<int> list = shownList();
            const int medal = keptCells[a - 1000].first;
            for (size_t k = 0; k < list.size(); k++) if (list[k] == medal) focus = int(k);
        }
        else if (a >= 400) { host.answer(CmdGadgetBack); return; }
        else if (a == 300) { host.showGameScreen(); host.answer(CmdGadgetGame); return; }
        else if (a == 301) { mine = !mine; focus = 0; sc.reset(); }
        else if (a >= 200) sc.wheel((a == 200 ? -1 : 1) * std::max(1, visibleRows(lastCanvas) - 1));
        else setTab(a - 100);
        host.redraw();
    }
    bool key(MenuHost& host, int qtKey, const QString&) override
    {
        if (qtKey == Qt::Key_Escape) { host.answer(CmdGadgetBack); return true; }
        return false;
    }
    void refused(int why) override { message = QString("The game didn't take that (reason %1).").arg(why); }

    QJsonObject state() const override
    {
        int collected = 0, hints = 0, waiting = 0;
        counts(collected, hints, waiting);
        QJsonArray cells, tabs, states;
        for (const auto& [medal, r] : keptCells) cells.append(QJsonObject{{"medal", medal}, {"state", medals[medal].state}, {"rect", RectJson(r)}});
        for (const QRectF& r : keptTabs) tabs.append(RectJson(r));
        for (int i = 0; i < MedalCount; i++) states.append(medals[i].state);
        const std::vector<int> list = shownList();
        QJsonObject o{{"collected", collected}, {"hint_medals", hints}, {"waiting", waiting}, {"rank", rank},
                      {"rank_name", rank < int(ranks.size()) ? ranks[rank] : QString()}, {"favourite", favourite}, {"given", given},
                      {"tab", tab}, {"mine", mine}, {"shown", int(list.size())}, {"focus", focus}, {"top", sc.top()}, {"scroller", sc.json()}, {"scroll_list", RectJson(keptGrid)}, {"scroll_bar", RectJson(keptBar)}, {"cells", cells},
                      {"tabs", tabs}, {"states", states}, {"text_loaded", !names.empty()}, {"message", message}};
        if (!list.empty())
        {
            const int medal = list[std::clamp(focus, 0, int(list.size()) - 1)];
            o["medal"] = medal;
            o["medal_name"] = medals[medal].state == Collected ? line(names, medal) : QString();
        }
        if (keptButtons.size() >= 2) { o["game"] = RectJson(keptButtons[0]); o["filter"] = RectJson(keptButtons[1]); }
        o["close"] = RectJson(keptClose);
        return o;
    }
    // menu_act: {"act": "tab", "to": 0-5}, {"act": "mine", "on": bool}, {"act": "focus", "to": n},
    // {"act": "press", "item": "game" | "close"}
    QString act(MenuHost& host, const QJsonObject& a) override
    {
        const QString what = a["act"].toString();
        if (what == "tab") { setTab(std::clamp(a["to"].toInt(), 0, int(KindCount))); host.redraw(); return {}; }
        if (what == "mine") { mine = a["on"].toBool(true); focus = 0; sc.reset(); host.redraw(); return {}; }
        if (what == "focus") { focus = std::max(0, a["to"].toInt()); padShown = true; follow(lastCanvas, int(shownList().size())); host.redraw(); return {}; }
        if (what == "press")
        {
            if (a["item"].toString() == "game") { host.showGameScreen(); host.answer(CmdGadgetGame); return {}; }
            if (a["item"].toString() == "close") { host.answer(CmdGadgetBack); return {}; }
            return "no such item (game, close)";
        }
        return "unknown act (tab, mine, focus, press)";
    }

private:
    void loadRom(const u8* r, u32 len)
    {
        if (r == rom) return;
        rom = r;
        names.clear(); descriptions.clear(); hintsText.clear(); ranks.clear();
        if (!r) return;
        PokeSprite ps;
        ps.setRom(r, len);
        u32 n = 0;
        if (const u8* narc = ps.romFile("a/0/0/2", n))
        {
            names = loadText(ps, narc, n, 83);
            descriptions = loadText(ps, narc, n, 80);
            hintsText = loadText(ps, narc, n, 81);
            ranks = loadText(ps, narc, n, 84);
        }
    }
    static QString line(const std::vector<QString>& v, int i) { return i >= 0 && i < int(v.size()) ? v[i] : QString(); }
    void counts(int& collected, int& hints, int& waiting) const
    {
        for (const Medal& m : medals)
        {
            if (m.state == Collected) collected++;
            if (m.state == HintMedal || (m.state == Earned && m.dated())) hints++;
            if (m.state == Earned || m.state == HintWaiting) waiting++;
        }
    }
    // in the box as the game shows it: collected, a Hint Medal (also one already earned)
    static bool inBox(const Medal& m) { return m.state == Collected || m.state == HintMedal || (m.state == Earned && m.dated()); }
    std::vector<int> shownList() const
    {
        std::vector<int> list;
        for (int i = 0; i < MedalCount; i++)
        {
            if (tab > 0 && kindOf(i) != tab - 1) continue;
            if (mine && !inBox(medals[i])) continue;
            list.push_back(i);
        }
        return list;
    }
    void setTab(int to) { tab = to; focus = 0; sc.reset(); }
    void follow(const Canvas& c, int n) { sc.show(std::clamp(focus, 0, std::max(0, n - 1)) / columns(c)); }   // (the view moves only when the focus would leave it)
    QRectF cardRect(const Canvas& c) const
    {
        const Frame f = MakeFrame(c);
        const qreal w = f.body.width() * 0.33;
        return QRectF(f.body.right() - w, f.body.top(), w, f.body.height());
    }
    std::vector<QRectF> tabRects(const Canvas& c) const
    {
        const Frame f = MakeFrame(c);
        std::vector<QRectF> T;
        const qreal h = c.u(c.phone ? 44 : 34), gap = c.u(6);
        const qreal widths[KindCount + 1] = {52, 82, 96, 70, 128, 96};
        qreal x = f.body.left();
        for (int i = 0; i <= KindCount; i++) { T.push_back(QRectF(x, f.body.top(), c.u(widths[i]), h)); x += c.u(widths[i]) + gap; }
        return T;
    }
    QRectF gridRect(const Canvas& c) const
    {
        const Frame f = MakeFrame(c);
        const QRectF card = cardRect(c);
        const qreal top = f.body.top() + c.u(c.phone ? 52 : 42);
        return QRectF(f.body.left(), top, card.left() - c.u(16) - f.body.left(), f.body.bottom() - top);
    }
    int columns(const Canvas& c) const { return c.phone ? 9 : 7; }
    qreal cellSize(const Canvas& c) const { return (gridRect(c).width() - c.u(16) - c.u(34)) / columns(c); }
    int visibleRows(const Canvas& c) const { return std::max(1, int((gridRect(c).height() - c.u(12)) / cellSize(c))); }
    std::vector<QRectF> pageRects(const Canvas& c) const
    {
        const QRectF g = gridRect(c);
        const qreal s = c.u(c.phone ? 44 : 28);
        return {QRectF(g.right() - s - c.u(6), g.top() + c.u(8), s, s), QRectF(g.right() - s - c.u(6), g.bottom() - c.u(8) - s, s, s)};
    }
    // 0 the game's Medal Box, 1 mine / all
    std::vector<QRectF> buttonRects(const Canvas& c) const
    {
        const QRectF card = cardRect(c);
        const qreal bh = c.u(c.phone ? 46 : 38), gap = c.u(8);
        const QRectF b1(card.left() + c.u(16), card.bottom() - c.u(14) - bh, card.width() - c.u(32), bh);
        return {QRectF(b1.left(), b1.top() - gap - bh, b1.width(), bh), b1};
    }
    void drawMedal(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int medal, const Medal& m)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const QColor kind = hex(KindColour[kindOf(medal)]);
        if (m.state == Collected)
        {
            // a disc in the kind's colour with a ribbon notch: ours (the game's medal pictures aren't read yet)
            QRadialGradient g(r.center() - QPointF(r.width() * 0.15, r.height() * 0.2), r.width() * 0.7);
            g.setColorAt(0, kind.lighter(150));
            g.setColorAt(1, kind.darker(170));
            p.setPen(QPen(t.accent(AccentTrainer), std::max<qreal>(1, c.u(2.5))));
            p.setBrush(g);
            p.drawEllipse(r);
            p.setPen(QPen(QColor(255, 255, 255, 150), std::max<qreal>(1, c.u(1.5))));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(r.adjusted(r.width() * 0.2, r.height() * 0.2, -r.width() * 0.2, -r.height() * 0.2));
        }
        else
        {
            const bool hint = m.state == HintMedal || (m.state == Earned && m.dated());
            p.setPen(QPen(m.state == None ? t.frame : m.state == Earned ? t.accent(AccentTrainer) : kind.darker(130), std::max<qreal>(1, c.u(2)),
                          m.state == Earned ? Qt::DashLine : Qt::SolidLine));
            p.setBrush(m.state == None ? t.surface : t.surfaceHigh);
            p.drawEllipse(r);
            if (hint || m.state == HintWaiting || m.state == Earned)
            {
                QFont f = p.font();
                SetGameFont(f, std::max(1, int(r.height() * 0.5)));
                p.setFont(f);
                Text(p, r, Qt::AlignCenter, m.state == Earned && !hint ? "!" : "?", m.state == Earned ? t.accent(AccentTrainer) : t.textDim);
            }
        }
        p.restore();
    }
    QString hint(int collected, int waiting) const
    {
        if (!message.isEmpty()) return message;
        if (!given) return "Mr. Medal gives you the Medal Box in Aspertia City's Pokémon Center.";
        if (waiting > 0) return QString("Mr. Medal has %1 thing%2 for you in any Pokémon Center.").arg(waiting).arg(waiting == 1 ? "" : "s");
        if (collected == 0) return "Medals you earn by playing. Collect them from Mr. Medal in any Pokémon Center.";
        return "Medals you've earned. Collect new ones from Mr. Medal in any Pokémon Center.";
    }

    const u8* rom = nullptr;
    std::vector<QString> names, descriptions, hintsText, ranks;
    std::array<Medal, MedalCount> medals{};
    std::array<u8, MedalCount * 4 + 4> last{};
    int favourite = 0xFF, rank = 0, tab = 0, focus = 0;
    bool given = false, mine = false, padShown = false, changed = true;
    QString message;
    Canvas lastCanvas = MakeCanvas(1024, 576, false);
    std::vector<std::pair<int, QRectF>> keptCells;
    QRectF keptGrid, keptBar;
    MenuScroll sc;   // the grid's scroll (rows)
    std::vector<QRectF> keptTabs, keptPages, keptButtons;
    QRectF keptClose;
};
}  // namespace

DUO_MENU_SCREEN(ScreenMedalBox, "medals", MenuMedals);
