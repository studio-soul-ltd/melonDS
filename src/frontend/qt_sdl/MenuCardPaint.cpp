/*
    Duotone: the Trainer Card's painting (GPL-3.0, same as melonDS; the page: MenuCardPage.h), and the button in a
    screen's accent colour that other pages have from it.
*/
#include "MenuCardPage.h"

#include <cmath>

#include <QDateTime>
#include <QPainterPath>

#include "PanelStyle.h"

using namespace PanelStyle;
using namespace MenuStyle;

namespace
{
QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t, a.blueF() + (b.blueF() - a.blueF()) * t);
}
}

// A button in a screen's accent colour (STYLE.md "Button": the colour tinted into the card, a
// lighter rim, a dark edge); `solid` = the primary (Save signature); focused = the selection rim
void MenuAccentButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, const QColor& colour,
                      bool solid, bool focused, bool centre, bool enabled)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (!enabled) p.setOpacity(p.opacity() * 0.4);
    const qreal rad = c.u(12);
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    QPainterPath edge;
    edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3), rad + c.u(3));
    p.fillPath(edge, t.edge);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor rim = colour, text = t.text;
    if (!colour.isValid()) { g.setColorAt(0, t.surfaceHigh); g.setColorAt(1, t.surfaceRaised); rim = t.frame.lighter(135); }
    else if (solid)
    {
        g.setColorAt(0, colour.lighter(108));
        g.setColorAt(1, Mix(colour, QColor(0, 0, 0), 0.25));
        rim = colour.lighter(130);
        text = colour.lightness() > 150 ? QColor(0x1a, 0x1c, 0x25) : t.onAccent;
    }
    else
    {
        g.setColorAt(0, Mix(t.surfaceHigh, colour, 0.40));
        g.setColorAt(1, Mix(t.surfaceRaised, colour, 0.20));
    }
    p.fillPath(path, g);
    if (focused) DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
    else { p.setPen(QPen(rim, std::max<qreal>(1, c.u(3)))); p.setBrush(Qt::NoBrush); p.drawPath(path); }
    Font(p, c, c.phone ? 19 : 17);
    Text(p, centre ? r : r.adjusted(c.u(18), 0, -c.u(10), 0), (centre ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter, label, text);
    p.restore();
}

namespace CardScreen
{
MenuCard::Layout MenuCard::layout(const Canvas& c) const
{
    Layout L;
    const qreal W = c.phone ? 1280 : 1024, x0 = c.phone ? 68 : 20;
    auto R = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(c.area.left() + x * c.k, c.area.top() + y * c.k, w * c.k, h * c.k); };
    const qreal pw = W - x0 - 20;
    const qreal E = c.extraH();   // (height past the 576 design: the card and the buttons' column get it, the strip stays on the bottom)
    L.panel = R(x0, c.phone ? 16 : 20, pw, (c.phone ? 544 : 536) + E);
    const qreal in = x0 + 20, top = c.phone ? 36 : 40;
    L.title = R(in, top, pw - 140, 34);
    const qreal cardW = c.phone ? 720 : 620;
    L.card = R(in, 92, cardW, 386 + E);
    const qreal sideX = in + cardW + 14, sideW = x0 + pw - 20 - sideX;
    L.side = R(sideX, 92, sideW, 386 + E);
    L.bx = L.side.left();
    L.bw = L.side.width();
    L.by = L.side.top();
    L.bh = c.u(c.phone ? 62 : 52);
    L.gap = c.u(c.phone ? 14 : 12);
    if (c.phone)
    {
        L.strip = R(in, 492 + E, pw - 40, 46);
        L.close = R(x0 + pw - 20 - 56, 26, 56, 56);
    }
    else
    {
        L.strip = R(in, 492 + E, 470, 46);
        L.hint = R(in + 478, 492 + E, pw - 40 - 478 - 150, 46);
        L.close = R(x0 + pw - 20 - 140, 492 + E, 140, 46);
    }
    return L;
}

