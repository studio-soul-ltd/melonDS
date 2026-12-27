/*
    Duotone on-screen DS buttons for the Android build (GPL-3.0, same as melonDS).

    D-pad bottom-left, L top-left, A/B/X/Y right, R top-right, Select bottom-left and Start
    bottom-right (left of the round menu button's place). Drawn see-through over the game. Works
    with several fingers at once; the D-pad gives diagonals. Key bits are the DS's:
    A, B, Select, Start, Right, Left, Up, Down, R, L, X, Y (bit 0..11, as in inputMask).
*/

#ifndef TOUCHCONTROLS_H
#define TOUCHCONTROLS_H

#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QPointF>

#include "UiRoom.h"
#include "types.h"
#include "IronStick.h"
#include "TouchControlsLook.h"

class TouchControls
{
public:
    // DS key bits pressed by a finger at `pt` (window coordinates); 0 = not on a control.
    // faceButtons = false: A/B/X/Y aren't there (the battle panel's buttons are).
    melonDS::u32 hit(QPointF pt, int w, int h, bool faceButtons) const;
    static constexpr melonDS::u32 KeyFastForward = 1 << 16;   // not a DS key: toggles fast forward
    static constexpr melonDS::u32 KeyTouchScreen = 1 << 17;   // not a DS key: shows / hides the touch screen
    // `held` = DS key bits currently held through the controls (drawn pressed)
    // menuX = X stands in for the round menu button (AppShell::menuKeyX): drawn in its colours
    // rosa = the player is Rosa: what is held is pink in the new look (TouchControlsLook.h), else blue
    // Today's look draws a cached image of the controls (redrawn only when one of these changes)
    void paint(QPainter& p, int w, int h, melonDS::u32 held, bool faceButtons, bool fastForward, bool menuX, bool rosa);
    // tests: which look they have now, and the place of each button that can be tapped
    // {"look": "new" | "today", "buttons": {"L": [x, y, w, h], ...}}
    QJsonObject state(int w, int h, bool faceButtons) const;
    // the part of the window no control covers (between the D-pad / L / Select column on the
    // left and the A B X Y / R / Start column on the right, under the top centre button):
    // overlays lay themselves out in it so they never sit under a button
    static QRectF SafeArea(int w, int h);
    // The new game's start (the professor, boy / girl, names, Hugh; 2026-12-03, the lead): one
    // area for the text box, menus and the name keyboard on every screen, whether the controls
    // show or not: between where the controls' columns are, centred in the window (the wider of
    // the two cutout sides taken off both), so nothing grows or shrinks as screens change.
    static QRectF IntroArea(int w, int h);

    // The on-screen stick in place of the D-pad (Settings -> Controls "On-screen left", IronStick
    // Settings::touchStick: 0 the D-pad, 1 a stick where the thumb lands in the left area, 2 a
    // stick that stays put; docs/CONTROLLER.md "The on-screen stick"). ScreenPanel hands it the
    // finger; the value goes to the emulator thread through IronStick::TouchSet. One stick for
    // the app (GUI thread only), so panel_shot pictures show it as the window does.
    static int StickMode();
    // a finger landing at `pt` takes the stick (the left area when floating, the base when fixed)
    bool stickZone(QPointF pt, int w, int h) const;
    void stickStart(int finger, QPointF pt, int w, int h);
    void stickMove(QPointF pt);
    static void StickEnd();
    static const IronStick::TouchStick& Stick();

