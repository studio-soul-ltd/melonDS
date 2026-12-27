/*
    Duotone: the X menu's Debug corner (see MenuDebugCorner.h). GPL-3.0, like melonDS.
*/
#include "MenuDebugCorner.h"

#include <algorithm>

#include <QJsonArray>

#include "MenuGadgets.h"
#include "MenuIcons.h"

using namespace MenuStyle;

namespace
{
struct Row
{
    const char* key;
    const char* label;
    const char* sub;
    int page;   // ShellPage's
};
const Row Rows[MenuDebugCorner::RowCount] = {
    {"send", "Send a bug report", "Tell us what went wrong", ShellPage::SendBug},
    {"save", "Save debug report", "Keeps it on this device", ShellPage::DebugReport},
    {"log", "Save battle log", "The last battle, turn by turn", ShellPage::BattleLog},
};
}

void MenuDebugCorner::reset()
{
    open = false;
    focus = 0;
    padShown = false;
    ready = false;
}

void MenuDebugCorner::paint(QPainter& p, const Canvas& c, const Theme& t, qreal slide, bool keep)
{
    if (c.viewers) return;   // (the player's tool: never in a video)
    // the sizes in canvas units: the button as big as the X menu's row icons, the Debug menu's rows
    // as tall as its tiles (a phone's >= 44 units: fingertips)
    const qreal side = c.phone ? 52 : 40, gap = c.phone ? 12 : 14;
    const QRectF b(c.safe.left() + c.u(gap), c.safe.top() + c.u(gap), c.u(side), c.u(side));
    const qreal w = c.phone ? 330 : 260, rowH = c.phone ? 56 : 46, head = c.phone ? 48 : 40, pad = 10;
    const QRectF cardR(b.left(), b.bottom() + c.u(8), c.u(w), c.u(head + RowCount * (rowH + 6) + pad));
    QRectF rowR[RowCount];
    for (int i = 0; i < RowCount; i++)
        rowR[i] = QRectF(cardR.left() + c.u(pad), cardR.top() + c.u(head + i * (rowH + 6)), cardR.width() - c.u(2 * pad), c.u(rowH));

    p.save();
    p.setOpacity(std::clamp<qreal>(slide, 0, 1));
    p.setRenderHint(QPainter::Antialiasing);
    // the button: the "!" on the menu's own icon tile, its border in the Debug red; lit while open
    const QColor red = DebugTone().bright;
    MenuIcons::DrawApp(p, b, open ? MenuIcons::DebugIcon().selected : MenuIcons::DebugIcon().normal, red, open);
    if (open)
    {
        Panel(p, c, cardR, t);
        // the title in the Debug red (the panel's top line stays the theme's)
        Font(p, c, c.phone ? 20 : 17);
        Text(p, QRectF(cardR.left() + c.u(pad + 4), cardR.top() + c.u(4), cardR.width() - c.u(2 * pad), c.u(head - 6)),
             Qt::AlignLeft | Qt::AlignVCenter, "Debug", red);
        for (int i = 0; i < RowCount; i++)
        {
            const QRectF& r = rowR[i];
            const bool sel = padShown && focus == i;
            Tile(p, c, r, c.u(10), t, true, sel);
            Font(p, c, c.phone ? 16 : 14);
            Text(p, QRectF(r.left() + c.u(12), r.top() + r.height() * 0.08, r.width() - c.u(16), r.height() * 0.5),
                 Qt::AlignLeft | Qt::AlignVCenter, Rows[i].label, t.text);
            Font(p, c, c.phone ? 12 : 11);
            Text(p, QRectF(r.left() + c.u(12), r.top() + r.height() * 0.54, r.width() - c.u(16), r.height() * 0.36),
                 Qt::AlignLeft | Qt::AlignVCenter, Rows[i].sub, t.textDim);
            if (sel) Focus(p, c, r, c.u(10), t);
        }
    }
    p.restore();
    if (!keep) return;
    // (kept open or not: a tap right after the button's, before the next paint, finds its row;
    // lift() reads the card and rows only while the menu is open)
    button = b;
    card = cardR;
    ready = slide >= 1 - 0.001;   // (the menus stop sliding within 0.001: MenuScreens' animating)
    for (int i = 0; i < RowCount; i++) rows[i] = rowR[i];
}

