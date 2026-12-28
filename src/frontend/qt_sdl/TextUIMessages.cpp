/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).
    The game's messages and its plain lists: their boxes, lines and wrapping. TextUI.h; TextUI.cpp reads them.
*/

#include <algorithm>

#include <QFontInfo>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QRegularExpression>

#include "TextUI.h"
#include "TextUIShared.h"

using namespace melonDS;
using namespace TextUIShared;

QRectF TextUI::frameRect(const Box& b, int winW, int winH) const
{
    qreal sx = winW / 256.0, sy = winH / 192.0;
    qreal x0 = std::max(0, (b.x - 1) * 8), y0 = std::max(0, (b.y - 1) * 8);
    qreal x1 = std::min(256, (b.x + b.w + 1) * 8), y1 = std::min(192, (b.y + b.h + 1) * 8);
    return QRectF(x0 * sx, y0 * sy, (x1 - x0) * sx, (y1 - y0) * sy).adjusted(2 * sx, 2 * sy, -2 * sx, -2 * sy);
}

void TextUI::paintBox(QPainter& p, const QRectF& r, int style) const
{
    qreal rad = std::min(r.height(), r.width()) * 0.12;
    // outline widths follow the box height; shop / bag panels (boxRadius set) use fixed ones
    qreal h = r.height();
    if (boxRadius >= 0) { rad = std::min(rad, boxRadius); h = std::min(h, boxRadius * 7); }
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    if (style == Speech)
    {
        // all white, like the game's speech tail that points at the speaker, so the two join
        p.fillPath(path, QColor(252, 252, 252));
        p.setPen(QPen(Qt::white, std::max(2.0, h * 0.03)));
        p.drawPath(path);
        return;
    }
    if (style == Sign)
    {
        // the game's sign: light blue with a dark blue frame and a pale inner line
        p.fillPath(path, QColor(184, 222, 248));
        p.setPen(QPen(QColor(40, 72, 144), std::max(2.0, h * 0.035)));
        p.drawPath(path);
        QPainterPath inner;
        qreal in = std::max(3.0, r.height() * 0.04);
        inner.addRoundedRect(r.adjusted(in, in, -in, -in), rad * 0.8, rad * 0.8);
        p.setPen(QPen(QColor(236, 246, 255), std::max(1.0, h * 0.014)));
        p.drawPath(inner);
        return;
    }
    p.fillPath(path, QColor(250, 250, 252, 245));
    p.setPen(QPen(QColor(96, 112, 136), std::max(2.0, h * 0.03)));
    p.drawPath(path);
    QPainterPath inner;
    qreal in = std::max(3.0, h * 0.035);
    inner.addRoundedRect(r.adjusted(in, in, -in, -in), rad * 0.8, rad * 0.8);
    p.setPen(QPen(QColor(200, 208, 220), std::max(1.0, h * 0.012)));
    p.drawPath(inner);
}

void TextUI::paintLine(QPainter& p, const Line& line, QPointF pos) const
{
    // the game's drop shadow: one font pixel right and down
    qreal sh = std::max(1.0, p.font().pixelSize() / qreal(FontEm));
    QFontMetricsF fm(p.font());
    for (const Run& r : line)
    {
        p.setPen(ShadowColor);
        p.drawText(pos + QPointF(sh, sh), r.text);
        p.setPen(r.color ? HighlightColor : TextColor);
        p.drawText(pos, r.text);
        pos.rx() += fm.horizontalAdvance(r.text);
    }
}

// Lines wider than maxW broken at spaces (colours kept; a word wider than maxW stays whole).
std::vector<TextUI::Line> TextUI::WrapLines(const std::vector<Line>& in, const QFontMetricsF& fm, qreal maxW)
{
    std::vector<Line> out;
    for (const Line& l : in)
    {
        qreal lw = 0;
        for (const Run& r : l) lw += fm.horizontalAdvance(r.text);
        if (lw <= maxW || maxW <= 0) { out.push_back(l); continue; }
        // words with the spaces after them, each with its run's colour
        std::vector<Run> words;
        for (const Run& r : l)
        {
            int i = 0;
            while (i < r.text.size())
            {
                int j = i;
                while (j < r.text.size() && r.text[j] != ' ') j++;
                while (j < r.text.size() && r.text[j] == ' ') j++;
                words.push_back({r.text.mid(i, j - i), r.color});
                i = j;
            }
        }
        Line cur;
        qreal cw = 0;
        auto add = [&](const Run& w) {
            if (!cur.empty() && cur.back().color == w.color) cur.back().text += w.text;
            else cur.push_back(w);
            cw += fm.horizontalAdvance(w.text);
        };
        for (const Run& w : words)
        {
            // (a word starting a run in the middle of a word, e.g. a coloured name before "'s", joins it)
            const bool joins = !cur.empty() && !cur.back().text.endsWith(' ');
            const qreal ww = fm.horizontalAdvance(QString(w.text).remove(QRegularExpression(" +$")));
            if (!cur.empty() && !joins && cw + ww > maxW)
            {
                while (!cur.empty() && cur.back().text.endsWith(' ')) { cur.back().text.chop(1); if (cur.back().text.isEmpty()) cur.pop_back(); }
                out.push_back(cur);
                cur.clear();
                cw = 0;
            }
            add(w);
        }
        while (!cur.empty() && cur.back().text.endsWith(' ')) { cur.back().text.chop(1); if (cur.back().text.isEmpty()) cur.pop_back(); }
        if (!cur.empty()) out.push_back(cur);
    }
    return out;
}

