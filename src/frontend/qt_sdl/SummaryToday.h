/*
    Duotone: what the files share that paint the summary, the party's plates and the box's marks as they are
    today (GPL-3.0, same as melonDS): the stats' and natures' names, the 1024 x 576 canvas, the letters, the
    types' marks. Those files' alone, but for the names: SummaryView.cpp says them too. AffixScreens.h has the
    screens.
*/
#ifndef SUMMARYTODAY_H
#define SUMMARYTODAY_H

#include <QColor>
#include <QFontMetricsF>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QString>
#include <algorithm>
#include <cmath>
#include <vector>

#include "PanelStyle.h"

namespace SummaryToday
{
using namespace PanelStyle;

inline const char* const Natures[25] = {"Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish",
                           "Lax", "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest", "Mild", "Quiet",
                           "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky"};
// the stats in the order shown (the game keeps HP, Atk, Def, Spe, SpA, SpD)
inline constexpr int ShowOrder[6] = {0, 1, 2, 4, 5, 3};
inline const char* const StatShort[6] = {"HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def"};
// the battle panel's type colours (TextUIStarter.cpp MonTypeColors), the game's type order (17 = Fairy)
inline const QColor TypeColors[18] = {
    QColor(0x9F, 0xA1, 0x9F), QColor(0xFF, 0x80, 0x00), QColor(0x81, 0xB9, 0xEF),
    QColor(0x91, 0x41, 0xCB), QColor(0x91, 0x51, 0x21), QColor(0xAF, 0xA9, 0x81),
    QColor(0x91, 0xA1, 0x19), QColor(0x70, 0x41, 0x70), QColor(0x60, 0xA1, 0xB8),
    QColor(0xE6, 0x28, 0x29), QColor(0x29, 0x80, 0xEF), QColor(0x3F, 0xA1, 0x29),
    QColor(0xFA, 0xC0, 0x00), QColor(0xEF, 0x41, 0x79), QColor(0x3D, 0xCE, 0xF3),
    QColor(0x50, 0x60, 0xE1), QColor(0x62, 0x4D, 0x4E), QColor(0xEF, 0x70, 0xEF)};

inline QString Capital(QString words)
{
    if (!words.isEmpty()) words[0] = words[0].toUpper();
    return words;
}

// the M line's target kinds in words (the battle panel's allowTargets kinds)
inline QString TargetWords(const QString& t)
{
    if (t == "self") return "the user";
    if (t == "adjacent") return "one next to it";
    if (t == "adjacent_foe") return "one foe";
    if (t == "all_adjacent_foes") return "both foes";
    if (t == "all_adjacent") return "all next to it";
    if (t == "ally") return "its ally";
    if (t == "self_or_ally") return "itself or its ally";
    if (t == "random_foe") return "a random foe";
    if (t == "foe_side") return "the foes' side";
    if (t == "user_side") return "its own side";
    if (t == "user_party") return "its party";
    if (t == "field" || t == "everyone") return "the whole field";
    if (t == "counter") return "the last attacker";
    return t;
}

// --- drawing --------------------------------------------------------------------------------
// The mockup's 1024 x 576 canvas scaled to fit the window, centred.
struct Canvas
{
    QPointF o; qreal s = 1;
    QRectF r(qreal x, qreal y, qreal w, qreal h) const { return QRectF(o.x() + x * s, o.y() + y * s, w * s, h * s); }
};
inline Canvas Fit(qreal w, qreal h)
{
    Canvas c;
    c.s = std::min(w / 1024.0, h / 576.0);
    c.o = QPointF((w - 1024 * c.s) / 2, (h - 576 * c.s) / 2);
    return c;
}

// (DeviceScale / DeviceGameFont: PanelStyle.h)
inline QFont DeviceFont(const QPainter& p, qreal px, qreal d) { return DeviceGameFont(p, px, d); }

// While the summary's content paints: where its text's ink lands (the painter's world coordinates;
// AffixScreens inkDrawn, in window units the control port's text_rects), so the type name's label
// can be put where it covers none (paintTypeTip). Null otherwise, also while the overlays are drawn over it
// (paintSummaryOverlays: the label's own word and the credits are no summary text).
inline std::vector<QRectF>* InkOut = nullptr;
inline void NoteInk(const QPainter& p, const QFont& f, const QRectF& rd, int flags, const QString& t, qreal d)
{
    if (!InkOut || t.isEmpty()) return;
    const QRectF b = QFontMetricsF(f).boundingRect(rd, flags, t);   // (device pixels, as drawn)
    InkOut->push_back(p.transform().mapRect(QRectF(b.x() / d, b.y() / d, b.width() / d, b.height() / d)));
}

// the pixel font at `px` canvas units with a faint shadow; drawn in device pixels
inline void Text(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, qreal scale, const QColor& c, bool elide = true)
{
    const qreal d = DeviceScale(p);
    const QFont f = DeviceFont(p, px * scale, d);
    const QRectF rd(r.x() * d, r.y() * d, r.width() * d, r.height() * d);
    QString t = elide && !(flags & Qt::TextWordWrap) ? QFontMetrics(f).elidedText(s, Qt::ElideRight, int(rd.width())) : s;
    const qreal sh = std::round(std::max<qreal>(1, scale * 0.8) * d);
    NoteInk(p, f, rd, flags, t, d);
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(f);
    p.setPen(QColor(0, 0, 0, 150));
    p.drawText(rd.translated(sh, sh), flags, t);
    p.setPen(c);
    p.drawText(rd, flags, t);
    p.restore();
}
// a small label (no shadow) at `px` painter units, in device pixels; and its width
inline void Label(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, const QColor& c)
{
    const qreal d = DeviceScale(p);
    NoteInk(p, DeviceFont(p, px, d), QRectF(r.x() * d, r.y() * d, r.width() * d, r.height() * d), flags, s, d);
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(DeviceFont(p, px, d));
    p.setPen(c);
    p.drawText(QRectF(r.x() * d, r.y() * d, r.width() * d, r.height() * d), flags, s);
    p.restore();
}
inline qreal LabelWidth(const QPainter& p, const QString& s, qreal px)
{
    const qreal d = DeviceScale(p);
    return QFontMetricsF(DeviceFont(p, px, d)).horizontalAdvance(s) / d;
}
// the height `s` takes wrapped into `w` at `px` (painter units)
inline qreal WrappedHeight(QPainter& p, const QString& s, qreal w, qreal px, qreal scale)
{
    const qreal d = DeviceScale(p);
    const QFont f = DeviceFont(p, px * scale, d);
    return QFontMetricsF(f).boundingRect(QRectF(0, 0, w * d, 100000), Qt::TextWordWrap, s).height() / d;
}
inline void Pixels(QPainter& p, const QRectF& dst, const QImage& img, const QRect& src)
{
    if (img.isNull()) return;
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(dst, img, src);
    p.restore();
}
// A type icon (the game's 32 x 16 pictures, <ROM dir>/type_icons/type_N.png) pixel-sharp: the
// largest whole number of device pixels per icon pixel that fits `box` (at least 1), left-aligned and
// centred down `box`, its corner on a whole device pixel (the painter's origin is on one: paint()).
// Returns where it went (painter units; empty = no picture). (2026-12-03: the icons had been
// stretched into 64 x 24, 2 : 1.5, at a fractional scale.)
inline QRectF TypeIconSharp(QPainter& p, const QRectF& box, const QImage& img)
{
    if (img.isNull()) return QRectF();
    const qreal d = DeviceScale(p);
    const int k = std::max(1, int(std::floor(std::min(box.width() * d / img.width(), box.height() * d / img.height()) + 0.02)));
    const qreal w = qreal(img.width() * k) / d, h = qreal(img.height() * k) / d;
    const QRectF r(std::round(box.left() * d) / d, std::round((box.center().y() - h / 2) * d) / d, w, h);
    Pixels(p, r, img, img.rect());
    return r;
}
// A type on the summary (2026-12-03, the lead): our own badge (PanelStyle::TypeBadge, the battle
// screen's move pills' ringed symbol: a white symbol in a circle of the type's colour), `d` across,
// its left edge at `left`, centred on `cy`, its middle on a whole device pixel; where the battle
// screen would show the game's icon (IRON_TYPE_SYMBOLS=0) or the type has no symbol of ours (past
// 17), the game's icon pixel-sharp in a 2d x d box instead. Returns where it went (painter units;
// a badge's rect is square: the tap area and the name's ring follow its shape).
inline QRectF TypeMark(QPainter& p, qreal left, qreal cy, qreal d, int type, const QImage& icon)
{
    if (!HasTypeSymbol(type)) return TypeIconSharp(p, QRectF(left, cy - d / 2, 2 * d, d), icon);
    const qreal dv = DeviceScale(p);
    const QPointF c(std::round((left + d / 2) * dv) / dv, std::round(cy * dv) / dv);
    TypeBadge(p, c, d / 2, type);
    return QRectF(c.x() - d / 2, c.y() - d / 2, d, d);
}
// how far apart two type marks sit on a row (a badge `d` across, else the game's 2d-wide icon)
inline qreal TypeMarkStep(int type, qreal d, qreal gap)
{
    return (HasTypeSymbol(type) ? d : 2 * d) + gap;
}
inline void Rounded(QPainter& p, const QRectF& r, qreal rad, const QBrush& fill, const QColor& line = QColor(), qreal lw = 0)
{
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    p.fillPath(path, fill);
    if (line.isValid() && lw > 0)
    {
        p.setPen(QPen(line, lw));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}
}

#endif
