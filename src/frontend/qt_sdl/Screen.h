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

#ifndef SCREEN_H
#define SCREEN_H

#include <optional>
#include <deque>
#include <map>
#include <set>

#include <QWidget>
#include <QImage>
#include <QMutex>
#include <QScreen>
#include <QCloseEvent>
#include <QTimer>
#include <QElapsedTimer>

#include "glad/glad.h"
#include "ScreenLayout.h"
#include "duckstation/gl/context.h"


class MainWindow;
class EmuInstance;


const struct { int id; float ratio; const char* label; } aspectRatios[] =
{
    { 0, 1,                       "4:3 (native)" },
    { 4, (5.f  / 3) / (4.f / 3), "5:3 (3DS)"},
    { 1, (16.f / 9) / (4.f / 3),  "16:9" },
    { 2, (21.f / 9) / (4.f / 3),  "21:9" },
    { 3, 0,                       "window" }
};
constexpr int AspectRatiosNum = sizeof(aspectRatios) / sizeof(aspectRatios[0]);


#include "TouchControls.h"

class ScreenPanel : public QWidget
{
    Q_OBJECT

public:
    explicit ScreenPanel(QWidget* parent);
    virtual ~ScreenPanel();

    void setFilter(bool filter);

    void setMouseHide(bool enable, int delay);
    // Duotone portrait: the touch screen slides down before it's turned off (true: a slide
    // started; the swap setting is toggled at its end through MainWindow::ironToggleSwap)
    bool closeOverlayAnimated();

    QTimer* setupMouseTimer();
    void updateMouseTimer();
    QTimer* mouseTimer;
    QSize screenGetMinSize(int factor);

    void osdSetEnabled(bool enabled);
    void osdAddMessage(unsigned int color, const char* msg);

private slots:
    void onScreenLayoutChanged();
    void onAutoScreenSizingChanged(int sizing);

protected:
    MainWindow* mainWindow;
    EmuInstance* emuInstance;

    bool filter;

    int screenRotation;
    int screenGap;
    int screenLayout;
    bool screenSwap;
    int screenSizing;
    bool integerScaling;
    int screenAspectTop, screenAspectBot;

    int autoScreenSizing;

    ScreenLayout layout;
    float screenMatrix[kMaxScreenTransforms][6];
    int screenKind[kMaxScreenTransforms];
    int numScreens;

    bool touching = false;
    // Duotone: on-screen DS buttons (Android build) and the finger that isn't on one
    TouchControls touchControls;
    bool showTouchControls = false;
    // Duotone portrait (a window taller than wide): the touch screen overlay slides up from the
    // bottom (overlaySlide 0 -> 1, eased, ~0.26 s) and back down before it closes; while it's up
    // the on-screen buttons are hidden (it replaces them)
    float overlaySlide = 1.f;
    int slideDir = 0;                 // +1 opening, -1 closing, 0 still
    QElapsedTimer slideClock;
    QTimer* slideTimer = nullptr;
    bool lastOverlayOn = false, portraitOverlay = false;
    void startSlide(int dir);
    void slideTick();
#ifdef __ANDROID__
    // Duotone: the phone keyboard types on the name screen
    bool imeUp = false;
    bool imeSeen = false;   // the phone keyboard has been seen up since it was asked for
    QString imeName;
    void imeCheck();
    int insetTicks = 0;   // ticks until the phone's cutout / corners are read again
    bool keepScreenOn = false;   // FLAG_KEEP_SCREEN_ON set (a game running: keepScreenOnCheck)
    void keepScreenOnCheck();
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    void inputMethodEvent(QInputMethodEvent* event) override;
#endif
    int pointerId = -1;           // the finger used as pointer (overlays / DS touch screen)
    bool pointerOnDS = false;     // ...and it is touching the DS screen
    melonDS::u32 touchHeld = 0;   // DS key bits held through the controls
    // Duotone: each finger's on-screen button and every finger down, kept between events (user,
    // 2026-11-26: couldn't hold a direction and B together). Qt 6 only lists the fingers that
    // changed in a touch event, not the ones resting still: rebuilding the held keys from one
    // event dropped a still finger's button (the direction let go when B was pressed).
    std::map<int, melonDS::u32> fingerKeys;
    std::set<int> fingersDown;
    void stickRelease();          // the on-screen stick lets go (TouchControls::Stick)
public:
    // Duotone: one touch event's fingers (touchEvent), a test's (IronControl `touch`) or the mouse
    // on a PC showing the on-screen controls (IRON_TOUCH_CONTROLS=1)
    struct Finger { int id; QPointF pos; bool pressed, released; };
    void fingers(const std::vector<Finger>& pts, bool ended, bool isUpdate);
    bool touchControlsShown() const { return showTouchControls; }
    void setTouchControlsShown(bool on) { showTouchControls = on; if (!on) stickRelease(); }
protected:
    bool mouseTraining = false;
    bool mouseFinger = false;     // the mouse button went down as a finger (IRON_TOUCH_CONTROLS)   // the mouse button went down on stat training
    bool pointerOnPanel = false;  // Duotone: the finger / mouse went down on an overlay (drags and lifts go to it)
    bool mouseOnPanel = false;
    void wheelEvent(QWheelEvent* event) override;

