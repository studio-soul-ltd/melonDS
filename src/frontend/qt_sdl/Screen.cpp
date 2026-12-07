/*
    Copyright 2016-2025 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#include <string.h>

#include <optional>
#include <algorithm>
#include <cmath>

#include <QPaintEvent>
#include <QPainter>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QTimer>
#ifdef __ANDROID__
#include <QJniObject>
#include <QCoreApplication>
#endif

#include <QDateTime>

#include "OpenGLSupport.h"
#include "duckstation/gl/context.h"

#include "main.h"
#include "EmuInstance.h"
#include "EmuThread.h"

#include "NDS.h"
#include "GPU.h"
#include "GPU3D_Soft.h"
#include "GPU3D_OpenGL.h"
#include "Platform.h"
#include "Config.h"

#include "main_shaders.h"
#include "FieldPopups.h"
#include "MenuScreens.h"   // (MenuStyle::SelectionRecordBegin: the panel's parts)
#include "IronFx.h"
#include "IronStickGame.h"
#include "OSD_shaders.h"
#include "font.h"
#include "version.h"

using namespace melonDS;

#if !defined(_WIN32) && !defined(APPLE)
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
using namespace QNativeInterface;
#else
#include <qpa/qplatformnativeinterface.h>
#endif
#endif


const u32 kOSDMargin = 6;
const int kLogoWidth = 192;


#ifdef __ANDROID__
// Duotone: the name screen draws its own keys; its keyboard key (2026-11-28) asks for the phone's
// own keyboard instead, and what that types goes to the name card like a PC keyboard
// (BattlePanel::typeKey: letters, Backspace, Enter = Done). Suggestions are off so each letter
// is committed at once; the card moves above the keyboard. Closing the phone's keyboard (its
// back / hide key) brings our keys back.
void ScreenPanel::imeCheck()
{
    QString name;
    bool up = emuInstance->battlePanel.namingName(name) && emuInstance->battlePanel.namingPhoneKeyboard();
    QInputMethod* im = QGuiApplication::inputMethod();
    if (up != imeUp)
    {
        imeUp = up;
        setAttribute(Qt::WA_InputMethodEnabled, up);
        imeSeen = false;
        if (up)
        {
            setFocus(Qt::OtherFocusReason);
            imeName = name;
            im->update(Qt::ImQueryAll);
            im->show();
        }
        else
        {
            im->hide();
            emuInstance->battlePanel.setKeyboardTop(0);
        }
    }
    if (!up) return;
    if (im->isVisible()) imeSeen = true;
    else if (imeSeen)
    {
        // dismissed: our keys again (the next imeCheck sees it's no longer wanted)
        imeSeen = false;
        emuInstance->battlePanel.namingPhoneKeyboardOff();
        return;
    }
    if (name != imeName) { imeName = name; im->update(Qt::ImSurroundingText | Qt::ImCursorPosition | Qt::ImAnchorPosition); }
    QRectF kb = im->keyboardRectangle();
    int top = (im->isVisible() && kb.height() > 0) ? (int)mapFromGlobal(kb.topLeft().toPoint()).y() : 0;
    emuInstance->battlePanel.setKeyboardTop(top);
}

QVariant ScreenPanel::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (!imeUp) return QWidget::inputMethodQuery(query);
    switch (query)
    {
    case Qt::ImEnabled: return true;
    case Qt::ImHints: return (int)(Qt::ImhNoPredictiveText | Qt::ImhSensitiveData);
    case Qt::ImSurroundingText: return imeName;
    case Qt::ImCursorPosition:
    case Qt::ImAnchorPosition: return (int)imeName.size();
    case Qt::ImEnterKeyType: return (int)Qt::EnterKeyDone;
    case Qt::ImCursorRectangle: return QRect(width() / 2, height() / 4, 1, 20);
    default: return QWidget::inputMethodQuery(query);
    }
}

void ScreenPanel::inputMethodEvent(QInputMethodEvent* event)
{
    if (!imeUp) { event->ignore(); return; }
    // a delete before the cursor comes as a replacement of the text before it
    if (event->replacementStart() < 0 && event->replacementLength() > 0)
        for (int i = 0; i < std::min<int>(-event->replacementStart(), event->replacementLength()); i++)
            emuInstance->battlePanel.typeKey(QString(), Qt::Key_Backspace);
    QString text = event->commitString();
    if (text.contains('\n')) { text.remove('\n'); if (!text.isEmpty()) emuInstance->battlePanel.typeKey(text, 0); emuInstance->battlePanel.typeKey(QString(), Qt::Key_Return); }
    else if (!text.isEmpty()) emuInstance->battlePanel.typeKey(text, 0);
    event->accept();
}
#endif

#ifdef __ANDROID__
// Duotone: the phone's screen stays on while a game runs (FLAG_KEEP_SCREEN_ON on the activity's
// window), so it never times out mid battle, in a cutscene or while played with a controller; the
// flag is cleared when the game is paused (or not running) and Android drops it by itself when
// the app goes to the background (it belongs to the window). Checked every 100 ms with the
// cutout (the ScreenPanel timer); the window is changed on Android's UI thread, only on a change.
void ScreenPanel::keepScreenOnCheck()
{
    EmuThread* t = emuInstance ? emuInstance->getEmuThread() : nullptr;
    const bool want = t && t->emuIsRunning()
        && QGuiApplication::applicationState() == Qt::ApplicationActive;
    if (want == keepScreenOn) return;
    keepScreenOn = want;
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([want] {
        QJniObject activity = QNativeInterface::QAndroidApplication::context();
        if (!activity.isValid() || !QNativeInterface::QAndroidApplication::isActivityContext()) return;
        QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (!window.isValid()) return;
        const jint FLAG_KEEP_SCREEN_ON = 0x80;
        if (want) window.callMethod<void>("addFlags", "(I)V", FLAG_KEEP_SCREEN_ON);
        else window.callMethod<void>("clearFlags", "(I)V", FLAG_KEEP_SCREEN_ON);
    });
}
#endif

ScreenPanel::ScreenPanel(QWidget* parent) : QWidget(parent)
{
    setMouseTracking(true);
    setAttribute(Qt::WA_AcceptTouchEvents);
#ifdef __ANDROID__
    showTouchControls = true;   // Duotone: no keyboard or gamepad on a phone
    {
        QTimer* ime = new QTimer(this);
        connect(ime, &QTimer::timeout, this, [this] {
            imeCheck();
            // the cutout and rounded corners (TouchControls::ReadAndroidInsets): at once, then
            // about once a second (turning the phone over moves the cutout to the other side)
            if (insetTicks-- <= 0)
            {
                insetTicks = 10;
                TouchControls::ScreenInsets in = TouchControls::ReadAndroidInsets(devicePixelRatioF());
                if (!(in == TouchControls::Insets())) { TouchControls::SetInsets(in); update(); }
            }
            keepScreenOnCheck();
        });
        ime->start(100);
    }
#else
    // Duotone tests / trying the phone's controls on a PC: the on-screen buttons and stick shown
    // (the native view draws them; panel_shot `controls` too), the mouse = one finger
    showTouchControls = qEnvironmentVariableIntValue("IRON_TOUCH_CONTROLS") == 1;
#endif

    QWidget* w = parent;
    for (;;)
    {
        mainWindow = qobject_cast<MainWindow*>(w);
        if (mainWindow) break;
        w = w->parentWidget();
        if (!w) break;
    }

    emuInstance = mainWindow->getEmuInstance();

    mouseHide = false;
    mouseHideDelay = 0;

    QTimer* mouseTimer = setupMouseTimer();
    connect(mouseTimer, &QTimer::timeout, [=] { if (mouseHide) setCursor(Qt::BlankCursor);});

    osdEnabled = false;
    osdID = 1;
    
    loadConfig();
    setFilter(mainWindow->getWindowConfig().GetBool("ScreenFilter"));

    splashLogo = QPixmap(":/melon-logo");

    strncpy(splashText[0].text, "File->Open ROM...", 256);
    splashText[0].id = 0x80000000;
    splashText[0].color = 0;
    splashText[0].rendered = false;
    splashText[0].rainbowstart = -1;

    strncpy(splashText[1].text, "to get started", 256);
    splashText[1].id = 0x80000001;
    splashText[1].color = 0;
    splashText[1].rendered = false;
    splashText[1].rainbowstart = -1;

    std::string url = MELONDS_URL;
    int urlpos = url.find("://");
    urlpos = (urlpos == std::string::npos) ? 0 : urlpos+3;
    strncpy(splashText[2].text, url.c_str() + urlpos, 256);
    splashText[2].id = 0x80000002;
    splashText[2].color = 0;
    splashText[2].rendered = false;
    splashText[2].rainbowstart = -1;
}

ScreenPanel::~ScreenPanel()
{
    mouseTimer->stop();
    delete mouseTimer;
}

void ScreenPanel::loadConfig()
{
    auto& cfg = mainWindow->getWindowConfig();
    
    screenRotation = cfg.GetInt("ScreenRotation");
    screenGap = cfg.GetInt("ScreenGap");
    screenLayout = cfg.GetInt("ScreenLayout");
    screenSwap = cfg.GetBool("ScreenSwap");
    screenSizing = cfg.GetInt("ScreenSizing");
    integerScaling = cfg.GetBool("IntegerScaling");
    screenAspectTop = cfg.GetInt("ScreenAspectTop");
    screenAspectBot = cfg.GetInt("ScreenAspectBot");
}

void ScreenPanel::setFilter(bool filter)
{
    this->filter = filter;
}

void ScreenPanel::setMouseHide(bool enable, int delay)
{
    mouseHide = enable;
    mouseHideDelay = delay;

    mouseTimer->setInterval(mouseHideDelay);
}

void ScreenPanel::startSlide(int dir)
{
    if (!slideTimer)
    {
        slideTimer = new QTimer(this);
        slideTimer->setInterval(16);
        connect(slideTimer, &QTimer::timeout, this, &ScreenPanel::slideTick);
    }
    slideDir = dir;
    slideClock.start();
    slideTimer->start();
}

void ScreenPanel::slideTick()
{
    float t = std::min(1.f, slideClock.elapsed() / 260.f);
    // opening eases out (fast, then settles), closing eases in (starts gently, drops away)
    overlaySlide = slideDir > 0 ? 1.f - (1.f - t) * (1.f - t) * (1.f - t) : 1.f - t * t * t;
    bool closing = slideDir < 0;
    if (t >= 1.f)
    {
        slideTimer->stop();
        slideDir = 0;
    }
    setupScreenLayout();
    update();
    if (t >= 1.f && closing)
    {
        overlaySlide = 1.f;   // (the next opening starts from 0 again)
        QMetaObject::invokeMethod(mainWindow, "ironToggleSwap", Qt::QueuedConnection);
    }
}

bool ScreenPanel::closeOverlayAnimated()
{
    if (!portraitOverlay || slideDir < 0) return slideDir < 0;   // (already sliding down: wait for it)
    startSlide(-1);
    return true;
}

void ScreenPanel::setupScreenLayout()
{
    int w = width();
    int h = height();

    int sizing = screenSizing;
    if (sizing == screenSizing_Auto) sizing = autoScreenSizing;

    float aspectTop, aspectBot;

    for (auto ratio : aspectRatios)
    {
        if (ratio.id == screenAspectTop)
            aspectTop = ratio.ratio;
        if (ratio.id == screenAspectBot)
            aspectBot = ratio.ratio;
    }

    // Duotone: "window" = the window's shape, also taller than 4:3 (portrait, 2026-11-25: the
    // game's cameras then show more below, src/code/field/widescreen.cpp); 1:4 at the most
    if (aspectTop == 0)
        aspectTop = std::max(0.1875f, ((float) w / h) / (4.f / 3.f));

    if (aspectBot == 0)
        aspectBot = std::max(0.1875f, ((float) w / h) / (4.f / 3.f));

    // Duotone portrait: the touch screen overlay slides up when it's turned on
    const bool portrait = h > w;
    const bool overlayOn = sizing == screenSizing_TopOnly && screenSwap;
    if (overlayOn && !lastOverlayOn && portrait && slideDir == 0) { overlaySlide = 0.f; startSlide(+1); }
    lastOverlayOn = overlayOn;
    portraitOverlay = portrait && overlayOn;
    layout.OverlaySlide = portrait ? overlaySlide : 1.f;

    layout.Setup(w, h,
                static_cast<ScreenLayoutType>(screenLayout),
                static_cast<ScreenRotation>(screenRotation),
                static_cast<ScreenSizing>(sizing),
                screenGap,
                integerScaling != 0,
                screenSwap != 0,
                aspectTop,
                aspectBot);

    numScreens = layout.GetScreenTransforms(screenMatrix[0], screenKind);

    // Duotone: where the top screen is in the window (DS pixels -> window), for overlays
    // drawn over things in the game's picture (the co-op partner's name tag)
    {
        bool shown = false;
        QTransform top;
        for (int i = 0; i < numScreens; i++)
            if (screenKind[i] == 0)
            {
                const float* m = screenMatrix[i];
                top.setMatrix(m[0], m[1], 0.f, m[2], m[3], 0.f, m[4], m[5], 1.f);
                shown = true;
            }
        emuInstance->battlePanel.setTopScreen(top, shown);
        // Engine 9: the affix screens draw over the top screen while no touch screen overlay covers
        // it ("top only" with the swap off, or the screens side by side)
        {
            QRectF topRect, botRect;
            for (int i = 0; i < numScreens; i++)
            {
                const float* m = screenMatrix[i];
                const QRectF r = QTransform(m[0], m[1], 0.f, m[2], m[3], 0.f, m[4], m[5], 1.f).mapRect(QRectF(0, 0, 256, 192));
                if (screenKind[i] == 0) topRect = r;
                if (screenKind[i] == 1) botRect = r;
            }
            // (an overlay covers a real part of the top screen; screens side by side or stacked
            // can touch with a fraction of a pixel in common at some window sizes, which read as
            // "covered" and the summary was the game's own at those sizes: 2026-12-01)
            const QRectF common = topRect.intersected(botRect);
            const bool overlay = !topRect.isEmpty() && !botRect.isEmpty() && common.width() > 2 && common.height() > 2;
            emuInstance->battlePanel.setTopOnly(!topRect.isEmpty() && !overlay, overlay, topRect, botRect);
        }
        // the shape each screen is shown at (width / height in the window; 0 = not shown), so
        // the game's 3D cameras fill it (src/code/field/widescreen.cpp)
        float shownAspect[2] = {0, 0};
        for (int i = 0; i < numScreens; i++)
        {
            const float* m = screenMatrix[i];
            float wx = 256.f * std::hypot(m[0], m[1]), hy = 192.f * std::hypot(m[2], m[3]);
            if (hy > 0 && screenKind[i] >= 0 && screenKind[i] <= 1) shownAspect[screenKind[i]] = wx / hy;
        }
        emuInstance->battlePanel.setScreenAspects(shownAspect[0], shownAspect[1]);
        // portrait: where the touch screen is (the panel draws its frame round it)
        QRectF touchRect;
        for (int i = 0; i < numScreens && portraitOverlay; i++)
            if (screenKind[i] == 1)
            {
                const float* m = screenMatrix[i];
                QTransform t(m[0], m[1], 0.f, m[2], m[3], 0.f, m[4], m[5], 1.f);
                touchRect = t.mapRect(QRectF(0, 0, 256, 192));
            }
        emuInstance->battlePanel.setTouchOverlay(touchRect);
    }

    calcSplashLayout();
}

QSize ScreenPanel::screenGetMinSize(int factor = 1)
{
    bool isHori = (screenRotation == screenRot_90Deg
        || screenRotation == screenRot_270Deg);
    int gap = screenGap * factor;

    int w = 256 * factor;
    int h = 192 * factor;

    if (screenSizing == screenSizing_TopOnly
        || screenSizing == screenSizing_BotOnly)
    {
        return QSize(w, h);
    }

    if (screenLayout == screenLayout_Natural)
    {
        if (isHori)
            return QSize(h+gap+h, w);
        else
            return QSize(w, h+gap+h);
    }
    else if (screenLayout == screenLayout_Vertical)
    {
        if (isHori)
            return QSize(h, w+gap+w);
        else
            return QSize(w, h+gap+h);
    }
    else if (screenLayout == screenLayout_Horizontal)
    {
        if (isHori)
            return QSize(h+gap+h, w);
        else
            return QSize(w+gap+w, h);
    }
    else // hybrid
    {
        if (isHori)
            return QSize(h+gap+h, 3*w + (int)ceil((4*gap) / 3.0));
        else
            return QSize(3*w + (int)ceil((4*gap) / 3.0), h+gap+h);
    }
}

void ScreenPanel::onScreenLayoutChanged()
{
    loadConfig();

    setMinimumSize(screenGetMinSize());
    setupScreenLayout();
}

void ScreenPanel::onAutoScreenSizingChanged(int sizing)
{
    autoScreenSizing = sizing;
    if (screenSizing != screenSizing_Auto) return;

    setupScreenLayout();
}

void ScreenPanel::resizeEvent(QResizeEvent* event)
{
    setupScreenLayout();
    QWidget::resizeEvent(event);
}

void ScreenPanel::mousePressEvent(QMouseEvent* event)
{
    event->accept();
    if (!emuInstance->emuIsActive()) { touching = false; return; }
    if (event->button() != Qt::LeftButton) return;
    // Duotone: the phone's on-screen controls shown on a PC (IRON_TOUCH_CONTROLS): the mouse is a finger
    if (showTouchControls) { mouseFinger = true; fingers({{0, QPointF(event->pos()), true, false}}, false, false); return; }

    // Duotone: stat training takes the mouse like a finger
    if (emuInstance->battlePanel.trainingOpen())
    {
        emuInstance->battlePanel.trainingTouch({{0, QPointF(event->pos())}});
        mouseTraining = true;
        return;
    }
    // Duotone: clicks on the battle panel go to the panel, not the touch screen
    if (emuInstance->battlePanel.click(event->pos().x(), event->pos().y())) { mouseOnPanel = true; return; }

    int x = event->pos().x();
    int y = event->pos().y();

    if (layout.GetTouchCoords(x, y, false))
    {
        touching = true;
        emuInstance->touchScreen(x, y);
    }
    else emuInstance->battlePanel.tapAnywhere();   // Duotone: a click anywhere moves a message on
}

void ScreenPanel::mouseReleaseEvent(QMouseEvent* event)
{
    event->accept();
    if (!emuInstance->emuIsActive()) { touching = false; return; }
    if (event->button() != Qt::LeftButton) return;
    if (mouseFinger) { mouseFinger = false; fingers({{0, QPointF(event->pos()), false, true}}, true, false); return; }
    if (mouseTraining) { mouseTraining = false; emuInstance->battlePanel.trainingTouch({}); return; }
    if (mouseOnPanel) { mouseOnPanel = false; emuInstance->battlePanel.release(event->pos().x(), event->pos().y()); return; }

    if (touching)
    {
        touching = false;
        emuInstance->releaseScreen();
    }
}

void ScreenPanel::mouseMoveEvent(QMouseEvent* event)
{
    event->accept();

    showCursor();

    if (!emuInstance->emuIsActive()) return;
    if (mouseFinger) { fingers({{0, QPointF(event->pos()), false, false}}, false, true); return; }
    if (mouseTraining) { emuInstance->battlePanel.trainingTouch({{0, QPointF(event->pos())}}); return; }
    if (mouseOnPanel) { emuInstance->battlePanel.drag(event->pos().x(), event->pos().y()); return; }
    //if (!(event->buttons() & Qt::LeftButton)) return;
    if (!touching) return;

    int x = event->pos().x();
    int y = event->pos().y();

    if (layout.GetTouchCoords(x, y, true))
    {
        emuInstance->touchScreen(x, y);
    }
}

// Duotone: the mouse wheel scrolls the shop / bag grids
void ScreenPanel::wheelEvent(QWheelEvent* event)
{
    static int acc = 0;
    acc += event->angleDelta().y();
    int steps = 0;
    while (acc >= 120) { acc -= 120; steps--; }
    while (acc <= -120) { acc += 120; steps++; }
    if (steps) emuInstance->battlePanel.wheel(steps);
    event->accept();
}

void ScreenPanel::tabletEvent(QTabletEvent* event)
{
    event->accept();
    if (!emuInstance->emuIsActive()) { touching = false; return; }

    switch(event->type())
    {
    case QEvent::TabletPress:
    case QEvent::TabletMove:
        {
#if QT_VERSION_MAJOR == 6
            int x = event->position().x();
            int y = event->position().y();
#else
            int x = event->x();
            int y = event->y();
#endif

            if (layout.GetTouchCoords(x, y, event->type()==QEvent::TabletMove))
            {
                touching = true;
                emuInstance->touchScreen(x, y);
            }
        }
        break;
    case QEvent::TabletRelease:
        if (touching)
        {
            emuInstance->releaseScreen();
            touching = false;
        }
        break;
    default:
        break;
    }
}

void ScreenPanel::touchEvent(QTouchEvent* event)
{
#if QT_VERSION_MAJOR == 6
    if (event->device()->type() == QInputDevice::DeviceType::TouchPad)
        return;
#endif

    event->accept();
    std::vector<Finger> pts;
#if QT_VERSION_MAJOR == 6
    for (const QEventPoint& pt : event->points())
        pts.push_back({pt.id(), pt.position(), pt.state() == QEventPoint::Pressed, pt.state() == QEventPoint::Released});
#else
    for (const QTouchEvent::TouchPoint& pt : event->touchPoints())
        pts.push_back({pt.id(), pt.pos(), pt.state() == Qt::TouchPointPressed, pt.state() == Qt::TouchPointReleased});
#endif
    const bool ended = event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel;
    fingers(pts, ended, event->type() == QEvent::TouchUpdate);
}

// Duotone: the fingers of one touch event (or a test's, IronControl `touch`, or the mouse on a PC
// with the on-screen controls shown: IRON_TOUCH_CONTROLS). ended = TouchEnd / TouchCancel (every
// finger is up), isUpdate = TouchUpdate.
void ScreenPanel::fingers(const std::vector<Finger>& pts, bool ended, bool isUpdate)
{
    if (!emuInstance->emuIsActive())
    {
        touching = false;
        pointerId = -1;
        touchHeld = 0;
        fingerKeys.clear();
        fingersDown.clear();
        stickRelease();
        emuInstance->touchInputMask = 0xFFF;
        return;
    }

    // Duotone: stat training has its own touch targets: every finger goes to it
    if (emuInstance->battlePanel.trainingOpen())
    {
        std::vector<std::pair<int, QPointF>> down;
        for (const Finger& pt : pts)
            if (!pt.released) down.push_back({pt.id, pt.pos});
        if (ended) down.clear();
        emuInstance->battlePanel.trainingTouch(down);
        touchHeld = 0;
        stickRelease();
        emuInstance->touchInputMask = 0xFFF;
        return;
    }

    // Duotone: every finger on an on-screen button holds that DS key; the first other
    // finger is the pointer: it goes to the overlays (battle panel, menus, text boxes) and,
    // if they don't take it, touches the DS screen.
    bool face = !emuInstance->battlePanel.menuShown();
    u32 held = 0;
    // the on-screen stick (TouchControls::StickMode, docs/CONTROLLER.md "The on-screen stick"):
    // one finger holds it; it lets go when the controls hide (a battle, a menu, a choice screen)
    const bool controlsUp = showTouchControls && !emuInstance->battlePanel.hidesControls() && !portraitOverlay;
    const bool stickOn = controlsUp && TouchControls::StickMode() != 0;
    if (!stickOn) stickRelease();
    for (const Finger& pt : pts)
    {
        QPointF pos = pt.pos;
        int id = pt.id;
        bool released = pt.released;
        bool pressed = pt.pressed;
        int x = (int)pos.x(), y = (int)pos.y();
        if (released) { fingersDown.erase(id); fingerKeys.erase(id); }
        else fingersDown.insert(id);
        if (TouchControls::Stick().active && id == TouchControls::Stick().finger)
        {
            if (released) TouchControls::StickEnd();
            else touchControls.stickMove(pos, width(), height());
            continue;
        }
        if (id == pointerId)
        {
            if (released)
            {
                if (pointerOnDS) emuInstance->releaseScreen();
                if (pointerOnPanel) emuInstance->battlePanel.release(x, y);
                pointerOnPanel = false;
                pointerId = -1;
                pointerOnDS = false;
                touching = false;
            }
            else if (pointerOnPanel)
                emuInstance->battlePanel.drag(x, y);
            else if (pointerOnDS && layout.GetTouchCoords(x, y, true))
                emuInstance->touchScreen(x, y);
            continue;
        }
        if (released) continue;
        bool overlay = pressed && pointerId < 0 && emuInstance->battlePanel.wantsPoint(x, y);
        // (a choice screen hides the controls and takes every touch: swipes and taps)
        u32 keys = (controlsUp && !overlay) ? touchControls.hit(pos, width(), height(), face) : 0;
        // hidden for a controller (IronStick::PadHidesTouch): a touch where one would be brings
        // them back and presses nothing
        if (keys && IronStick::PadHidesTouch()) { IronStick::PadShowTouch(); continue; }
        if (keys) { fingerKeys[id] = keys; continue; }
        fingerKeys.erase(id);   // (slid off its button)
        // a finger landing in the stick's place takes the stick (buttons there come first)
        if (pressed && stickOn && !overlay && !TouchControls::Stick().active && touchControls.stickZone(pos, width(), height()))
        {
            if (IronStick::PadHidesTouch()) { IronStick::PadShowTouch(); continue; }
            touchControls.stickStart(id, pos, width(), height());
            continue;
        }
        if (pressed && pointerId < 0)
        {
            pointerId = id;
            pointerOnDS = false;
            if (emuInstance->battlePanel.click(x, y))
            {
                pointerOnPanel = true;
#ifdef __ANDROID__
                if (imeUp) QGuiApplication::inputMethod()->show();   // dismissed: a tap brings it back
#endif
                continue;
            }
            if (layout.GetTouchCoords(x, y, false))
            {
                pointerOnDS = true;
                touching = true;
                emuInstance->touchScreen(x, y);
            }
            else emuInstance->battlePanel.tapAnywhere();   // a touch anywhere moves a message on
        }
    }
    if (ended) { fingerKeys.clear(); fingersDown.clear(); TouchControls::StickEnd(); }
    // the keys every finger resting on a button holds, including ones this event doesn't list
    for (const auto& [fid, k] : fingerKeys) held |= k;
    // the pointer finger is gone only when it lifted (an event that doesn't list it may just mean
    // it's resting still)
    if (ended || (pointerId >= 0 && !fingersDown.count(pointerId)))
    {
        if (pointerOnDS) emuInstance->releaseScreen();
        if (pointerOnPanel) emuInstance->battlePanel.release(-1, -1);   // lost: lifted nowhere (a held move doesn't fire)
        pointerOnPanel = false;
        pointerId = -1;
        pointerOnDS = false;
        touching = false;
        if (!isUpdate) held = 0;
    }
    // (a stick finger that vanished without a release: let go)
    if (TouchControls::Stick().active && !fingersDown.count(TouchControls::Stick().finger)) TouchControls::StickEnd();
    {
        const IronStick::TouchStick& st = TouchControls::Stick();
        IronStick::TouchSet(st.active, st.x, st.y);
    }
    if (u32 fresh = held & ~touchHeld)
    {
        if (fresh & TouchControls::KeyFastForward) emuInstance->ironFFToggleReq = true;
        if ((fresh & TouchControls::KeyTouchScreen)   // same as the DS X / swap toggle in top-only mode
            && !emuInstance->battlePanel.cgearInstead())   // (Duotone's C-Gear page on the map)
            QMetaObject::invokeMethod(mainWindow, "onMenuButtonPressed", Qt::QueuedConnection);
        if (u32 keys = fresh & 0xFFF) emuInstance->touchPressLatch.fetch_or(keys);
    }
    touchHeld = held;
    emuInstance->touchInputMask = 0xFFF & ~held;
    QWidget::update();
}

// Duotone: the on-screen stick lets go (the controls hid, a game stopped)
void ScreenPanel::stickRelease()
{
    if (!TouchControls::Stick().active) return;
    TouchControls::StickEnd();
    IronStick::TouchSet(false, 0, 0);
}

bool ScreenPanel::event(QEvent* event)
{

    if (event->type() == QEvent::TouchBegin
        || event->type() == QEvent::TouchEnd
        || event->type() == QEvent::TouchUpdate
        || event->type() == QEvent::TouchCancel)
    {
        touchEvent((QTouchEvent*)event);
        return true;
    }
    else if (event->type() == QEvent::FocusIn)
        mainWindow->onFocusIn();
    else if (event->type() == QEvent::FocusOut)
        mainWindow->onFocusOut();

    return QWidget::event(event);
}

void ScreenPanel::showCursor()
{
    mainWindow->panel->setCursor(Qt::ArrowCursor);
    mouseTimer->start();
}

QTimer* ScreenPanel::setupMouseTimer()
{
    mouseTimer = new QTimer();
    mouseTimer->setSingleShot(true);
    mouseTimer->setInterval(mouseHideDelay);
    mouseTimer->start();

    return mouseTimer;
}

int ScreenPanel::osdFindBreakPoint(const char* text, int i)
{
    // i = character that went out of bounds

    for (int j = i; j >= 0; j--)
    {
        if (text[j] == ' ')
            return j;
    }

    return i;
}

void ScreenPanel::osdLayoutText(const char* text, int* width, int* height, int* breaks)
{
    int w = 0;
    int h = 14;
    int totalw = 0;
    int maxw = ((QWidget*)this)->width() - (kOSDMargin*2);
    int lastbreak = -1;
    int numbrk = 0;
    u16* ptr;

    memset(breaks, 0, sizeof(int)*64);

    for (int i = 0; text[i] != '\0'; )
	{
	    int glyphsize;
		if (text[i] == ' ')
		{
			glyphsize = 6;
		}
		else
        {
            u32 ch = text[i];
            if (ch < 0x10 || ch > 0x7E) ch = 0x7F;

            ptr = &::font[(ch-0x10) << 4];
            glyphsize = ptr[0];
            if (!glyphsize) glyphsize = 6;
            else            glyphsize += 2; // space around the character
        }

		w += glyphsize;
		if (w > maxw)
        {
            // wrap shit as needed
            if (text[i] == ' ')
            {
                if (numbrk >= 64) break;
                breaks[numbrk++] = i;
                i++;
            }
            else
            {
                int brk = osdFindBreakPoint(text, i);
                if (brk != lastbreak) i = brk;

                if (numbrk >= 64) break;
                breaks[numbrk++] = i;

                lastbreak = brk;
            }

            w = 0;
            h += 14;
        }
        else
            i++;

        if (w > totalw) totalw = w;
    }

    *width = totalw;
    *height = h;
}

unsigned int ScreenPanel::osdRainbowColor(int inc)
{
    // inspired from Acmlmboard

    if      (inc < 100) return 0xFFFF9B9B + (inc << 8);
    else if (inc < 200) return 0xFFFFFF9B - ((inc-100) << 16);
    else if (inc < 300) return 0xFF9BFF9B + (inc-200);
    else if (inc < 400) return 0xFF9BFFFF - ((inc-300) << 8);
    else if (inc < 500) return 0xFF9B9BFF + ((inc-400) << 16);
    else                return 0xFFFF9BFF - (inc-500);
}

void ScreenPanel::osdRenderItem(OSDItem* item)
{
    int w, h;
    int breaks[64];

    char* text = item->text;
    u32 color = item->color;

    bool rainbow = (color == 0);
    u32 rainbowinc;
    if (item->rainbowstart == -1)
    {
        u32 ticks = (u32) QDateTime::currentMSecsSinceEpoch();
        rainbowinc = ((text[0] * 17) + (ticks * 13)) % 600;
    }
    else
        rainbowinc = (u32)item->rainbowstart;

    color |= 0xFF000000;
    const u32 shadow = 0xE0000000;

    osdLayoutText(text, &w, &h, breaks);

    item->bitmap = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
    u32* bitmap = (u32*)item->bitmap.bits();
    memset(bitmap, 0, w*h*sizeof(u32));

    int x = 0, y = 1;
    u32 maxw = ((QWidget*)this)->width() - (kOSDMargin*2);
    int curline = 0;
    u16* ptr;

    for (int i = 0; text[i] != '\0'; )
	{
	    int glyphsize;
		if (text[i] == ' ')
		{
			x += 6;
		}
		else
        {
            u32 ch = text[i];
            if (ch < 0x10 || ch > 0x7E) ch = 0x7F;

            ptr = &::font[(ch-0x10) << 4];
            int glyphsize = ptr[0];
            if (!glyphsize) x += 6;
            else
            {
                x++;

                if (rainbow)
                {
                    color = osdRainbowColor(rainbowinc);
                    rainbowinc = (rainbowinc + 30) % 600;
                }

                // draw character
                for (int cy = 0; cy < 12; cy++)
                {
                    u16 val = ptr[4+cy];

                    for (int cx = 0; cx < glyphsize; cx++)
                    {
                        if (val & (1<<cx))
                            bitmap[((y+cy) * w) + x+cx] = color;
                    }
                }

                x += glyphsize;
                x++;
            }
        }

		i++;
		if (breaks[curline] && i >= breaks[curline])
        {
            i = breaks[curline++];
            if (text[i] == ' ') i++;

            x = 0;
            y += 14;
        }
    }

    // shadow
    for (y = 0; y < h; y++)
    {
        for (x = 0; x < w; x++)
        {
            u32 val;

            val = bitmap[(y * w) + x];
            if ((val >> 24) == 0xFF) continue;

            if (x > 0)   val  = bitmap[(y * w) + x-1];
            if (x < w-1) val |= bitmap[(y * w) + x+1];
            if (y > 0)
            {
                if (x > 0)   val |= bitmap[((y-1) * w) + x-1];
                val |= bitmap[((y-1) * w) + x];
                if (x < w-1) val |= bitmap[((y-1) * w) + x+1];
            }
            if (y < h-1)
            {
                if (x > 0)   val |= bitmap[((y+1) * w) + x-1];
                val |= bitmap[((y+1) * w) + x];
                if (x < w-1) val |= bitmap[((y+1) * w) + x+1];
            }

            if ((val >> 24) == 0xFF)
                bitmap[(y * w) + x] = shadow;
        }
    }

    item->rainbowend = (int)rainbowinc;
}

void ScreenPanel::osdDeleteItem(OSDItem* item)
{
}

void ScreenPanel::osdSetEnabled(bool enabled)
{
    osdMutex.lock();
    osdEnabled = enabled;
    osdMutex.unlock();
}

void ScreenPanel::osdAddMessage(unsigned int color, const char* text)
{
    if (!osdEnabled) return;

    osdMutex.lock();

    OSDItem item;

    item.id = (osdID++) & 0x7FFFFFFF;
    item.timestamp = QDateTime::currentMSecsSinceEpoch();
    strncpy(item.text, text, 255); item.text[255] = '\0';
    item.color = color;
    item.rendered = false;
    item.rainbowstart = -1;

    osdItems.push_back(item);

    osdMutex.unlock();
}

void ScreenPanel::osdUpdate()
{
    osdMutex.lock();

    qint64 tick_now = QDateTime::currentMSecsSinceEpoch();
    qint64 tick_min = tick_now - 2500;

    for (auto it = osdItems.begin(); it != osdItems.end(); )
    {
        OSDItem& item = *it;

        if ((!osdEnabled) || (item.timestamp < tick_min))
        {
            osdDeleteItem(&item);
            it = osdItems.erase(it);
            continue;
        }

        if (!item.rendered)
        {
            osdRenderItem(&item);
            item.rendered = true;
        }

        it++;
    }

    // render splashscreen text items if needed

    int rainbowinc = -1;
    bool needrecalc = false;

    for (int i = 0; i < 3; i++)
    {
        if (!splashText[i].rendered)
        {
            splashText[i].rainbowstart = rainbowinc;
            osdRenderItem(&splashText[i]);
            splashText[i].rendered = true;
            rainbowinc = splashText[i].rainbowend;
            needrecalc = true;
        }
    }

    osdMutex.unlock();

    if (needrecalc)
        calcSplashLayout();
}

void ScreenPanel::calcSplashLayout()
{
    if (!splashText[0].rendered)
        return;

    osdMutex.lock();

    int w = width();
    int h = height();

    int xlogo = (w - kLogoWidth) / 2;
    int ylogo = (h - kLogoWidth) / 2;

    // top text
    int totalwidth = splashText[0].bitmap.width() + 6 + splashText[1].bitmap.width();
    if (totalwidth >= w)
    {
        // stacked vertically
        splashPos[0].setX((width() - splashText[0].bitmap.width()) / 2);
        splashPos[1].setX((width() - splashText[1].bitmap.width()) / 2);

        int basey = ylogo / 2;
        splashPos[0].setY(basey - splashText[0].bitmap.height() - 1);
        splashPos[1].setY(basey + 1);
    }
    else
    {
        // horizontal
        splashPos[0].setX((w - totalwidth) / 2);
        splashPos[1].setX(splashPos[0].x() + splashText[0].bitmap.width() + 6);

        int basey = (ylogo - splashText[0].bitmap.height()) / 2;
        splashPos[0].setY(basey);
        splashPos[1].setY(basey);
    }

    // bottom text
    splashPos[2].setX((w - splashText[2].bitmap.width()) / 2);
    splashPos[2].setY(ylogo + kLogoWidth + ((ylogo - splashText[2].bitmap.height()) / 2));

    // logo
    splashPos[3].setX(xlogo);
    splashPos[3].setY(ylogo);

    osdMutex.unlock();
}



#ifdef __ANDROID__
static QWidget* MakeIronGLView(ScreenPanelNative* owner);
#endif

ScreenPanelNative::ScreenPanelNative(QWidget* parent) : ScreenPanel(parent)
{
    screen[0] = QImage(256, 192, QImage::Format_RGB32);
    screen[1] = QImage(256, 192, QImage::Format_RGB32);

    screenTrans[0].reset();
    screenTrans[1].reset();
#ifdef __ANDROID__
    AndroidGL::PrepareSurface();
    glView = MakeIronGLView(this);
    glView->setGeometry(rect());
    glView->show();
#endif
}

ScreenPanelNative::~ScreenPanelNative()
{
}

void ScreenPanelNative::setupScreenLayout()
{
    ScreenPanel::setupScreenLayout();

    for (int i = 0; i < numScreens; i++)
    {
        float* mtx = screenMatrix[i];
        screenTrans[i].setMatrix(mtx[0], mtx[1], 0.f,
                                 mtx[2], mtx[3], 0.f,
                                 mtx[4], mtx[5], 1.f);
    }
}

#ifdef __ANDROID__
static QWidget* MakeIronGLView(ScreenPanelNative* owner) { return AndroidGL::CreateView(owner, owner); }

bool ScreenPanelNative::androidFrame(AndroidGL::Frame& f)
{
    auto emuThread = emuInstance->getEmuThread();
    auto nds = emuInstance->getNDS();
    if (!emuThread->emuIsActive() || !nds) return false;
    if (!nds->GPU.GetRenderer3D().Accelerated) return true;   // software: paintContent draws
#ifdef OGLRENDERER_ENABLED
    f.texture = static_cast<GLRenderer&>(nds->GPU.GetRenderer3D()).GetOutputTextureID(emuThread->frontBuffer);
#endif
    f.count = std::min(numScreens, 2);
    for (int i = 0; i < f.count; i++) { f.trans[i] = screenTrans[i]; f.kind[i] = screenKind[i]; }
    f.filter = filter;
    return true;
}

void ScreenPanelNative::resizeEvent(QResizeEvent* event)
{
    ScreenPanel::resizeEvent(event);
    if (glView) glView->setGeometry(rect());
}
#endif

void ScreenPanelNative::paintEvent(QPaintEvent* event)
{
#ifdef __ANDROID__
    if (glView) { glView->update(); return; }
#endif
    QPainter painter(this);
    paintContent(painter, event->rect());
}

void ScreenPanelNative::paintContent(QPainter& painter, const QRect& rect, bool screensDrawn)
{
    // fill background
    if (!screensDrawn) painter.fillRect(rect, QColor::fromRgb(0, 0, 0));

    auto emuThread = emuInstance->getEmuThread();

    if (emuThread->emuIsActive())
    {
        emuInstance->renderLock.lock();
        auto nds = emuInstance->getNDS();

        assert(nds != nullptr);
        emuThread->frontBufferLock.lock();
        int frontbuf = emuThread->frontBuffer;
        if (!nds->GPU.Framebuffer[frontbuf][0] || !nds->GPU.Framebuffer[frontbuf][1])
        {
            emuThread->frontBufferLock.unlock();
            return;
        }

        memcpy(screen[0].scanLine(0), nds->GPU.Framebuffer[frontbuf][0].get(), 256 * 192 * 4);
        memcpy(screen[1].scanLine(0), nds->GPU.Framebuffer[frontbuf][1].get(), 256 * 192 * 4);
        emuThread->frontBufferLock.unlock();

        QRect screenrc(0, 0, 256, 192);

        for (int i = 0; i < numScreens && !screensDrawn; i++)
        {
            painter.setTransform(screenTrans[i]);
            painter.drawImage(screenrc, screen[screenKind[i]]);
        }
        emuInstance->renderLock.unlock();

        // Duotone: the on-screen DS buttons (Android build), then the overlays on top, in
        // window coordinates
        painter.resetTransform();
        // (over stat training / the route Pokedex, which are played with them, they go on top)
        bool controlsOnTop = emuInstance->battlePanel.fullOverlay();
        bool controlsShown = showTouchControls && !emuInstance->battlePanel.trainingOpen()   // training: own targets
                             && !emuInstance->battlePanel.hidesControls()           // choice screens, touch lists: swipes and taps
                             && !portraitOverlay                                    // portrait: the touch screen replaces them
                             && !IronStick::PadHidesTouch();                        // a controller in use (Android)
        if (!controlsShown) stickRelease();   // (the on-screen stick lets go when they hide)
        bool face = !emuInstance->battlePanel.menuShown();
        if (controlsShown && !controlsOnTop) touchControls.paint(painter, width(), height(), touchHeld, face, emuInstance->ironFastForward);
        emuInstance->battlePanel.paint(painter, width(), height());
        if (controlsShown && controlsOnTop) touchControls.paint(painter, width(), height(), touchHeld, face, emuInstance->ironFastForward);
    }

    osdUpdate();

    // Duotone: no melonDS splash (logo, "File->Open ROM...") once our save screen is in use: the
    // moment between picking a save and the game's loading cover stays black (user, 2026-11-25)
    if (!emuThread->emuIsActive() && !emuInstance->ironSlotAsked)
    {
        // splashscreen
        osdMutex.lock();

        painter.drawPixmap(QRect(splashPos[3], QSize(kLogoWidth, kLogoWidth)), splashLogo);

        for (int i = 0; i < 3; i++)
            painter.drawImage(splashPos[i], splashText[i].bitmap);

        osdMutex.unlock();
    }

    if (osdEnabled)
    {
        osdMutex.lock();

        u32 y = kOSDMargin;

        painter.resetTransform();

        for (auto it = osdItems.begin(); it != osdItems.end(); )
        {
            OSDItem& item = *it;

            painter.drawImage(kOSDMargin, y, item.bitmap);

            y += item.bitmap.height();
            it++;
        }

        osdMutex.unlock();
    }
}



ScreenPanelGL::ScreenPanelGL(QWidget* parent) : ScreenPanel(parent)
{
    setAutoFillBackground(false);
    setAttribute(Qt::WA_NativeWindow, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_PaintOnScreen, true);
    setAttribute(Qt::WA_KeyCompression, false);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(screenGetMinSize());

    glInited = false;
}

ScreenPanelGL::~ScreenPanelGL()
{}

bool ScreenPanelGL::createContext()
{
    std::optional<WindowInfo> windowinfo = getWindowInfo();

    // if our parent window is parented to another window, we will
    // share our OpenGL context with that window
    MainWindow* ourwin = (MainWindow*)parentWidget();
    MainWindow* parentwin = (MainWindow*)parentWidget()->parentWidget();
    //if (parentwin)
    if (ourwin->getWindowID() != 0)
    {
        if (windowinfo.has_value())
            if ((glContext = parentwin->getOGLContext()->CreateSharedContext(*windowinfo)))
                glContext->DoneCurrent();
    }
    else
    {
        std::array<GL::Context::Version, 2> versionsToTry = {
                GL::Context::Version{GL::Context::Profile::Core, 4, 3},
                GL::Context::Version{GL::Context::Profile::Core, 3, 2}};
        if (windowinfo.has_value())
            if ((glContext = GL::Context::Create(*windowinfo, versionsToTry)))
                glContext->DoneCurrent();
    }

    return glContext != nullptr;
}

void ScreenPanelGL::setSwapInterval(int intv)
{
    if (!glContext) return;

    glContext->SetSwapInterval(intv);
}

void ScreenPanelGL::initOpenGL()
{
    if (!glContext) return;
    if (glInited) return;

    glContext->MakeCurrent();

    OpenGL::CompileVertexFragmentProgram(screenShaderProgram,
                                         kScreenVS, kScreenFS,
                                         "ScreenShader",
                                         {{"vPosition", 0}, {"vTexcoord", 1}},
                                         {{"oColor", 0}});

    glUseProgram(screenShaderProgram);
    glUniform1i(glGetUniformLocation(screenShaderProgram, "ScreenTex"), 0);

    screenShaderScreenSizeULoc = glGetUniformLocation(screenShaderProgram, "uScreenSize");
    screenShaderTransformULoc = glGetUniformLocation(screenShaderProgram, "uTransform");

    // to prevent bleeding between both parts of the screen
    // with bilinear filtering enabled
    const int paddedHeight = 192*2+2;
    const float padPixels = 1.f / paddedHeight;

    const float vertices[] =
    {
        0.f,   0.f,    0.f, 0.f,
        0.f,   192.f,  0.f, 0.5f - padPixels,
        256.f, 192.f,  1.f, 0.5f - padPixels,
        0.f,   0.f,    0.f, 0.f,
        256.f, 192.f,  1.f, 0.5f - padPixels,
        256.f, 0.f,    1.f, 0.f,

        0.f,   0.f,    0.f, 0.5f + padPixels,
        0.f,   192.f,  0.f, 1.f,
        256.f, 192.f,  1.f, 1.f,
        0.f,   0.f,    0.f, 0.5f + padPixels,
        256.f, 192.f,  1.f, 1.f,
        256.f, 0.f,    1.f, 0.5f + padPixels
    };

    glGenBuffers(1, &screenVertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, screenVertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glGenVertexArrays(1, &screenVertexArray);
    glBindVertexArray(screenVertexArray);
    glEnableVertexAttribArray(0); // position
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4*4, (void*)(0));
    glEnableVertexAttribArray(1); // texcoord
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4*4, (void*)(2*4));

    glGenTextures(1, &screenTexture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, screenTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, paddedHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    // fill the padding
    u8 zeroData[256*4*4];
    memset(zeroData, 0, sizeof(zeroData));
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 192, 256, 2, GL_RGBA, GL_UNSIGNED_BYTE, zeroData);


    OpenGL::CompileVertexFragmentProgram(osdShader,
                                         kScreenVS_OSD, kScreenFS_OSD,
                                         "OSDShader",
                                         {{"vPosition", 0}},
                                         {{"oColor", 0}});

    glUseProgram(osdShader);
    glUniform1i(glGetUniformLocation(osdShader, "OSDTex"), 0);

    osdScreenSizeULoc = glGetUniformLocation(osdShader, "uScreenSize");
    osdPosULoc = glGetUniformLocation(osdShader, "uOSDPos");
    osdSizeULoc = glGetUniformLocation(osdShader, "uOSDSize");
    osdScaleFactorULoc = glGetUniformLocation(osdShader, "uScaleFactor");
    osdTexScaleULoc = glGetUniformLocation(osdShader, "uTexScale");

    const float osdvertices[6*2] =
    {
        0, 0,
        1, 1,
        1, 0,
        0, 0,
        0, 1,
        1, 1
    };

    glGenBuffers(1, &osdVertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, osdVertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(osdvertices), osdvertices, GL_STATIC_DRAW);

    glGenVertexArrays(1, &osdVertexArray);
    glBindVertexArray(osdVertexArray);
    glEnableVertexAttribArray(0); // position
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void*)(0));

    // splash logo texture
    QImage logo = splashLogo.scaled(kLogoWidth*2, kLogoWidth*2).toImage();
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, logo.width(), logo.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, logo.bits());
    logoTexture = tex;

    transferLayout();
    glInited = true;
}

void ScreenPanelGL::deinitOpenGL()
{
    if (!glContext) return;
    if (!glInited) return;

    glContext->MakeCurrent();

    glDeleteTextures(1, &screenTexture);

    glDeleteVertexArrays(1, &screenVertexArray);
    glDeleteBuffers(1, &screenVertexBuffer);

    glDeleteProgram(screenShaderProgram);
    if (fxProgram) { glDeleteProgram(fxProgram); fxProgram = 0; fxStamp = -1; }   // (Duotone)


    for (const auto& [key, tex] : osdTextures)
    {
        glDeleteTextures(1, &tex);
    }
    osdTextures.clear();

    if (panelTexture) { glDeleteTextures(1, &panelTexture); panelTexture = 0; }
    glDeleteVertexArrays(1, &osdVertexArray);
    glDeleteBuffers(1, &osdVertexBuffer);

    glDeleteTextures(1, &logoTexture);

    glDeleteProgram(osdShader);


    glContext->DoneCurrent();

    lastScreenWidth = lastScreenHeight = -1;
    glInited = false;
}

void ScreenPanelGL::makeCurrentGL()
{
    if (!glContext) return;

    glContext->MakeCurrent();
}

void ScreenPanelGL::releaseGL()
{
    if (!glContext) return;

    glContext->DoneCurrent();
}

void ScreenPanelGL::osdRenderItem(OSDItem* item)
{
    ScreenPanel::osdRenderItem(item);

    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, item->bitmap.width(), item->bitmap.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, item->bitmap.bits());

    osdTextures[item->id] = tex;
}

void ScreenPanelGL::osdDeleteItem(OSDItem* item)
{
    if (osdTextures.count(item->id))
    {
        GLuint tex = osdTextures[item->id];
        glDeleteTextures(1, &tex);
        osdTextures.erase(item->id);
    }

    ScreenPanel::osdDeleteItem(item);
}

// Duotone: the screen effect's program (IronFx.h), built from shaders/ on first use and rebuilt
// when the files change (checked every ~30 frames while an effect runs). A file that doesn't
// compile is reported once (IronFx::ReportError) and the screen is drawn plainly.
bool ScreenPanelGL::useFxProgram()
{
    if (fxProgram && --fxPoll > 0) return true;
    fxPoll = 30;
    long long stamp = IronFx::FilesStamp();
    if (fxProgram && stamp == fxStamp) return true;
    if (!fxProgram && stamp == fxStamp) return false;   // (failed before, nothing changed)
    fxStamp = stamp;
    std::string error;
    std::string fs = IronFx::BuildFragment(false, "fTexcoord", error);
    if (fs.empty()) { IronFx::ReportError(error); return fxProgram != 0; }
    GLuint prog = 0;
    if (!OpenGL::CompileVertexFragmentProgram(prog, kScreenVS, fs, "DuotoneFx",
                                              {{"vPosition", 0}, {"vTexcoord", 1}}, {{"oColor", 0}}))
    {
        IronFx::ReportError("the effect shaders didn't compile (see the log above)");
        return fxProgram != 0;
    }
    if (fxProgram) glDeleteProgram(fxProgram);
    fxProgram = prog;
    return true;
}

void ScreenPanelGL::drawScreenGL()
{
    if (!glContext) return;

    auto emuThread = emuInstance->getEmuThread();

    glContext->MakeCurrent();

    int w = windowInfo.surface_width;
    int h = windowInfo.surface_height;
    float factor = windowInfo.surface_scale;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(false);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glClear(GL_COLOR_BUFFER_BIT);

    glViewport(0, 0, w, h);

    if (emuThread->emuIsActive())
    {
        auto nds = emuInstance->getNDS();

        glUseProgram(screenShaderProgram);
        glUniform2f(screenShaderScreenSizeULoc, w / factor, h / factor);

        int frontbuf = emuThread->frontBuffer;
        glActiveTexture(GL_TEXTURE0);

#ifdef OGLRENDERER_ENABLED
        if (nds->GPU.GetRenderer3D().Accelerated)
        {
            // hardware-accelerated render
            nds->GPU.GetRenderer3D().BindOutputTexture(frontbuf);
        } else
#endif
        {
            // regular render
            glBindTexture(GL_TEXTURE_2D, screenTexture);

            if (nds->GPU.Framebuffer[frontbuf][0] && nds->GPU.Framebuffer[frontbuf][1])
            {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 192, GL_RGBA,
                                GL_UNSIGNED_BYTE, nds->GPU.Framebuffer[frontbuf][0].get());
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 192 + 2, 256, 192, GL_RGBA,
                                GL_UNSIGNED_BYTE, nds->GPU.Framebuffer[frontbuf][1].get());
            }
        }

        screenSettingsLock.lock();

        GLint filter = this->filter ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);

        glBindBuffer(GL_ARRAY_BUFFER, screenVertexBuffer);
        glBindVertexArray(screenVertexArray);

        for (int i = 0; i < numScreens; i++)
        {
            // Duotone: a screen effect running (IronFx.h, e.g. Mega Evolution's burst): the top
            // screen through its program; else (every normal frame) the plain one
            IronFx::Params fx;
            const float* m = screenMatrix[i];
            const float qw = 256.f * std::hypot(m[0], m[1]), qh = 192.f * std::hypot(m[2], m[3]);
            if (screenKind[i] == 0 && qh > 0 && IronFx::Current(qw / qh, fx) && useFxProgram())
            {
                glUseProgram(fxProgram);
                glUniform2f(glGetUniformLocation(fxProgram, "uScreenSize"), w / factor, h / factor);
                glUniformMatrix2x3fv(glGetUniformLocation(fxProgram, "uTransform"), 1, GL_TRUE, screenMatrix[i]);
                glUniform1i(glGetUniformLocation(fxProgram, "ScreenTex"), 0);
                glUniform1f(glGetUniformLocation(fxProgram, "duo_time"), fx.time);
                glUniform2f(glGetUniformLocation(fxProgram, "duo_resolution"), qw * factor, qh * factor);
                glUniform2f(glGetUniformLocation(fxProgram, "duo_scene_size"), qw * factor, qh * factor);
                glUniform1f(glGetUniformLocation(fxProgram, "duo_progress"), fx.progress);
                glUniform2f(glGetUniformLocation(fxProgram, "duo_focus"), fx.focusX, fx.focusY);
                glUniform4f(glGetUniformLocation(fxProgram, "duo_color"), fx.color[0], fx.color[1], fx.color[2], fx.color[3]);
                glUniform1f(glGetUniformLocation(fxProgram, "duo_strength"), fx.strength);
                glUniform1i(glGetUniformLocation(fxProgram, "duo_effect"), fx.effect);
                glUniform4fv(glGetUniformLocation(fxProgram, "duo_spots"), IronFx::MaxSpots, &fx.spots[0][0]);
                glUniform4fv(glGetUniformLocation(fxProgram, "duo_spot_info"), IronFx::MaxSpots, &fx.spotInfo[0][0]);
                // IRON_FX_TIMING=1: the effect's GPU time per frame on stderr (averaged)
                static const bool timing = getenv("IRON_FX_TIMING") != nullptr;
                static GLuint query = 0;
                static double sumMs = 0; static int samples = 0;
                if (timing) { if (!query) glGenQueries(1, &query); glBeginQuery(GL_TIME_ELAPSED, query); }
                glDrawArrays(GL_TRIANGLES, 0, 2 * 3);
                if (timing)
                {
                    glEndQuery(GL_TIME_ELAPSED);
                    GLuint64 ns = 0;
                    glGetQueryObjectui64v(query, GL_QUERY_RESULT, &ns);
                    sumMs += ns / 1e6;
                    if (++samples == 30) { fprintf(stderr, "Duotone fx: GPU %.3f ms a frame (%dx%d px)\n", sumMs / samples, int(qw * factor), int(qh * factor)); sumMs = 0; samples = 0; }
                }
                glUseProgram(screenShaderProgram);
                continue;
            }
            glUniformMatrix2x3fv(screenShaderTransformULoc, 1, GL_TRUE, screenMatrix[i]);
            glDrawArrays(GL_TRIANGLES, screenKind[i] == 0 ? 0 : 2 * 3, 2 * 3);
        }

        screenSettingsLock.unlock();

        // Duotone: battle panel over the screens
        if (emuInstance->battlePanel.isVisible())
        {
            // drawn at physical resolution (sharp on HiDPI); laid out in logical
            // coordinates like mouse events. The OSD shader reads BGRA texels 1:1.
            int lw = int(w / factor), lh = int(h / factor);
            melonDS::u32 ver = emuInstance->battlePanel.version();
            // Only the field popups' animation changed (the item card's turning rays, a fade, the
            // heal note's balls): repaint just their rect into a small picture and upload that
            // (card fqe2x193: the whole window's picture rebuilt every frame took the Mac to
            // ~20 fps). IRON_NO_PANEL_PARTS=1 = the whole picture every time.
            // The animated selection's running rim likewise (card i6jl46o1: an idle battle menu
            // rebuilt the whole picture ~27 times a second for the rim on Fight): its rect from the
            // last whole rebuild (MenuStyle::SelectionRecordBegin). A part whose rect isn't known
            // = the whole picture.
            static const bool noParts = getenv("IRON_NO_PANEL_PARTS") != nullptr;
            const melonDS::u32 popTicks = emuInstance->battlePanel.popupTicks();
            const melonDS::u32 selTicks = emuInstance->battlePanel.selectionTicks();
            const melonDS::u32 base = ver - popTicks - selTicks;
            QRect part;
            if (!noParts && panelTexture && ver != panelVersion && base == panelBase && w == panelW && h == panelH)
            {
                bool known = true;
                if (popTicks != panelPopTicks)
                {
                    const QRect r = emuInstance->battlePanel.popupRect(w, h);
                    known = !r.isEmpty();
                    part |= r;
                }
                if (selTicks != panelSelTicks)
                {
                    known = known && !panelSelRect.isEmpty();
                    part |= panelSelRect;
                }
                part = known ? part & QRect(0, 0, w, h) : QRect();
            }
            if (!part.isEmpty())
            {
                QElapsedTimer t;
                t.start();
                QImage img(part.size(), QImage::Format_ARGB32_Premultiplied);
                img.fill(Qt::transparent);
                {
                    QPainter p(&img);
                    p.translate(-part.topLeft());
                    p.scale(factor, factor);
                    FieldPopups::SetPartialPaint(true);
                    emuInstance->battlePanel.paint(p, lw, lh);
                    FieldPopups::SetPartialPaint(false);
                }
                glBindTexture(GL_TEXTURE_2D, panelTexture);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                glTexSubImage2D(GL_TEXTURE_2D, 0, part.x(), part.y(), part.width(), part.height(), GL_RGBA, GL_UNSIGNED_BYTE, img.constBits());
                emuInstance->battlePanel.noteOverlayPart(t.nsecsElapsed() / 1e6, part.width(), part.height());
                panelVersion = ver; panelPopTicks = popTicks; panelSelTicks = selTicks;
            }
            else if (!panelTexture || ver != panelVersion || w != panelW || h != panelH)
            {
                QElapsedTimer rebuild;   // (timed: BattlePanel::noteOverlay, state overlay_ms)
                rebuild.start();
                QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
                img.fill(Qt::transparent);
                const double clearMs = rebuild.nsecsElapsed() / 1e6;
                {
                    QPainter p(&img);
                    p.scale(factor, factor);
                    MenuStyle::SelectionRecordBegin(&img);
                    emuInstance->battlePanel.paint(p, lw, lh);
                    panelSelRect = MenuStyle::SelectionRecordEnd();
                }
                const double paintMs = rebuild.nsecsElapsed() / 1e6 - clearMs;
                if (!panelTexture)
                {
                    glGenTextures(1, &panelTexture);
                    glBindTexture(GL_TEXTURE_2D, panelTexture);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                }
                glBindTexture(GL_TEXTURE_2D, panelTexture);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.constBits());
                emuInstance->battlePanel.noteOverlay(clearMs, paintMs, rebuild.nsecsElapsed() / 1e6 - clearMs - paintMs, w, h);
                panelVersion = ver; panelW = w; panelH = h; panelBase = base; panelPopTicks = popTicks; panelSelTicks = selTicks;
            }

            glUseProgram(osdShader);
            glUniform2f(osdScreenSizeULoc, w, h);
            glUniform1f(osdScaleFactorULoc, 1.0);
            glUniform1f(osdTexScaleULoc, 1.0);
            glUniform2i(osdPosULoc, 0, 0);
            glUniform2i(osdSizeULoc, panelW, panelH);
            glBindBuffer(GL_ARRAY_BUFFER, osdVertexBuffer);
            glBindVertexArray(osdVertexArray);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, panelTexture);
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glDrawArrays(GL_TRIANGLES, 0, 2*3);
            glDisable(GL_BLEND);
            glUseProgram(0);
        }
    }

    osdUpdate();

    if (!emuThread->emuIsActive() && !emuInstance->ironSlotAsked)   // (Duotone: see the native view)
    {
        // splashscreen
        osdMutex.lock();

        glUseProgram(osdShader);

        glUniform2f(osdScreenSizeULoc, w, h);
        glUniform1f(osdScaleFactorULoc, factor);
        glUniform1f(osdTexScaleULoc, 2.0);

        glBindBuffer(GL_ARRAY_BUFFER, osdVertexBuffer);
        glBindVertexArray(osdVertexArray);

        glActiveTexture(GL_TEXTURE0);

        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        glBindTexture(GL_TEXTURE_2D, logoTexture);
        glUniform2i(osdPosULoc, splashPos[3].x(), splashPos[3].y());
        glUniform2i(osdSizeULoc, kLogoWidth, kLogoWidth);
        glDrawArrays(GL_TRIANGLES, 0, 2*3);

        glUniform1f(osdTexScaleULoc, 1.0);

        for (int i = 0; i < 3; i++)
        {
            OSDItem& item = splashText[i];

            if (!osdTextures.count(item.id))
                continue;

            glBindTexture(GL_TEXTURE_2D, osdTextures[item.id]);
            glUniform2i(osdPosULoc, splashPos[i].x(), splashPos[i].y());
            glUniform2i(osdSizeULoc, item.bitmap.width(), item.bitmap.height());
            glDrawArrays(GL_TRIANGLES, 0, 2*3);
        }

        glDisable(GL_BLEND);
        glUseProgram(0);

        osdMutex.unlock();
    }

    if (osdEnabled)
    {
        osdMutex.lock();

        u32 y = kOSDMargin;

        glUseProgram(osdShader);

        glUniform2f(osdScreenSizeULoc, w, h);
        glUniform1f(osdScaleFactorULoc, factor);
        glUniform1f(osdTexScaleULoc, 1.0);

        glBindBuffer(GL_ARRAY_BUFFER, osdVertexBuffer);
        glBindVertexArray(osdVertexArray);

        glActiveTexture(GL_TEXTURE0);

        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        for (auto it = osdItems.begin(); it != osdItems.end(); )
        {
            OSDItem& item = *it;

            if (!osdTextures.count(item.id))
                continue;

            glBindTexture(GL_TEXTURE_2D, osdTextures[item.id]);
            glUniform2i(osdPosULoc, kOSDMargin, y);
            glUniform2i(osdSizeULoc, item.bitmap.width(), item.bitmap.height());
            glDrawArrays(GL_TRIANGLES, 0, 2*3);

            y += item.bitmap.height();
            it++;
        }

        glDisable(GL_BLEND);
        glUseProgram(0);

        osdMutex.unlock();
    }

    // Duotone: a headless test window (IRON_HEADLESS, tools/debug/testapp.py) never presents: the
    // window isn't seen, and screenshots / recordings read the renderer's output (IronControl.cpp)
    static const bool headless = getenv("IRON_HEADLESS") && atoi(getenv("IRON_HEADLESS")) != 0;
    if (headless) glFlush();
    else glContext->SwapBuffers();
}

qreal ScreenPanelGL::devicePixelRatioFromScreen() const
{
    const QScreen* screen_for_ratio = window()->windowHandle()->screen();
    if (!screen_for_ratio)
        screen_for_ratio = QGuiApplication::primaryScreen();

    return screen_for_ratio ? screen_for_ratio->devicePixelRatio() : static_cast<qreal>(1);
}

int ScreenPanelGL::scaledWindowWidth() const
{
  return std::max(static_cast<int>(std::ceil(static_cast<qreal>(width()) * devicePixelRatioFromScreen())), 1);
}

int ScreenPanelGL::scaledWindowHeight() const
{
  return std::max(static_cast<int>(std::ceil(static_cast<qreal>(height()) * devicePixelRatioFromScreen())), 1);
}

std::optional<WindowInfo> ScreenPanelGL::getWindowInfo()
{
    WindowInfo wi;

    // Windows and Apple are easy here since there's no display connection.
    #if defined(_WIN32)
    wi.type = WindowInfo::Type::Win32;
    wi.window_handle = reinterpret_cast<void*>(winId());
    #elif defined(__APPLE__)
    wi.type = WindowInfo::Type::MacOS;
    wi.window_handle = reinterpret_cast<void*>(winId());
    #elif defined(__ANDROID__)
    // Duotone Android build: no OpenGL view (software renderer)
    #else
    const QString platform_name = QGuiApplication::platformName();

    #if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (platform_name == QStringLiteral("xcb"))
    {
        wi.type = WindowInfo::Type::X11;
        const QX11Application* x11 = qApp->nativeInterface<QX11Application>();
        wi.display_connection = x11->display();
        wi.window_handle = reinterpret_cast<void*>(winId());
    }
    else if (platform_name == QStringLiteral("wayland"))
    {
        wi.type = WindowInfo::Type::Wayland;
        const QWaylandApplication* wl = qApp->nativeInterface<QWaylandApplication>();
        wi.display_connection = wl->display();
        wi.window_handle = reinterpret_cast<void*>(winId());
    }
    #else
    QPlatformNativeInterface* pni = QGuiApplication::platformNativeInterface();
    if (platform_name == QStringLiteral("xcb"))
    {
        wi.type = WindowInfo::Type::X11;
        wi.display_connection = pni->nativeResourceForWindow("display", windowHandle());
        wi.window_handle = reinterpret_cast<void*>(winId());
    }
    else if (platform_name == QStringLiteral("wayland"))
    {
        wi.type = WindowInfo::Type::Wayland;
        QWindow* handle = windowHandle();
        if (handle == nullptr)
            return std::nullopt;

        wi.display_connection = pni->nativeResourceForWindow("display", handle);
        wi.window_handle = pni->nativeResourceForWindow("surface", handle);
    }
    #endif
    else
    {
        Platform::Log(Platform::LogLevel::Error, "Unknown PNI platform %s\n", platform_name.toStdString().c_str());
        return std::nullopt;
    }
    #endif

    wi.surface_width = static_cast<u32>(scaledWindowWidth());
    wi.surface_height = static_cast<u32>(scaledWindowHeight());
    wi.surface_scale = static_cast<float>(devicePixelRatioFromScreen());

    return wi;
}


QPaintEngine* ScreenPanelGL::paintEngine() const
{
  return nullptr;
}

void ScreenPanelGL::setupScreenLayout()
{
    ScreenPanel::setupScreenLayout();
    transferLayout();
}

void ScreenPanelGL::showEvent(QShowEvent* event)
{
    ScreenPanel::showEvent(event);
    // (see transferLayout: now and once the window has laid the view out)
    for (int ms : {0, 150})
        QTimer::singleShot(ms, this, [this]() { setupScreenLayout(); transferLayout(true); });
}

// force (Duotone): resize the surface even when the size looks unchanged. A panel resized while
// hidden (the first-start page hides it and the window can be resized meanwhile) got its resize
// when shown again, before its native view had its new size, so the surface kept the old one and
// the whole picture (game, panels) was drawn small and stretched until the next resize; showEvent
// asks again once the view is settled.
void ScreenPanelGL::transferLayout(bool force)
{
    std::optional<WindowInfo> windowInfo = getWindowInfo();
    if (windowInfo.has_value())
    {
        screenSettingsLock.lock();

        if (force || lastScreenWidth != windowInfo->surface_width || lastScreenHeight != windowInfo->surface_height)
        {
            if (glContext)
                glContext->ResizeSurface(windowInfo->surface_width, windowInfo->surface_height);
            lastScreenWidth = windowInfo->surface_width;
            lastScreenHeight = windowInfo->surface_height;
        }

        this->windowInfo = *windowInfo;

        screenSettingsLock.unlock();
    }
}