std::vector<MenuCard::Btn> MenuCard::buttons() const
{
    const Theme t = host ? host->theme() : ForPlayer(false);
    const QColor acc = t.accent(AccentTrainer), amber(0xff, 0xc6, 0x6e);
    std::vector<Btn> bs;
    if (view == ViewFront)
    {
        bs.push_back({"flip", "Flip  ⟲", acc});
        bs.push_back({"badges", "Badges", amber});
        bs.push_back({"sign", "Signature", acc, false, false, data.editable});
    }
    else if (view == ViewBack)
    {
        bs.push_back({"flip", "Flip  ⟲", acc});
        bs.push_back({"sign", "✎ Edit signature", acc, false, false, data.editable});
        bs.push_back({"play", "▶ Play it back", QColor()});
    }
    else if (view == ViewSign)
    {
        Btn pen{"pen", "✎ Pen", QColor()};
        pen.toggle = true;
        Btn er{"eraser", "⌫ Eraser", QColor()};
        er.toggle = true;
        bs.push_back(pen);
        bs.push_back(er);
        bs.push_back({"undo", "↶ Undo", QColor(), false, true, !undoStack.empty()});
        bs.push_back({"clear", "Clear", MenuStyle::Danger, false, true});
        bs.push_back({"preview", "▶ Preview", QColor(), false, true});
        bs.push_back({"save", "Save signature", acc, true, true});
        bs.push_back({"cancel", "Cancel", QColor(), false, true});
    }
    return bs;
}

void MenuCard::paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    host = &h;
    const Theme& t = h.theme();
    const Layout L = layout(c);
    Hits hits;
    p.setRenderHint(QPainter::Antialiasing);
    Dim(p, c);
    Panel(p, c, L.panel, t);
    const QColor acc = t.accent(AccentTrainer);

    // the header: the player's name in the card's yellow, what this page is
    Font(p, c, 26);
    const QString title = view == ViewBadges ? QString("Badges") : view == ViewSign ? QString("Signature") : data.name;
    Text(p, L.title, Qt::AlignLeft | Qt::AlignVCenter, title, acc);
    const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(title);
    Font(p, c, 14);
    const QString sub = view == ViewBack ? "Trainer Card · back" : view == ViewBadges ? QString("Trainer Card · %1 of 8").arg(__builtin_popcount(data.badges & 0xFF))
                                                                           : QString("Trainer Card");
    Text(p, L.title.adjusted(tw + c.u(16), 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, sub, t.textDim);

    if (view == ViewFront) paintFront(p, c, t, L, hits);
    else if (view == ViewBack) paintBack(p, c, t, L, hits);
    else if (view == ViewBadges) paintBadges(p, c, t, L, hits);
    else paintSign(p, c, t, L, hits);

    // the buttons on the right
    if (view != ViewBadges)
    {
        const std::vector<Btn> bs = buttons();
        for (size_t i = 0; i < bs.size(); i++)
        {
            const QRectF r = L.button(int(i), view == ViewSign);
            hits.buttons.push_back({bs[i].key, r});
            const bool foc = padShown && focus == int(i);
            if (bs[i].toggle)
            {
                // the pen / eraser pair: a tab, white when chosen
                const bool on = (bs[i].key == "pen") == !eraser;
                QPainterPath path;
                path.addRoundedRect(r, c.u(10), c.u(10));
                p.fillPath(path, on ? QColor(0xf6, 0xf3, 0xee) : t.surfaceRaised);
                p.setPen(QPen(on ? acc : t.frame, std::max<qreal>(1, c.u(on ? 3 : 2))));
                p.setBrush(Qt::NoBrush);
                p.drawPath(path);
                if (foc) DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
                Font(p, c, 16);
                Text(p, r, Qt::AlignCenter, bs[i].label, on ? QColor(0x1a, 0x1c, 0x25) : t.textDim);
            }
            else MenuAccentButton(p, c, t, r, bs[i].label, bs[i].colour, bs[i].solid, foc, bs[i].centre, bs[i].enabled);
        }
    }

    // the bottom row: the message, the hints, Close / Back (a phone: the X at the top)
    const QString hint = view == ViewFront ? "A choose · L R flip · X badges · B back"
                         : view == ViewBack ? "◀ ▶ scroll · L R flip · B back"
                         : view == ViewBadges ? "D-pad choose · B back"
                                          : "D-pad pen · A down / up · Y eraser · X undo";
    Strip(p, c, L.strip, t, message.isEmpty() ? stripText() : message);
    if (!c.phone)
    {
        Font(p, c, 10);
        Text(p, L.hint, Qt::AlignRight | Qt::AlignVCenter | Qt::TextWordWrap, hint, t.textDim);
        MenuAccentButton(p, c, t, L.close, "Back", QColor(), false, false, true, true);
    }
    else
    {
        Flat(p, c, L.close, c.u(14), t);
        p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
        const QRectF x = L.close.adjusted(L.close.width() * 0.32, L.close.height() * 0.32, -L.close.width() * 0.32, -L.close.height() * 0.32);
        p.drawLine(x.topLeft(), x.bottomRight());
        p.drawLine(x.topRight(), x.bottomLeft());
    }
    hits.close = L.close;
    hits.panel = L.panel;
    if (keep) lastHits = hits;
    if (playStart) h.redraw();   // (the signature playing back)
}