std::vector<XMenuView::CornerRow> MenuDebugCorner::rowsShown() const
{
    std::vector<XMenuView::CornerRow> out;
    for (const Row& r : Rows) out.push_back({r.key, QString(r.label).toUpper(), r.sub});
    return out;
}

void MenuDebugCorner::placed(const UiTargets& at, qreal slide)
{
    button = at.rect("corner.button");
    card = at.rect("corner.card");
    ready = slide >= 1 - 0.001;   // (as paint())
    for (int i = 0; i < RowCount; i++) rows[i] = at.rect(QString("corner.") + Rows[i].key);
}

bool MenuDebugCorner::lift(MenuHost& host, QPointF from, QPointF to)
{
    // a tap = pressed and lifted on the same thing: a row (0..RowCount - 1), else one of these
    enum Hit { OnButton = -1, OnCard = -2, Elsewhere = -3 };
    auto hit = [&](QPointF pt) -> int {
        if (button.contains(pt)) return OnButton;
        for (int i = 0; i < RowCount; i++)
            if (rows[i].contains(pt)) return i;
        return card.contains(pt) ? OnCard : Elsewhere;   // (OnCard: between its rows)
    };
    const int a = hit(from), b = hit(to);
    if (!open)
    {
        if (a != OnButton || b != OnButton) return false;   // (not the button: the X menu's)
        if (!ready) return true;   // (the X menu still sliding in: see ready)
        open = true;
        focus = 0;
        padShown = false;
        host.redraw();
        return true;
    }
    // open: every tap is the corner's; the button or a tap outside closes it, a row picks
    if (a == b && a >= 0) pick(host, a);
    else if (a == b && (a == OnButton || a == Elsewhere)) open = false;
    host.redraw();
    return true;
}

bool MenuDebugCorner::pad(MenuHost& host, const MenuPad& p)
{
    if (!open)
    {
        if (!p.select) return false;
        if (!ready) return true;
        open = true;
        focus = 0;
        padShown = true;
        host.redraw();
        return true;
    }
    if (p.b || p.select) open = false;
    else if (p.a) pick(host, focus);
    else if (p.dy) focus = (focus + (p.dy > 0 ? 1 : RowCount - 1)) % RowCount;
    if (p.any()) { padShown = true; host.redraw(); }
    return true;
}

bool MenuDebugCorner::key(int qtKey)
{
    if (!open || qtKey != Qt::Key_Escape) return false;
    open = false;
    return true;
}

void MenuDebugCorner::pick(MenuHost& host, int row)
{
    open = false;
    host.openDuotonePage(Rows[row].page);   // (the shell does it once the game is back on the map)
    host.close();
}

QJsonObject MenuDebugCorner::state() const
{
    QJsonArray rs;
    for (int i = 0; i < RowCount; i++) rs.append(QJsonObject{{"key", Rows[i].key}, {"label", Rows[i].label}, {"rect", MenuGadgets::RectJson(rows[i])}});
    return QJsonObject{{"button", MenuGadgets::RectJson(button)}, {"open", open}, {"focus", focus}, {"pad_shown", padShown}, {"ready", ready},
                       {"card", MenuGadgets::RectJson(card)}, {"rows", rs}};
}

QString MenuDebugCorner::act(MenuHost& host, const QJsonObject& a)
{
    if (a.contains("open"))
    {
        open = a["open"].toBool();
        focus = 0;
        host.redraw();
        return {};
    }
    for (int i = 0; i < RowCount; i++)
        if (a["pick"].toString() == Rows[i].key) { pick(host, i); return {}; }
    return "debug: {\"open\": true | false} or {\"pick\": \"send\" | \"save\" | \"log\"}";
}
