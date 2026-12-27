/*
    Duotone: the Credits & licences page's painting (GPL-3.0, same as melonDS; the page: MenuCredits.h).
*/
#include "MenuCredits.h"

#include <QFontMetricsF>
#include <QPainterPath>

#include "GameData.h"
#include "MenuIcons.h"
#include "PanelStyle.h"

namespace CreditsScreen
{
namespace
{
QFont FontAt(const QPainter& p, const Canvas& c, qreal px)
{
    QFont f = p.font();
    PanelStyle::SetGameFont(f, MenuStyle::FontPx(c, px));   // (a phone: bigger, never under the minimum)
    return f;
}
}  // namespace

void MenuCredits::segment(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const QRectF& r, const QString& label, bool chosen, qreal px)
{
    p.save();
    QPainterPath path;
    path.addRoundedRect(r, c.u(12), c.u(12));
    if (chosen)   // (STYLE.md: a chosen tab = the crisp white fill, the accent's bar under it)
    {
        p.fillPath(path, White);
        QPainterPath bar;
        bar.addRoundedRect(QRectF(r.left() + c.u(4), r.bottom() - c.u(7), r.width() - c.u(8), c.u(5)), c.u(2.5), c.u(2.5));
        p.fillPath(bar, accent);
        Font(p, c, px);
        Text(p, r.adjusted(0, -c.u(2), 0, -c.u(2)), Qt::AlignCenter, label, QColor(24, 28, 38));
    }
    else
    {
        p.fillPath(path, t.surfaceRaised);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        Font(p, c, px);
        Text(p, r, Qt::AlignCenter, label, t.text);
    }
    p.restore();
}

qreal MenuCredits::layBlocks(QPainter& p, const Canvas& c, const std::vector<Block>& bs, qreal w, bool twoCols, std::vector<QRectF>& out) const
{
    const QFontMetricsF fTitle(FontAt(p, c, 18)), fSub(FontAt(p, c, 13)), fText(FontAt(p, c, 15)), fHead(FontAt(p, c, 22)), fDim(FontAt(p, c, 13));
    const qreal pad = c.u(14), gap = c.u(10);
    auto wrapH = [](const QFontMetricsF& fm, const QString& s, qreal width) {
        return s.isEmpty() ? 0.0 : fm.boundingRect(QRectF(0, 0, std::max<qreal>(10, width), 1e6), Qt::TextWordWrap, s).height();
    };
    auto cardH = [&](const Block& b, qreal width) {
        qreal hh = pad * 2 + fTitle.height();
        if (!b.sub.isEmpty()) hh += fSub.height() + c.u(2);
        if (!b.text.isEmpty()) hh += wrapH(fText, b.text, width - pad * 2) + c.u(6);
        if (!b.link.isEmpty()) hh += fDim.height() + c.u(4);
        return hh;
    };
    out.assign(bs.size(), QRectF());
    qreal y = 0;
    for (size_t i = 0; i < bs.size();)
    {
        const Block& b = bs[i];
        if (b.kind == Block::Heading)
        {
            if (i) y += c.u(12);
            out[i] = QRectF(0, y, w, fHead.height() + c.u(8));
            y += out[i].height() + gap;
            i++;
        }
        else if (b.kind == Block::Card)
        {
            const bool pair = twoCols && !b.wide && i + 1 < bs.size() && bs[i + 1].kind == Block::Card && !bs[i + 1].wide;
            const qreal cw = twoCols && !b.wide ? (w - gap) / 2 : w;
            const qreal hh = std::max(cardH(b, cw), pair ? cardH(bs[i + 1], cw) : 0.0);
            out[i] = QRectF(0, y, cw, hh);
            if (pair) out[i + 1] = QRectF(cw + gap, y, cw, hh);
            y += hh + gap;
            i += pair ? 2 : 1;
        }
        else if (b.kind == Block::Note)
        {
            out[i] = QRectF(0, y, w, wrapH(fText, b.text, w - pad * 2) + pad * 1.4);
            y += out[i].height() + gap;
            i++;
        }
        else
        {
            out[i] = QRectF(0, y, w, wrapH(fDim, b.text, w - c.u(8)) + c.u(2));
            y += out[i].height() + gap;
            i++;
        }
    }
    return std::max<qreal>(0, y - gap);
}

void MenuCredits::paintBlocks(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const QRectF& view, const std::vector<Block>& bs, bool twoCols,
                              Scroll& s, qreal headCut) const
{
    std::vector<QRectF> rects;
    const qreal total = layBlocks(p, c, bs, view.width(), twoCols, rects);
    s.max = std::max<qreal>(0, total - view.height());
    s.step(c.u(20));
    const qreal pad = c.u(14);
    p.save();
    p.setClipRect(view.adjusted(-c.u(4), 0, c.u(4), 0));
    for (size_t i = 0; i < bs.size(); i++)
    {
        const Block& b = bs[i];
        QRectF r = rects[i].translated(view.left(), view.top() - s.pos);
        if (r.bottom() < view.top() || r.top() > view.bottom()) continue;
        if (b.kind == Block::Heading)
        {
            if (i == 0) r.setWidth(r.width() - headCut);   // (a button sits at its right end)
            p.setFont(FontAt(p, c, 22));
            Text(p, r, Qt::AlignLeft | Qt::AlignTop, QFontMetricsF(p.font()).elidedText(b.title, Qt::ElideRight, r.width()), accent);
            QColor line = accent;
            line.setAlpha(120);
            p.fillRect(QRectF(r.left(), r.bottom() - c.u(2), r.width(), std::max<qreal>(1, c.u(2))), line);
        }
        else if (b.kind == Block::Card)
        {
            QPainterPath path;
            path.addRoundedRect(r, c.u(14), c.u(14));
            p.fillPath(path, t.surfaceRaised);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            const QFont fTitle = FontAt(p, c, 18), fSub = FontAt(p, c, 13), fText = FontAt(p, c, 15), fTag = FontAt(p, c, 12);
            qreal titleRight = r.right() - pad;
            if (!b.tag.isEmpty())   // the licence's name (or a count): a quiet chip at the right
            {
                const QFontMetricsF fm(fTag);
                const qreal maxTag = r.width() * 0.55;
                const QString tag = fm.elidedText(b.tag, Qt::ElideRight, maxTag);
                const QRectF tr(r.right() - pad - fm.horizontalAdvance(tag) - c.u(16), r.top() + pad - c.u(1), fm.horizontalAdvance(tag) + c.u(16), c.u(22));
                QPainterPath tp;
                tp.addRoundedRect(tr, c.u(8), c.u(8));
                p.fillPath(tp, t.surface);
                p.setFont(fTag);
                Text(p, tr, Qt::AlignCenter, tag, t.textDim);
                titleRight = tr.left() - c.u(8);
            }
            qreal y = r.top() + pad;
            const QFontMetricsF fmT(fTitle), fmS(fSub), fmX(fText);
            p.setFont(fTitle);
            Text(p, QRectF(r.left() + pad, y, titleRight - r.left() - pad, fmT.height()), Qt::AlignLeft | Qt::AlignVCenter,
                 fmT.elidedText(b.title, Qt::ElideRight, titleRight - r.left() - pad), t.text);
            y += fmT.height();
            if (!b.sub.isEmpty())
            {
                p.setFont(fSub);
                Text(p, QRectF(r.left() + pad, y + c.u(2), r.width() - pad * 2, fmS.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     fmS.elidedText(b.sub, Qt::ElideRight, r.width() - pad * 2), t.youText);
                y += fmS.height() + c.u(2);
            }
            if (!b.text.isEmpty())
            {
                p.setFont(fText);
                const qreal hh = fmX.boundingRect(QRectF(0, 0, r.width() - pad * 2, 1e6), Qt::TextWordWrap, b.text).height();
                Text(p, QRectF(r.left() + pad, y + c.u(6), r.width() - pad * 2, hh + 1), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, b.text,
                     b.sub.isEmpty() && b.tag.isEmpty() ? t.text : mixText(t));
                y += hh + c.u(6);
            }
            if (!b.link.isEmpty())
            {
                p.setFont(fSub);
                Text(p, QRectF(r.left() + pad, y + c.u(4), r.width() - pad * 2, fmS.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     fmS.elidedText(b.link, Qt::ElideMiddle, r.width() - pad * 2), t.textDim);
            }
        }
        else if (b.kind == Block::Note)
        {
            QPainterPath path;
            path.addRoundedRect(r, c.u(12), c.u(12));
            p.fillPath(path, t.surfaceBand);
            p.fillRect(QRectF(r.left(), r.top() + c.u(10), std::max<qreal>(2, c.u(4)), r.height() - c.u(20)), accent);
            p.setFont(FontAt(p, c, 15));
            Text(p, r.adjusted(pad, 0, -pad, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, b.text, t.text);
        }
        else
        {
            p.setFont(FontAt(p, c, 13));
            Text(p, r.adjusted(c.u(4), 0, -c.u(4), 0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, b.text, t.textDim);
        }
    }
    p.restore();
    scrollBar(p, c, t, QRectF(view.right() + c.u(6), view.top(), c.u(4), view.height()), s, view.height());
}

QColor MenuCredits::mixText(const Theme& t)
{
    return QColor((t.text.red() * 3 + t.textDim.red()) / 4, (t.text.green() * 3 + t.textDim.green()) / 4, (t.text.blue() * 3 + t.textDim.blue()) / 4);
}

void MenuCredits::scrollBar(QPainter& p, const Canvas& c, const Theme& t, const QRectF& track, const Scroll& s, qreal viewH)
{
    if (s.max <= 0) return;
    const qreal bh = std::max(c.u(24), track.height() * viewH / (viewH + s.max));
    const qreal by = track.top() + (track.height() - bh) * (s.pos / s.max);
    QPainterPath bp;
    bp.addRoundedRect(QRectF(track.left(), by, track.width(), bh), c.u(2), c.u(2));
    p.fillPath(bp, t.textDim);
}

QImage MenuCredits::monIcon(MenuHost&, int species) { return GameData::MonIcon(species).convertToFormat(QImage::Format_ARGB32); }

void MenuCredits::rowCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, bool picked, bool rim)
{
    QPainterPath path;
    path.addRoundedRect(r, c.u(12), c.u(12));
    if (picked) p.fillPath(path, SelectionFill(r, t));
    else p.fillPath(path, t.surfaceRaised);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    if (picked && rim) DrawSelection(p, path, c.u(3), t, false);
}

void MenuCredits::layDoc(QPainter& p, const Canvas& c, qreal w)
{
    if (doc.w == w && doc.k == c.k) return;
    doc.w = w;
    doc.k = c.k;
    const QFontMetricsF fText(FontAt(p, c, 14)), fHead(FontAt(p, c, 18));
    doc.y.assign(doc.lines.size(), 0);
    doc.hgt.assign(doc.lines.size(), 0);
    qreal y = 0;
    for (size_t i = 0; i < doc.lines.size(); i++)
    {
        const Doc::Line& l = doc.lines[i];
        const QFontMetricsF& fm = l.kind == 1 ? fHead : fText;
        qreal hh;
        if (l.s.trimmed().isEmpty()) hh = fText.height() * 0.6;
        else if (fm.horizontalAdvance(l.s) <= w) hh = fm.height();
        else hh = fm.boundingRect(QRectF(0, 0, w, 1e6), Qt::TextWordWrap, l.s).height();
        doc.y[i] = y;
        doc.hgt[i] = hh;
        y += hh + (l.kind == 1 ? c.u(4) : 0);
    }
    doc.total = y;
}

void MenuCredits::paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    const Theme& t = h.theme();
    const QColor accent = t.youText;   // (no X-menu icon of its own: the player's colour, STYLE.md "Screen accents")
    Hits H;
    lastK = c.k;
    p.setRenderHint(QPainter::Antialiasing);
    Dim(p, c);
    const qreal ox = c.area.center().x() - c.u(c.phone ? 640 : 512), oy = c.top576();
    const qreal E = c.extraH();   // (height past the 576 design: to the body, the strip on the bottom)
    auto at = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(ox + c.u(x), oy + c.u(y), c.u(w), c.u(hh)); };
    const QRectF panel = c.phone ? at(64, 16, 1200, 544 + E) : at(18, 18, 988, 540 + E);
    Panel(p, c, panel, t);
    H.panel = panel;
    const qreal L = c.phone ? 88 : 40, R = c.phone ? 1240 : 984;

    // header: the title, the tabs (a phone: the X too)
    const qreal headY = c.phone ? 36 : 38, headH = c.phone ? 48 : 40;
    Font(p, c, 28);
    Text(p, at(L, headY, 360, headH), Qt::AlignLeft | Qt::AlignVCenter, "Credits & licences", accent);
    const qreal tabW = c.phone ? 180 : 150, tabGap = 8, closeW = c.phone ? 56 : 0;
    const qreal tabsRight = R - (c.phone ? closeW + 12 : 0);
    const qreal tabsLeft = tabsRight - TabCount * tabW - (TabCount - 1) * tabGap;
    for (int i = 0; i < TabCount; i++)
    {
        H.tabs[i] = at(tabsLeft + i * (tabW + tabGap), headY, tabW, headH);
        segment(p, c, t, accent, H.tabs[i], TabNames[i], i == tab, c.phone ? 16 : 15);
    }
    if (c.phone)
    {
        H.close = at(R - closeW, headY - 4, closeW, closeW);
        Flat(p, c, H.close, c.u(14), t);
        p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
        const QRectF x = H.close.adjusted(H.close.width() * 0.32, H.close.height() * 0.32, -H.close.width() * 0.32, -H.close.height() * 0.32);
        p.drawLine(x.topLeft(), x.bottomRight());
        p.drawLine(x.topRight(), x.bottomLeft());
    }

    const qreal bodyTop = headY + headH + (c.phone ? 16 : 14), bodyBottom = (c.phone ? 474 : 470) + E;
    const QRectF body = at(L, bodyTop, R - L, bodyBottom - bodyTop);
    H.body = body;
    const qreal leftW = c.phone ? 430 : 330, colGap = 16;
    const QRectF left = at(L, bodyTop, leftW, bodyBottom - bodyTop);
    const QRectF right = at(L + leftW + colGap, bodyTop, R - L - leftW - colGap, bodyBottom - bodyTop);
    const qreal rowH = c.u(c.phone ? 54 : 46), rowGap = c.u(6);

    auto paneFrame = [&](const QRectF& r) {
        QPainterPath path;
        path.addRoundedRect(r, c.u(14), c.u(14));
        p.fillPath(path, t.surfaceBand);
        if (zone == ZPane && tab != TabDuotone) Focus(p, c, r.adjusted(c.u(4), c.u(4), -c.u(4), -c.u(4)), c.u(12), t);
    };

    if (tab == TabDuotone)
    {
        H.pane = body;
        paintBlocks(p, c, t, accent, body.adjusted(0, 0, -c.u(12), 0), duotone, true, sDuotone);
    }
    else if (tab == TabArtists)
    {
        // the search field
        const QRectF field(left.left(), left.top(), left.width(), c.u(c.phone ? 52 : 44));
        H.field = field;
        Flat(p, c, field, c.u(12), t);
        {
            // a magnifier, drawn (the pixel font has none)
            const qreal m = field.height() * 0.2;
            const QPointF mc(field.left() + c.u(24), field.center().y() - m * 0.2);
            p.setPen(QPen(t.textDim, std::max<qreal>(1.5, c.u(3)), Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(mc, m, m);
            p.drawLine(mc + QPointF(m * 0.75, m * 0.75), mc + QPointF(m * 1.7, m * 1.7));
            Font(p, c, c.phone ? 18 : 17);
            const QRectF tr = field.adjusted(c.u(46), 0, -c.u(48), 0);
            const bool caret = keysOpen && (NowMs() / 500) % 2 == 0;
            if (query.isEmpty()) Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, keysOpen ? QString(caret ? "|" : "") : QString("Search a Pokémon"), t.textDim);
            else Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, query + (caret ? "|" : ""), t.text);
            if (!query.isEmpty())   // clear: an x at the right end
            {
                H.clear = QRectF(field.right() - field.height(), field.top(), field.height(), field.height());
                p.setPen(QPen(t.textDim, std::max<qreal>(1.5, c.u(3)), Qt::SolidLine, Qt::RoundCap));
                const QRectF x = H.clear.adjusted(H.clear.width() * 0.36, H.clear.height() * 0.36, -H.clear.width() * 0.36, -H.clear.height() * 0.36);
                p.drawLine(x.topLeft(), x.bottomRight());
                p.drawLine(x.topRight(), x.bottomLeft());
            }
        }
        if (zone == ZField) Focus(p, c, field, c.u(12), t);

        // the letters (when the field is being typed in), at the bottom of the column
        qreal listBottom = left.bottom();
        if (keysOpen)
        {
            const qreal kg = c.u(6), kw = (left.width() - kg * (KeyCols - 1)) / KeyCols, kh = c.u(c.phone ? 46 : 40);
            const int rows = (KeyCount + KeyCols - 1) / KeyCols;
            const qreal top = left.bottom() - rows * kh - (rows - 1) * kg;
            listBottom = top - c.u(10);
            H.keys.resize(KeyCount);
            for (int i = 0; i < KeyCount; i++)
            {
                const QRectF kr(left.left() + (i % KeyCols) * (kw + kg), top + (i / KeyCols) * (kh + kg), kw, kh);
                H.keys[i] = kr;
                Flat(p, c, kr, c.u(10), t, grab.on && !grab.moved && kr.contains(grab.from));
                Font(p, c, i < 26 ? 18 : 13);
                Text(p, kr, Qt::AlignCenter, keyLabel(i), i == 27 ? accent : t.text);
                if (zone == ZKeys && i == keyAt) Focus(p, c, kr, c.u(10), t);
            }
        }

        // the Pokemon the letters leave
        const QRectF list(left.left(), field.bottom() + c.u(10), left.width() - c.u(10), listBottom - field.bottom() - c.u(10));
        H.list = list;
        const int n = int(results.size());
        sMons.max = std::max<qreal>(0, n * (rowH + rowGap) - rowGap - list.height());
        if (showCursor && n)   // (the controller's row stays in view)
        {
            const qreal top = monCursor * (rowH + rowGap);
            if (top < sMons.target) sMons.by(top - sMons.target);
            else if (top + rowH > sMons.target + list.height()) sMons.by(top + rowH - list.height() - sMons.target);
        }
        sMons.step(c.u(20));
        p.save();
        p.setClipRect(list.adjusted(-c.u(6), 0, c.u(6), 0));
        for (int i = 0; i < n; i++)
        {
            const QRectF r(list.left(), list.top() + i * (rowH + rowGap) - sMons.pos, list.width(), rowH);
            if (r.bottom() < list.top() || r.top() > list.bottom()) continue;
            const Mon& m = mons[results[i]];
            const bool picked = results[i] == monSel;
            rowCard(p, c, t, r, picked, zone == ZList);
            if (const QImage& ic = monIcon(h, m.species); !ic.isNull()) MenuIcons::Draw(p, QRectF(r.left() + c.u(6), r.top() + c.u(2), c.u(40), r.height() - c.u(6)), ic);
            const QRectF tr = r.adjusted(c.u(54), 0, -c.u(10), 0);
            if (m.formName.isEmpty())
            {
                Font(p, c, 17);
                Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, m.name, t.text);
            }
            else
            {
                Font(p, c, 17);
                Text(p, QRectF(tr.left(), r.center().y() - c.u(21), tr.width(), c.u(22)), Qt::AlignLeft | Qt::AlignBottom, m.name, t.text);
                Font(p, c, 12);
                Text(p, QRectF(tr.left(), r.center().y() + c.u(2), tr.width(), c.u(18)), Qt::AlignLeft | Qt::AlignTop,
                     QFontMetricsF(p.font()).elidedText(m.formName, Qt::ElideRight, tr.width()), picked ? t.text : t.textDim);
            }
            H.rows.push_back({i, r.intersected(list)});
        }
        p.restore();
        if (n == 0)
        {
            Font(p, c, 15);
            Text(p, list.adjusted(c.u(8), c.u(8), -c.u(8), 0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                 mons.empty() ? QString("No sprite credits were found.")
                              : QString("No Pokémon with a fan-made sprite matches \"%1\". #1–649 use the original game's sprites.").arg(query),
                 t.textDim);
        }
        scrollBar(p, c, t, QRectF(left.right() - c.u(4), list.top(), c.u(4), list.height()), sMons, list.height());

        // the right pane: the artists by role, or the picked Pokemon
        paneFrame(right);
        H.pane = right;
        QRectF view = right.adjusted(c.u(16), c.u(14), -c.u(22), -c.u(12));
        if (monSel >= 0 && monSel < int(mons.size()))
        {
            // back to everyone: a button over the Pokemon's credits
            const qreal bw = c.u(c.phone ? 150 : 130);
            H.all = QRectF(view.right() - bw, right.top() + c.u(8), bw, c.u(c.phone ? 46 : 36));
            // (the heading's first line is elided short of the button; lower blocks pass under nothing: it is at the top)
            view.setTop(view.top() + (c.phone ? c.u(10) : 0));
            paintBlocks(p, c, t, accent, view, monBlocks(mons[monSel]), view.width() > c.u(520), sMonPane, bw + c.u(10));
            Flat(p, c, H.all, c.u(10), t);
            Font(p, c, 14);
            Text(p, H.all, Qt::AlignCenter, "All artists", t.text);
        }
        else paintBlocks(p, c, t, accent, view, artists, false, sMonPane);
    }
    else   // licences
    {
        const QRectF list(left.left(), left.top(), left.width() - c.u(10), left.height());
        H.list = list;
        const int n = int(components.size());
        licSel = std::clamp(licSel, 0, std::max(0, n - 1));
        sLics.max = std::max<qreal>(0, n * (rowH + rowGap) - rowGap - list.height());
        if (showCursor && n)
        {
            const qreal top = licSel * (rowH + rowGap);
            if (top < sLics.target) sLics.by(top - sLics.target);
            else if (top + rowH > sLics.target + list.height()) sLics.by(top + rowH - list.height() - sLics.target);
        }
        sLics.step(c.u(20));
        p.save();
        p.setClipRect(list.adjusted(-c.u(6), 0, c.u(6), 0));
        for (int i = 0; i < n; i++)
        {
            const QRectF r(list.left(), list.top() + i * (rowH + rowGap) - sLics.pos, list.width(), rowH);
            if (r.bottom() < list.top() || r.top() > list.bottom()) continue;
            const Component& cmp = components[i];
            const bool picked = i == licSel;
            rowCard(p, c, t, r, picked, zone == ZList);
            const QRectF tr = r.adjusted(c.u(14), 0, -c.u(10), 0);
            // (the long names carry a note in brackets: the list shows the name before it)
            QString name = cmp.name;
            if (const int b = name.indexOf(" ("); b > 0) name = name.left(b);
            Font(p, c, 16);
            Text(p, QRectF(tr.left(), r.center().y() - c.u(21), tr.width(), c.u(22)), Qt::AlignLeft | Qt::AlignBottom,
                 QFontMetricsF(p.font()).elidedText(name, Qt::ElideRight, tr.width()), t.text);
            Font(p, c, 12);
            Text(p, QRectF(tr.left(), r.center().y() + c.u(2), tr.width(), c.u(18)), Qt::AlignLeft | Qt::AlignTop,
                 QFontMetricsF(p.font()).elidedText(cmp.licence, Qt::ElideRight, tr.width()), picked ? t.text : t.youText);
            H.rows.push_back({i, r.intersected(list)});
        }
        p.restore();
        scrollBar(p, c, t, QRectF(left.right() - c.u(4), list.top(), c.u(4), list.height()), sLics, list.height());

        // the picked component's notice and full licence text
        paneFrame(right);
        H.pane = right;
        const QRectF view = right.adjusted(c.u(16), c.u(12), -c.u(22), -c.u(12));
        if (docKey != licSel) buildDoc(licSel);
        layDoc(p, c, view.width());
        sLicPane.max = std::max<qreal>(0, doc.total - view.height());
        sLicPane.step(c.u(20));
        p.save();
        p.setClipRect(view);
        const QFont fText = FontAt(p, c, 14), fHead = FontAt(p, c, 18);
        // (the lines in view: found by halving, a licence is hundreds of lines)
        const auto first = std::upper_bound(doc.y.begin(), doc.y.end(), sLicPane.pos) - doc.y.begin();
        for (size_t i = first > 0 ? size_t(first - 1) : 0; i < doc.lines.size(); i++)
        {
            const qreal y = view.top() + doc.y[i] - sLicPane.pos;
            if (y > view.bottom()) break;
            const Doc::Line& l = doc.lines[i];
            if (l.s.isEmpty()) continue;
            p.setFont(l.kind == 1 ? fHead : fText);
            Text(p, QRectF(view.left(), y, view.width(), doc.hgt[i] + 1), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, l.s,
                 l.kind == 1 ? accent : l.kind == 2 ? t.textDim : t.text);
        }
        p.restore();
        scrollBar(p, c, t, QRectF(right.right() - c.u(12), view.top(), c.u(4), view.height()), sLicPane, view.height());
    }
    showCursor = false;

    // the bottom: what must always be said, the keys, Close
    const QString strip = tab == TabLicences ? QString(EmuLine) + " Pokémon is a trademark of Nintendo, Game Freak, Creatures and The Pokémon Company."
                                             : QString(FanLine);
    auto stripText = [&](const QRectF& r) {
        p.save();
        QPainterPath path;
        path.addRoundedRect(r, c.u(14), c.u(14));
        p.fillPath(path, t.surfaceRaised);
        Font(p, c, 13);
        Text(p, r.adjusted(c.u(14), c.u(4), -c.u(14), -c.u(4)), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, strip, t.text);
        p.restore();
    };
    if (c.phone) stripText(at(L, 488 + E, R - L, 52));
    else
    {
        stripText(at(L, 490 + E, 560, 46));
        Font(p, c, 11);
        const QString keys = tab == TabDuotone ? "↑↓ scroll · L / R tabs · B back"
                             : tab == TabArtists ? (keysOpen ? "type a name · Enter done · Y all artists" : "↑↓ choose · A search / read · Y all artists · L / R tabs · B back")
                                                 : "↑↓ choose · A / → read · ← list · L / R tabs · B back";
        Text(p, at(L + 574, 490 + E, 250, 46), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, keys, t.textDim);
        H.close = at(R - 120, 490 + E, 120, 46);
        Flat(p, c, H.close, c.u(14), t);
        Font(p, c, 16);
        Text(p, H.close, Qt::AlignCenter, "Close", t.text);
    }
    if (keep) hits = H;
}
}  // namespace CreditsScreen
