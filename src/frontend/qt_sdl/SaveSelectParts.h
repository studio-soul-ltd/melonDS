#ifndef SAVESELECTPARTS_H
#define SAVESELECTPARTS_H
// Duotone: what the save screen (SaveSelect.cpp) and its painting (SaveSelectPaint.cpp) share: the
// volume + hide box and the words for a save's times. Only those two include it.

#include <algorithm>
#include <cmath>
#include <functional>
#include <QColor>
#include <QDateTime>
#include <QElapsedTimer>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <QWidget>

#include "SaveSelect.h"

namespace SaveSelectParts
{
// The volume + hide box (the lead, 2026-12-02: "add a sound slider / mute in the menu, it's way
// too loud", then "put the slider in the same box as Hide, to the left ... in line with the other
// UI"): one rounded box just above the picked save's big box, its right edge on the big box's,
// [speaker | slider | level] on the left and Hide / Show on the right (the hide button of
// 2026-11-25: "a button that turns off the menus so you can appreciate Kyurem"; only with Kyurem
// behind: without him there's nothing to look at, and the box is the volume alone). A child widget
// over the save screen, so it stays while the cards are hidden (Show + volume: it's how you'd
// silence the music); faint then (40 %), full while touched. The speaker mutes / unmutes, the
// slider (tap or drag) sets the master volume, the Settings page's (Duotone.MasterVolume): the
// title music follows at once, the game later. The widget is `pad` bigger than the box all round
// so a fingertip finds it. Drawn by VolumePaint (SaveSelectPaint.cpp).
class VolumeControl : public QWidget
{
public:
    VolumeControl(QWidget* parent, std::function<int()> get, std::function<void(int, bool)> set, std::function<void()> mute,
                  std::function<void()> hideTap, std::function<bool()> hidden)
        : QWidget(parent), get(std::move(get)), set(std::move(set)), mute(std::move(mute)), hideTap(std::move(hideTap)),
          hidden(std::move(hidden))
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setCursor(Qt::PointingHandCursor);
    }
    qreal scale = 1, pad = 0, hideW = 0;   // canvas unit, touch margin, the Hide part's width (0: none), pixels
    QColor accent = QColor(80, 140, 230);  // the big box's outline colour (blue / pink by the save)
    QElapsedTimer flash;                   // a key / button changed the volume: outlined for a moment
    bool withHide() const { return hideW > 0; }
    bool menusHidden() const { return hidden && hidden(); }
    bool pressed() const { return iconDown || dragging || hideDown; }
    QRectF box() const { return QRectF(rect()).adjusted(pad, pad, -pad, -pad); }
    QRectF hidePart() const { const QRectF b = box(); return QRectF(b.right() - hideW, b.top(), hideW, b.height()); }
    QRectF icon() const { const QRectF b = box(); return QRectF(b.left() + 3 * scale, b.top(), b.height() * 1.1, b.height()); }
    QRectF track() const
    {
        const QRectF b = box();
        const qreal l = icon().right() + 5 * scale, r = b.right() - hideW - 36 * scale;   // (6 + level 24 + 6)
        return QRectF(l, b.center().y() - 1.5 * scale, std::max<qreal>(10, r - l), 3 * scale);
    }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* e) override
    {
        const qreal x = e->position().x();
        hideDown = withHide() && x >= hidePart().left();
        iconDown = !hideDown && x < icon().right() + 2 * scale;
        dragging = !hideDown && !iconDown;
        if (dragging) set(fromX(x), false);
        update();
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (dragging) set(fromX(e->position().x()), false);
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent* e) override
    {
        const QPointF pt = e->position();
        const bool inside = rect().contains(pt.toPoint());
        if (hideDown && inside && pt.x() >= hidePart().left()) hideTap();
        else if (iconDown && inside && pt.x() < icon().right() + 2 * scale) mute();
        else if (dragging) set(pt.x() < 0 && pt.y() < 0 ? get() : fromX(pt.x()), true);   // (both below 0: the touch was taken away)
        iconDown = dragging = hideDown = false;
        update();
        e->accept();
    }

private:
    int fromX(qreal x) const
    {
        const QRectF t = track();
        return std::clamp(int(std::lround((x - t.left()) / t.width() * 100)), 0, 100);
    }
    std::function<int()> get;
    std::function<void(int, bool)> set;
    std::function<void()> mute, hideTap;
    std::function<bool()> hidden;
    bool iconDown = false, dragging = false, hideDown = false;
};

void VolumePaint(QPainter& p, const VolumeControl& v, int level);   // SaveSelectPaint.cpp

inline QString PlayTime(const SaveInfo& i) { return QString("%1:%2").arg(i.hours).arg(i.minutes, 2, 10, QChar('0')); }

inline QString SavedWhen(const QDateTime& t)
{
    if (!t.isValid()) return "-";
    const QDate today = QDate::currentDate();
    const QString time = t.time().toString("HH:mm");
    if (t.date() == today) return "Today, " + time;
    if (t.date() == today.addDays(-1)) return "Yesterday, " + time;
    return QLocale(QLocale::English).toString(t.date(), "d MMM yyyy") + ", " + time;
}
}

#endif
