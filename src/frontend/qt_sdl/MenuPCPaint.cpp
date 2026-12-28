/*
    Duotone: the PC page, its layout and painting (GPL-3.0, same as melonDS; the page: MenuPC.h).
*/
#include "MenuPC.h"

namespace PcScreen
{
MenuPC::Layout MenuPC::layout(const Canvas& c) const
{
    Layout L;
    L.f = MakeFrame(c);
    const QRectF b = L.f.body;
    const qreal leftW = c.u(c.phone ? 236 : 196), rightW = c.u(c.phone ? 330 : 268), gap = c.u(16);
    L.leftPanel = QRectF(b.left(), b.top(), leftW, b.height());
    L.right = QRectF(b.right() - rightW, b.top(), rightW, b.height());
    L.mid = QRectF(L.leftPanel.right() + gap, b.top(), L.right.left() - gap - L.leftPanel.right() - gap, b.height());
    const qreal hh = c.u(c.phone ? 48 : 40);
    L.header = QRectF(L.mid.left(), L.mid.top(), L.mid.width(), hh);
    const qreal bw = c.u(c.phone ? 50 : 42), ow = c.u(c.phone ? 92 : 80);
    L.options = QRectF(L.header.right() - ow, L.header.top(), ow, hh);
    L.search = QRectF(L.options.left() - c.u(8) - ow, L.header.top(), ow, hh);
    L.prev = QRectF(L.header.left(), L.header.top(), bw, hh);
    // the Island button (the island open), on the title's row: the header has no room for it beside
    // the page's name
    L.isle = storeGrid.islandOpen() ? QRectF(L.f.title.right() - ow, L.f.title.center().y() - hh / 2, ow, hh) : QRectF();
    L.next = QRectF(L.search.left() - c.u(8) - bw, L.header.top(), bw, hh);
    L.name = QRectF(L.prev.right() + c.u(6), L.header.top(), L.next.left() - c.u(6) - L.prev.right() - c.u(6), hh);
    L.grid = QRectF(L.mid.left(), L.header.bottom() + c.u(10), L.mid.width(), L.mid.bottom() - L.header.bottom() - c.u(10));
    // the grid's shape: a game box's 6 x 5, or the store page's (MenuPCStore.h Page)
    const int cols = grid().cols(), rows = grid().rows();
    L.cellCount = std::min(cols * rows, int(Slots));
    const qreal cw = L.grid.width() / cols, ch = L.grid.height() / rows, inset = c.u(4);
    for (int s = 0; s < L.cellCount; s++)
        L.cells[s] = QRectF(L.grid.left() + (s % cols) * cw + inset, L.grid.top() + (s / cols) * ch + inset, cw - 2 * inset, ch - 2 * inset);
    // the party: a title row, then six rows
    const qreal top = L.leftPanel.top() + c.u(34), rh = (L.leftPanel.bottom() - top) / 6;
    for (int i = 0; i < 6; i++) L.party[i] = QRectF(L.leftPanel.left() + c.u(6), top + i * rh + c.u(3), L.leftPanel.width() - c.u(12), rh - c.u(6));
    // the right: details on top, the actions (2 columns x 3) at the bottom
    const qreal bh = c.u(c.phone ? 52 : 40), bg = c.u(8);
    const qreal actTop = L.right.bottom() - 3 * bh - 2 * bg - c.u(10);
    const qreal aw = (L.right.width() - c.u(20) - bg) / 2;
    for (int i = 0; i < ActCount; i++)
        L.actions[i] = QRectF(L.right.left() + c.u(10) + (i % 2) * (aw + bg), actTop + (i / 2) * (bh + bg), aw, bh);
    L.details = QRectF(L.right.left(), L.right.top(), L.right.width(), actTop - c.u(10) - L.right.top());
    L.dialog = DialogIn(c, L.f.panel);
    return L;
}

QRectF MenuPC::DialogIn(const Canvas& c, const QRectF& page)
{
    const qreal dw = std::min(page.width() - c.u(80), c.u(c.phone ? 760 : 640)), dh = std::min(page.height() - c.u(60), c.u(c.phone ? 440 : 400));
    return QRectF(page.center().x() - dw / 2, page.center().y() - dh / 2, dw, dh);
}

void MenuPC::paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    Db().load(host.dataDir());
    affixKeyNow = host.affixKey();
    if (keep) { lastCanvas = c; keptSize = c.screen.size().toSize(); hits.clear(); targets = {}; offered.clear(); }
    if (const RomArt* art = look(host)) paintLook(p, c, *art, host, keep);
    else paintToday(p, c, host, keep);
}

