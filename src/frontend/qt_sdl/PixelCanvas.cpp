#include "PixelCanvas.h"

#include <algorithm>
#include <cmath>

#include <QImage>

#include "MenuPictures.h"
#include "TextAudit.h"

PixelCanvas::PixelCanvas(const QRectF& room, qreal density, int low)
    : density(std::max<qreal>(0.1, density))
{
    const QSizeF px = room.size() * this->density;
    const auto fit = [&](int rows) { return std::max<qreal>(0.1, std::min(px.width() / Wide, px.height() / rows)); };
    const bool lower = fit(low) > fit(High) * (1 + LowGain);
    if (!lower) low = High;
    const qreal s = fit(low), over = lower ? 0 : SharpRoom;
    // (a hair under a whole number, 1079.9 from a density like 2.625, is that whole number)
    const int whole = int(s + 0.001);
    const bool sharp = whole >= 1 && s <= whole * (1 + over);
    drawn = sharp ? whole : int(std::ceil(s));
    pixel = sharp ? whole : s;
    const int rows = int(px.height() / pixel + 0.001);
    grid = QSize(int(px.width() / pixel + 0.001), lower ? rows / LowStep * LowStep : rows).expandedTo(QSize(Wide, low));
    const QSizeF rest = px - QSizeF(grid) * pixel;
    origin = QPoint(qRound(room.x() * this->density + rest.width() / 2), qRound(room.y() * this->density + rest.height() / 2));
}

QRectF PixelCanvas::toWindow(const QRect& r) const
{
    return QRectF((QPointF(origin) + QPointF(r.topLeft()) * pixel) / density, QSizeF(r.size()) * pixel / density);
}

void PixelCanvas::paint(QPainter& p, const QRect& piece, const PictureKey& key, const std::function<void(QPainter&)>& draw, QPointF shift) const
{
    // where it goes: whole screen pixels at every edge
    const QPointF from = QPointF(origin) + QPointF(piece.topLeft()) * pixel;
    const QPoint a = from.toPoint(), b = (from + QPointF(piece.width(), piece.height()) * pixel).toPoint();
    const QSize shown(b.x() - a.x(), b.y() - a.y());
    if (piece.isEmpty() || shown.isEmpty()) return;
    const QRectF at(QPointF(a + (shift * density).toPoint()) / density, QSizeF(shown) / density);

    if (TextAudit::Listening())   // (a kept picture wouldn't say what is written in it)
    {
        p.save();
        p.translate(at.topLeft());
        p.scale(pixel / density, pixel / density);
        p.translate(-piece.topLeft());
        p.setClipRect(piece, Qt::IntersectClip);   // (as the picture's edge cuts it)
        draw(p);
        p.restore();
        return;
    }

    auto picture = [&](QPainter& into) {
        QImage img(piece.size() * drawn, QImage::Format_ARGB32_Premultiplied);
        img.fill(0);
        {
            QPainter g(&img);
            g.scale(drawn, drawn);
            g.translate(-piece.topLeft());
            draw(g);
        }
        if (img.size() != shown) img = img.scaled(shown, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        into.save();
        into.setRenderHint(QPainter::SmoothPixmapTransform, false);   // (now one picture pixel is one screen pixel)
        into.drawImage(QRectF(QPointF(), at.size()), img);
        into.restore();
    };
    PictureKey all = key;
    all << drawn << piece.x() << piece.y() << piece.width() << piece.height();
    // (a little inside: a corner at 99.9999 of a pixel must not take a row more)
    const qreal hair = 0.01 / density;
    p.save();
    p.translate(at.topLeft());   // (the painter moves, not the drawing: a piece sliding in keeps its picture)
    MenuPictures::Draw(p, QRectF(QPointF(), at.size()).adjusted(hair, hair, -hair, -hair), all.numbers, picture, MenuPictures::Keep::AtOnce);
    p.restore();
}
