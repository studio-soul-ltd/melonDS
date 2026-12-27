/*
    Duotone: the Xtransceiver's layout and painting (GPL-3.0, same as melonDS; the page:
    MenuXtransceiver.h).
*/
#include "MenuXtransceiver.h"

#include <algorithm>

#include <QPainterPath>

namespace XtransceiverScreen
{
namespace
{
const QColor CallGreen(0x3f, 0xa8, 0x62);
}

QRectF MenuXtransceiver::listRect(const Canvas& c) const
{
    const Frame f = MakeFrame(c);
    const qreal rightW = f.body.width() * 0.38;
    return QRectF(f.body.left(), f.body.top(), f.body.width() - rightW - c.u(20), f.body.height());
}

QRectF MenuXtransceiver::cardRect(const Canvas& c) const
{
    const Frame f = MakeFrame(c);
    const qreal rightW = f.body.width() * 0.38;
    return QRectF(f.body.right() - rightW, f.body.top(), rightW, f.body.height());
}

std::vector<QRectF> MenuXtransceiver::buttons(const Canvas& c) const
{
    const Frame f = MakeFrame(c);
    std::vector<QRectF> B(3);
    if (part == 2)
    {
        const QRectF card = incomingRect(c);
        const qreal bw = card.width() * 0.5, bh = c.u(c.phone ? 60 : 56);
        B[0] = QRectF(card.center().x() - bw / 2, card.bottom() - c.u(28) - bh, bw, bh);
        return B;
    }
    const QRectF card = cardRect(c);
    const qreal bh = c.u(c.phone ? 52 : 48), gap = c.u(10), w = card.width() - c.u(32);
    B[0] = QRectF(card.left() + c.u(16), card.bottom() - c.u(16) - bh, w * 0.5 - gap / 2, bh);
    B[1] = QRectF(B[0].right() + gap, B[0].top(), w * 0.5 - gap / 2, bh);
    B[2] = f.close;
    return B;
}

QRectF MenuXtransceiver::incomingRect(const Canvas& c) const
{
    const qreal w = c.u(c.phone ? 560 : 520), h = c.u(c.phone ? 330 : 320);
    return QRectF(c.area.center().x() - w / 2, c.area.center().y() - h / 2, w, h);
}

void MenuXtransceiver::paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    const Theme& t = host.theme();
    const Frame f = MakeFrame(c);
    if (part == 2) { paintIncoming(p, c, host, keep); return; }
    const int n = int(contacts.size());
    const std::vector<QRectF> B = buttons(c);
    auto bsel = [&](int i) { return padShown && zone == 1 && button == i; };
    PaintFrame(p, c, t, f, "Xtransceiver", t.title, "calls", hint(), c.phone ? QString() : "↑↓ choose · A call · B close", bsel(2));
    const QRectF list = listRect(c);
    std::vector<QRectF> rows;
    const qreal gap = c.u(8), rh = std::min(c.u(c.phone ? 62 : 64), (list.height() - c.u(52) - 5 * gap) / 6);
    if (n == 0)
    {
        Card(p, c, QRectF(list.left(), list.top(), list.width(), rh * 1.6), t);
        Font(p, c, 15);
        Text(p, QRectF(list.left() + c.u(20), list.top(), list.width() - c.u(40), rh * 1.6), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
             "Nobody to call yet. People are added as you meet them in the story.", t.textDim);
    }
    for (int i = 0; i < n; i++)
    {
        const Who& w = who(contacts[i]);
        const QRectF r(list.left(), list.top() + i * (rh + gap), list.width(), rh);
        rows.push_back(r);
        const bool on = i == focus;
        MenuStyle::Tile(p, c, r, c.u(14), t, true, on);
        const QRectF face(r.left() + c.u(12), r.top() + rh * 0.12, rh * 0.76, rh * 0.76);
        drawFace(p, c, host, face, w, false);
        const qreal tx = face.right() + c.u(14);
        Font(p, c, 18);
        Text(p, QRectF(tx, r.top() + rh * 0.10, r.width() - tx + r.left(), rh * 0.45), Qt::AlignLeft | Qt::AlignVCenter, w.name, t.text);
        Font(p, c, 12);
        Text(p, QRectF(tx, r.top() + rh * 0.52, r.width() - tx + r.left(), rh * 0.36), Qt::AlignLeft | Qt::AlignVCenter, w.role, on ? t.text : t.textDim);
    }
    // the players' own chat: gone
    const QRectF dead(list.left(), list.bottom() - c.u(44), list.width(), c.u(44));
    Card(p, c, dead, t);
    Font(p, c, 12);
    Text(p, dead.adjusted(c.u(16), 0, -c.u(16), 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
         "Video chat with other players used DS wireless and Nintendo WFC: gone. Co-op's waves and battles take its place.", t.textDim);
    // the one chosen
    const QRectF card = cardRect(c);
    Card(p, c, card, t);
    if (n > 0)
    {
        const Who& w = who(contacts[std::clamp(focus, 0, n - 1)]);
        const QRectF pic(card.left() + c.u(16), card.top() + c.u(16), card.width() - c.u(32), B[0].top() - card.top() - c.u(16) - c.u(c.phone ? 92 : 100));
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath pp;
        pp.addRoundedRect(pic, c.u(14), c.u(14));
        p.fillPath(pp, t.surface);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.drawPath(pp);
        p.restore();
        const qreal side = std::min(pic.width(), pic.height()) * 0.82;
        drawFace(p, c, host, QRectF(pic.center().x() - side / 2, pic.center().y() - side / 2, side, side), w, true);
        Font(p, c, 22);
        Text(p, QRectF(pic.left(), pic.bottom() + c.u(8), pic.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, w.name, t.text);
        Font(p, c, 13);
        Text(p, QRectF(pic.left(), pic.bottom() + c.u(38), pic.width(), c.u(46)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, w.about, t.textDim);
    }
    Button(p, c, B[0], t, "Call", n > 0, bsel(0) || (!padShown && n > 0), false, 18, n > 0 ? CallGreen : QColor());
    Button(p, c, B[1], t, "The game's list", true, bsel(1), false, 14);
    if (keep) { lastCanvas = c; keptRows = rows; keptButtons = B; }
}

void MenuXtransceiver::paintIncoming(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    const Theme& t = host.theme();
    const QRectF card = incomingRect(c);
    const std::vector<QRectF> B = buttons(c);
    MenuStyle::Dim(p, c, 0.85);
    MenuStyle::Panel(p, c, card, t);
    Caption(p, c, QRectF(card.left() + c.u(28), card.top() + c.u(20), card.width() - c.u(56), c.u(18)), t, "XTRANSCEIVER");
    // the ring: three arcs that pulse (about twice a second)
    const QPointF ctr(card.center().x(), card.top() + card.height() * 0.36);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const int beat = (ticks / 20) % 3;
    for (int i = 0; i < 3; i++)
    {
        QColor ring = i <= beat ? t.you : t.frame;
        p.setPen(QPen(ring, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
        const qreal rr = c.u(26 + 14 * i);
        p.drawArc(QRectF(ctr.x() - rr, ctr.y() - rr, 2 * rr, 2 * rr), 45 * 16, 90 * 16);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(t.you);
    p.drawEllipse(ctr, c.u(9), c.u(9));
    p.restore();
    Font(p, c, 24);
    Text(p, QRectF(card.left(), card.top() + card.height() * 0.46, card.width(), c.u(36)), Qt::AlignCenter, "Incoming call", t.text);
    Font(p, c, 13);
    Text(p, QRectF(card.left() + c.u(28), card.top() + card.height() * 0.46 + c.u(38), card.width() - c.u(56), c.u(22)), Qt::AlignCenter,
         "Someone is calling your Xtransceiver.", t.textDim);
    Button(p, c, B[0], t, "Answer", true, true, false, 20, CallGreen);
    if (keep) { lastCanvas = c; keptRows.clear(); keptButtons = B; }
}

void MenuXtransceiver::drawFace(QPainter& p, const Canvas& c, MenuHost& host, const QRectF& box, const Who& w, bool big)
{
    // a portrait from assets/portraits (the lead's own pictures: only some people have one),
    // else a round badge with the first letter
    auto it = faces.find(w.portrait);
    if (it == faces.end())
        it = faces.emplace(w.portrait, QImage(QString::fromStdString(host.dataDir() + "/../assets/portraits/" + w.portrait + ".png"))).first;
    const QImage& img = it->second;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath round;
    if (big) round.addRoundedRect(box, c.u(12), c.u(12)); else round.addEllipse(box);
    if (!img.isNull())
    {
        // the top of the picture (head and shoulders), cropped square
        const int side = std::min(img.width(), img.height());
        const QRect src((img.width() - side) / 2, 0, side, side);
        p.setClipPath(round);
        p.fillPath(round, host.theme().surfaceBand);
        p.drawImage(box, img, src);
        p.setClipping(false);
    }
    else
    {
        p.fillPath(round, host.theme().surfaceBand);
        QFont f = p.font();
        SetGameFont(f, std::max(1, int(box.height() * 0.5)));
        p.setFont(f);
        Text(p, box, Qt::AlignCenter, QString(w.name).left(1), host.theme().youLight);
    }
    p.setPen(QPen(host.theme().frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(round);
    p.restore();
}
}  // namespace XtransceiverScreen
