/*
    Duotone: touch scrolling for the menu screens' lists and grids (GPL-3.0, same as melonDS).
    docs/MENUS.md "Scrolling".

    One helper every scrolled list of ours uses (the Pokedex list, the shop's grid, the Bag, the
    medals, the Pal Pad, Options, the party's item list, the Trainer Card's back ...), so they all
    feel the same:
      - the list follows the finger as it moves, 1:1 (the row under the finger stays under it),
        fractional rows (sub-row smooth), clipped to the list;
      - lifted while moving, it rolls on (a flick) and slows down (speed x e^-2.6t, as the test
        battles' list and the route Pokedex), a touch stops it;
      - when it comes to rest it settles on a whole row (eased);
      - the mouse wheel moves whole rows (eased), a trackpad's pixels move it smoothly;
      - the stick that doesn't walk moves it smoothly (stick(), from the screen's scrollStick);
      - the scroll bar can be grabbed (or tapped) and dragged;
      - a tap that didn't move still picks (lift() says whether the touch was a scroll);
      - the controller / keys move the screen's focus; show(row) brings that row into view (eased).
        The view is never pulled back to the focus by the paint: only a focus that moves asks.
    Positions are in ROWS from the list's top (pos 2.5 = row 2 half scrolled out), so a screen's
    old int `scroll` = top(). The screen's paint calls layout(rowPx, shown, total) then step() each
    paint, draws rows top() .. top() + shown (one more when offsetPx() > 0) moved up by offsetPx(),
    clipped to the list. animating() of the screen returns moving().

    Threads: press / drag / lift / wheel / layout / step run on the GUI thread; show() and
    visibleFirst/Last are also used from pad() (the emulator thread), both under the battle
    panel's mutex, so plain members are enough (wanted = a request the next paint carries out).
*/
#ifndef MENUSCROLL_H
#define MENUSCROLL_H

#include <algorithm>
#include <cmath>
#include <utility>

#include <QDateTime>
#include <QJsonObject>
#include <QPointF>
#include <QRectF>

class MenuScroll
{
public:
    // ---- geometry (the screen's paint, before drawing the rows) --------------------------------
    // rowPx = one row's step in window pixels, shown = whole rows that fit, total = rows in all
    void layout(qreal rowPx, int shownRows, int totalRows)
    {
        drawRow = std::max<qreal>(1, rowPx);
        if (!PaintLive) return;   // (a recording / screenshot paint at another size: draw at its scale, the touch scale stays the window's)
        row = drawRow;
        shown = std::max(1, shownRows);
        total = std::max(0, totalRows);
        if (!held) pos = std::clamp(pos, 0.0, maxTop());
        if (target >= 0) target = std::clamp(target, 0.0, maxTop());
    }
    // For as long as it lives: is this the window's own paint (keepRects), or a recording's or a screenshot's at another
    // size? Then it is again what it was. Each thread has its own (the recorder paints on the emulator's)
    class Painting
    {
    public:
        explicit Painting(bool window) : before(std::exchange(PaintLive, window)) {}
        ~Painting() { PaintLive = before; }
        Painting(const Painting&) = delete;
        Painting& operator=(const Painting&) = delete;
    private:
        const bool before;
    };

    qreal at() const { return pos; }                                            // where it is, in rows, whatever the paint's size (UiScroll::Length)
    qreal maxTop() const { return std::max(0, total - shown); }
    int top() const { return int(std::floor(pos + 1e-4)); }                      // the first row drawn
    qreal offsetPx() const { const qreal f = pos - top(); return f > 1e-4 ? f * drawRow : 0; }   // how far it is moved up
    int drawCount() const { return shown + (offsetPx() > 0 ? 1 : 0); }          // rows to draw from top()
    qreal rowPx() const { return row; }
    // the rows wholly in view
    int visibleFirst() const { return firstAt(pos); }
    int visibleLast() const { return lastAt(pos); }
    bool visible(int r) const { return r >= visibleFirst() && r <= visibleLast(); }
    // ... or will be, once the list is where it is going (show(), the wheel, a row's settling)
    bool staysVisible(int r) const { return r == nearestVisible(r); }
    // a row the focus left out of view: the nearest one in view once the list is where it is going (the D-pad after a drag
    // starts there)
    int nearestVisible(int r) const
    {
        const qreal to = goingTo();
        return std::clamp(r, firstAt(to), std::max(firstAt(to), lastAt(to)));
    }

    // ---- the focus (pad, emulator thread) ------------------------------------------------------
    // bring row r into view (eased by the next paints); nothing when it already is
    void show(int r) { wanted = r; }
    // straight there, no easing (a new tab / pocket / page)
    void jump(qreal toTop)
    {
        vel = 0; target = -1; wanted = -1; held = moved = barHeld = false;
        pos = std::clamp(toTop, 0.0, maxTop());
        fresh = true;
    }
    void reset() { jump(0); }