// The messages on the screen (not the ones a panel or a popup card shows), and what was drawn, for the tests
void TextUI::paintMessages(QPainter& p, int winW, int winH, const QFont& font)
{
    const qreal sx = winW / 256.0, sy = winH / 192.0;
    const QFontMetricsF fm(font);
    std::vector<PaintedMessage> paintedNow;
    for (const Message& m0 : state.messages)
    {
        if (m0.panel) continue;   // drawn by the shop / bag panel
        if (m0.cardHidden) continue;   // the field popups' item card stands in for it (FieldPopups::frame)
        // a line wider than the window can hold is wrapped at its spaces (2026-12-03, the lead on the
        // phone: the professor's lines ran past the box in the start's narrower text area, where the
        // pixel font's whole-pixel size is a little larger than the area's DS pixel); the box grows
        // taller for the extra lines, the text stays one size
        Message m = m0;
        m.lines = WrapLines(m0.lines, fm, winW - 2 * 4 * sx - 10 * sx);
        const QRectF gameRect = frameRect(m.box, winW, winH);
        QRectF r = frameRect(m.box, winW, winH);
        if (m.style == Speech && !shopTalkNow)   // (a shop's talk: no tail to reach, the game's is hidden)
        {
            // taller on the speaker's side, so it overlaps the end of the game's speech tail
            const qreal reach = 7;   // DS pixels
            if (m.box.y >= 12) r.setTop(std::max(0.0, r.top() - reach * sy));
            else r.setBottom(std::min<qreal>(winH, r.bottom() + reach * sy));
        }
        // the text is always the same size (user, 2026-11-26: shrinking it to fit looked odd); the
        // box changes shape instead: wider for a long line (both sides, inside the window), taller
        // for more lines (away from the screen edge it sits on: a box at the bottom grows up into
        // the speaker's side, overlapping more of the game's speech tail, so the two stay joined)
        const qreal lineH = LinePx * sy;
        // mid-scroll the first line is the one going out: the box keeps its size meanwhile
        const size_t rows = m.lines.size() - (m.scrollPx > 0 ? 1 : 0);
        qreal x = (m.box.x * 8 + 4) * sx;
        {
            qreal textW = 0;
            for (const Line& l : m.lines) { qreal lw = 0; for (const Run& run : l) lw += fm.horizontalAdvance(run.text); textW = std::max(textW, lw); }
            const qreal pad = 6 * sx, margin = 4 * sx;
            const qreal needW = (x - r.left()) + textW + pad;
            if (needW > r.width())
            {
                const qreal grow = std::min(needW, winW - 2 * margin) - r.width();
                r.adjust(-grow / 2, 0, grow / 2, 0);
                if (r.left() < margin) r.moveLeft(margin);
                if (r.right() > winW - margin) r.moveRight(winW - margin);
                x = r.left() + 4 * sx;
            }
            const qreal needH = lineH * std::max<qreal>(2, rows) + 10 * sy;
            if (needH > r.height())
            {
                const qreal grow = needH - r.height();
                if (m.box.y >= 12) r.setTop(std::max(0.0, r.top() - grow));
                else r.setBottom(std::min<qreal>(winH, r.bottom() + grow));
            }
        }
        paintBox(p, r, m.style);
        messageRects.push_back(r);
        QFont mf = font;
        p.setFont(mf);
        QFontMetricsF mfm(mf);
        // the text block centred in the box as drawn (it is taller than the game's)
        qreal y = r.center().y() - lineH * rows / 2;
        p.save();
        if (m.scrollPx > 0)
        {
            // a scroll, as the game's: every line moves up by the game's own count (4 DS pixels a
            // frame), the top one out of the text's rows, the next one in from below them
            p.setClipRect(QRectF(r.left(), y, r.width(), lineH * rows));
            y -= m.scrollPx * sy;
        }
        for (const Line& l : m.lines)
        {
            paintLine(p, l, QPointF(x, y + (lineH + mfm.ascent() - mfm.descent()) / 2));
            y += lineH;
        }
        p.restore();
        p.setFont(font);
        const bool arrow = m.more && !state.menu.valid;   // one condition: drawn, and exported to the tests
        {   // tests: what was drawn (paintedMessages)
            PaintedMessage pm;
            pm.box = r; pm.game = gameRect; pm.fontPx = QFontInfo(mf).pixelSize(); pm.lineH = lineH; pm.style = m.style;
            pm.more = arrow;   // (the arrow below)
            for (const Line& l : m.lines)
            {
                qreal lw = 0;
                for (const Run& run : l) { lw += mfm.horizontalAdvance(run.text); pm.text += run.text; }
                pm.lineW.push_back(lw);
                pm.text += QChar('\n');
            }
            paintedNow.push_back(pm);
        }
        if (arrow)   // waiting for A: the game's red arrow
        {
            qreal a = 5 * sy, cx = r.right() - 10 * sx, cy = r.bottom() - 9 * sy;
            QPainterPath tri;
            tri.moveTo(cx - a, cy - a * 0.6); tri.lineTo(cx + a, cy - a * 0.6); tri.lineTo(cx, cy + a * 0.6); tri.closeSubpath();
            p.fillPath(tri, QColor(232, 72, 56));
        }
    }

    {
        std::lock_guard<std::mutex> lk(paintedLock);
        painted = std::move(paintedNow);
    }
}