void MenuPC::paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    const Theme& t = host.theme();
    const Layout L = layout(c);
    const qint64 now = clock.elapsed();
    if (keep) kept = L;

    if (onIsland()) { paintIslandScreen(p, c, t, keep, now); return; }

    // the CRT: on = a beam opening into the picture; off = the picture squeezed to a line, then a dot
    qreal sy = 1, sx = 1, flash = 0, beam = 0;
    bool crt = false;
    if (offAt >= 0)
    {
        const qreal tt = (now - offAt) / 1000.0;
        crt = true;
        if (tt < 0.28) { const qreal k = tt / 0.28; sy = std::max(0.006, 1 - k * k); flash = k * 0.6; }
        else if (tt < 0.50) { sy = 0.006; sx = std::max(0.02, 1 - (tt - 0.28) / 0.22); flash = 0.8; beam = 1; }
        else { sy = 0.006; sx = 0.02 * std::max(0.0, 1 - (tt - 0.50) / 0.26); beam = std::max(0.0, 1 - (tt - 0.50) / 0.26); flash = 0; }
    }
    else if (onAt >= 0 && now - onAt < OnMs)
    {
        const qreal tt = (now - onAt) / 1000.0;
        crt = true;
        if (tt < 0.16) { sy = 0.006; sx = std::max(0.02, tt / 0.16); beam = 1; }
        else { const qreal k = std::min(1.0, (tt - 0.16) / 0.30); sy = std::max(0.006, 1 - (1 - k) * (1 - k)); flash = std::max(0.0, 0.9 - (tt - 0.16) / 0.40); }
    }
    if (crt)
    {
        const qreal dimK = offAt >= 0 ? std::max(0.0, 1 - (now - offAt) / qreal(OffMs)) : std::min(1.0, (now - onAt) / 200.0);
        MenuStyle::Dim(p, c, 0.8 * dimK);
        if (sy <= 0.01)
        {
            // just the beam: a thin line in the Duotone blue -> pink, glowing
            const QPointF mid = L.f.panel.center();
            const qreal w = L.f.panel.width() * sx;
            QLinearGradient g(mid.x() - w / 2, 0, mid.x() + w / 2, 0);
            g.setColorAt(0, QColor(Duo::Blue.red(), Duo::Blue.green(), Duo::Blue.blue(), int(255 * beam)));
            g.setColorAt(0.5, QColor(255, 255, 255, int(255 * beam)));
            g.setColorAt(1, QColor(Duo::Pink.red(), Duo::Pink.green(), Duo::Pink.blue(), int(255 * beam)));
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            for (int i = 3; i >= 0; i--)
            {
                const qreal h = c.u(2) + i * c.u(5);
                p.setOpacity((i == 0 ? 1.0 : 0.18) * beam);
                p.fillRect(QRectF(mid.x() - w / 2, mid.y() - h / 2, w, h), g);
            }
            p.restore();
            return;
        }
        p.save();
        const QPointF mid = L.f.panel.center();
        p.translate(mid);
        p.scale(sx, sy);
        p.translate(-mid);
    }
    paintPage(p, c, t, L, keep && !crt);
    if (crt)
    {
        // scanlines and the flash
        p.save();
        p.setClipRect(L.f.panel);
        for (int i = 0; L.f.panel.top() + i * c.u(4) < L.f.panel.bottom(); i++)
            p.fillRect(QRectF(L.f.panel.left(), L.f.panel.top() + i * c.u(4), L.f.panel.width(), c.u(1.5)), QColor(0, 0, 0, 60));
        if (flash > 0) p.fillRect(L.f.panel, QColor(235, 240, 255, int(200 * flash)));
        p.restore();
        p.restore();
    }
}