    bool mouseHide;
    int mouseHideDelay;

    struct OSDItem
    {
        unsigned int id;
        qint64 timestamp;

        char text[256];
        unsigned int color;

        bool rendered;
        QImage bitmap;

        int rainbowstart;
        int rainbowend;
    };

    QMutex osdMutex;
    bool osdEnabled;
    unsigned int osdID;
    std::deque<OSDItem> osdItems;

    QPixmap splashLogo;
    OSDItem splashText[3];
    QPoint splashPos[4];

    void loadConfig();

    virtual void setupScreenLayout();

    void resizeEvent(QResizeEvent* event) override;

    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

    void tabletEvent(QTabletEvent* event) override;
    void touchEvent(QTouchEvent* event);
    bool event(QEvent* event) override;

    void showCursor();

    int osdFindBreakPoint(const char* text, int i);
    void osdLayoutText(const char* text, int* width, int* height, int* breaks);
    unsigned int osdRainbowColor(int inc);

    virtual void osdRenderItem(OSDItem* item);
    virtual void osdDeleteItem(OSDItem* item);

    void osdUpdate();

    void calcSplashLayout();
};


#ifdef __ANDROID__
#include "AndroidGLView.h"
#define IRON_PANEL_BASES public ScreenPanel, public AndroidGL::Owner
#else
#define IRON_PANEL_BASES public ScreenPanel
#endif

class ScreenPanelNative : IRON_PANEL_BASES
{
    Q_OBJECT

public:
    explicit ScreenPanelNative(QWidget* parent);
    virtual ~ScreenPanelNative();
    // the panel's picture (screens unless already drawn, overlays, OSD); Duotone Android
    // build: called by the OpenGL view
    void paintContent(QPainter& painter, const QRect& rect, bool screensDrawn = false)
#ifdef __ANDROID__
        override
#endif
        ;
#ifdef __ANDROID__
    bool androidFrame(AndroidGL::Frame& f) override;   // the GL renderer's output, for the view
    QWidget* glView = nullptr;   // AndroidGL view: QPainter and the 3D output on the GPU
#endif

protected:
    void paintEvent(QPaintEvent* event) override;
#ifdef __ANDROID__
    void resizeEvent(QResizeEvent* event) override;
#endif

private:
    void setupScreenLayout() override;

    QImage screen[2];
    QTransform screenTrans[kMaxScreenTransforms];
};


class ScreenPanelGL : public ScreenPanel
{
    Q_OBJECT

public:
    explicit ScreenPanelGL(QWidget* parent);
    virtual ~ScreenPanelGL();

    std::optional<WindowInfo> getWindowInfo();

    bool createContext();

    void setSwapInterval(int intv);

    void initOpenGL();
    void deinitOpenGL();
    void makeCurrentGL();
    void releaseGL();
    void drawScreenGL();

    GL::Context* getContext() { return glContext.get(); }

    void transferLayout(bool force = false);
protected:
    // Duotone: shown again after being hidden (the first-start page hides it, FirstStart.cpp):
    // the drawing surface is brought to the panel's current size (transferLayout(true))
    void showEvent(QShowEvent* event) override;

    qreal devicePixelRatioFromScreen() const;
    int scaledWindowWidth() const;
    int scaledWindowHeight() const;

    QPaintEngine* paintEngine() const override;

private:
    void setupScreenLayout() override;

    std::unique_ptr<GL::Context> glContext;
    bool glInited;

    GLuint screenVertexBuffer, screenVertexArray;
    GLuint screenTexture;
    GLuint screenShaderProgram;
    GLint screenShaderTransformULoc, screenShaderScreenSizeULoc;
    // Duotone: the screen effect program (IronFx.h: shaders/mega_burst.glsl), built when an
    // effect first runs and again when the files change; 0 = none / failed (then drawn plainly)
    GLuint fxProgram = 0;
    long long fxStamp = -1;
    int fxPoll = 0;
    bool useFxProgram();

    QMutex screenSettingsLock;
    WindowInfo windowInfo;

    int lastScreenWidth = -1, lastScreenHeight = -1;

    GLuint osdShader;
    GLint osdScreenSizeULoc, osdPosULoc, osdSizeULoc;
    GLint osdScaleFactorULoc;
    GLint osdTexScaleULoc;
    GLuint osdVertexArray;
    GLuint osdVertexBuffer;
    std::map<unsigned int, GLuint> osdTextures;

    GLuint logoTexture;

    // Duotone: battle panel, cached as a texture and redrawn when it changes
    GLuint panelTexture = 0;
    melonDS::u32 panelVersion = 0;
    int panelW = 0, panelH = 0;
    // Duotone: the field popups' animation alone repaints a part (card fqe2x193): the version
    // without their ticks at the last whole rebuild, and the picture kept for the parts
    melonDS::u32 panelBase = 0;
    QImage panelImage;
    // ... and the animated selection's (card i6jl46o1): the ticks last painted and where the
    // selection was drawn at the last whole rebuild (device pixels; empty = none / unknown)
    melonDS::u32 panelPopTicks = 0, panelSelTicks = 0;
    QRect panelSelRect;

    void osdRenderItem(OSDItem* item) override;
    void osdDeleteItem(OSDItem* item) override;
};

#endif // SCREEN_H

