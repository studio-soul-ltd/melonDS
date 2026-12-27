/*
    Duotone: where a page that scrolls freely is (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md, "It
    scrolls". A list of rows has MenuScroll, which always comes to rest on a whole row; this one stays where the
    finger, the stick or the page itself put it. The sign beside it is UiScroll's.

    Places are the page's grid pixels, a finger's are the window's. The paint says how long the page is (layout) and
    asks where it is (at). Not for two threads at once: the screen's own lock keeps them apart.
*/
#ifndef PAGESCROLL_H
#define PAGESCROLL_H

#include <algorithm>
#include <cmath>
#include <utility>

#include <QJsonObject>
#include <QPointF>
#include <QtGlobal>

class PageScroll
{
public:
    void put(qreal at) { reset(); now = std::max<qreal>(0, at); }   // it comes up there (the next layout knows how long it is)
    void reset() { *this = PageScroll(); }   // the page comes up, or another one of its tabs: its top

    // The window's own paint. unit: window units a grid pixel
    void layout(qreal unit, int all, int shown)
    {
        grid = std::max<qreal>(unit, 1e-3);
        most = std::max(0, all - shown);
        now = std::min(now, most);
        if (goal >= 0) goal = std::min(goal, most);
    }
    bool scrolls() const { return most > 0; }
    qreal at() const { return now; }
    qreal end() const { return most; }

    // Goes there by itself. A far place is no fault: the end
    void go(qreal to) { if (!held) { speed = 0; goal = std::clamp<qreal>(to, 0, Far); } }
    void wheel(int steps) { go((goal >= 0 ? std::min(goal, most) : now) + steps * Notch); }
    // The stick that doesn't walk, every frame (Menu::scrollStick): true = it moved
    bool stick(float y, qint64 ms)
    {
        const qreal went = y * StickSpeed * std::clamp<qint64>(ms - stickMs, 0, 100) / 1000, to = std::clamp(now + went, 0.0, most);
        stickMs = ms;
        if (y == 0 || held) return false;
        speed = 0;
        goal = -1;
        return std::exchange(now, to) != to;
    }

    // A finger. press: it stops where it is. drag, lift: true = it scrolls, so it is no tap
    void press(QPointF p, qint64 ms)
    {
        stopped = speed != 0;
        speed = 0;
        goal = -1;
        held = scrolls();
        moved = sideways = false;
        from = p;
        start = now;
        last = {p.y(), ms};
        before = last;
    }
    bool drag(QPointF p, qint64 ms)
    {
        if (!held || sideways) return false;
        const QPointF by = p - from;
        if (!moved && std::max(std::abs(by.x()), std::abs(by.y())) < Slop * grid) return false;
        if (!moved && std::abs(by.x()) > std::abs(by.y())) { sideways = true; return false; }   // (a swipe is the page's)
        moved = true;
        now = std::clamp(start - by.y() / grid, 0.0, most);
        if (ms - last.ms >= SampleMs) { before = last; last = {p.y(), ms}; }
        return true;
    }
    bool lift(QPointF p, qint64 ms)
    {
        const bool was = drag(p, ms) || (held && stopped);
        // (a finger that rested before it let go throws nothing)
        if (moved && ms - last.ms < RestMs && last.ms > before.ms) speed = std::clamp(-(last.y - before.y) / grid * 1000 / qreal(last.ms - before.ms), -MaxSpeed, MaxSpeed);
        letGo();
        return was;
    }
    void letGo() { held = moved = stopped = false; }   // it was taken away, or does something else now

    // As time goes on, before each paint
    void step(qint64 ms)
    {
        const qreal dt = std::clamp<qint64>(ms - stepMs, 0, 100) / 1000.0;
        stepMs = ms;
        if (goal >= 0)
        {
            const qreal to = std::min(goal, most);
            now += (to - now) * (1 - std::exp(-14 * dt));
            if (std::abs(to - now) < 0.5) { now = to; goal = -1; }
        }
        else if (speed != 0)
        {
            const qreal fades = std::exp(-2.6 * dt);   // (as MenuScroll)
            now = std::clamp(now + speed * (1 - fades) / 2.6, 0.0, most);
            speed *= fades;
            if (now <= 0 || now >= most || std::abs(speed) < 20) speed = 0;
        }
    }
    bool moving() const { return goal >= 0 || speed != 0; }
    bool dragging() const { return moved; }

    QJsonObject json() const { return {{"at", now}, {"most", most}, {"moving", moving()}}; }   // for a test

private:
    static constexpr qreal Slop = 14, Notch = 120, StickSpeed = 1400, MaxSpeed = 6000, Far = 1e6;   // grid pixels (a second)
    static constexpr qint64 SampleMs = 12, RestMs = 90;
    struct Sample { qreal y = 0; qint64 ms = 0; };
    qreal grid = 1, most = 0, now = 0, goal = -1, speed = 0, start = 0;
    bool held = false, moved = false, sideways = false, stopped = false;
    QPointF from;
    Sample last, before;
    qint64 stepMs = 0, stickMs = 0;
};

#endif
