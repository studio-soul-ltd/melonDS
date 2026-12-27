/*
    Duotone: Options in today's look, its layout and painting (GPL-3.0, same as melonDS; the page:
    MenuOptionsPage.h).
*/
#include "MenuOptionsPage.h"

#include <QFontMetricsF>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace OptionsScreen
{
namespace
{

// a segment / tab: chosen = the light fill with the accent's bar along the bottom
void paintSegment(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const QRectF& r, const QString& label, bool chosen,
                  bool enabled, qreal px)
{
    p.save();
    QPainterPath path;
    path.addRoundedRect(r, c.u(12), c.u(12));
    if (chosen)
    {
        const QColor fill = enabled ? White : Grey2;
        p.fillPath(path, fill);
        QPainterPath bar;
        const QRectF b(r.left() + c.u(4), r.bottom() - c.u(7), r.width() - c.u(8), c.u(5));
        bar.addRoundedRect(b, c.u(2.5), c.u(2.5));
        p.fillPath(bar, enabled ? accent : accent.darker(150));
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
        QColor col = enabled ? t.text : t.textDim;
        if (!enabled) col.setAlpha(150);
        Text(p, r, Qt::AlignCenter, label, col);
    }
    p.restore();
}
}  // namespace

// ---- today's look (MenuOptionsPaint.cpp) ----------------------------------------
void MenuOptions::paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    const Theme& t = h.theme();
    const QColor accent = MenuStyle::OwnPalette() != 0 && MenuStyle::SettingsPage() ? t.title : t.accent(AccentOptions);   // (Settings in a colour direction: its row's)
    Hits H;
    p.setRenderHint(QPainter::Antialiasing);
    Dim(p, c);
    const qreal ox = c.area.center().x() - c.u(c.phone ? 640 : 512), oy = c.top576();
    const qreal E = c.extraH();   // (height past the 576 design: to the rows, the strip on the bottom)
    auto at = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(ox + c.u(x), oy + c.u(y), c.u(w), c.u(hh)); };
    const qreal W = c.phone ? 1280 : 1024;
    const QRectF panel = c.phone ? at(64, 16, 1200, 544 + E) : at(18, 18, 988, 540 + E);
    Panel(p, c, panel, t);
    H.panel = panel;
    const qreal L = c.phone ? 88 : 40, R = c.phone ? 1240 : 984;   // the content's left / right (units)

    // header: the title in Options' green, the line under it, the tabs (a phone: the X too)
    const qreal headY = c.phone ? 36 : 38, headH = c.phone ? 48 : 40;
    Font(p, c, 28);
    Text(p, at(L, headY, 200, headH), Qt::AlignLeft | Qt::AlignVCenter, "Options", accent);
    Font(p, c, 12);
    const qreal tabW = c.phone ? 112 : 92, tabGap = 8;
    const qreal closeW = c.phone ? 56 : 0;
    const qreal tabsRight = R - (c.phone ? closeW + 12 : 0);
    const qreal tabsLeft = tabsRight - TabCount * tabW - (TabCount - 1) * tabGap;
    if (tabsLeft - L > 330)
    {
        // (only where it fits whole: a phone's bigger text would cut it off)
        const QRectF sub = at(L + 128, headY, tabsLeft - L - 140, headH);
        const QString s = "the game's options + Duotone's settings";
        if (QFontMetricsF(p.font()).horizontalAdvance(s) <= sub.width())
            Text(p, sub, Qt::AlignLeft | Qt::AlignVCenter, s, t.textDim);
    }
    for (int i = 0; i < TabCount; i++)
    {
        const QRectF r = at(tabsLeft + i * (tabW + tabGap), headY, tabW, headH);
        H.tabs[i] = r;
        paintSegment(p, c, t, accent, r, TabNames[i], i == tab, true, c.phone ? 16 : 15);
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

    // the rows (scrolling when they don't fit)
    const std::vector<Row> rs = rows(tab);
    const int n = int(rs.size());
    const qreal bodyTop = headY + headH + (c.phone ? 16 : 14), bodyBottom = (c.phone ? 474 : 470) + E;
    const QRectF body = at(L - 4, bodyTop, R - L + 8, bodyBottom - bodyTop);
    H.body = body;
    const qreal gap = 8, minH = c.phone ? 60 : 48, maxH = c.phone ? 66 : 58;
    const qreal rowH = std::clamp((bodyBottom - bodyTop - gap * (n - 1)) / std::max(1, n), minH, maxH);
    const int fits = std::max(1, int((bodyBottom - bodyTop + gap) / (rowH + gap) + 0.01));
    const int maxScroll = std::max(0, n - fits);
    // (the view is never pulled to the focus here: only a focus that moves asks, sc.show)
    H.rowStep = c.u(rowH + gap);
    sc.layout(H.rowStep, fits, n);
    sc.step();
    const int scroll = sc.top();
    p.save();
    p.setClipRect(body.adjusted(-c.u(8), maxScroll > 0 ? 0 : -c.u(8), c.u(8), maxScroll > 0 ? 0 : c.u(8)));
    for (int i = scroll; i < n && i < scroll + sc.drawCount(); i++)
    {
        const Row& r = rs[i];
        const QRectF rr = at(L, bodyTop + (i - scroll) * (rowH + gap), R - L, rowH).translated(0, -sc.offsetPx());
        H.rowRects.resize(i + 1);
        H.rowRects[i] = rr;
        paintRow(p, c, t, accent, r, i, rr, i == focus, H);
    }
    p.restore();
    if (maxScroll > 0)   // where in the list: a thin bar at the right edge
    {
        const QRectF track = at(R + 8, bodyTop, 4, bodyBottom - bodyTop);
        H.bar = track.adjusted(-c.u(8), 0, c.u(10), 0);   // (grab it: wider than it's drawn)
        QPainterPath bp;
        bp.addRoundedRect(sc.thumb(track, c.u(12)), c.u(2), c.u(2));
        p.fillPath(bp, t.textDim);
    }

    // the bottom: what the focused row does (or a message), the keys, Close
    const QString help = !message.isEmpty() ? message : focus < n ? rs[focus].help : QString("Back to the X menu. Everything is kept.");
    if (c.phone) Strip(p, c, at(L, 488 + E, R - L, 52), t, help);
    else
    {
        Strip(p, c, at(L, 490 + E, 560, 46), t, help);
        Font(p, c, 11);
        Text(p, at(L + 574, 490 + E, 250, 46), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
             "↑↓ choose · ←→ change · L / R tabs · B back (saved)", t.textDim);
        H.close = at(R - 120, 490 + E, 120, 46);
        Flat(p, c, H.close, c.u(14), t);
        Font(p, c, 16);
        Text(p, H.close, Qt::AlignCenter, "Close", t.text);
        if (focus == n) Focus(p, c, H.close, c.u(14), t);
    }
    if (keep)
    {
        lastHits = H;
        lastRows = rs;
        lastCanvasPhone = c.phone;
    }
    (void)W;
}

