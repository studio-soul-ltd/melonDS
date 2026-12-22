/*
    Duotone on-screen DS buttons. See TouchControls.h.
*/

#include <algorithm>
#include <cmath>

#include <QPainterPath>

#include "TouchControls.h"
#include "PanelStyle.h"
#include "IronStickGame.h"

#ifdef __ANDROID__
#include <QCoreApplication>   // QNativeInterface::QAndroidApplication
#include <QJniObject>
#endif

using namespace melonDS;

namespace
{
const u32 KeyA = 1 << 0, KeyB = 1 << 1, KeySelect = 1 << 2, KeyStart = 1 << 3, KeyRight = 1 << 4,
          KeyLeft = 1 << 5, KeyUp = 1 << 6, KeyDown = 1 << 7, KeyR = 1 << 8, KeyL = 1 << 9,
          KeyX = 1 << 10, KeyY = 1 << 11;
// face buttons around their centre, like the DS: X top, A right, B bottom, Y left
const QPointF FaceDir[4] = {QPointF(0, -1), QPointF(1, 0), QPointF(0, 1), QPointF(-1, 0)};
const u32 FaceKey[4] = {KeyX, KeyA, KeyB, KeyY};
const char* FaceName[4] = {"X", "A", "B", "Y"};

qreal Dist(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

// only the GUI thread reads and writes these (painting, touches, ScreenPanel's timer)
TouchControls::ScreenInsets g_insets;
IronStick::TouchStick g_stick;
}

void TouchControls::SetInsets(const ScreenInsets& in) { g_insets = in; }
TouchControls::ScreenInsets TouchControls::Insets() { return g_insets; }
qreal TouchControls::CornerMargin() { return g_insets.corner * 0.3; }

QRectF TouchControls::FullArea(int w, int h)
{
    const ScreenInsets& in = g_insets;
    return QRectF(in.left, in.top, w - in.left - in.right, h - in.top - in.bottom);
}

qreal TouchControls::BattleTop(int w, int h)
{
    const QRectF full = FullArea(w, h);
    return std::max(full.y() + full.width() * 0.80, full.bottom() - full.width() / 192.0 * 0.85 * 215);
}

bool TouchControls::PhoneLayout()
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

QRectF TouchControls::PageArea(int w, int h) { return PhoneLayout() ? ContentArea(w, h) : FullArea(w, h); }

QRectF TouchControls::ContentArea(int w, int h, qreal margin)
{
    const ScreenInsets& in = g_insets;
    const qreal r = std::max<qreal>(0, in.corner);
    // across: the cutout's band, or at least where a corner's arc is 0.3 r deep
    const qreal left = std::max(in.left, 0.3 * r) + margin, right = std::max(in.right, 0.3 * r) + margin;
    // down: deep enough that the rect's corner `a` in from the side edge is inside the arc
    // (the circle of radius r about (r, r) from the screen's corner)
    auto below = [r](qreal a) { if (r <= 0 || a >= r) return qreal(0); const qreal d = r - a; return r - std::sqrt(r * r - d * d); };
    const qreal arc = std::max(below(left), below(right));
    const qreal top = std::max(in.top, arc) + margin, bottom = std::max(in.bottom, arc) + margin;
    return QRectF(left, top, std::max<qreal>(1, w - left - right), std::max<qreal>(1, h - top - bottom));
}

#ifdef __ANDROID__
// Found 2026-11-23 on the user's phone (adb dumpsys window): corners of radius 170 px (57 window
// units at 3x), the camera cutout a 144 px band on one long side (48 units, rows 189-211 in
// landscape), which the D-pad's upper left reached into.
TouchControls::ScreenInsets TouchControls::ReadAndroidInsets(qreal dpr)
{
    ScreenInsets in;
    if (dpr <= 0) dpr = 1;
    QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (!activity.isValid() || !QNativeInterface::QAndroidApplication::isActivityContext()) return in;
    QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
    if (!window.isValid()) return in;
    QJniObject decor = window.callObjectMethod("getDecorView", "()Landroid/view/View;");
    if (!decor.isValid()) return in;
    QJniObject insets = decor.callObjectMethod("getRootWindowInsets", "()Landroid/view/WindowInsets;");
    if (!insets.isValid()) return in;
    QJniObject cutout = insets.callObjectMethod("getDisplayCutout", "()Landroid/view/DisplayCutout;");
    if (cutout.isValid())
    {
        in.left = cutout.callMethod<jint>("getSafeInsetLeft") / dpr;
        in.top = cutout.callMethod<jint>("getSafeInsetTop") / dpr;
        in.right = cutout.callMethod<jint>("getSafeInsetRight") / dpr;
        in.bottom = cutout.callMethod<jint>("getSafeInsetBottom") / dpr;
    }
    if (QNativeInterface::QAndroidApplication::sdkVersion() >= 31)   // RoundedCorner: Android 12
        for (jint pos = 0; pos < 4; pos++)
        {
            QJniObject rc = insets.callObjectMethod("getRoundedCorner", "(I)Landroid/view/RoundedCorner;", pos);
            if (rc.isValid()) in.corner = std::max(in.corner, rc.callMethod<jint>("getRadius") / dpr);
        }
    return in;
}
#endif

QRectF TouchControls::SafeArea(int w, int h)
{
    if (IronStick::PadHidesTouch()) return FullArea(w, h);   // hidden for a controller (Android)
    if (h > w)
    {
        // portrait: everything above the controls (they take the bottom ~0.98 w, the Touch
        // screen button at their top edge)
        const ScreenInsets& in = g_insets;
        const qreal top = std::max(h * 0.01, in.top), bottom = h - w * 1.0;
        return QRectF(in.left, top, w - in.left - in.right, std::max<qreal>(h * 0.3, bottom - top));
    }
    // D-pad reaches 0.36 h from the left edge, the face buttons 0.373 h from the right; the
    // touch screen button ends at 0.09 h
    // ...each moved in by the cutout on its side (the controls move with it)
    const ScreenInsets& in = g_insets;
    const qreal left = h * 0.39 + in.left, right = h * 0.39 + in.right;
    const qreal top = std::max(h * 0.10, in.top), bottom = std::max(h * 0.01, in.bottom);
    if (w - left - right < h * 0.6) return FullArea(w, h);   // a narrow window: no room for both
    return QRectF(left, top, w - left - right, h - top - bottom);
}

QRectF TouchControls::IntroArea(int w, int h)
{
    if (h > w) return SafeArea(w, h);   // (upright: the controls across the bottom, as before)
    const ScreenInsets& in = g_insets;
    const qreal side = h * 0.39 + std::max(in.left, in.right);
    const qreal top = std::max(h * 0.10, in.top), bottom = std::max(h * 0.01, in.bottom);
    if (w - 2 * side < h * 0.6) return FullArea(w, h);   // (a narrow window: as SafeArea)
    return QRectF(side, top, w - 2 * side, h - top - bottom);
}

TouchControls::Layout TouchControls::layout(int w, int h) const
{
    Layout L;
    if (h > w)
    {
        // portrait (a phone held upright, 2026-11-25): the controls across the bottom, sized by
        // the width: D-pad left, A B X Y right, L / R above them, Select / Start at the bottom in
        // the middle, fast forward under R, and the Touch screen button in the middle above them
        const ScreenInsets& in = g_insets;
        const qreal k = CornerMargin(), bottom = h - std::max(k, in.bottom);
        L.dpadR = w * 0.17;
        L.dpad = QPointF(w * 0.25 + in.left, bottom - w * 0.36);
        L.faceR = w * 0.075;
        L.faceOff = w * 0.125;
        L.faceRB = w * 0.095;
        L.faceOffB = w * 0.14;
        L.face = QPointF(w * 0.75 - in.right, bottom - w * 0.38);
        qreal sw = w * 0.26, sh = w * 0.085;
        qreal shoulderY = bottom - w * 0.76;
        L.l = QRectF(w * 0.04 + std::max(k, in.left), shoulderY, sw, sh);
        L.r = QRectF(w - w * 0.04 - std::max(k, in.right) - sw, shoulderY, sw, sh);
        L.touchScreen = QRectF(w / 2.0 - w * 0.19, bottom - w * 0.93, w * 0.38, w * 0.085);
        // fast forward right of the Touch screen button, on its line (the user's choice)
        L.ff = QRectF(L.touchScreen.right() + w * 0.025, L.touchScreen.top(), w * 0.13, L.touchScreen.height());
        qreal bw = w * 0.17, bh = w * 0.065;
        L.select = QRectF(w * 0.5 - bw - w * 0.02, bottom - bh - w * 0.03, bw, bh);
        L.start = QRectF(w * 0.5 + w * 0.02, bottom - bh - w * 0.03, bw, bh);
        // the stick: the left half under L (Select, on its right edge, is a button first)
        L.stickArea = QRectF(in.left, L.l.bottom() + w * 0.02, w * 0.5 - in.left, h - L.l.bottom() - w * 0.02);
        return L;
    }
    // clear of the phone's cutout (cl / cr: its band on the left / right) and rounded corners
    // (k: how far in a corner control sits); all 0 on a PC
    const ScreenInsets& in = g_insets;
    const qreal cl = in.left, cr = in.right, k = CornerMargin();
    L.dpadR = h * 0.15;
    L.dpad = QPointF(h * 0.19 + cl, h * 0.62);
    L.faceR = h * 0.068;
    L.faceOff = h * 0.115;
    L.faceRB = h * 0.088;
    L.faceOffB = h * 0.125;
    L.face = QPointF(w - h * 0.19 - cr, h * 0.58);
    qreal sw = h * 0.26, sh = h * 0.1;
    const qreal shoulderY = std::max(h * 0.04, std::max(k, in.top));
    L.l = QRectF(h * 0.03 + std::max(k, cl), shoulderY, sw, sh);
    L.r = QRectF(w - h * 0.03 - std::max(k, cr) - sw, shoulderY, sw, sh);
    L.ff = QRectF(w - h * 0.03 - cr - h * 0.17, shoulderY + h * 0.13, h * 0.17, h * 0.08);   // fast forward, under R
    L.touchScreen = QRectF(w / 2.0 - h * 0.16, std::max(h * 0.015, in.top), h * 0.32, h * 0.075);   // top centre
    qreal bw = h * 0.17, bh = h * 0.07;
    const qreal bottomY = std::min(h * 0.84, h - std::max(k, in.bottom) - bh);
    L.select = QRectF(h * 0.1 + cl, bottomY, bw, bh);
    // Start sits left of the round menu button's place (RoundMenu: bottom-right corner; there while
    // the on-screen X doesn't stand in for it)
    L.start = QRectF(w - h * 0.15 - cr - bw, bottomY, bw, bh);
    // the stick: the left column under L, as wide as the D-pad's column (overlays keep out of it:
    // SafeArea), down to the bottom (Select inside it is a button first)
    {
        const qreal top = L.l.bottom() + h * 0.03, right = std::max(h * 0.39 + cl, L.dpad.x() + L.dpadR * 1.25);
        L.stickArea = QRectF(0, top, right, h - top);
    }
    return L;
}

u32 TouchControls::hit(QPointF pt, int w, int h, bool faceButtons) const
{
    Layout L = layout(w, h);
    // D-pad: a direction (or a diagonal) from the angle to the centre; a little dead zone
    // (not with the on-screen stick: ScreenPanel gives that finger to stickStart)
    qreal d = Dist(pt, L.dpad);
    if (StickMode() == 0 && d <= L.dpadR * 1.15)
    {
        if (d < L.dpadR * 0.18) return 0;
        qreal a = std::atan2(pt.y() - L.dpad.y(), pt.x() - L.dpad.x());   // 0 = right, +y down
        const qreal pi = 3.14159265358979;
        int sector = int(std::floor((a + pi / 8) / (pi / 4))) & 7;          // 0 right, 2 down, 4 left, 6 up
        static const u32 keys[8] = {KeyRight, KeyRight | KeyDown, KeyDown, KeyDown | KeyLeft,
                                    KeyLeft, KeyLeft | KeyUp, KeyUp, KeyUp | KeyRight};
        return keys[sector];
    }
    if (faceButtons)
    {
        int best = -1;
        qreal bestD = 1.35;   // (in radii) a little larger than drawn: easier to hit
        for (int i = 0; i < 4; i++)
        {
            qreal di = Dist(pt, L.face + FaceDir[i] * L.offsetOf(i)) / L.radiusOf(i);
            if (di < bestD) { bestD = di; best = i; }
        }
        if (best >= 0) return FaceKey[best];
    }
    if (L.l.adjusted(-8, -8, 8, 8).contains(pt)) return KeyL;
    if (L.r.adjusted(-8, -8, 8, 8).contains(pt)) return KeyR;
    if (L.ff.adjusted(-8, -8, 8, 8).contains(pt)) return KeyFastForward;
    if (L.touchScreen.adjusted(-8, -8, 8, 8).contains(pt)) return KeyTouchScreen;
    if (L.select.adjusted(-8, -8, 8, 8).contains(pt)) return KeySelect;
    if (L.start.adjusted(-8, -8, 8, 8).contains(pt)) return KeyStart;
    return 0;
}

void TouchControls::paint(QPainter& p, int w, int h, u32 held, bool faceButtons, bool fastForward, bool menuX)
{
    qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1;
    const int stickMode = StickMode();
    if (cache.isNull() || w != cacheW || h != cacheH || held != cacheHeld || faceButtons != cacheFace
        || dpr != cacheDpr || fastForward != cacheFF || !(g_insets == cacheInsets) || stickMode != cacheStick || menuX != cacheMenuX)
    {
        cache = QImage(int(w * dpr), int(h * dpr), QImage::Format_ARGB32_Premultiplied);
        cache.setDevicePixelRatio(dpr);
        cache.fill(Qt::transparent);
        QPainter cp(&cache);
        cp.setFont(p.font());
        draw(cp, w, h, held, faceButtons, fastForward, menuX);
        cacheW = w; cacheH = h; cacheHeld = held; cacheFace = faceButtons; cacheDpr = dpr; cacheFF = fastForward;
        cacheInsets = g_insets;
        cacheStick = stickMode;
        cacheMenuX = menuX;
    }
    p.drawImage(QPointF(0, 0), cache);
    if (stickMode) drawStick(p, w, h);
}

void TouchControls::draw(QPainter& p, int w, int h, u32 held, bool faceButtons, bool fastForward, bool menuX) const
{
    Layout L = layout(w, h);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QColor fill(255, 255, 255, 60), fillOn(255, 255, 255, 150), edge(255, 255, 255, 120), text(255, 255, 255, 200);
    QFont font = p.font();

    // D-pad: a cross (the on-screen stick is drawn by drawStick instead)
    if (StickMode() == 0)
    {
        qreal r = L.dpadR, t = r * 0.36;
        QPainterPath cross;
        cross.addRoundedRect(QRectF(L.dpad.x() - r, L.dpad.y() - t, 2 * r, 2 * t), t * 0.4, t * 0.4);
        cross.addRoundedRect(QRectF(L.dpad.x() - t, L.dpad.y() - r, 2 * t, 2 * r), t * 0.4, t * 0.4);
        cross.setFillRule(Qt::WindingFill);
        p.fillPath(cross.simplified(), fill);
        p.setPen(QPen(edge, std::max(2.0, std::min(w, h) * 0.004)));
        p.drawPath(cross.simplified());
        struct Arm { u32 key; QPointF dir; };
        const Arm arms[4] = {{KeyUp, QPointF(0, -1)}, {KeyRight, QPointF(1, 0)}, {KeyDown, QPointF(0, 1)}, {KeyLeft, QPointF(-1, 0)}};
        for (const Arm& a : arms)
        {
            QPointF c = L.dpad + a.dir * (r * 0.62);
            if (held & a.key)
            {
                QPainterPath on;
                on.addRoundedRect(QRectF(c.x() - t * 0.95, c.y() - t * 0.95, 1.9 * t, 1.9 * t), t * 0.3, t * 0.3);
                p.fillPath(on, fillOn);
            }
            // a small arrow pointing outwards
            QPointF n(-a.dir.y(), a.dir.x());
            QPainterPath tri;
            tri.moveTo(c + a.dir * (t * 0.45));
            tri.lineTo(c - a.dir * (t * 0.25) + n * (t * 0.45));
            tri.lineTo(c - a.dir * (t * 0.25) - n * (t * 0.45));
            tri.closeSubpath();
            p.fillPath(tri, text);
        }
    }

    auto label = [&](const QRectF& r, const char* s, qreal size, const QColor& colour) {
        PanelStyle::SetGameFont(font, std::max(10, int(size)));
        p.setFont(font);
        p.setPen(colour);
        p.drawText(r, Qt::AlignCenter, s);
    };

    if (faceButtons)
    {
        for (int i = 0; i < 4; i++)
        {
            const qreal fr = L.radiusOf(i);
            QPointF c = L.face + FaceDir[i] * L.offsetOf(i);
            QRectF r(c.x() - fr, c.y() - fr, 2 * fr, 2 * fr);
            QPainterPath circle;
            circle.addEllipse(r);
            const bool on = held & FaceKey[i];
            const qreal lw = std::max(2.0, std::min(w, h) * 0.004);
            if (menuX && FaceKey[i] == KeyX)
            {
                // the round menu button's look, see-through like its neighbours (the lead, 2026-12-22)
                QColor panel = PanelStyle::Duo::Panel;
                panel.setAlpha(on ? 165 : 73);
                p.fillPath(circle, panel);
                p.setOpacity(on ? 1 : 0.7);
                p.setPen(QPen(QBrush(PanelStyle::DuoGradient(r)), lw * 1.6));
                p.drawPath(circle);
                p.setOpacity(1);
                label(r.translated(lw * 0.6, lw * 0.6), FaceName[i], fr * 0.95, PanelStyle::Duo::Edge);   // (a shadow: clear on light grass)
                label(r, FaceName[i], fr * 0.95, PanelStyle::Duo::Pastel);
                continue;
            }
            p.fillPath(circle, on ? fillOn : fill);
            p.setPen(QPen(edge, lw));
            p.drawPath(circle);
            label(r, FaceName[i], fr * 0.95, text);
        }
    }

    auto pill = [&](const QRectF& r, u32 key, const char* s) {
        QPainterPath path;
        path.addRoundedRect(r, r.height() / 2, r.height() / 2);
        p.fillPath(path, (held & key) ? fillOn : fill);
        p.setPen(QPen(edge, std::max(2.0, std::min(w, h) * 0.004)));
        p.drawPath(path);
        label(r, s, r.height() * 0.55, text);
    };
    pill(L.l, KeyL, "L");
    pill(L.r, KeyR, "R");
    pill(L.select, KeySelect, "SELECT");
    pill(L.start, KeyStart, "START");
    pill(L.touchScreen, KeyTouchScreen, "TOUCH SCREEN");
    // fast forward: lit while it's on; two arrows drawn (no font glyph needed)
    {
        QPainterPath path;
        path.addRoundedRect(L.ff, L.ff.height() / 2, L.ff.height() / 2);
        p.fillPath(path, fastForward ? QColor(255, 200, 60, 190) : fill);
        p.setPen(QPen(edge, std::max(2.0, std::min(w, h) * 0.004)));
        p.drawPath(path);
        qreal a = L.ff.height() * 0.28, cy = L.ff.center().y();
        for (int k = 0; k < 2; k++)
        {
            qreal cx = L.ff.center().x() + (k ? a * 0.55 : -a * 0.55);
            QPainterPath t;
            t.moveTo(cx - a * 0.55, cy - a);
            t.lineTo(cx + a * 0.55, cy);
            t.lineTo(cx - a * 0.55, cy + a);
            t.closeSubpath();
            p.fillPath(t, fastForward ? QColor(60, 40, 0, 230) : text);
        }
    }
    p.restore();
}

// portrait: where the feature menu's round button goes (RoundMenu): right of fast
// forward, on the Touch screen button's line
QRectF TouchControls::PortraitMenuSpot(int w, int h)
{
    TouchControls tc;
    Layout L = tc.layout(w, h);
    qreal d = std::min(L.touchScreen.height() * 1.25, w - L.ff.right() - w * 0.04);
    return QRectF(L.ff.right() + w * 0.02, L.touchScreen.center().y() - d / 2, d, d);
}

// ---- the on-screen stick (docs/CONTROLLER.md "The on-screen stick") ---------------------------

int TouchControls::StickMode()
{
    return std::clamp(IronStick::Current().touchStick, 0, 2);
}

const IronStick::TouchStick& TouchControls::Stick() { return g_stick; }

bool TouchControls::stickZone(QPointF pt, int w, int h) const
{
    const int mode = StickMode();
    if (!mode) return false;
    const Layout L = layout(w, h);
    if (mode == 2) return Dist(pt, L.dpad) <= L.dpadR * 1.25;   // fixed: on (or just round) the base
    return L.stickArea.contains(pt);
}

void TouchControls::stickStart(int finger, QPointF pt, int w, int h)
{
    const Layout L = layout(w, h);
    const ScreenInsets& in = g_insets;
    const qreal r = L.dpadR, k = CornerMargin() * 0.5;
    // the base stays whole on the screen, clear of the cutout and (roughly) the rounded corners
    const qreal minX = r + std::max(in.left, k) + 2, maxX = w - r - std::max(in.right, k) - 2;
    const qreal minY = r + std::max(in.top, k) + 2, maxY = h - r - std::max(in.bottom, k) - 2;
    g_stick.start(finger, float(pt.x()), float(pt.y()), float(r), StickMode() == 1, float(L.dpad.x()), float(L.dpad.y()),
                  float(minX), float(minY), float(maxX), float(maxY));
}

void TouchControls::stickMove(QPointF pt)
{
    g_stick.move(float(pt.x()), float(pt.y()));
}

void TouchControls::StickEnd() { g_stick.end(); }

void TouchControls::drawStick(QPainter& p, int w, int h) const
{
    const Layout L = layout(w, h);
    const int mode = StickMode();
    const bool duo = IronStick::Current().touchLook == 1;
    const IronStick::Settings st = IronStick::Current();
    const qreal r = L.dpadR, lw = std::max(2.0, std::min(w, h) * 0.004);
    const bool on = g_stick.active;
    const QPointF c = on ? QPointF(g_stick.bx, g_stick.by) : L.dpad;
    const QPointF knob = c + QPointF(g_stick.x, g_stick.y) * r;
    // what the game gets, as IronStick works it out (same mapper, same dead zone)
    static IronStick::Mapper m;
    const int dir = on ? m.update(g_stick.x, g_stick.y, st.deadzone) : (m.update(0, 0, st.deadzone), int(IronStick::None));
    const bool run = on && dir != IronStick::None && st.strength && m.band == IronStick::Run;
    const qreal runR = r * (st.deadzone + (1 - st.deadzone) * IronStick::Mapper::RunAt);   // a full push from here on
    static const QPointF dirVec[4] = {QPointF(0, -1), QPointF(0, 1), QPointF(-1, 0), QPointF(1, 0)};   // Up Down Left Right
    const qreal knobR = r * 0.44;

    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    auto chevron = [&](QPointF dv, const QColor& col, qreal size) {
        const QPointF at = c + dv * (r * 0.73), n(-dv.y(), dv.x());
        QPainterPath t;
        t.moveTo(at + dv * (size * 0.6));
        t.lineTo(at - dv * (size * 0.4) + n * (size * 0.7));
        t.lineTo(at - dv * (size * 0.4) - n * (size * 0.7));
        t.closeSubpath();
        p.fillPath(t, col);
    };

    if (!on && mode == 1)
    {
        // floating, at rest: a faint ghost where it sits by default (a thumb anywhere in the left
        // column starts it)
        p.setPen(QPen(QColor(255, 255, 255, 90), lw, Qt::DashLine));
        p.setBrush(duo ? QColor(24, 27, 37, 60) : QColor(255, 255, 255, 25));
        p.drawEllipse(c, r, r);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 45));
        p.drawEllipse(c, knobR, knobR);
        p.restore();
        return;
    }

    if (duo)
    {
        QColor panel = PanelStyle::Duo::Panel;
        panel.setAlpha(on ? 165 : 110);
        QLinearGradient rim(c - QPointF(r, r), c + QPointF(r, r));
        rim.setColorAt(0, PanelStyle::Duo::Blue);
        rim.setColorAt(1, PanelStyle::Duo::Pink);
        p.setBrush(panel);
        p.setPen(QPen(QBrush(rim), lw * 1.6));
        p.drawEllipse(c, r, r);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(run ? PanelStyle::Duo::Pink : QColor(255, 255, 255, 70), run ? lw * 1.2 : lw * 0.7, Qt::DashLine));
        p.drawEllipse(c, runR, runR);
        for (int d = 0; d < 4; d++)
            chevron(dirVec[d], d == dir ? PanelStyle::Duo::Pink : QColor(233, 236, 243, 115), r * 0.14);
        QRadialGradient g(knob - QPointF(knobR * 0.3, knobR * 0.35), knobR * 1.4);
        g.setColorAt(0, QColor(74, 84, 112, on ? 245 : 170));
        g.setColorAt(1, QColor(31, 36, 51, on ? 245 : 170));
        p.setBrush(g);
        p.setPen(QPen(PanelStyle::Duo::Pastel, lw * 1.2));
        p.drawEllipse(knob, knobR, knobR);
        if (on)
        {
            QColor halo = PanelStyle::Duo::Blue;
            halo.setAlpha(130);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(halo, lw));
            p.drawEllipse(knob, knobR + lw * 2, knobR + lw * 2);
        }
    }
    else
    {
        // glass: the other buttons' white see-through fill and edge
        p.setBrush(QColor(255, 255, 255, on ? 60 : 45));
        p.setPen(QPen(QColor(255, 255, 255, 120), lw));
        p.drawEllipse(c, r, r);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, run ? 170 : 55), lw * 0.7, Qt::DashLine));
        p.drawEllipse(c, runR, runR);
        if (dir != IronStick::None)
        {
            // the quarter of the rim the game gets lights up
            static const int angle[4] = {90, 270, 180, 0};   // Qt: degrees anticlockwise from 3 o'clock
            p.setPen(QPen(QColor(255, 255, 255, 235), lw * 2.6, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), (angle[dir] - 45) * 16, 90 * 16);
        }
        for (int d = 0; d < 4; d++) chevron(dirVec[d], QColor(255, 255, 255, 200), r * 0.13);
        p.setBrush(QColor(255, 255, 255, run ? 215 : on ? 150 : 90));
        p.setPen(QPen(QColor(255, 255, 255, 220), lw));
        p.drawEllipse(knob, knobR, knobR);
    }
    p.restore();
}