void MenuCard::paintCardFrame(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r) const
{
    QPainterPath path;
    path.addRoundedRect(r, c.u(20), c.u(20));
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0, Mix(t.surfaceRaised, t.you, 0.22));
    g.setColorAt(1, Mix(t.surface, t.youDark, 0.12));
    p.fillPath(path, g);
    p.save();
    p.setClipPath(path);
    QLinearGradient top(r.topLeft(), r.topRight());
    top.setColorAt(0, t.youDark);
    top.setColorAt(0.5, t.you);
    top.setColorAt(1, t.youLight);
    p.fillRect(QRectF(r.left(), r.top(), r.width(), c.u(8)), top);
    p.restore();
    p.setPen(QPen(t.you, std::max<qreal>(1, c.u(3))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

void MenuCard::paintDiamond(QPainter& p, QPointF ctr, qreal s, const QColor& fill, const QColor& line, qreal lw) const
{
    QPolygonF dia({QPointF(ctr.x(), ctr.y() - s / 2), QPointF(ctr.x() + s / 2, ctr.y()), QPointF(ctr.x(), ctr.y() + s / 2), QPointF(ctr.x() - s / 2, ctr.y())});
    p.setBrush(fill.isValid() ? QBrush(fill) : Qt::NoBrush);
    p.setPen(line.isValid() ? QPen(line, lw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin) : Qt::NoPen);
    p.drawPolygon(dia);
}

// the player's picture framed for the card's box, exactly `size` device pixels, sharp (whole
// device pixels per DS pixel), cached per size and picture. Framed like the save card
// (SaveSelect::portrait, keep the two alike): the intro picture (128 x 256, the whole figure)
// head to hips: k = the whole number that makes ~56% of the figure fill the box's height, the
// crop starting just above the hair, centred on the head (the top fifth's pixels). The battle
// sprite (no intro art in the ROM) stands whole on the box's floor.
const QImage& MenuCard::bust(int g, QSize size)
{
    const QImage& src = art[g];
    if (src.isNull() || size.isEmpty()) { bustImg[g] = QImage(); bustFor[g] = QSize(); return bustImg[g]; }
    if (bustFor[g] == size && bustKey[g] == src.cacheKey()) return bustImg[g];
    bustFor[g] = size;
    bustKey[g] = src.cacheKey();
    QImage& out = bustImg[g];
    out = QImage(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(0);
    QPainter q(&out);
    q.setRenderHint(QPainter::SmoothPixmapTransform, false);
    if (artIntro[g])
    {
        // (a box too small for 2 device pixels per DS pixel (a 1x screen): the exact scale,
        // smoothed, so it stays a bust instead of the whole figure at 1:1)
        const qreal want = size.height() / (src.height() * 0.56);
        const qreal k = want >= 1.5 ? qreal(std::lround(want)) : want;
        if (want < 1.5) q.setRenderHint(QPainter::SmoothPixmapTransform, true);
        int hx0 = src.width(), hx1 = -1;
        for (int y = 0; y < src.height() / 5; y++)
        {
            const QRgb* row = (const QRgb*)src.constScanLine(y);
            for (int x = 0; x < src.width(); x++)
                if (qAlpha(row[x])) { hx0 = std::min(hx0, x); hx1 = std::max(hx1, x); }
        }
        const int head = hx1 >= 0 ? (hx0 + hx1 + 1) / 2 : src.width() / 2;
        const int top = std::max(2, int(size.height() / k / 24));   // DS pixels of room above the hair
        q.drawImage(QRectF(std::round(size.width() / 2 - head * k), std::round(top * k), src.width() * k, src.height() * k), src);
    }
    else
    {
        const qreal fit = std::min(size.width() * 0.92 / src.width(), size.height() * 0.95 / src.height());
        const qreal k = fit >= 1 ? std::floor(fit) : fit;
        const int w = int(src.width() * k), h = int(src.height() * k);
        q.drawImage(QRect((size.width() - w) / 2, size.height() - h - size.height() / 40, w, h), src);
    }
    return out;
}

void MenuCard::paintFront(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
{
    const QRectF r = L.card;
    hits.card = r;
    paintCardFrame(p, c, t, r);
    Font(p, c, 22);
    Text(p, QRectF(r.left() + c.u(28), r.top() + c.u(24), r.width() * 0.6, c.u(32)), Qt::AlignLeft | Qt::AlignVCenter, "TRAINER CARD", t.youLight);
    // the card's rank: stars (the game's own rank: Hall of Fame, the National Pokedex ...)
    {
        const QRectF sr(r.right() - c.u(28) - c.u(150), r.top() + c.u(26), c.u(150), c.u(28));
        QPainterPath sp;
        sp.addRoundedRect(sr, c.u(14), c.u(14));
        p.fillPath(sp, QColor(0, 0, 0, 70));
        Font(p, c, 18);
        QString stars;
        for (int i = 0; i < 5; i++) stars += i < data.rank ? QString("★") : QString("☆");
        Text(p, sr, Qt::AlignCenter, stars, QColor(0xff, 0xc6, 0x6e));
    }
    // the facts (label left, value right) and the picture
    const qreal ex = std::max<qreal>(0, r.height() - c.u(386));   // (a taller card: a taller picture, the rows spread)
    const QRectF pic(r.right() - c.u(28) - c.u(190), r.top() + c.u(70), c.u(190), c.u(236) + ex);
    const qreal lx = r.left() + c.u(28), vx = pic.left() - c.u(24);
    struct Row { const char* label; QString value; QColor colour; int size; };
    const Row rows[] = {
        {"NAME", data.name, t.text, 26},
        {"ID NO.", QString("%1").arg(data.id, 5, 10, QChar('0')), t.text, 20},
        {"POKÉDEX", QString::number(data.dex), t.text, 20},
        {"MONEY", QString("₽ %L1").arg(data.money), QColor(0xff, 0xc6, 0x6e), 20},
        {"PLAY TIME", Clock(data.hours, data.minutes), t.text, 20},
        {"STARTED", Date(data.started.y, data.started.m, data.started.d), t.text, 20}};
    qreal y = r.top() + c.u(74);
    for (const Row& row : rows)
    {
        const QRectF line(lx, y, vx - lx, c.u(36));
        Font(p, c, 12);
        Text(p, line, Qt::AlignLeft | Qt::AlignVCenter, row.label, t.textDim);
        Font(p, c, row.size);
        Text(p, line, Qt::AlignRight | Qt::AlignVCenter, row.value, row.colour);
        y += c.u(38) + ex / 6;
    }
    QPainterPath pp;
    pp.addRoundedRect(pic, c.u(16), c.u(16));
    p.fillPath(pp, QColor(0, 0, 0, 60));
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(pp);
    // the player: the save card's portrait (head to hips, SaveSelect::portrait), made once per
    // box size in device pixels (bust()); the battle sprite (a ROM without the intro art) stands
    // whole on the box's floor
    const qreal dv = PanelStyle::DeviceScale(p);
    const QImage& img = bust(data.rosa ? 1 : 0, QSize(int(pic.width() * dv), int(pic.height() * dv)));
    if (!img.isNull())
    {
        p.save();
        p.setClipPath(pp);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(QRectF(std::round(pic.left() * dv) / dv, std::round(pic.top() * dv) / dv, img.width() / dv, img.height() / dv), img);
        p.restore();
    }
    // the badges along the bottom
    const qreal by = r.bottom() - c.u(40);
    for (int i = 0; i < 8; i++)
    {
        const QPointF ctr(lx + c.u(14) + i * c.u(38), by);
        const bool on = data.badges >> i & 1;
        paintDiamond(p, ctr, c.u(26), on ? QColor(Badges[i].colour) : QColor(), on ? QColor(Badges[i].colour).lighter(125) : t.frame, std::max<qreal>(1, c.u(2)));
    }
    Font(p, c, 13);
    Text(p, QRectF(lx + c.u(14) + 8 * c.u(38), by - c.u(12), c.u(160), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter,
         QString("BADGES %1 / 8").arg(__builtin_popcount(data.badges & 0xFF)), t.textDim);
}

std::vector<MenuCard::BackRow> MenuCard::backRows() const
{
    std::vector<BackRow> rows;
    rows.push_back({"ID No.", QString("%1").arg(data.id, 5, 10, QChar('0'))});
    rows.push_back({"Time", Clock(data.hours, data.minutes)});
    rows.push_back({"Adventure started", Date(data.started.y, data.started.m, data.started.d)});
    rows.push_back({"Hall of Fame debut", data.hof.m ? QString("%1 %2").arg(Date(data.hof.y, data.hof.m, data.hof.d), Clock(data.hof.h, data.hof.mi)) : QString("—")});
    for (size_t i = 0; i < data.records.size() && i < std::size(Records); i++)
        if (Records[i].always || data.records[i]) rows.push_back({Records[i].label, QString("%L1").arg(data.records[i])});
    return rows;
}

void MenuCard::paintSignature(QPainter& p, const Canvas& c, const QRectF& box, const std::array<u8, SigW * SigH>& bits, qreal reveal) const
{
    QPainterPath path;
    path.addRoundedRect(box, c.u(14), c.u(14));
    p.fillPath(path, QColor(0xf5, 0xee, 0xe6));
    // the picture: a crisp 1-bit image scaled up (whole pixels where it fits)
    QImage img(SigW, SigH, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    const int cols = int(SigW * std::clamp<qreal>(reveal, 0, 1));
    for (int y = 0; y < SigH; y++)
        for (int x = 0; x < cols; x++)
            if (bits[y * SigW + x]) img.setPixel(x, y, qRgb(0x14, 0x16, 0x1c));
    const QRectF in = box.adjusted(c.u(8), c.u(8), -c.u(8), -c.u(8));
    p.save();
    p.setClipPath(path);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(in, img);
    p.restore();
}

QRectF MenuCard::sigBoxIn(const QRectF& area) const
{
    // 3 : 1 (192 x 64), as wide as fits
    qreal w = area.width(), h = (w - 0) / 3;
    if (h > area.height()) { h = area.height(); w = h * 3; }
    return QRectF(area.center().x() - w / 2, area.top(), w, h);
}

qreal MenuCard::playback() const
{
    if (!playStart) return 1;
    const qint64 ms = QDateTime::currentMSecsSinceEpoch() - playStart;
    if (ms > 1600) { playStart = 0; return 1; }
    return ms / 1600.0;
}

void MenuCard::paintBack(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
{
    const QRectF r = L.card;
    hits.card = QRectF();
    paintCardFrame(p, c, t, r);
    const std::vector<BackRow> rows = backRows();
    const qreal rh = c.u(36), lx = r.left() + c.u(28), rx = r.right() - c.u(36);
    const QRectF list(r.left(), r.top() + c.u(16), r.width(), rh * visibleRows());
    backScroll.layout(rh, visibleRows(), int(rows.size()));
    backScroll.step();
    keptBackList = list;
    keptBackBar = QRectF();
    p.save();
    p.setClipRect(list.adjusted(0, 0, 0, c.u(2)));
    for (int i = 0; i < backScroll.drawCount() && backScroll.top() + i < int(rows.size()); i++)
    {
        const BackRow& row = rows[backScroll.top() + i];
        const QRectF line = QRectF(lx, list.top() + i * rh, rx - lx, rh).translated(0, -backScroll.offsetPx());
        Font(p, c, 16);
        Text(p, line, Qt::AlignLeft | Qt::AlignVCenter, row.label, t.text);
        Font(p, c, 18);
        Text(p, line, Qt::AlignRight | Qt::AlignVCenter, row.value, t.text);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.drawLine(QPointF(lx, line.bottom()), QPointF(rx, line.bottom()));
    }
    p.restore();
    // the scroll bar
    if (maxScroll() > 0)
    {
        const QRectF track(r.right() - c.u(22), list.top(), c.u(6), list.height());
        QPainterPath tp;
        tp.addRoundedRect(track, c.u(3), c.u(3));
        p.fillPath(tp, QColor(0, 0, 0, 80));
        keptBackBar = track.adjusted(-c.u(10), 0, c.u(10), 0);   // (grab it: wider than it's drawn)
        QPainterPath thumb;
        thumb.addRoundedRect(backScroll.thumb(track, c.u(12)), c.u(3), c.u(3));
        p.fillPath(thumb, t.textDim);
    }
    Font(p, c, 12);
    const QRectF sigLabel(lx, list.bottom() + c.u(10), c.u(200), c.u(18));
    Text(p, sigLabel, Qt::AlignLeft | Qt::AlignVCenter, "SIGNATURE", t.textDim);
    const QRectF box = sigBoxIn(QRectF(lx, sigLabel.bottom() + c.u(6), r.right() - c.u(28) - lx, r.bottom() - c.u(16) - sigLabel.bottom() - c.u(6)));
    hits.sig = box;
    paintSignature(p, c, box, data.sig, playback());
    hits.card = QRectF(r.left(), r.top(), r.width(), list.height() + c.u(16));   // (a tap on the rows flips)
}

void MenuCard::paintBadges(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
{
    const QRectF area = L.card;
    const qreal gap = c.u(12), tw = (area.width() - 3 * gap) / 4, th = (area.height() - gap) / 2;
    for (int i = 0; i < 8; i++)
    {
        const QRectF r(area.left() + (i % 4) * (tw + gap), area.top() + (i / 4) * (th + gap), tw, th);
        hits.badges.push_back(r);
        const bool on = data.badges >> i & 1, sel = badgeSel == i;
        Tile(p, c, r, c.u(14), t, true, sel);
        const QColor col(Badges[i].colour);
        paintDiamond(p, QPointF(r.center().x(), r.top() + th * 0.40), std::min(tw, th) * 0.42, on ? col : QColor(0, 0, 0, 60),
                     on ? col.lighter(130) : t.frame, std::max<qreal>(1, c.u(3)));
        if (on)
        {
            // a shine on the earned badge
            p.setPen(QPen(QColor(255, 255, 255, 150), std::max<qreal>(1, c.u(2)), Qt::SolidLine, Qt::RoundCap));
            const QPointF ctr(r.center().x(), r.top() + th * 0.40);
            const qreal s = std::min(tw, th) * 0.42;
            p.drawLine(QPointF(ctr.x() - s * 0.18, ctr.y() - s * 0.20), QPointF(ctr.x() + s * 0.02, ctr.y() - s * 0.32));
        }
        Font(p, c, 15);
        Text(p, QRectF(r.left(), r.top() + th * 0.66, r.width(), c.u(22)), Qt::AlignCenter, on ? QString(Badges[i].leader) : QString("?????"), on ? t.text : t.textDim);
        Font(p, c, 11);
        Text(p, QRectF(r.left(), r.top() + th * 0.66 + c.u(22), r.width(), c.u(18)), Qt::AlignCenter, data.capOff ? QString("No cap") : QString("Cap %1").arg(CapText(badgeCap(i))), t.textDim);
    }
    // the chosen badge's details
    const QRectF d = L.side;
    QPainterPath dp;
    dp.addRoundedRect(d, c.u(18), c.u(18));
    p.fillPath(dp, t.surfaceBand);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(dp);
    const int i = badgeSel;
    const bool on = data.badges >> i & 1;
    const qreal x = d.left() + c.u(22), w = d.width() - c.u(44);
    Font(p, c, 22);
    Text(p, QRectF(x, d.top() + c.u(20), w, c.u(32)), Qt::AlignLeft | Qt::AlignVCenter, Badges[i].name, on ? t.accent(AccentTrainer) : t.textDim);
    Font(p, c, 14);
    Text(p, QRectF(x, d.top() + c.u(56), w, c.u(22)), Qt::AlignLeft | Qt::AlignVCenter,
         on ? QString("%1 · %2").arg(Badges[i].leader, Badges[i].gym) : QString(Badges[i].gym), t.text);
    auto fact = [&](qreal y, const QString& k, const QString& v, const QColor& col) {
        Font(p, c, 12);
        Text(p, QRectF(x, y, w, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, k, t.textDim);
        Font(p, c, 17);
        Text(p, QRectF(x, y, w, c.u(26)), Qt::AlignRight | Qt::AlignVCenter, v, col);
    };
    const Ymd& dt = data.badgeDate[i];
    fact(d.top() + c.u(96), "EARNED", on ? Date(dt.y, dt.m, dt.d) : QString("Not yet"), t.text);
    fact(d.top() + c.u(130), "LEVEL CAP WITH IT", CapText(badgeCap(i)), QColor(0xff, 0xc6, 0x6e));
    fact(d.top() + c.u(164), "LEVEL CAP NOW", CapText(capNow()), QColor(0xff, 0xc6, 0x6e));
    Font(p, c, 13);
    const QString obey = Badges[i].obey ? QString("Traded Pokémon up to Lv. %1 will obey you.").arg(Badges[i].obey)
                                        : QString("All traded Pokémon, regardless of level, will obey you.");
    Text(p, QRectF(x, d.top() + c.u(206), w, c.u(60)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, obey, t.textDim);
    Text(p, QRectF(x, d.bottom() - c.u(80), w, c.u(64)), Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap,
         capLine(), t.textDim);
}

void MenuCard::paintSign(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
{
    const QRectF area = L.card;
    const QRectF box = sigBoxIn(QRectF(area.left(), area.top(), area.width(), area.height() - c.u(40)));
    hits.sig = box;
    paintSignature(p, c, box, edit, playback());
    QPainterPath bp;
    bp.addRoundedRect(box, c.u(14), c.u(14));
    p.setPen(QPen(t.you, std::max<qreal>(1, c.u(3))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(bp);
    // the controller's pen
    if (padShown || penDown)
    {
        const QRectF in = box.adjusted(c.u(8), c.u(8), -c.u(8), -c.u(8));
        const QPointF at(in.left() + (pen.x() + 0.5) * in.width() / SigW, in.top() + (pen.y() + 0.5) * in.height() / SigH);
        p.setPen(QPen(penDown ? t.you : t.textDim, std::max<qreal>(1, c.u(2))));
        p.drawEllipse(at, c.u(eraser ? 10 : 6), c.u(eraser ? 10 : 6));
    }
    Font(p, c, 11);
    Text(p, QRectF(box.left() + c.u(6), box.bottom() + c.u(6), box.width(), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
         "192 × 64, one bit a pixel, as the game keeps it", t.textDim);
}

QString MenuCard::stripText() const
{
    if (view == ViewFront) return "Your Trainer Card. Tap it to flip it over.";
    if (view == ViewBack) return data.editable ? "The back of your card." : "The back of your card. It can't be changed here.";
    if (view == ViewBadges)
    {
        const BadgeInfo& b = Badges[badgeSel];
        return data.badges >> badgeSel & 1 ? QString("%1, from %2.").arg(b.name, b.leader) : QString("The %1 isn't yours yet.").arg(b.name);
    }
    return "Draw with the mouse or a finger. The game's card shows it on the back.";
}
}  // namespace CardScreen