    // ---- the motion (the screen's paint, every paint) ------------------------------------------
    void step()
    {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        // (real time since the last paint while it moves; a motion that starts now starts from here)
        const qreal dt = stepAt && active ? std::clamp((now - stepAt) / 1000.0, 0.0, 0.1) : 0;
        stepAt = now;
        active = true;
        struct Done { MenuScroll* s; ~Done() { s->active = s->held || s->moving(); } } done{this};
        if (wanted >= 0 && fresh)   // (the first paint after opening: straight there, no easing in)
        {
            pos = std::clamp(goingTo(), 0.0, maxTop());
            wanted = -1;
        }
        fresh = false;
        if (wanted >= 0 && !held)
        {
            const qreal to = goingTo();
            wanted = -1;
            if (to != (target >= 0 ? target : pos)) { target = to; vel = 0; }
        }
        if (held || now - pushedAt < PushMs) return;   // the finger has it, or the stick
        if (vel != 0)
        {
            // (the exact distance of a speed dying off as e^-2.6t, whatever the gap between paints)
            pos += vel * (1 - std::exp(-2.6 * dt)) / 2.6;
            vel *= std::exp(-2.6 * dt);
            if (pos <= 0 || pos >= maxTop()) vel = 0;
            pos = std::clamp(pos, 0.0, maxTop());
            if (std::abs(vel) < SettleSpeed)
            {
                // slow enough: settle on the row it is heading for
                target = std::clamp<qreal>(vel > 0 ? std::ceil(pos - 0.15) : vel < 0 ? std::floor(pos + 0.15) : std::round(pos), 0, maxTop());
                vel = 0;
            }
            return;
        }
        if (target < 0 && std::abs(pos - std::round(pos)) > 1e-4)
            target = std::clamp<qreal>(std::round(pos), 0, maxTop());   // at rest between rows
        if (target >= 0)
        {
            const qreal k = 1 - std::exp(-18 * dt);
            pos += (target - pos) * k;
            if (std::abs(target - pos) < 0.004) { pos = target; target = -1; }
        }
    }
    bool moving() const
    {
        return held ? moved : (vel != 0 || target >= 0 || wanted >= 0 || std::abs(pos - std::round(pos)) > 1e-4);
    }

    // ---- touch (GUI thread) --------------------------------------------------------------------
    // The scroll bar: where a finger takes hold of it, and what its handle runs in, `least` high or more. (Only a
    // rectangle: both are that)
    struct Bar
    {
        Bar(const QRectF& all = QRectF()) : felt(all), groove(all) {}
        Bar(const QRectF& felt, const QRectF& groove, qreal least) : felt(felt), groove(groove), least(least) {}
        QRectF felt, groove;
        qreal least = 0;
    };
    // a press in the list (or on its bar): a rolling list stops. false = not ours
    bool press(QPointF p, const QRectF& list, const Bar& bar = {})
    {
        held = moved = barHeld = false;
        if (bar.felt.contains(p) && total > shown) { barHeld = held = moved = true; heldBar = bar; dragBar(p); return true; }
        if (!list.contains(p)) return false;
        const bool wasMoving = vel != 0 || target >= 0;
        vel = 0; target = -1; wanted = -1;
        held = true;
        sideways = false;
        stopped = wasMoving;     // (a touch that stopped a flick is not a tap)
        from = p; start = pos;
        count = 0;
        sample(p);
        return true;
    }
    // the finger moved: true = the list moved (redraw)
    bool drag(QPointF p)
    {
        if (!held) return false;
        if (barHeld) { dragBar(p); return true; }
        const qreal dy = p.y() - from.y(), dx = p.x() - from.x();
        if (sideways) return false;
        if (!moved && std::abs(dx) >= 8 && std::abs(dx) > std::abs(dy)) { sideways = true; return false; }   // (a sideways drag: a slider's, not ours)
        if (!moved && std::abs(dy) < slop()) { sample(p); return false; }
        moved = true;   // (past the slop: 1:1 from where the finger went down, so the row under it stays under it)
        pos = std::clamp(start - (p.y() - from.y()) / row, 0.0, maxTop());
        sample(p);
        return true;
    }
    // the touch was taken away: no flick, it settles on the nearest row
    void letGo() { held = moved = barHeld = false; }
    // lifted: true = it was a scroll (or stopped a flick), so no tap
    bool lift(QPointF p)
    {
        if (!held) return false;
        drag(p);
        const bool was = moved || stopped;
        held = false;
        if (barHeld) { barHeld = false; moved = false; target = std::clamp<qreal>(std::round(pos), 0, maxTop()); return true; }
        if (moved)
        {
            // a flick: the finger's speed over its last ~0.1 s (not when it rested before lifting)
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            const Sample& last = samples[(count - 1) % N];
            if (count >= 2 && now - last.ms < 90)
            {
                int i = std::max(0, count - N);
                for (; i < count - 2; i++)
                    if (last.ms - samples[i % N].ms <= 110) break;
                const Sample& first = samples[i % N];
                const qreal dt = std::max<qreal>(8, last.ms - first.ms) / 1000.0;
                const qreal v = -(last.y - first.y) / row / dt;   // rows / s
                if (std::abs(v) > FlickSpeed) vel = std::clamp<qreal>(v, -MaxSpeed, MaxSpeed);
            }
            flickV = vel;
        }
        moved = false;
        return was;
    }
    // the touch was lost: it ends where it last was, and picks nothing
    void cancel()
    {
        held = moved = barHeld = false;
        vel = 0;
    }
    bool dragging() const { return held && moved; }
    QPointF pressedAt() const { return from; }                                   // where the last press on the list was
    qreal slop() const { return std::max<qreal>(8, row * 0.12); }                // a finger that moved less than this is a tap's
    bool pressed() const { return held; }                                        // a finger is on the list

