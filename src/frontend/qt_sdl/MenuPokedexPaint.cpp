/*
    Duotone: the Pokedex in today's look, its layout and painting (GPL-3.0, same as melonDS; the page:
    MenuPokedexPage.h).
*/
#include "MenuPokedexPage.h"

#include <algorithm>
#include <cmath>

#include "MenuIcons.h"
#include "PanelStyle.h"
#include "SpriteCredits.h"

using namespace PanelStyle;

namespace PokedexScreen
{
void MenuPokedex::paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    host = &h;
    const Theme& t = h.theme();
    DexDb& db = Db();
    db.sync(h.dataDir());
    if (newLook) { paintLook(p, c, h, keep); return; }
    const Layout L = layout(c);
    Hits hits;
    hits.panel = L.panel;
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Dim(p, c);
    MenuStyle::Panel(p, c, L.panel, t);
    if (view == Entry) paintEntry(p, c, t, L, hits);
    else paintList(p, c, t, L, hits);
    // the footer: what the game would say, the keys, Back / Close
    const QString hint = view == Entry ? QString("◀▶ tabs · ▲▼ previous / next · A look · Y cry · B back")
                         : searchOpen ? QString("A choose · B / X done")
                         : QString("▲▼ choose · ◀▶ page · A entry · X search · L / R list · Y cry · B back");
    MenuStyle::Strip(p, c, L.strip, t, message.isEmpty() ? stripText() : message);
    if (!c.phone)
    {
        Font(p, c, 9);
        Text(p, L.hint, Qt::AlignRight | Qt::AlignVCenter | Qt::TextWordWrap, hint, t.textDim);
    }
    button(p, c, t, L.close, c.phone ? QString("✕") : view == Entry ? QString("Back") : QString("Close"), false, false, true);
    hits.close = L.close;
    if (view == List && searchOpen) paintSearch(p, c, t, L, hits);
    if (cardShown && !hits.sprite.isEmpty())
    {
        const int sp = view == Entry ? entrySpecies : selectedSpecies();
        SpriteCredits::PaintCard(p, hits.sprite, L.panel, SpriteCredits::CardFor(sp, view == Entry ? lookNow.form : 0, showBack, view == Entry && lookNow.shiny, false), c.k, t.rosa);
    }
    if (keep) lastHits = hits;
}

MenuPokedex::Layout MenuPokedex::layout(const Canvas& c) const
{
    Layout L;
    L.c = &c;
    L.phone = c.phone;
    const qreal cx = c.area.center().x() - c.u(c.phone ? 640 : 512), cy = c.top576();
    const qreal E = L.E = c.extraH();
    L.bodyH = 400 + E;
    L.pw = c.phone ? 1200 : 988;
    L.ox = cx + c.u(c.phone ? 64 : 18);
    L.oy = cy + c.u(c.phone ? 16 : 18);
    L.panel = L.at(0, 0, L.pw, (c.phone ? 544 : 540) + E);
    L.left = c.phone ? 330 : 300;
    L.x0 = 24 + L.left + 16;
    L.tabH = c.phone ? 46 : 40;
    L.rows = 7 + int(E / (400.0 / 7));   // (whole rows where they fit; the rest makes them taller)
    if (c.phone)
    {
        L.close = L.at(L.pw - 24 - 56, 12, 56, 52);
        L.strip = L.at(24, 484 + E, L.pw - 48, 44);
        L.tabsRight = L.pw - 24 - 56 - 12;
    }
    else
    {
        L.close = L.at(L.pw - 24 - 110, 480 + E, 110, 46);
        L.strip = L.at(24, 482 + E, L.pw - 48 - 110 - 12 - 250, 42);
        L.hint = L.at(L.pw - 24 - 110 - 12 - 244, 482 + E, 238, 42);
        L.tabsRight = L.pw - 24;
    }
    return L;
}

QPainterPath MenuPokedex::rounded(const QRectF& r, qreal rad)
{
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    return path;
}

void MenuPokedex::card(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal rad)
{
    const QPainterPath path = rounded(r, c.u(rad));
    p.fillPath(path, t.surfaceBand);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

// a button: primary = the player's fill; selected = the travelling selection round it
void MenuPokedex::button(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, bool primary, bool selected,
            bool flat, qreal font, bool enabled)
{
    p.save();
    const qreal rad = c.u(12);
    const QPainterPath path = rounded(r, rad);
    p.fillPath(rounded(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3)), t.edge);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor rim = t.frame.lighter(135);
    if (primary && enabled) { g = MenuStyle::SelectionFill(r, t); rim = t.accent(AccentPokedex); }
    else if (flat) { g.setColorAt(0, t.surfaceRaised); g.setColorAt(1, t.surfaceBand); rim = t.frame; }
    else { g.setColorAt(0, t.surfaceHigh); g.setColorAt(1, t.surfaceRaised); }
    p.fillPath(path, g);
    if (selected) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
    else { p.setPen(QPen(rim, std::max<qreal>(1, c.u(flat ? 2 : 3)))); p.setBrush(Qt::NoBrush); p.drawPath(path); }
    Font(p, c, font);
    Text(p, r, Qt::AlignCenter, label, enabled ? t.text : t.textDim);
    p.restore();
}