void MenuPC::paintIslandScreen(QPainter& p, const Canvas& c, const Theme& t, bool keep, qint64 now)
{
    // a door of light: the island comes in out of a white flash (shown: the opening, the Island
    // button) and goes into one (closing); nothing is kept while it does
    qreal show = 1, flash = 0;
    if (offAt >= 0)
    {
        const qreal k = std::min(1.0, (now - offAt) / qreal(OffMs));
        show = 1 - k;
        flash = std::sin(k * M_PI) * 0.85;
    }
    else if (islandFlashing(now))
    {
        const qreal k = (now - islandAt) / qreal(OnMs);
        flash = 0.9 * (1 - k) * (1 - k);
    }
    const bool still = offAt < 0 && !islandFlashing(now);
    p.save();
    p.setOpacity(show);
    paintIsland(p, c, t, keep && still);
    p.restore();
    if (flash > 0) p.fillRect(c.screen, QColor(t.onAccent.red(), t.onAccent.green(), t.onAccent.blue(), int(255 * flash)));
}

PcIsland::Chrome MenuPC::islandChrome() const
{
    return {"Pocket Dimension", "Your Pokemon's island", byKey ? "Leave" : "Back to PC", message.isEmpty() ? island.hint() : message,
            "Drag: look around or move a Pokemon · wheel: zoom · tap: a Pokemon", byKey};
}

void MenuPC::paintIsland(QPainter& p, const Canvas& c, const Theme& t, bool keep)
{
    PcIsland::Chrome chrome = islandChrome();
    if (c.phone) chrome.hint.clear();
    WinRects rects;
    island.paint(p, c, t, chrome, keep, padShown, rects);
    if (keep) for (const auto& [id, r] : rects) hits.push_back({HitIsland + id, r});
    paintWindows(p, c, t, PcIsland::PictureArea(c), DialogIn(c, PcIsland::ControlsArea(c)), keep);
}

void MenuPC::paintWindows(QPainter& p, const Canvas& c, const Theme& t, const QRectF& page, const QRectF& dialog, bool keep)
{
    windows.paint(p, c, t, page, dialog, keep, padShown, monAt(selected) != nullptr);
    if (keep) for (const auto& [id, r] : windows.rects()) hits.push_back({HitOv + id, r});
}

// A store page's name on the left and its count against the room on the right (in the warning
// colour when over: decision 3); where the two don't fit side by side, the count under the name.
// A game's box: its name alone.
void MenuPC::paintPill(QPainter& p, const Canvas& c, const QRectF& r, const PcGrid::Pill& pill, bool keep)
{
    Font(p, c, 18);
    if (keep) pillName = pillCount = QRectF();
    if (pill.count.isEmpty()) { Text(p, r, Qt::AlignCenter, pill.name, White); return; }
    const QRectF in = r.adjusted(c.u(14), 0, -c.u(14), 0);
    const qreal countW = QFontMetricsF(p.font()).horizontalAdvance(pill.count);
    const bool beside = QFontMetricsF(p.font()).horizontalAdvance(pill.name) + c.u(12) + countW <= in.width();
    QRectF name = in, count = in;
    if (beside)
    {
        count.setLeft(in.right() - countW);
        name.setRight(count.left() - c.u(12));
    }
    else
    {
        name.setBottom(in.top() + in.height() * 0.58);
        count.setTop(name.bottom());
        Font(p, c, 15);
    }
    const int side = beside ? Qt::AlignLeft : Qt::AlignHCenter;
    Text(p, name, side | Qt::AlignVCenter, QFontMetricsF(p.font()).elidedText(pill.name, Qt::ElideRight, name.width()), White);
    if (!beside) Font(p, c, 12);
    Text(p, count, (beside ? Qt::AlignRight : Qt::AlignHCenter) | Qt::AlignVCenter, pill.count, pill.over ? Duo::Amber : White);
    if (keep) { pillName = name; pillCount = count; }
}