    // the wheel: whole rows (+ = further down), eased
    void wheel(int steps)
    {
        vel = 0;
        wanted = -1;   // (the hand has the last word: a row show() asked for before this doesn't pull the list back)
        const qreal base = target >= 0 ? target : std::round(pos);
        target = std::clamp<qreal>(base + steps, 0, maxTop());
    }
    // the stick that doesn't walk, every frame (Menu::scrollStick; -1 up .. 1 down; ms: the page's clock): true = it moved.
    // As fast on the glass as a page that scrolls freely (PageScroll); let go, it settles on a row
    bool stick(float y, qint64 ms)
    {
        const qreal went = y * shown * StickViews * std::clamp<qint64>(ms - stickMs, 0, 100) / 1000;
        stickMs = ms;
        if (y == 0 || held) return false;
        vel = 0; target = -1; wanted = -1;
        pushedAt = QDateTime::currentMSecsSinceEpoch();
        const qreal was = std::exchange(pos, std::clamp(pos + went, 0.0, maxTop()));
        return pos != was;
    }
    // the bar's thumb in its track (where to draw it); empty when everything fits
    QRectF thumb(const QRectF& track, qreal minH) const
    {
        if (total <= shown || track.height() <= 0) return QRectF();
        const qreal h = std::max(minH, track.height() * shown / total);
        const qreal y = track.top() + (track.height() - h) * pos / std::max<qreal>(1, maxTop());
        return QRectF(track.left(), y, track.width(), h);
    }

    // control port (state): the first row, the exact place, moving or not
    QJsonObject json() const
    {
        return QJsonObject{{"top", top()}, {"pos", pos}, {"max", maxTop()}, {"rows_shown", shown}, {"rows", total},
                           {"row_px", row}, {"moving", moving()}, {"held", held}, {"flick", flickV}};
    }

    static constexpr qreal FlickSpeed = 1.5;    // rows / s: slower than this is no flick
    static constexpr qreal SettleSpeed = 1.2;   // rows / s: a flick this slow settles on its row
    static constexpr qreal MaxSpeed = 60;       // rows / s
    static constexpr qreal StickViews = 1.6;    // of what shows, a second: the stick all the way

private:
    // the rows wholly in view with the list's top at `at`
    static int firstAt(qreal at) { return int(std::ceil(at - 1e-3)); }
    int lastAt(qreal at) const { return std::min(total - 1, int(std::floor(at + 1e-3)) + shown - 1); }
    // where the list's top comes to rest: a row show() asked for, brought in from where it was easing to (a flick's end isn't
    // known yet: where it is now)
    qreal goingTo() const
    {
        const qreal base = target >= 0 ? target : pos;
        if (wanted < 0) return base;
        const int r = std::min(wanted, std::max(0, total - 1));
        return r < base ? r : r > base + shown - 1 ? r - shown + 1 : base;
    }
    // (a finger that rests sends no new place: the last move's time tells a flick from a lift at rest)
    void sample(QPointF p)
    {
        if (count > 0 && samples[(count - 1) % N].y == p.y()) return;
        samples[count % N] = {QDateTime::currentMSecsSinceEpoch(), p.y()};
        count++;
    }
    void dragBar(QPointF p)
    {
        // the thumb's middle follows the finger
        const QRectF& in = heldBar.groove;
        const qreal h = std::max({qreal(1), heldBar.least, in.height() * shown / std::max(1, total)});
        const qreal f = std::clamp((p.y() - in.top() - h / 2) / std::max<qreal>(1, in.height() - h), 0.0, 1.0);
        pos = f * maxTop();
        vel = 0; target = -1; wanted = -1;
    }

    static inline thread_local bool PaintLive = true;   // Painting sets it
    qreal row = 1;       // the window's row height (finger pixels -> rows)
    qreal drawRow = 1;   // the row height of the paint being drawn (offsetPx)
    int shown = 1, total = 0;
    qreal pos = 0, vel = 0, target = -1, flickV = 0;
    int wanted = -1;
    qint64 stepAt = 0, stickMs = 0, pushedAt = 0;
    bool held = false, moved = false, stopped = false, barHeld = false, active = false, sideways = false, fresh = true;
    QPointF from;
    qreal start = 0;
    Bar heldBar;
    struct Sample { qint64 ms; qreal y; };
    static constexpr int N = 8;
    static constexpr qint64 PushMs = 60;   // (the stick is asked every frame: after so long without it, it was let go)
    Sample samples[N] = {};
    int count = 0;
};

#endif