// a tab / chip: the chosen one is white with the Pokedex's accent along its bottom
void MenuPokedex::chip(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, bool chosen, bool focused,
          qreal font, bool enabled, const QColor& fill)
{
    p.save();
    const qreal rad = c.u(10);
    const QPainterPath path = rounded(r, rad);
    if (chosen && !fill.isValid())
    {
        p.fillPath(path, MenuStyle::White);
        p.save();
        p.setClipPath(path);
        p.fillRect(QRectF(r.left(), r.bottom() - c.u(4), r.width(), c.u(4)), t.accent(AccentPokedex));
        p.restore();
    }
    else p.fillPath(path, fill.isValid() ? fill : t.surfaceRaised);
    if (focused) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
    else
    {
        p.setPen(QPen(chosen && fill.isValid() ? MenuStyle::White : t.frame, std::max<qreal>(1, c.u(chosen && fill.isValid() ? 3 : 2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    Font(p, c, font);
    const QColor ink = fill.isValid() ? MenuStyle::White : chosen ? QColor(0x1a, 0x1c, 0x25) : enabled ? t.text : t.textDim;
    Text(p, chosen && !fill.isValid() ? r.adjusted(0, 0, 0, -c.u(3)) : r, Qt::AlignCenter, label, ink);
    p.restore();
}

void MenuPokedex::status(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, bool isCaught)
{
    const QColor col = isCaught ? Duo::Green : t.textDim;
    QColor fill = col;
    fill.setAlpha(46);
    p.fillPath(rounded(r, r.height() / 2), fill);
    Font(p, c, 9);
    Text(p, r, Qt::AlignCenter, isCaught ? "CAUGHT" : "SEEN", col);
}

// the game's type icons, left to right from `at`; returns the right edge
qreal MenuPokedex::types(QPainter& p, const Canvas& c, const QRectF& row, int species)
{
    DexDb& db = Db();
    qreal x = row.left();
    const int a = db.type(species, 0), b = db.type(species, 1);
    for (int k = 0; k < (a == b ? 1 : 2); k++)
    {
        const QRectF box(x, row.top(), row.height() * 2, row.height());
        MenuIcons::Draw(p, box, db.typeIcon(k ? b : a));
        x += box.width() + c.u(6);
    }
    return x;
}

// the sprite standing on the bottom of `area`, pixel-sharp (as the summary card's)
void MenuPokedex::paintSprite(QPainter& p, const Canvas& c, const QRectF& area, int species, bool seenIt)
{
    if (!seenIt)
    {
        Font(p, c, 40);
        Text(p, area, Qt::AlignCenter, "?", host->theme().textDim);
        return;
    }
    const PokeSprite::Anim* a = showBack && back.ok ? &back : &front;
    if (!a->ok || a->frames.empty())
    {
        const QImage& ic = Db().monIcon(species);
        if (!ic.isNull()) MenuIcons::DrawCentred(p, area.center(), std::max(1, int(c.u(3) * DeviceScale(p))), ic, QRect(0, 0, 32, 32));
        return;
    }
    QRect box = front.box;
    if (back.ok) box = box.united(back.box);
    const qreal d = DeviceScale(p);
    qreal k = std::min({area.width() / box.width(), (area.height() - c.u(16)) / box.height(), c.u(2.6)});
    if (k * d >= 2) k = std::floor(k * d) / d;
    const qreal cx = std::round((area.center().x() - (box.x() + box.width() / 2.0) * k) * d) / d;
    // (standing a little under the middle: the room left over is shared 62 / 38 above / below)
    const qreal spare = std::max<qreal>(0, area.height() - c.u(10) - box.height() * k);
    const qreal feet = std::round((area.bottom() - c.u(10) - spare * 0.38 - (box.y() + box.height()) * k) * d) / d;
    const qreal mid = cx + (box.x() + box.width() / 2.0) * k;
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 70));
    const qreal w = std::max(c.u(24), box.width() * k * 0.62);
    p.drawEllipse(QPointF(mid, feet - c.u(2)), w / 2, w * 0.11);
    const QImage& img = a->frames[std::clamp(a->frameAt(spriteStep()), 0, int(a->frames.size()) - 1)];
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRectF(cx + a->box.x() * k, feet + a->box.y() * k, a->box.width() * k, a->box.height() * k), img);
    p.restore();
}

void MenuPokedex::tabs(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits, const std::vector<std::pair<QString, QString>>& items,
          const QString& chosen, const std::vector<qreal>& widths)
{
    qreal x = L.tabsRight;
    for (int i = int(items.size()) - 1; i >= 0; i--)
    {
        x -= widths[i];
        const QRectF r = L.at(x, 16, widths[i], L.tabH);
        chip(p, c, t, r, items[i].second, items[i].first == chosen, false, c.phone ? 15 : 14);
        hits.keys.emplace_back(items[i].first, r);
        x -= 8;
    }
}

void MenuPokedex::paintList(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
{
    DexDb& db = Db();
    Font(p, c, 24);
    Text(p, L.at(24, 16, 160, L.tabH), Qt::AlignLeft | Qt::AlignVCenter, "Pokédex", t.accent(AccentPokedex));
    Font(p, c, 12);
    Text(p, L.at(150, 16, 260, L.tabH), Qt::AlignLeft | Qt::AlignVCenter,
         QString("Seen %1 · Caught %2").arg(seenCount).arg(caughtCount), t.textDim);
    std::vector<std::pair<QString, QString>> items{{"unova", "Unova"}, {"national", "National"}};
    std::vector<qreal> widths{96, 110};
    QString searchLabel = "Search";
    if (order || filtered()) searchLabel = QString("Search · %1").arg(OrderNames[order]);
    items.emplace_back("search", searchLabel);
    widths.push_back(order || filtered() ? 150 : 100);
    tabs(p, c, t, L, hits, items, mode == National ? "national" : "unova", widths);

    // the selected one, on the left
    const QRectF pv = L.at(24, 68, L.left, L.bodyH);
    card(p, c, t, pv);
    const Row* row = cursor >= 0 && cursor < int(rows.size()) ? &rows[cursor] : nullptr;
    const QRectF sbox = QRectF(pv.left() + c.u(16), pv.top() + c.u(42), pv.width() - c.u(32), c.u(170 + L.E));   // (the extra height: a bigger picture)
    const qreal dy = c.u(L.E);   // (what's under the picture moves down with it)
    p.fillPath(rounded(sbox, c.u(12)), t.surface);
    if (row)
    {
        Font(p, c, 14);
        Text(p, QRectF(pv.left() + c.u(16), pv.top() + c.u(10), c.u(120), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter,
             QString("#%1").arg(row->number, 3, 10, QChar('0')), t.textDim);
        if (row->seen) status(p, c, t, QRectF(pv.right() - c.u(16 + 74), pv.top() + c.u(12), c.u(74), c.u(22)), row->caught);
        spriteFor(row->seen ? row->species : 0, 0, row->seen && !db.canBe(row->species, false), false);
        paintSprite(p, c, sbox, row->species, row->seen);
        if (row->seen) hits.sprite = sbox;
        Font(p, c, 22);
        Text(p, QRectF(pv.left() + c.u(16), pv.top() + dy + c.u(218), pv.width() - c.u(32), c.u(32)), Qt::AlignLeft | Qt::AlignVCenter,
             row->seen ? db.name(row->species) : QString("?????"), t.text);
        Font(p, c, 12);
        Text(p, QRectF(pv.left() + c.u(16), pv.top() + dy + c.u(250), pv.width() - c.u(32), c.u(22)), Qt::AlignLeft | Qt::AlignVCenter,
             row->caught ? DexDb::line(db.categories, row->species) : QString("????? Pokémon"), t.textDim);
        if (row->seen) types(p, c, QRectF(pv.left() + c.u(16), pv.top() + dy + c.u(278), pv.width() - c.u(32), c.u(22)), row->species);
        Font(p, c, 12);
        Text(p, QRectF(pv.left() + c.u(16), pv.top() + dy + c.u(308), pv.width() - c.u(32), c.u(22)), Qt::AlignLeft | Qt::AlignVCenter,
             QString("HT %1   WT %2").arg(row->caught ? DexDb::line(db.heights, row->species) : QString("?????"),
                                          row->caught ? DexDb::line(db.weights, row->species) : QString("?????")), t.textDim);
    }
    const QRectF openR = QRectF(pv.left() + c.u(16), pv.bottom() - c.u(16 + 46), (pv.width() - c.u(32 + 8)) * 0.62, c.u(46));
    const QRectF cryR = QRectF(openR.right() + c.u(8), openR.top(), pv.right() - c.u(16) - openR.right() - c.u(8), c.u(46));
    const bool can = row && row->seen;
    button(p, c, t, openR, "Open entry", true, false, false, 15, can);
    button(p, c, t, cryR, "♪ Cry", false, false, false, 15, can);
    hits.keys.emplace_back("open", openR);
    hits.keys.emplace_back("cry", cryR);

    // the list
    const qreal lw = L.pw - L.x0 - 24 - 22;
    const qreal step = L.bodyH / L.rows;
    hits.list = L.at(L.x0, 68, lw, L.bodyH);
    hits.rowStep = c.u(step);
    lastRows = L.rows;
    const int n = int(rows.size());
    if (n == 0)
    {
        Font(p, c, 14);
        Text(p, hits.list, Qt::AlignCenter, stripText(), t.textDim);
    }
    sc.layout(c.u(step), L.rows, n);
    sc.step();
    p.save();
    p.setClipRect(hits.list.adjusted(-c.u(4), 0, c.u(4), 0));   // (rows half scrolled out are cut at the list's edges)
    for (int k = 0; k < sc.drawCount() && sc.top() + k < n; k++)
    {
        const int i = sc.top() + k;
        const Row& r = rows[i];
        const QRectF rr = L.at(L.x0, 68 + step * k, lw, step - 7).translated(0, -sc.offsetPx());
        const bool sel = i == cursor && !searchOpen;
        MenuStyle::Tile(p, c, rr, c.u(12), t, r.seen, sel);
        // the mark: a ball = caught, a ring = seen, faint = not seen
        const QPointF mc(rr.left() + c.u(26), rr.center().y());
        const qreal mr = c.u(9);
        p.save();
        if (r.caught)
        {
            QPainterPath ball;
            ball.addEllipse(mc, mr, mr);
            p.setClipPath(ball);
            p.fillRect(QRectF(mc.x() - mr, mc.y() - mr, 2 * mr, mr), t.accent(AccentPokedex));
            p.fillRect(QRectF(mc.x() - mr, mc.y(), 2 * mr, mr), MenuStyle::White);
            p.setClipping(false);
            p.setPen(QPen(QColor(0x1a, 0x1c, 0x25), std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(mc, mr, mr);
            p.drawLine(QPointF(mc.x() - mr, mc.y()), QPointF(mc.x() + mr, mc.y()));
        }
        else
        {
            p.setPen(QPen(r.seen ? MenuStyle::Grey : t.frame, std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(mc, mr, mr);
        }
        p.restore();
        Font(p, c, 14);
        Text(p, QRectF(rr.left() + c.u(46), rr.top(), c.u(56), rr.height()), Qt::AlignLeft | Qt::AlignVCenter,
             QString("#%1").arg(r.number, 3, 10, QChar('0')), t.textDim);
        if (r.seen)
        {
            const QImage& ic = db.monIcon(r.species);
            if (!ic.isNull())
                MenuIcons::DrawCentred(p, QPointF(rr.left() + c.u(124), rr.center().y()), std::max(1, int(c.u(1.25) * DeviceScale(p))), ic, QRect(0, 0, 32, 32));
        }
        Font(p, c, 17);
        Text(p, QRectF(rr.left() + c.u(156), rr.top(), rr.width() - c.u(156 + 150), rr.height()), Qt::AlignLeft | Qt::AlignVCenter,
             r.seen ? db.name(r.species) : QString("?????"), r.seen ? t.text : t.textDim);
        if (r.seen)
        {
            const int a = db.type(r.species, 0), b = db.type(r.species, 1);
            const qreal th = c.u(18), tw = th * 2;
            qreal x = rr.right() - c.u(14) - tw;
            if (a != b) { MenuIcons::Draw(p, QRectF(x, rr.center().y() - th / 2, tw, th), db.typeIcon(b)); x -= tw + c.u(6); }
            MenuIcons::Draw(p, QRectF(x, rr.center().y() - th / 2, tw, th), db.typeIcon(a));
        }
        hits.rows.emplace_back(i, rr.intersected(hits.list));
    }
    p.restore();
    // the bar: where the window is in the list (drag / tap to jump)
    const QRectF bar = L.at(L.pw - 24 - 12, 68, 12, L.bodyH - 7);
    hits.bar = bar.adjusted(-c.u(12), 0, c.u(12), 0);
    p.fillPath(rounded(bar, c.u(6)), t.surfaceBand);
    const QRectF thumb = sc.thumb(bar, c.u(28));
    if (!thumb.isEmpty()) p.fillPath(rounded(thumb, c.u(6)), MenuStyle::Grey2);
}

void MenuPokedex::paintSearch(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
{
    DexDb& db = Db();
    // (a phone's chips are 44 tall: a wider panel with more chips to a row)
    const qreal w = c.phone ? 720 : 500, ph = (c.phone ? 544 : 540) + L.E;
    const int typeCols = c.phone ? 9 : 6, shapeCols = c.phone ? 7 : 5;
    const qreal ch = c.phone ? 44 : 34, th = c.phone ? 44 : 30, lh = c.phone ? 44 : 30, sh = c.phone ? 44 : 28;
    const qreal gap = c.phone ? 5 : 6, lab = c.phone ? 16 : 18;
    const QRectF box = L.at(L.pw - w, 0, w, ph);
    p.fillRect(L.panel.adjusted(0, 0, -box.width(), 0), QColor(10, 12, 18, 120));
    MenuStyle::Panel(p, c, box, t);
    hits.searchBox = box;
    const qreal x = L.pw - w + 22, iw = w - 44;
    auto put = [&](const QString& key, const QRectF& r, const QString& label, bool chosen, qreal font, const QColor& fill = QColor()) {
        chip(p, c, t, r, label, chosen, key == searchFocus, font, true, fill);
        hits.keys.emplace_back(key, r);
    };
    auto label = [&](qreal y, const QString& s) {
        Font(p, c, 10);
        Text(p, L.at(x, y, iw, lab), Qt::AlignLeft | Qt::AlignVCenter, s, t.textDim);
    };
    auto cell = [&](int i, int cols, qreal y, qreal h) {
        return L.at(x + (i % cols) * (iw + gap) / cols, y + (i / cols) * (h + gap), (iw + gap) / cols - gap, h);
    };
    Font(p, c, 22);
    Text(p, L.at(x, 10, 140, 34), Qt::AlignLeft | Qt::AlignVCenter, "Search", t.accent(AccentPokedex));
    Font(p, c, 12);
    Text(p, L.at(x + 110, 10, iw - 110, 34), Qt::AlignLeft | Qt::AlignVCenter, QString("%1 match").arg(rows.size()), t.textDim);
    qreal y = c.phone ? 44 : 52;
    label(y, "ORDER");
    y += lab;
    for (int i = 0; i < 6; i++) put(QString("order:%1").arg(i), cell(i, 6, y, ch), OrderNames[i], order == i, 12);
    y += ch + gap + 2;
    label(y, "TYPE (ANY TWO)");
    y += lab;
    static const char* fallback[TypeCount] = {"Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
                                              "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy"};
    for (int i = 0; i < TypeCount; i++)
    {
        const bool on = std::find(searchTypes.begin(), searchTypes.end(), i) != searchTypes.end();
        const QString tn = GameData::TypeName(i);
        QColor fill = TypeColour(i);
        if (!on && !searchTypes.empty()) fill = fill.darker(190);
        put(QString("type:%1").arg(i), cell(i, typeCols, y, th), (tn.isEmpty() ? QString(fallback[i]) : tn).toUpper(), on, 9, fill);
    }
    y += ((TypeCount + typeCols - 1) / typeCols) * (th + gap) + 2;
    label(y, "NAME STARTS WITH");
    y += lab;
    for (int i = 0; i < 26; i++) put(QString("letter:%1").arg(i), cell(i, 13, y, lh), QString(QChar('A' + i)), letter == i, 12);
    y += 2 * (lh + gap) + 2;
    label(y, "SHAPE");
    y += lab;
    for (int i = 0; i < ShapeCount; i++) put(QString("shape:%1").arg(i), cell(i, shapeCols, y, sh), ShapeNames[i], shape == i, 8);
    const qreal by = ph - (c.phone ? 12 : 18) - 46;
    const QRectF resetR = L.at(x, by, 130, 46), showR = L.at(x + 142, by, iw - 142, 46);
    button(p, c, t, resetR, "Reset", false, searchFocus == "reset");
    button(p, c, t, showR, QString("Show %1").arg(rows.size()), true, searchFocus == "show");
    hits.keys.emplace_back("reset", resetR);
    hits.keys.emplace_back("show", showR);
}

void MenuPokedex::paintEntry(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
{
    DexDb& db = Db();
    const int sp = entrySpecies;
    const bool isCaught = bit(caught, sp);
    Font(p, c, 24);
    const QString name = db.name(sp);
    Text(p, L.at(24, 16, 300, L.tabH), Qt::AlignLeft | Qt::AlignVCenter, name, t.accent(AccentPokedex));
    const qreal nameW = p.fontMetrics().horizontalAdvance(name) / c.k;
    Font(p, c, 12);
    Text(p, L.at(24 + nameW + 14, 16, 200, L.tabH), Qt::AlignLeft | Qt::AlignVCenter,
         QString("Pokédex · #%1").arg(numberOf(sp), 3, 10, QChar('0')), t.textDim);
    std::vector<std::pair<QString, QString>> items;
    std::vector<qreal> widths;
    for (int i = 0; i < 4; i++) { items.emplace_back(QString("tab:%1").arg(i), TabNames[i]); widths.push_back(c.phone ? 96 : 88); }
    items.emplace_back("up", "▲");
    items.emplace_back("down", "▼");
    widths.push_back(48);
    widths.push_back(48);
    tabs(p, c, t, L, hits, items, QString("tab:%1").arg(tab), widths);

    // the picture, its look and its credits
    const QRectF sbox = L.at(24, 68, L.left, 286 + L.E);   // (the extra height: a bigger picture)
    card(p, c, t, sbox);
    spriteFor(sp, lookNow.form, lookNow.female, lookNow.shiny);
    paintSprite(p, c, sbox.adjusted(c.u(8), c.u(8), -c.u(8), -c.u(4)), sp, true);
    hits.sprite = sbox;
    const std::vector<LookKey> seenLooks = looksSeen();
    auto has = [&](bool female, bool shiny) {
        for (const LookKey& k : seenLooks) if (k.form == lookNow.form && k.female == female && k.shiny == shiny) return true;
        return false;
    };
    const qreal bw = (L.left - 18) / 4;
    struct Toggle { const char* key; QString label; bool chosen, enabled; };
    const int g = db.gender(sp);
    const Toggle toggles[4] = {
        {"male", g == 255 ? "–" : "♂", !lookNow.female && g != 255, has(false, lookNow.shiny) && g != 255},
        {"female", "♀", lookNow.female, has(true, lookNow.shiny)},
        {"shiny", "✦", lookNow.shiny, has(lookNow.female, !lookNow.shiny)},
        {"flip", showBack ? "Front" : "Back", showBack, back.ok},
    };
    for (int i = 0; i < 4; i++)
    {
        const QRectF r = L.at(24 + i * (bw + 6), 362 + L.E, bw, 46);
        chip(p, c, t, r, toggles[i].label, toggles[i].chosen, false, i == 3 ? 12 : 16, toggles[i].enabled);
        if (toggles[i].enabled || toggles[i].chosen) hits.keys.emplace_back(toggles[i].key, r);
    }
    const QRectF cr = L.at(24, 416 + L.E, L.left, 52);
    card(p, c, t, cr, 12);
    Font(p, c, 9);
    Text(p, cr.adjusted(c.u(12), c.u(5), -c.u(10), 0), Qt::AlignLeft | Qt::AlignTop, "SPRITE", t.textDim);
    Font(p, c, 10);
    Text(p, cr.adjusted(c.u(12), c.u(18), -c.u(10), -c.u(3)), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
         SpriteCredits::PokedexLine(sp, lookNow.form), t.text);

    const QRectF area = L.at(L.x0, 68, L.pw - L.x0 - 24, L.bodyH);
    if (tab == TabInfo) paintInfo(p, c, t, area, hits, isCaught);
    else if (tab == TabArea) paintArea(p, c, t, area, hits);
    else if (tab == TabForms) paintForms(p, c, t, area, hits, seenLooks);
    else paintCry(p, c, t, area, hits);
}

void MenuPokedex::paintInfo(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits, bool isCaught)
{
    DexDb& db = Db();
    const int sp = entrySpecies, idx = db.index(sp, lookNow.form);
    Font(p, c, 16);
    Text(p, QRectF(a.left(), a.top(), c.u(70), c.u(40)), Qt::AlignLeft | Qt::AlignVCenter, QString("#%1").arg(numberOf(sp), 3, 10, QChar('0')), t.textDim);
    Font(p, c, 26);
    const QString nm = look.formCount > 1 && lookNow.form > 0 ? db.formName(sp, lookNow.form) : db.name(sp);
    Text(p, QRectF(a.left() + c.u(64), a.top(), a.width() - c.u(64 + 90), c.u(40)), Qt::AlignLeft | Qt::AlignVCenter, nm, t.text);
    status(p, c, t, QRectF(a.right() - c.u(80), a.top() + c.u(9), c.u(80), c.u(22)), isCaught);
    const qreal tx = types(p, c, QRectF(a.left(), a.top() + c.u(46), a.width(), c.u(24)), sp);
    Font(p, c, 13);
    Text(p, QRectF(tx + c.u(8), a.top() + c.u(46), a.right() - tx - c.u(8), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter,
         isCaught ? DexDb::line(db.categories, sp) : QString("????? Pokémon"), t.textDim);
    // three facts
    const qreal fw = (a.width() - c.u(20)) / 3;
    QString looks;
    const int g = db.gender(sp);
    if (g == 255) looks = look.forms[0] ? "✓" : "–";
    else looks = QString("♂ %1 · ♀ %2").arg(look.species == sp && look.sex[0] ? "✓" : "–", look.species == sp && look.sex[2] ? "✓" : "–");
    if (look.species == sp && (look.forms[1] || look.sex[1] || look.sex[3])) looks += " · ✦";
    const QString facts[3][2] = {{"HEIGHT", isCaught ? DexDb::line(db.heights, idx) : QString("?????")},
                                 {"WEIGHT", isCaught ? DexDb::line(db.weights, idx) : QString("?????")},
                                 {"SEEN", looks}};
    for (int i = 0; i < 3; i++)
    {
        const QRectF r(a.left() + i * (fw + c.u(10)), a.top() + c.u(80), fw, c.u(66));
        card(p, c, t, r, 12);
        Font(p, c, 9);
        Text(p, r.adjusted(c.u(14), c.u(9), 0, 0), Qt::AlignLeft | Qt::AlignTop, facts[i][0], t.textDim);
        Font(p, c, 16);
        Text(p, r.adjusted(c.u(14), c.u(24), -c.u(8), -c.u(6)), Qt::AlignLeft | Qt::AlignVCenter, facts[i][1], t.text);
    }
    // the entry
    const QRectF er(a.left(), a.top() + c.u(156), a.width(), a.height() - c.u(156 + 58));
    card(p, c, t, er);
    Font(p, c, 9);
    Text(p, er.adjusted(c.u(16), c.u(12), 0, 0), Qt::AlignLeft | Qt::AlignTop, "ENTRY", t.textDim);
    Font(p, c, 15);
    Text(p, er.adjusted(c.u(16), c.u(34), -c.u(16), -c.u(10)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
         isCaught ? (entryText(sp).isEmpty() ? QString("—") : entryText(sp)) : QString("Catch it to fill in this entry."),
         isCaught ? t.text : t.textDim);
    const QRectF cryR(a.left(), a.bottom() - c.u(48), c.u(150), c.u(46));
    const QRectF findR(cryR.right() + c.u(10), cryR.top(), c.u(210), c.u(46));
    button(p, c, t, cryR, "♪ Play cry", true, false);
    button(p, c, t, findR, "Where to find it →", false, false);
    hits.keys.emplace_back("cry", cryR);
    hits.keys.emplace_back("find", findR);
}

bool MenuPokedex::paintAreaMap(QPainter& p, const Canvas& c, const Theme& t, const QRectF& box, const std::vector<Area>& areas)
{
    DexDb& db = Db();
    if (!db.map.ok()) return false;
    auto mix = [](const QColor& a, const QColor& b, qreal f) {
        return QColor(int(a.red() + (b.red() - a.red()) * f), int(a.green() + (b.green() - a.green()) * f), int(a.blue() + (b.blue() - a.blue()) * f));
    };
    UnovaMap::Colours col;
    col.sea = t.edge;
    col.land = t.surfaceRaised;
    col.coast = t.frame;
    col.dim = mix(t.frame, t.surfaceHigh, 0.35);
    col.dimEdge = mix(t.frame, t.textDim, 0.35);
    col.lit = t.accent(AccentPokedex);
    col.litEdge = MenuStyle::White;
    col.dungeon = t.accent(AccentPokedex);
    col.you = t.you; col.youLight = t.youLight; col.youDark = t.youDark;
    // the fog over what hasn't been reached (as the route Pokedex's map)
    col.fog = mix(col.land, col.sea, 0.62);
    col.fogCoast = mix(col.coast, col.sea, 0.6);
    col.fogSea = mix(col.sea, QColor(0, 0, 0), 0.3);
    const std::vector<UnovaMap::Mark> marks = areaMarks(areas);
    UnovaMap::View view;
    view.closeUp = true;               // (starts zoomed on the places reached)
    view.area = db.map.reachedArea(marks);
    for (size_t i = 0; i < marks.size(); i++) if (marks[i].seen) { view.focus = int(i); break; }
    view.fog = true;
    p.save();
    p.fillPath(rounded(box, c.u(12)), col.sea);
    p.setClipPath(rounded(box, c.u(12)));
    db.map.paint(p, box, view, marks, col);
    p.restore();
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(rounded(box, c.u(12)));
    return true;
}

void MenuPokedex::paintArea(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits)
{
    const qreal sw = (a.width() - c.u(18)) / 4;
    for (int i = 0; i < 4; i++)
    {
        const QRectF r(a.left() + i * (sw + c.u(6)), a.top(), sw, c.u(c.phone ? 46 : 40));
        chip(p, c, t, r, SeasonNames[i], season == i, false, 13);
        hits.keys.emplace_back(QString("season:%1").arg(i), r);
    }
    bool more = false;   // (found in places not reached yet: one line, no names, no count)
    const std::vector<Area> areas = shownAreas(entrySpecies, season, more);
    QRectF body(a.left(), a.top() + c.u(54), a.width(), a.height() - c.u(54));
    // the region on the left (its places lit), the list beside it; no map in this ROM: the list alone
    const QRectF mapBox(body.left(), body.top(), body.width() * 0.6, body.height());
    const bool withMap = paintAreaMap(p, c, t, mapBox, areas);
    if (withMap) body.setLeft(mapBox.right() + c.u(10));
    const QString moreLine = "Also found in places you haven't been yet";
    if (areas.empty())
    {
        card(p, c, t, body);
        Font(p, c, withMap ? 13 : 16);
        Text(p, body.adjusted(c.u(10), 0, -c.u(10), 0), Qt::AlignCenter | Qt::TextWordWrap,
             more ? "Found only in places you haven't been yet" : "Area unknown", t.textDim);
        return;
    }
    const int fullRows = 7;
    const int maxRows = more ? fullRows - 1 : fullRows;
    if (more)
    {
        // the last row says there's more, nothing about where
        const qreal step0 = body.height() / fullRows;
        const QRectF r(body.left(), body.bottom() - step0 + c.u(6), body.width(), step0 - c.u(6));
        Font(p, c, withMap ? 10 : 12);
        Text(p, r.adjusted(c.u(8), 0, -c.u(8), 0), Qt::AlignCenter | Qt::TextWordWrap, moreLine, t.textDim);
        body.setBottom(r.top() - c.u(6));
    }
    const qreal step = body.height() / maxRows;
    for (int i = 0; i < int(areas.size()) && i < maxRows; i++)
    {
        const Area& ar = areas[i];
        const QRectF r(body.left(), body.top() + step * i, body.width(), step - c.u(6));
        card(p, c, t, r, 10);
        if (i == maxRows - 1 && int(areas.size()) > maxRows)
        {
            Font(p, c, 12);
            Text(p, r, Qt::AlignCenter, QString("and %1 more places").arg(int(areas.size()) - maxRows + 1), t.textDim);
            break;
        }
        const QString nums = QString("Lv. %1 · %2%").arg(ar.lo == ar.hi ? QString::number(ar.lo) : QString("%1–%2").arg(ar.lo).arg(ar.hi)).arg(ar.chance);
        if (withMap)
        {
            // (narrow: the place over how / levels / chance)
            Font(p, c, 13);
            Text(p, QRectF(r.left() + c.u(12), r.top() + c.u(3), r.width() - c.u(20), r.height() * 0.5), Qt::AlignLeft | Qt::AlignVCenter, ar.place, t.text);
            Font(p, c, 9);
            Text(p, QRectF(r.left() + c.u(12), r.center().y() - c.u(1), r.width() - c.u(20), r.height() * 0.5), Qt::AlignLeft | Qt::AlignVCenter,
                 QString("%1 · %2").arg(ar.method, nums), t.textDim);
            continue;
        }
        Font(p, c, 15);
        Text(p, r.adjusted(c.u(14), 0, -r.width() * 0.5, 0), Qt::AlignLeft | Qt::AlignVCenter, ar.place, t.text);
        Font(p, c, 12);
        Text(p, r.adjusted(r.width() * 0.5, 0, -c.u(150), 0), Qt::AlignLeft | Qt::AlignVCenter, ar.method, t.textDim);
        Text(p, r.adjusted(0, 0, -c.u(14), 0), Qt::AlignRight | Qt::AlignVCenter, nums, t.text);
    }
}

void MenuPokedex::paintForms(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits, const std::vector<LookKey>& seenLooks)
{
    const int sp = entrySpecies;
    Font(p, c, 10);
    Text(p, QRectF(a.left(), a.top(), a.width(), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
         look.species == sp ? QString("LOOKS SEEN · %1").arg(seenLooks.size()) : QString("LOOKS SEEN"), t.textDim);
    const int perPage = 8, n = int(seenLooks.size());
    const int pages = std::max(1, (n + perPage - 1) / perPage);
    int at = 0;
    for (int i = 0; i < n; i++) if (seenLooks[i].form == lookNow.form && seenLooks[i].female == lookNow.female && seenLooks[i].shiny == lookNow.shiny) at = i;
    formPage = pages > 1 ? ((formPage % pages) + pages) % pages : 0;
    if (at / perPage != lastLookPage) { formPage = at / perPage; lastLookPage = formPage; }   // (the page follows the look when it changes)
    const qreal bw = (a.width() - c.u(8)) / 2, bh = c.u(c.phone ? 46 : 42), step = bh + c.u(8);
    for (int k = 0; k < perPage && formPage * perPage + k < n; k++)
    {
        const int i = formPage * perPage + k;
        const QRectF r(a.left() + (k % 2) * (bw + c.u(8)), a.top() + c.u(24) + (k / 2) * step, bw, bh);
        button(p, c, t, r, lookName(seenLooks[i]), false, i == at, true, 13);
        hits.keys.emplace_back(QString("look:%1").arg(i), r);
    }
    if (pages > 1)
    {
        const QRectF r(a.right() - c.u(120), a.top() - c.u(4), c.u(120), c.u(24));
        Font(p, c, 10);
        Text(p, r, Qt::AlignRight | Qt::AlignVCenter, QString("%1 / %2 ▾").arg(formPage + 1).arg(pages), t.textDim);
        hits.keys.emplace_back("lookpage", r);
    }
    // the credits of the side, form and colours shown
    const QRectF cr(a.left(), a.top() + c.u(24) + 4 * step + c.u(4), a.width(), a.bottom() - (a.top() + c.u(24) + 4 * step + c.u(4)));
    card(p, c, t, cr);
    const SpriteCredits::Card cardNow = SpriteCredits::CardFor(sp, lookNow.form, showBack, lookNow.shiny, false);
    Font(p, c, 9);
    Text(p, cr.adjusted(c.u(16), c.u(10), 0, 0), Qt::AlignLeft | Qt::AlignTop,
         QString("SPRITE CREDITS · %1").arg(showBack ? "BACK" : "FRONT"), t.textDim);
    QStringList lines = cardNow.lines;
    if (lines.isEmpty()) lines << SpriteCredits::PokedexLine(sp, lookNow.form);
    Font(p, c, 12);
    Text(p, cr.adjusted(c.u(16), c.u(28), -c.u(16), -c.u(26)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, lines.join("\n"), t.text);
    Font(p, c, 9);
    Text(p, cr.adjusted(c.u(16), 0, -c.u(16), -c.u(8)), Qt::AlignLeft | Qt::AlignBottom, "Full credits in Settings → More → Credits", t.textDim);
}

void MenuPokedex::paintCry(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits)
{
    card(p, c, t, a);
    const QRectF r(a.center().x() - c.u(120), a.center().y() - c.u(50), c.u(240), c.u(64));
    button(p, c, t, r, "♪ Play cry", true, false, false, 18);
    hits.keys.emplace_back("cry", r);
    Font(p, c, 12);
    Text(p, QRectF(a.left(), r.bottom() + c.u(14), a.width(), c.u(40)), Qt::AlignHCenter | Qt::AlignTop,
         entrySpecies > 649 ? QString("This Pokémon's cry isn't in the game yet.") : QString("A or Y plays it; so does a tap on the picture."), t.textDim);
}
}  // namespace PokedexScreen