// The game's list (its choices, Yes / No) as the plain box, when no popup stands in for it
void TextUI::paintGameMenu(QPainter& p, int winW, int winH, int unit, const QFont& font)
{
    const qreal sx = winW / 256.0, sy = winH / 192.0;
    const QFontMetricsF fm(font);
    const Menu& m = state.menu;
    QRectF r = frameRect(m.box, winW, winH);
    paintBox(p, r);
    qreal rowH = std::min(16.0, m.box.h * 8.0 / m.rows) * sy;
    qreal y0 = m.box.y * 8 * sy + (m.box.h * 8 * sy - rowH * m.rows) / 2;
    bool numbers = m.rows <= 9;
    for (int i = 0; i < m.rows; i++)
    {
        int idx = m.top + i;
        QRectF row(m.box.x * 8 * sx, y0 + i * rowH, m.box.w * 8 * sx, rowH);
        if (row.bottom() > r.bottom()) break;   // cut off by the quantity windows
        rowRects.push_back(row);
        if (idx == m.cursor)
        {
            QPainterPath hl;
            hl.addRoundedRect(row.adjusted(-2 * sx, sy, 2 * sx, -sy), rowH * 0.25, rowH * 0.25);
            p.fillPath(hl, QColor(72, 136, 232, 60));
            QPainterPath tri;   // the game's cursor arrow
            qreal a = 3.2 * sy, cx = row.x() + 4 * sx, cy = row.center().y();
            tri.moveTo(cx - a * 0.6, cy - a); tri.lineTo(cx + a * 0.6, cy); tri.lineTo(cx - a * 0.6, cy + a); tri.closeSubpath();
            p.fillPath(tri, TextColor);
        }
        qreal base = row.y() + (rowH + fm.ascent() - fm.descent()) / 2;
        paintLine(p, {{m.items[idx], 0}}, QPointF(row.x() + 10 * sx, base));
        QString right = m.prices[idx] >= 0 ? QString::fromUtf8("\u20BD%1").arg(m.prices[idx]) : QString();
        if (!right.isEmpty())
        {
            qreal w = fm.horizontalAdvance(right);
            paintLine(p, {{right, 0}}, QPointF(row.right() - w - 4 * sx, base));
        }
        else if (numbers)   // the 1-9 key that picks this row
        {
            QFont small = pixelFont(std::max(1, unit * 2 / 3));
            p.setFont(small);
            p.setPen(QColor(150, 156, 170));
            p.drawText(row.adjusted(0, 0, -4 * sx, 0), Qt::AlignRight | Qt::AlignVCenter, QString::number(i + 1));
            p.setFont(font);
        }
    }
    auto arrow = [&](qreal cy, bool up) {   // more rows above / below
        qreal a = 3.5 * sy, cx = r.center().x();
        QPainterPath t;
        t.moveTo(cx - a, cy + (up ? a * 0.5 : -a * 0.5)); t.lineTo(cx + a, cy + (up ? a * 0.5 : -a * 0.5));
        t.lineTo(cx, cy + (up ? -a * 0.5 : a * 0.5)); t.closeSubpath();
        p.fillPath(t, QColor(232, 72, 56));
    };
    if (m.top > 0) arrow(r.top() + 4 * sy, true);
    if (m.top + m.rows < (int)m.items.size()) arrow(r.bottom() - 4 * sy, false);
}

std::vector<TextUI::PaintedMessage> TextUI::paintedMessages()
{
    std::lock_guard<std::mutex> lk(paintedLock);
    return painted;
}