void MenuPC::paintPage(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, bool keep)
{
    if (onIsland()) { paintIsland(p, c, t, keep); return; }
    const Mon* sel = monAt(selected);
    const QString who = playerName.isEmpty() ? QString("Someone's PC") : playerName + "'s Pokemon";
    const QString sub = game.mode == ModeBattleBox ? QString("Battle Box%1").arg(game.locked ? " · locked" : "") : grid().where(who);
    QString msg = message;
    if (msg.isEmpty())
    {
        if (held >= 0) { const Mon* h = monAt(held); msg = h ? QString("Moving %1. Pick where it goes.").arg(monName(*h)) : QString(); }
        else if (sel) msg = QString("%1 is picked. Tap it again to move it.").arg(monName(*sel));
        else msg = "Pick a Pokemon.";
    }
    PaintFrame(p, c, t, L.f, "Pokemon Storage", t.title, sub, msg,
               c.phone ? QString() : "Tap: pick · again: move · drag: move · hold: details · L/R box · Y search · START options",
               focus == HitClose && padShown);
    if (keep) hits.push_back({HitClose, L.f.close});

    // ---- the party / the Battle Box
    Card(p, c, L.leftPanel, t);
    Font(p, c, 13);
    Text(p, QRectF(L.leftPanel.left() + c.u(12), L.leftPanel.top() + c.u(6), L.leftPanel.width() - c.u(24), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter,
         game.mode == ModeBattleBox ? "BATTLE BOX" : "PARTY", t.textDim);
    Text(p, QRectF(L.leftPanel.left() + c.u(12), L.leftPanel.top() + c.u(6), L.leftPanel.width() - c.u(24), c.u(24)), Qt::AlignRight | Qt::AlignVCenter,
         QString("%1/6").arg(game.leftCount), t.textDim);
    for (int i = 0; i < 6; i++)
    {
        const int place = int(PlaceParty) + i;
        const QRectF r = L.party[i];
        if (keep) hits.push_back({HitParty + i, r});
        paintSlot(p, c, t, r, place, true, HitParty + i);
    }

    // ---- the box
    const PcGrid::Pill pill = grid().pill();
    const Wall& wall = Walls[pill.wall];
    Button(p, c, L.prev, t, "◀", true, focus == HitPrev && padShown);
    Button(p, c, L.next, t, "▶", true, focus == HitNext && padShown);
    Button(p, c, L.search, t, filters.any() ? "Search •" : "Search", true, (focus == HitSearch && padShown) || windows.top() == &search, false, 15);
    if (!L.isle.isEmpty()) Button(p, c, L.isle, t, "Island", true, focus == HitIsle && padShown, true, 15);
    Button(p, c, L.options, t, grid().options() == PcGrid::Options::Sort ? "Sort ▾" : "Box ▾", true, (focus == HitOptions && padShown) || windows.top() == &options, false, 15);
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(L.name, c.u(10), c.u(10));
        QLinearGradient g(L.name.topLeft(), L.name.topRight());
        g.setColorAt(0, wall.top);
        g.setColorAt(1, wall.bottom);
        p.fillPath(path, g);
        p.setPen(QPen(t.frame, c.u(1.5)));
        p.drawPath(path);
        p.restore();
        paintPill(p, c, L.name, pill, keep);
        if (focus == HitName && padShown) Focus(p, c, L.name, c.u(10), t);
    }
    if (keep) { hits.push_back({HitPrev, L.prev}); hits.push_back({HitNext, L.next}); hits.push_back({HitName, L.name});
                hits.push_back({HitSearch, L.search}); hits.push_back({HitOptions, L.options});
                if (!L.isle.isEmpty()) hits.push_back({HitIsle, L.isle}); }
    {
        // the wallpaper
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(L.grid, c.u(16), c.u(16));
        QLinearGradient g(L.grid.topLeft(), L.grid.bottomLeft());
        g.setColorAt(0, wall.top);
        g.setColorAt(1, wall.bottom);
        p.fillPath(path, g);
        p.setClipPath(path);
        // a soft pattern: diagonal light bands
        p.setPen(Qt::NoPen);
        for (int i = 0; L.grid.left() - L.grid.height() + i * c.u(46) < L.grid.right(); i++)
        {
            const qreal x = L.grid.left() - L.grid.height() + i * c.u(46);
            QPainterPath band;
            band.moveTo(x, L.grid.bottom());
            band.lineTo(x + c.u(18), L.grid.bottom());
            band.lineTo(x + c.u(18) + L.grid.height(), L.grid.top());
            band.lineTo(x + L.grid.height(), L.grid.top());
            p.fillPath(band, QColor(255, 255, 255, 12));
        }
        p.restore();
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(t.frame, c.u(2)));
        p.drawPath(path);
        p.restore();
    }
    for (int s = 0; s < L.cellCount; s++)
    {
        if (keep) hits.push_back({HitCell + s, L.cells[s]});
        const int key = grid().keyAt(s);
        if (key < 0) { paintPastCapacity(p, c, L.cells[s]); continue; }
        paintSlot(p, c, t, L.cells[s], key, false, HitCell + s);
    }

    // ---- the details and the actions
    Card(p, c, L.right, t);
    paintDetailsShort(p, c, t, L.details, sel);
    for (int i = 0; i < ActCount; i++)
    {
        const bool en = actionEnabled(i);
        const bool danger = i == ActRelease;
        Button(p, c, L.actions[i], t, i == ActMove && held >= 0 ? QString("Put down") : QString(ActionNames[i]), en,
               focus == HitAction + i && padShown, i == ActMove && en, c.phone ? 16 : 14, danger && en ? ReleaseFill : QColor());
        if (keep) hits.push_back({HitAction + i, L.actions[i]});
    }

    // the Pokemon being moved, following the finger / the focus
    if (held >= 0)
    {
        const Mon* h = monAt(held);
        QPointF at = dragAt;
        if (!pressOn)
        {
            const int fp = placeOfHit(focus);
            QRectF r = fp >= 0 ? rectOf(L, fp) : QRectF();
            at = r.isEmpty() ? QPointF(-1, -1) : QPointF(r.center().x(), r.top() - c.u(6));
        }
        if (h && at.x() >= 0)
        {
            const qreal bob = std::sin(clock.elapsed() / 180.0) * c.u(3);
            const qreal sz = c.u(c.phone ? 64 : 56);
            p.save();
            p.setOpacity(0.92);
            const QImage& img = Db().icon(h->species);
            if (!h->egg && !img.isNull()) MenuIcons::Draw(p, QRectF(at.x() - sz / 2, at.y() - sz / 2 + bob, sz, sz), img);
            else DrawEgg(p, QRectF(at.x() - sz / 4, at.y() - sz / 3 + bob, sz / 2, sz * 0.6));
            p.restore();
        }
    }

    paintWindows(p, c, t, L.f.panel, L.dialog, keep);
}

