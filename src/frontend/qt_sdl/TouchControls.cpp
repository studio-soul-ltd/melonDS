/*
    Duotone on-screen DS buttons. See TouchControls.h; their painting: TouchControlsPaint.cpp.
*/

#include <algorithm>
#include <cmath>

#include <QJsonArray>

#include "TouchControls.h"
#include "UiLook.h"
#include "IronStickGame.h"

#ifdef __ANDROID__
#include <QCoreApplication>   // QNativeInterface::QAndroidApplication
#include <QJniObject>
#endif

using namespace melonDS;

namespace
{
QRectF Square(QPointF middle, qreal r) { return QRectF(middle.x() - r, middle.y() - r, 2 * r, 2 * r); }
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
UiRoom TouchControls::PageRoom(int w, int h, int low) { return PhoneLayout() ? UiRoom::Phone(ContentArea(w, h), low) : UiRoom(FullArea(w, h)); }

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

constexpr qreal Beside = 8;   // a plate is felt so far round it, in window units

TouchControls::Layout TouchControls::layout(int w, int h, bool newLook) const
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
    L.faceRB = h * (newLook ? TouchControlsLook::RadiusB : 0.088);
    L.faceOffB = h * 0.125;
    L.face = QPointF(w - h * 0.19 - cr, h * 0.58);
    qreal sw = h * 0.26, sh = h * 0.1;
    const qreal shoulderY = std::max(h * 0.04, std::max(k, in.top));
    L.l = QRectF(h * 0.03 + std::max(k, cl), shoulderY, sw, sh);
    L.r = QRectF(w - h * 0.03 - std::max(k, cr) - sw, shoulderY, sw, sh);
    L.ff = QRectF(w - h * 0.03 - cr - h * 0.17, shoulderY + h * 0.13, h * 0.17, h * 0.08);   // fast forward, under R
    L.touchScreen = QRectF(w / 2.0 - h * 0.16, std::max(h * 0.015, in.top), h * 0.32, h * 0.075);   // top centre
    if (newLook)   // (fast forward ends where R does)
    {
        const QSizeF ff(h * TouchControlsLook::FastForward.wide, h * TouchControlsLook::FastForward.high), ts(h * TouchControlsLook::TouchScreen.wide, h * TouchControlsLook::TouchScreen.high);
        L.ff = QRectF(QPointF(L.r.right() - ff.width(), L.ff.y()), ff);
        // in the middle; in a window nearly as high as it is wide, a cutout moves L or R up to it: clear of what is felt as theirs
        const qreal first = L.l.right() + Beside, last = L.r.left() - Beside - ts.width(), middle = w / 2.0 - ts.width() / 2;
        L.touchScreen = QRectF(QPointF(first < last ? std::clamp(middle, first, last) : (first + last) / 2, L.touchScreen.y()), ts);
    }
    const qreal bw = h * (newLook ? TouchControlsLook::Small.wide : 0.17), bh = h * (newLook ? TouchControlsLook::Small.high : 0.07);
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
    Layout L = layout(w, h, LookArt(w, h) != nullptr);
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
    if (L.l.adjusted(-Beside, -Beside, Beside, Beside).contains(pt)) return KeyL;
    if (L.r.adjusted(-Beside, -Beside, Beside, Beside).contains(pt)) return KeyR;
    if (L.ff.adjusted(-Beside, -Beside, Beside, Beside).contains(pt)) return KeyFastForward;
    if (L.touchScreen.adjusted(-Beside, -Beside, Beside, Beside).contains(pt)) return KeyTouchScreen;
    if (L.select.adjusted(-Beside, -Beside, Beside, Beside).contains(pt)) return KeySelect;
    if (L.start.adjusted(-Beside, -Beside, Beside, Beside).contains(pt)) return KeyStart;
    return 0;
}

bool TouchControls::NewLook() { return UiLook::For(UiLook::Screen::Touch, PhoneLayout()) != nullptr; }