    // The phone's screen edges that can't show things well, in window units: the camera cutout's
    // band on each side (Android's DisplayCutout safe insets) and the radius of its rounded
    // corners (RoundedCorner, Android 12+). All 0 on a PC. Read from Android by ReadAndroidInsets
    // (ScreenPanel, about once a second: turning the phone over moves the cutout to the other side
    // without resizing the window); the controls, SafeArea and FullArea keep clear of them.
    struct ScreenInsets
    {
        qreal left = 0, top = 0, right = 0, bottom = 0, corner = 0;
        bool operator==(const ScreenInsets& o) const
        { return left == o.left && top == o.top && right == o.right && bottom == o.bottom && corner == o.corner; }
    };
    static void SetInsets(const ScreenInsets& in);
    static ScreenInsets Insets();
    // how far in from both edges a corner control sits to clear a rounded corner (a rectangle's
    // corner is inside the arc once it's r (1 - 1/sqrt 2) ~ 0.3 r in from each edge)
    static qreal CornerMargin();
    // the whole window less the cutout (for screens that hide the controls and use everything)
    static QRectF FullArea(int w, int h);
    // upright: where the battle's area starts under the DS's view (the battle panel, the intro's
    // message; the round button and a test battle's quick bar sit by it): as tall as the battle UI
    // needs (BattlePanel's dock(): s = width / 192 * 0.85), at the bottom of FullArea, never over
    // the DS's view (the top 0.80 of the width)
    static qreal BattleTop(int w, int h);
    // Where a phone page's content may go (2026-12-03, the lead: pages ran into the rounded
    // corner and left an empty band by the cutout): the window less the cutout band(s), less the
    // corners' arcs (each corner of this rect sits inside its arc) and `margin` more all round.
    // Backgrounds may still fill the whole window; buttons and text stay in here.
    static QRectF ContentArea(int w, int h, qreal margin = 6);
    // A full-window page's place: ContentArea on a phone (Android / IRON_PHONE_LAYOUT), else
    // FullArea (a PC: the whole window, unchanged)
    static QRectF PageArea(int w, int h);
    // The same place for a page in the new look, which on a phone can do with `low` rows (UiRoom.h). Outside the menus,
    // whose pages ask their canvas (Canvas::room)
    static UiRoom PageRoom(int w, int h, int low);
    static bool PhoneLayout();
    // the buttons have their new look while the phone is held sideways: see-through or solid (Settings::touchSolid) in
    // place of the stick's look (Settings::touchLook), which only today's have. Any thread
    static bool NewLook();
    // portrait: the feature menu button's place (right of fast forward, on the Touch screen line)
    static QRectF PortraitMenuSpot(int w, int h);
#ifdef __ANDROID__
    static ScreenInsets ReadAndroidInsets(qreal devicePixelRatio);
#endif

private:
    static constexpr melonDS::u32 KeyA = 1 << 0, KeyB = 1 << 1, KeySelect = 1 << 2, KeyStart = 1 << 3, KeyRight = 1 << 4,
                                  KeyLeft = 1 << 5, KeyUp = 1 << 6, KeyDown = 1 << 7, KeyR = 1 << 8, KeyL = 1 << 9,
                                  KeyX = 1 << 10, KeyY = 1 << 11;
    // face buttons around their centre, like the DS: X top, A right, B bottom, Y left
    static constexpr QPointF FaceDir[4] = {QPointF(0, -1), QPointF(1, 0), QPointF(0, 1), QPointF(-1, 0)};
    static constexpr melonDS::u32 FaceKey[4] = {KeyX, KeyA, KeyB, KeyY};
    // today's look (TouchControlsPaint.cpp): the buttons (paint() keeps their picture), and the stick
    // every frame (it moves with the finger), not cached
    void draw(QPainter& p, int w, int h, melonDS::u32 held, bool faceButtons, bool fastForward, bool menuX) const;
    void drawStick(QPainter& p, int w, int h) const;
    // the new look's (TouchControlsLook.h), held sideways: its parts, or null: today's
    static const RomArt* LookArt(int w, int h);
    QImage cache;
    int cacheW = 0, cacheH = 0;
    melonDS::u32 cacheHeld = ~0u;
    bool cacheFace = false, cacheFF = false, cacheMenuX = false;
    int cacheStick = -1;
    ScreenInsets cacheInsets;
    qreal cacheDpr = 0;
    struct Layout
    {
        QPointF dpad; qreal dpadR;
        QPointF face; qreal faceOff, faceR;
        // B is the run button: bigger than A / X / Y and a little further out (2026-12-05)
        qreal faceRB, faceOffB;
        qreal radiusOf(int i) const { return i == 2 ? faceRB : faceR; }
        qreal offsetOf(int i) const { return i == 2 ? faceOffB : faceOff; }
        QRectF l, r, select, start, ff, touchScreen;
        QRectF stickArea;   // a floating stick starts where a finger lands in it (the left column)
    };
    // newLook: some buttons have the approved picture's size (TouchControlsLook.h). What is drawn is what is tapped
    Layout layout(int w, int h, bool newLook = false) const;
    // the stick as it is to be drawn: where it is and what the game gets of it
    struct StickShown { bool on; QPointF base, knob; int dir; bool run; qreal runAt; };   // base: its middle; knob: from there, in radii; runAt: in radii
    static StickShown ShownStick(const Layout& L);
    static TouchControlsView ButtonsOf(const Layout& L, melonDS::u32 held, bool faceButtons);   // the new look's, without the stick
};

#endif