void MenuOptions::paintRow(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const Row& r, int index, const QRectF& rr, bool focused,
                           Hits& H) const
{
    // the row's card
    QPainterPath card;
    card.addRoundedRect(rr, c.u(14), c.u(14));
    p.fillPath(card, t.surfaceRaised);
    p.save();
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.drawPath(card);
    p.restore();
    if (focused) DrawSelection(p, card, c.u(4), t);

    // the controls, from the right
    const qreal segH = std::min(rr.height() - c.u(14), c.u(phoneLayout ? 48 : 40));
    const qreal segW = c.u(phoneLayout ? 112 : 96), segGap = c.u(10);
    const qreal cy = rr.center().y() - segH / 2;
    qreal right = rr.right() - c.u(16);
    qreal controlsLeft = right;
    const bool on = r.enabled;
    if (r.kind == Choice || r.kind == Locked)
    {
        const int k = int(r.opts.size());
        qreal w = segW;
        if (k >= 4) w = c.u(phoneLayout ? 92 : 76);
        for (int s = k - 1; s >= 0; s--)
        {
            const QRectF sr(right - w, cy, w, segH);
            right -= w + segGap;
            paintSegment(p, c, t, accent, sr, r.opts[s], s == r.value, on, phoneLayout ? 16 : 15);
            H.controls.push_back({index, s, sr});
        }
        controlsLeft = right;
    }
    else if (r.kind == Level)
    {
        const qreal bw = segH;   // the - / + buttons are square
        const QRectF plus(right - bw, cy, bw, segH);
        const QRectF pct(plus.left() - c.u(70), cy, c.u(62), segH);
        const qreal barW = c.u(phoneLayout ? 260 : 200);
        const QRectF bar(pct.left() - c.u(8) - barW, rr.center().y() - c.u(6), barW, c.u(12));
        const QRectF minus(bar.left() - c.u(12) - bw, cy, bw, segH);
        paintSegment(p, c, t, accent, minus, "−", false, on, 18);
        paintSegment(p, c, t, accent, plus, "+", false, on, 18);
        QPainterPath track;
        track.addRoundedRect(bar, c.u(6), c.u(6));
        p.fillPath(track, t.surface);
        QPainterPath fill;
        fill.addRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * r.value / 100.0, bar.height()), c.u(6), c.u(6));
        p.fillPath(fill, accent);
        Font(p, c, 15);
        Text(p, pct, Qt::AlignRight | Qt::AlignVCenter, QString("%1%").arg(r.value), t.text);
        H.controls.push_back({index, -1, minus});
        H.controls.push_back({index, 1, plus});
        H.controls.push_back({index, 100, bar.adjusted(0, -c.u(14), 0, c.u(14))});   // a tap on the bar: that level
        controlsLeft = minus.left();
    }
    else if (r.kind == Step)
    {
        const qreal bw = segH;
        const QRectF plus(right - bw, cy, bw, segH);
        const QRectF val(plus.left() - c.u(8) - c.u(210), cy, c.u(210), segH);
        const QRectF minus(val.left() - c.u(8) - bw, cy, bw, segH);
        paintSegment(p, c, t, accent, minus, "◀", false, on, 15);
        paintSegment(p, c, t, accent, plus, "▶", false, on, 15);
        paintSegment(p, c, t, accent, val, r.opts.value(r.value), true, on, 15);
        H.controls.push_back({index, -1, minus});
        H.controls.push_back({index, 1, plus});
        H.controls.push_back({index, 0, val});
        controlsLeft = minus.left();
    }
    else   // Action
    {
        const QRectF b(right - segW, cy, segW, segH);
        paintSegment(p, c, t, accent, b, r.opts.value(0), false, on, 15);
        H.controls.push_back({index, 0, b});
        controlsLeft = b.left();
    }

    // the label, its note under it (locked: a SET AT NEW GAME tag beside it)
    const QRectF textR(rr.left() + c.u(20), rr.top(), controlsLeft - rr.left() - c.u(30), rr.height());
    Font(p, c, phoneLayout ? 20 : 19);
    const QFontMetricsF fm(p.font());
    QColor labelCol = on || r.kind == Action ? t.text : t.textDim;
    if (r.kind == Locked)
    {
        Text(p, textR, Qt::AlignLeft | Qt::AlignVCenter, r.label, t.textDim);
        const qreal lw = fm.horizontalAdvance(r.label);
        Font(p, c, 10);
        const QString tag = "SET AT NEW GAME";
        const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(tag) + c.u(16);
        const QRectF tr(textR.left() + lw + c.u(10), rr.center().y() - c.u(11), tw, c.u(22));
        QPainterPath tp;
        tp.addRoundedRect(tr, c.u(8), c.u(8));
        p.fillPath(tp, t.surface);
        Text(p, tr, Qt::AlignCenter, tag, t.textDim);
        return;
    }
    if (r.note.isEmpty()) { Text(p, textR, Qt::AlignLeft | Qt::AlignVCenter, r.label, labelCol); return; }
    const qreal mid = rr.center().y();
    Text(p, QRectF(textR.left(), mid - c.u(24), textR.width(), c.u(24)), Qt::AlignLeft | Qt::AlignBottom, r.label, labelCol);
    Font(p, c, phoneLayout ? 14 : 13);
    Text(p, QRectF(textR.left(), mid + c.u(1), textR.width(), c.u(22)), Qt::AlignLeft | Qt::AlignTop,
         QFontMetricsF(p.font()).elidedText(r.note, Qt::ElideRight, textR.width()), t.textDim);
}
}  // namespace OptionsScreen