void MenuPC::paintPastCapacity(QPainter& p, const Canvas& c, const QRectF& r)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(RoundPath(r, c.u(12)), QColor(6, 8, 12, 150));
    p.setPen(QPen(QColor(255, 255, 255, 30), c.u(1), Qt::DashLine));
    p.drawPath(RoundPath(r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), c.u(10)));
    p.restore();
}

void MenuPC::paintSlot(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int place, bool row, int hit)
{
    const Mon* m = monAt(place);
    const bool isSel = place == selected, isHeld = place == held;
    const bool dim = filters.any() && !(m && filters.matches(*m));
    p.save();
    if (dim && m) p.setOpacity(0.28);
    if (row)
    {
        MenuStyle::Tile(p, c, r, c.u(12), t, m != nullptr, isSel);
    }
    else if (m || isSel)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(r, c.u(12), c.u(12));
        p.fillPath(path, QColor(10, 12, 18, m ? 110 : 60));
        p.restore();
        if (isSel) DrawSelection(p, RoundPath(r, c.u(12)), c.u(3), t);
    }
    if (m)
    {
        // the rarity outline + its letter
        if (m->rarity > 0)
        {
            const QColor tc = AffixScreens::TierColor(m->rarity);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(tc, c.u(2.5)));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), c.u(10), c.u(10));
            const QRectF tag(r.left() + c.u(3), r.top() + c.u(3), c.u(16), c.u(16));
            QPainterPath tp;
            tp.addRoundedRect(tag, c.u(5), c.u(5));
            p.fillPath(tp, tc);
            p.restore();
            Font(p, c, 11);
            Text(p, tag, Qt::AlignCenter, QString(QChar(TierLetter[m->rarity])), QColor(16, 18, 24));
        }
        const qreal isz = row ? std::min(r.height() - c.u(4), c.u(48)) : std::min(r.width(), r.height()) * 0.86;
        const QRectF ib = row ? QRectF(r.left() + c.u(4), r.center().y() - isz / 2, isz, isz)
                              : QRectF(r.center().x() - isz / 2, r.center().y() - isz / 2, isz, isz);
        if (!isHeld || pressOn == false)
        {
            p.save();
            if (isHeld) p.setOpacity(p.opacity() * 0.3);
            DrawMonIcon(p, ib, *m);
            p.restore();
        }
        if (m->item)
        {
            // the held item: a small diamond
            const qreal d = c.u(6);
            const QPointF cpt(r.right() - c.u(9), r.bottom() - c.u(9));
            QPainterPath dp;
            dp.moveTo(cpt.x(), cpt.y() - d);
            dp.lineTo(cpt.x() + d, cpt.y());
            dp.lineTo(cpt.x(), cpt.y() + d);
            dp.lineTo(cpt.x() - d, cpt.y());
            dp.closeSubpath();
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.fillPath(dp, Duo::Amber);
            p.setPen(QPen(QColor(30, 24, 10), c.u(1)));
            p.drawPath(dp);
            p.restore();
        }
        if (row)
        {
            const QRectF tr(ib.right() + c.u(6), r.top() + c.u(4), r.right() - ib.right() - c.u(12), r.height() - c.u(8));
            Font(p, c, c.phone ? 15 : 14);
            Text(p, QRectF(tr.left(), tr.top(), tr.width(), tr.height() / 2), Qt::AlignLeft | Qt::AlignVCenter, monName(*m), t.text);
            Font(p, c, 11);
            QString line = m->egg ? QString() : QString("Lv. %1").arg(m->level);
            if (m->maxHp > 0 && !m->egg) line += QString("   %1/%2").arg(m->hp).arg(m->maxHp);
            Text(p, QRectF(tr.left(), tr.center().y(), tr.width(), tr.height() / 2), Qt::AlignLeft | Qt::AlignVCenter, line,
                 m->hp == 0 ? Danger : t.textDim);
        }
    }
    else if (row)
    {
        Font(p, c, 12);
        Text(p, r, Qt::AlignCenter, "—", t.textDim);
    }
    p.restore();
    if (padShown && focus == hit) Focus(p, c, r, c.u(12), t);
}

void MenuPC::paintDetailsShort(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Mon* m)
{
    const qreal pad = c.u(14);
    const QRectF in = r.adjusted(pad, pad, -pad, -pad);
    if (m) { PaintMonShort(p, c, t, in, *m); return; }
    Font(p, c, 14);
    Text(p, in, Qt::AlignCenter | Qt::TextWordWrap, held >= 0 ? "Pick a space to put it in." : "Nothing picked.", t.textDim);
}
}  // namespace PcScreen
