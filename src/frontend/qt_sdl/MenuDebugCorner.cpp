/*
    Duotone: the X menu's Debug corner (see MenuDebugCorner.h). GPL-3.0, like melonDS.
*/
#include "MenuDebugCorner.h"

#include <algorithm>

#include "MenuIcons.h"

using namespace MenuStyle;

void MenuDebugCorner::reset()
{
    corner.setOpen(false);
    ready = false;
}

void MenuDebugCorner::paint(QPainter& p, const Canvas& c, const Theme& t, qreal slide, bool keep)
{
    if (c.viewers) return;   // (the player's tool: never in a video)
    const std::vector<BugCorner::Report>& all = BugCorner::Reports();
    const int RowCount = int(all.size());
    const bool open = corner.isOpen();
    // the sizes in canvas units: the button as big as the X menu's row icons, the Debug menu's rows
    // as tall as its tiles (a phone's >= 44 units: fingertips)
    const qreal side = c.phone ? 52 : 40, gap = c.phone ? 12 : 14;
    const QRectF b(c.safe.left() + c.u(gap), c.safe.top() + c.u(gap), c.u(side), c.u(side));
    const qreal w = c.phone ? 330 : 260, rowH = c.phone ? 56 : 46, head = c.phone ? 48 : 40, pad = 10;
    const QRectF cardR(b.left(), b.bottom() + c.u(8), c.u(w), c.u(head + RowCount * (rowH + 6) + pad));
    std::vector<QRectF> rowR;
    for (int i = 0; i < RowCount; i++)
        rowR.push_back(QRectF(cardR.left() + c.u(pad), cardR.top() + c.u(head + i * (rowH + 6)), cardR.width() - c.u(2 * pad), c.u(rowH)));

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
            const bool sel = corner.picked() == i;
            Tile(p, c, r, c.u(10), t, true, sel);
            Font(p, c, c.phone ? 16 : 14);
            Text(p, QRectF(r.left() + c.u(12), r.top() + r.height() * 0.08, r.width() - c.u(16), r.height() * 0.5),
                 Qt::AlignLeft | Qt::AlignVCenter, all[i].label, t.text);
            Font(p, c, c.phone ? 12 : 11);
            Text(p, QRectF(r.left() + c.u(12), r.top() + r.height() * 0.54, r.width() - c.u(16), r.height() * 0.36),
                 Qt::AlignLeft | Qt::AlignVCenter, all[i].sub, t.textDim);
            if (sel) Focus(p, c, r, c.u(10), t);
        }
    }
    p.restore();
    if (!keep) return;
    // (kept open or not: a tap right after the button's, before the next paint, finds its row;
    // at() reads the card and rows only while the menu is open)
    button = b;
    card = cardR;
    rows = rowR;
}

QString MenuDebugCorner::at(QPointF pt) const
{
    if (button.contains(pt)) return "corner.button";
    if (!isOpen()) return {};
    for (size_t i = 0; i < rows.size(); i++)
        if (rows[i].contains(pt)) return QString("corner.") + BugCorner::Reports()[i].key;
    return card.contains(pt) ? "corner.card" : "";
}

bool MenuDebugCorner::did(MenuHost& host, const BugCorner::Did& what)
{
    if (what.row >= 0)
    {
        corner.shut();
        host.openDuotonePage(BugCorner::Reports()[what.row].page);   // (the shell does it once the game is back on the map)
        host.close();
    }
    if (what.taken) host.redraw();
    return what.taken;
}

bool MenuDebugCorner::tap(MenuHost& host, const QString& name) { return did(host, corner.tap(name, ready)); }

bool MenuDebugCorner::pad(MenuHost& host, const MenuPad& p)
{
    const BugCorner::Did what = corner.pad(p, ready);
    return p.any() ? did(host, what) : what.taken;
}

bool MenuDebugCorner::key(int qtKey) { return corner.key(qtKey); }

QJsonObject MenuDebugCorner::state(const UiTargets* drawn) const
{
    QJsonObject s = corner.state([&](const QString& name) {
        if (drawn) return drawn->rect(name);
        if (name == "corner.button") return button;
        if (name == "corner.card") return card;
        for (size_t i = 0; i < rows.size(); i++)
            if (name == QString("corner.") + BugCorner::Reports()[i].key) return rows[i];
        return QRectF();
    });
    s["ready"] = ready;
    return s;
}

QString MenuDebugCorner::act(MenuHost& host, const QJsonObject& a)
{
    return did(host, corner.act(a)) ? QString() : "debug: {\"open\": true | false} or {\"pick\": \"send\" | \"save\" | \"log\"}";
}