const RomArt* TouchControls::LookArt(int w, int h)
{
    return h > w ? nullptr : UiLook::For(UiLook::Screen::Touch, PhoneLayout());   // (upright has no approved picture; the touch screen is there instead)
}

void TouchControls::paint(QPainter& p, int w, int h, u32 held, bool faceButtons, bool fastForward, bool menuX, bool rosa)
{
    if (const RomArt* art = LookArt(w, h))
    {
        cache = QImage();
        const Layout L = layout(w, h, true);
        TouchControlsView v = ButtonsOf(L, held, faceButtons);
        if (const int mode = StickMode())
        {
            const StickShown s = ShownStick(L);
            v.stick = TouchControlsView::Stick{Square(L.dpad, L.dpadR), s.on, mode == 1, s.base - L.dpad, s.knob * L.dpadR, s.dir, s.run, s.runAt};
        }
        v.rosa = rosa;
        v.solid = IronStick::Current().touchSolid;
        v.fastForward = fastForward;
        v.menuX = menuX;
        TouchControlsLook::Paint(p, QRectF(0, 0, w, h), *art, v);
        return;
    }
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

TouchControlsView TouchControls::ButtonsOf(const Layout& L, u32 held, bool faceButtons)
{
    using Key = TouchControlsView::Key;
    TouchControlsView v;
    auto button = [&](Key key, const QRectF& at, u32 bit) { v.buttons.push_back({key, at, (held & bit) != 0}); };
    button(Key::L, L.l, KeyL);
    button(Key::R, L.r, KeyR);
    button(Key::FastForward, L.ff, KeyFastForward);
    button(Key::TouchScreen, L.touchScreen, KeyTouchScreen);
    button(Key::Select, L.select, KeySelect);
    button(Key::Start, L.start, KeyStart);
    static constexpr Key Faces[4] = {Key::X, Key::A, Key::B, Key::Y};   // as FaceKey
    for (int i = 0; faceButtons && i < 4; i++) button(Faces[i], Square(L.face + FaceDir[i] * L.offsetOf(i), L.radiusOf(i)), FaceKey[i]);
    if (StickMode() == 0)
        v.pad = TouchControlsView::Pad{Square(L.dpad, L.dpadR), {(held & KeyUp) != 0, (held & KeyDown) != 0, (held & KeyLeft) != 0, (held & KeyRight) != 0}};
    return v;
}

QJsonObject TouchControls::state(int w, int h, bool faceButtons) const
{
    static constexpr const char* Names[] = {"L", "R", "FAST FORWARD", "TOUCH SCREEN", "SELECT", "START", "X", "A", "B", "Y"};   // by TouchControlsView::Key
    const bool newLook = LookArt(w, h) != nullptr;
    const Layout L = layout(w, h, newLook);
    QJsonObject buttons;
    auto put = [&](const char* name, const QRectF& r) { buttons[name] = QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    const TouchControlsView v = ButtonsOf(L, 0, faceButtons);
    for (const TouchControlsView::Button& b : v.buttons) put(Names[int(b.key)], b.at);
    put(StickMode() ? "STICK" : "D-PAD", Square(L.dpad, L.dpadR));
    return {{"look", newLook ? "new" : "today"}, {"buttons", buttons}};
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

TouchControls::StickShown TouchControls::ShownStick(const Layout& L)
{
    const IronStick::Settings st = IronStick::Current();
    // what the game gets, as IronStick works it out (same mapper, same dead zone)
    static IronStick::Mapper m;
    StickShown s;
    s.on = g_stick.active;
    s.base = s.on ? QPointF(g_stick.bx, g_stick.by) : L.dpad;
    s.knob = QPointF(g_stick.x, g_stick.y);
    s.dir = s.on ? m.update(g_stick.x, g_stick.y, st.deadzone) : (m.update(0, 0, st.deadzone), int(IronStick::None));
    s.run = s.on && s.dir != IronStick::None && st.strength && m.band == IronStick::Run;
    s.runAt = st.deadzone + (1 - st.deadzone) * IronStick::Mapper::RunAt;   // a full push from here on
    return s;
}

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
