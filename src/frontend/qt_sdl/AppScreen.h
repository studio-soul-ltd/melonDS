/*
    Duotone App screens for melonDS (GPL-3.0, same as melonDS).

    An App screen is one thing the App shell (AppShell, AppShell.h) draws over the game and
    gives taps, keys and buttons to: the title, the loading screen, the Settings page, the battle
    panel ... (the glossary's word; Refactor 6b, card bw2l5rzc, design
    docs/handover/2026-12-08-refactor-6b-design.md section 2).

    The shell keeps them in one list, back to front (AppShell::screens):
      - drawing walks it back to front, from the front-most visible screen that covers() the rest;
      - a press, the DS buttons, the wheel and typed keys walk it front to back: the first screen
        that takes it ends the walk, and so does a screen that takesEveryTap() or covers(). An
        every-tap screen takes every tap and wheel step (D1, D12); a typed key it doesn't use
        goes nowhere behind it but still reaches the emulator, where the keyboard plays the DS
        buttons (AppShell::WalkEnd::Stopped);
      - drag and release go only to the screen that took the press.
    Reading the game each frame has its own order, not the drawing order: two hand-written lists
    the shell runs at two points of its frame (AppShell::frameAfterRead, AppShell::frameAtEnd).

    Threads and the lock: every call is made with the shell's mutex held. A screen never locks it
    and never calls the shell's public (locking) methods; what it needs from the shell it asks
    through AppShellHost. frame() / buttons() run on the emulator thread, the rest on the GUI
    thread (paint() on the OpenGL view's thread on a phone).
    The one exception: a screen may have an emulator-thread method the shell calls without the lock
    (CoopWait::step); such a method touches only state no locked call reads from another thread.

    For C++ beginners: "virtual ... = 0" is a method every screen must write; the others have a
    default here (do nothing / take nothing), so a screen writes only what it uses.
*/

#ifndef APPSCREEN_H
#define APPSCREEN_H

#include <string>
#include <utility>
#include <vector>

#include <QJsonObject>
#include <QPainter>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <QTransform>

#include "AccountDoor.h"
#include "AffixLines.h"
#include "FieldPlace.h"
#include "GameFacts.h"
#include "KeyBindings.h"
#include "MessageTaps.h"
#include "OverlayClock.h"
#include "PadPictures.h"
#include "BattleDraw.h"   // (PanelStyle::PlayerTheme: the player's colours)
#include "types.h"

class EmuInstance;
namespace melonDS { class NDS; }

// Where a screen is laid out. The shell turns it into a rect (AppView::area) before each paint.
enum class AppArea
{
    Window,   // the whole window
    Safe,     // clear of a phone's on-screen controls (TouchControls::SafeArea); the whole window on a PC
    Intro,    // the new game's start (TouchControls::IntroArea)
    Full      // the window less a phone's cutout (TouchControls::FullArea)
};

// What is being painted (the shell's and the battle panel's AppShell::picture; AppView::picture).
enum class AppPicture
{
    Window,      // the window itself: tap areas may be kept
    Recording,   // a screenshot or the recorder: a picture of the window at another size
    Shot         // a test's panel_shot: laid out as a window of that size
};

// Who a paint is for (AppView::audience; card a172xi85, 2026-12-11). The player at this window
// sees everything; a picture made for other people to see (a video: the recorder, record_start and
// F9) leaves out what is the player's alone: their connection (the co-op room code, addresses,
// ping, where the partner stands) and the tools' own notes (the editor's banner, "Recording video").
// What a player of the game sees (dialogue, menus, toasts, the partner's name tag) stays, and so do the device's
// clock and battery on the X menu's bar: they name nobody (Playwright, 2026-12-27).
//   - a whole screen that is private says so (AppScreen::privateToPlayer): the shell leaves it out
//     of such a paint (AppShell::paintScreens, paintTouchPicture), as if it weren't up;
//   - a public screen with a private part asks its view (AppView::forViewers) and leaves the part
//     out (the co-op status line in AppShell::paintCoop; the C-Gear page's room and address rows,
//     through MenuStyle::Canvas::viewers).
// Orthogonal to AppPicture: a test's screenshot is a Recording picture for the Player (it checks
// what the window shows); the window itself is always the Player's, recording or not.
enum class AppAudience
{
    Player,    // the window, tests' screenshots, panel_shot / ui_audit
    Viewers    // a video (IronControl's recorder); panel_shot / ui_audit with viewers: true
};

// The window as one paint or one tap sees it.
struct AppView
{
    int winW = 0, winH = 0;
    QRectF area;                     // this screen's area() as a rect
    bool phone = false;              // PhoneLayout()
    bool upright = false;            // winH > winW
    AppPicture picture = AppPicture::Window;
    AppAudience audience = AppAudience::Player;
    QTransform topScreen;            // DS top-screen pixels -> window pixels
    bool topScreenShown = true;
    GameFacts game;                  // what the game is doing (GameFacts.h)
    // drawn as a place under a cover in front (AppScreen::showsUnderCovers): shown only, nothing
    // of it is tapped meanwhile, so it keeps no tap areas
    bool underCover = false;
    bool keeps() const { return picture == AppPicture::Window && !underCover; }   // tap areas may be kept
    // laid out as the live window, so the window's own state is kept (a menu's tap rects, which a
    // Shot keeps too): not a Recording, and not drawn under a cover. The one rule for a screen
    // that shows under covers (AppScreen::showsUnderCovers)
    bool live() const { return asWindow() && !underCover; }
    bool asWindow() const { return picture != AppPicture::Recording; }   // laid out as a window (not a picture of one)
    bool forViewers() const { return audience == AppAudience::Viewers; }   // leave the player's private parts out (AppAudience)
};

// Where the window shows the two DS screens (Screen.cpp's layout, sent each time it is set up):
// window pixels, empty = not shown. overlay = a touch screen overlay covers a real part of the top
// screen (screens side by side or stacked may share a fraction of a pixel: not an overlay).
// overlaySet = the player has it switched on, also while it is left out because its picture is
// black (TouchBlank.h): what switches it on or off asks this one.
struct AppDsLayout
{
    QRectF top, touch;
    bool overlay = false, overlaySet = false;
    QSizeF window;   // the window's size (the rects are in it; set with them, never empty while one is shown)
    bool topAlone() const { return !top.isEmpty() && !overlay; }   // the top screen shows with nothing over it
    // the touch screen shows and the top screen doesn't (MainWindow::onOverlayRequest: Bianca's
    // starter scene and the title, in the window's shape; the battle Bag's plain switch, at 4:3)
    bool touchAlone() const { return top.isEmpty() && !touch.isEmpty(); }
    // `r` (window pixels, one of the shown rects) in a picture of the whole window at another size
    // (the recorder's frame): scaled on each axis, so a window that isn't the picture's shape (not
    // 16:9) is stretched to it, as the recorder's top screen always was
    QRectF inPicture(const QRectF& r, const QSizeF& picture) const
    {
        const qreal sx = picture.width() / window.width(), sy = picture.height() / window.height();
        return QRectF(r.x() * sx, r.y() * sy, r.width() * sx, r.height() * sy);
    }
};

// One emulated frame (emulator thread).
struct AppFrame
{
    melonDS::NDS* nds = nullptr;
    EmuInstance* inst = nullptr;
    int instance = 0;                // the emulator instance's number (debug events)
    GameFacts game;
};

// The DS buttons of one frame as the shell saw them change, both active high (a 1 bit is a
// button): pressed = just pressed this frame, held = held now. (The DS's own mask, the `mask` a
// screen takes buttons from, is active low: the shell flips it once, AppShell::buttonsScreens.)
struct AppButtons { melonDS::u32 pressed = 0, held = 0; };
// The DS's buttons as AppButtons' bits (the DS key register's order: A B Select Start Right Left
// Up Down R L, then X Y), and all twelve.
namespace DsButton
{
constexpr melonDS::u32 A = 1u << 0, B = 1u << 1, Select = 1u << 2, Start = 1u << 3, Right = 1u << 4, Left = 1u << 5,
                       Up = 1u << 6, Down = 1u << 7, R = 1u << 8, L = 1u << 9, X = 1u << 10, Y = 1u << 11,
                       All = 0xFFF;
}

class UiKeySheet;

// What a screen may ask of the shell (the lock is already held when the screen asks).
class AppShellHost
{
public:
    virtual ~AppShellHost() = default;
    virtual void redraw() = 0;                    // the window's picture changed: draw it again
    virtual void showGameScreen(int how) = 0;     // the window's bottom screen: +1 show, +2 at 16:9, -1 back
    virtual void touchScreen(bool show) = 0;      // portrait: slide the touch screen up (true) / down (false)
    virtual bool openMenu(melonDS::u16 id) = 0;   // one of our Menus by its number (MenuScreens::openLocal)
    virtual void activate(int item) = 0;          // what a round-menu item / a Duotone row does
    virtual const std::string& dataDir() const = 0;            // the ROM's folder
    virtual const GameFacts& game() const = 0;                 // what the game is doing now (GameFacts.h)
    // the screens over the field show now: not in a battle, its intro's message or Bianca's
    // starter scene (the text box, the toasts, the place banner, the VS prompt)
    virtual bool overField() const = 0;
    virtual const PanelStyle::PlayerTheme& theme() const = 0;  // this player's colours
    // what animations run by: this instance's overlay clock (OverlayClock.h; the game's clock
    // while it records). Input timing (holds, taps) stays on real time.
    virtual const OverlayClock& clock() const = 0;
    // a tap meant for the message that has just gone (MessageTaps.h)
    virtual MessageTaps& messageTaps() = 0;
    // the phone's on-screen X shows now, so a finger can press it (the controls are shown, nothing
    // hides them, no controller is in use, no battle menu has taken A / B / X / Y's place)
    virtual bool onScreenX() const = 0;
    // What the game's 3D was last given for the top screen (AppShell::writeViewMailbox: the
    // IRONVIEW shape and the X menu's pan), so where a spot of the map shows (FieldPlace.h)
    virtual FieldPlace::View topViewGiven() const = 0;
    // What to press for an action (KeyBindings::Buttons + HK_...): its key's name, or its button on the
    // controller while the player uses that. Ask when painting, and don't keep it: when a binding, the
    // controller or what the player uses changes, every screen is painted again (AppShell::pictureChanges),
    // so a screen needs no version of its own for it. An empty name: nothing is on it, say nothing.
    // Empty on Android, but for the pages' letters: no other key is bound there and its controllers go
    // another way (IronStick::PadToDS), so a screen that must name a button on a phone needs its own words
    virtual KeyBindings::Hint controlHint(int action) const = 0;
    // The player plays with a controller now, not with the keyboard
    virtual bool padInUse() const = 0;
    // The keyboard that slides up where the player has none at hand (UiKeySheet.h), one for every screen
    virtual UiKeySheet& keySheet() = 0;
    // The affixes' grades and numbers (AffixLines.h): is their key held now, and which one is it.
    // The same at every call of a frame
    virtual const AffixLines::Key& affixKey() const = 0;
    // The account pages (AccountPage.h): the X menu's button to them, and what they are told when it is pressed. They open with
    // ShellPage::Account, once the game is back on the map. saves: the game can be saved where the player is
    virtual AccountDoor accountDoor() const = 0;
    virtual void accountFor(const QString& trainer, bool saves) = 0;
    // The pictures of a hint's buttons (PadPictures::paint), one set for every screen
    virtual const PadPictures& padPictures() = 0;
};

class AppScreen
{
public:
    virtual ~AppScreen() = default;
    virtual const char* name() const = 0;   // its key in the control port's state, the flight recorder, tap tests

    // --- emulator thread ---
    virtual void load(const std::string& romDir) { (void)romDir; }   // once the ROM's folder is known
    virtual void frame(const AppFrame& f) { (void)f; }               // read the game (AppShell::frameAfterRead / frameAtEnd)
    // The DS buttons, front to back. Take a button from the game by setting its bit in mask; return
    // true = every button is mine (the game gets none, nobody behind is asked). A visible cover
    // that returns false still ends the walk: the game gets the mask as the screens left it
    // (the catch card's name screen, the title's Start). Also called while hidden, so a screen
    // can note what is held. A button still held from the press that closed a screen in front is in
    // neither mask nor b until it is let go (ButtonHold.h). A screen that sets buttons in mask and lets
    // the walk go on answers keepsButtons() too, or such a button still gets past it to the game.
    virtual bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) { (void)f; (void)mask; (void)b; return false; }
    // The DS buttons that are this screen's now though the walk goes on past it: its own, or those of the game's
    // window it draws. One still held from a screen in front that has closed doesn't get past it to the game.
    virtual melonDS::u32 keepsButtons() const { return 0; }
    // Asked in a frame in which it took the buttons: those of them the game doesn't get after it has gone either, until
    // they are let go (ButtonHold.h). For a question on the map: the A that answers it would talk to whoever stands there
    virtual melonDS::u32 eatsButtons() const { return 0; }
    // The analog stick, asked front to back before the buttons (-1 .. 1, y down; 0, 0 at rest): true =
    // this screen uses it itself (the dressing room moves a prop with it), so it isn't the D-pad.
    virtual bool stick(float x, float y) { (void)x; (void)y; return false; }
    // The stick that doesn't walk (the right one; the left when the player walks with the right), asked every frame after
    // the other: -1 up .. 1 down, 0 at rest, by a direction the player gave to a button too. true = this screen
    // scrolls with it, so it isn't the D-pad's meanwhile. Pressed in, it does what it always does
    virtual bool scrollStick(float y) { (void)y; return false; }
    virtual bool wantsTurbo() const { return false; }                // run the emulator fast meanwhile (asked while hidden too)

    // --- what the shell asks (either thread) ---
    virtual bool visible() const = 0;                     // up now: drawn and asked (it may draw nothing at a moment: the text box off the field, the band)
    virtual bool covers() const { return false; }         // nothing behind is drawn or tapped
    // A place (the Pocket Dimension's island): while visible it stays drawn under a cover in front
    // of it (a page opened over the island keeps the island behind it), painted with
    // AppView::underCover; it still gets no input while covered
    virtual bool showsUnderCovers() const { return false; }
    virtual bool takesEveryTap() const { return false; }  // every tap, key and wheel step is mine while visible
    // it comes up by itself where the player taps through messages: a tap meant for the last of them
    // isn't its (the shell keeps it away: MessageTaps.h)
    virtual bool comesAfterMessages() const { return false; }
    virtual bool takesEveryFinger() const { return false; }   // multi-touch: every finger goes to fingers()
    // all it shows is the player's alone (AppAudience): a paint for Viewers (a video) leaves it out,
    // as if it weren't up; the window still shows it, and it still takes taps
    virtual bool privateToPlayer() const { return false; }
    virtual bool hidesControls(const AppView& v) const { (void)v; return false; }   // a phone's on-screen controls hidden
    virtual AppArea area() const { return AppArea::Window; }
    virtual melonDS::u32 version() const { return 0; }    // changes when what it shows changed (asked while hidden too)
    virtual bool animating() { return false; }            // moves by itself: keep redrawing (asked while hidden too)

    // --- GUI thread ---
    // every paint's start, on every screen in the list (also one not drawn this time): forget last
    // paint's tap areas, which are set again as it lays out and paints
    virtual void beginPaint(const AppView& v) { (void)v; }
    virtual void layout(const AppView& v) { (void)v; }    // rects another screen needs, before any paint
    virtual void paint(QPainter& p, const AppView& v) = 0;
    // The window's layout of the DS screens changed (AppShell::setDsLayout): every screen in the
    // list is told, visible or not (the affix screens show only while the top screen is alone)
    virtual void dsLayout(const AppDsLayout& l) { (void)l; }
    // The recorder's own picture of the touch screen, at `touch` (its pixels; AppShell::
    // paintTouchPicture), every visible screen back to front: what this screen shows on the touch
    // screen, or over the whole window, goes there too (the party plates' tiers; a cover's
    // backdrop, so the recording never shows a game screen the window hides)
    virtual void paintTouchPicture(QPainter& p, const QRectF& touch) { (void)p; (void)touch; }
    // A Recording / Shot paint keeps the window's tap areas: the shell calls saveHits() on every
    // screen in the list before the whole picture (before any beginPaint() and layout()) and
    // restoreHits() after it (AppShell::paintAs / paintShot; design section 8, risk 6)
    virtual void saveHits() {}
    virtual void restoreHits() {}
    virtual bool wantsPoint(QPoint at) const { (void)at; return takesEveryTap(); }   // a part of mine is there (no side effects)
    virtual bool press(QPoint at) { (void)at; return takesEveryTap(); }              // true = taken (drag / release come here)
    virtual void drag(QPoint at) { (void)at; }
    virtual void release(QPoint at, bool lost) { (void)at; (void)lost; }            // lost = the finger vanished
    virtual bool hover(QPoint at) { (void)at; return false; }                       // the mouse moved, no button down
    // the mouse is over nothing of mine any more: it left the window, or a screen in front has it
    virtual void hoverEnds() {}
    virtual bool wheel(int steps) { (void)steps; return false; }
    virtual void fingers(const std::vector<std::pair<int, QPointF>>& down) { (void)down; }
    virtual bool tapAnywhere() { return false; }          // a tap nothing took: A when a message waits
    // a key before anything else reads it (KeyBindings::KeyCode; repeated: still held): true = taken,
    // so neither the player's mapping nor a shortcut sees it (the Keys and buttons page)
    virtual bool rawKey(int code, bool repeated) { (void)code; (void)repeated; return false; }
    virtual bool typing() const { return false; }         // the keyboard writes text here now: keys are letters before DS buttons
    virtual bool key(int qtKey, const QString& text) { (void)qtKey; (void)text; return false; }
    // what of this screen its keys go to now: a key held on is for that alone (AppShell::typeKey)
    virtual const void* keyPage() const { return this; }
    virtual bool numberKey(int digit) { (void)digit; return false; }   // 1-9 (0 = Backspace): the n-th button / row

    // --- tests (the control port) ---
    virtual QJsonObject state() const { return QJsonObject(); }
    virtual QString act(const QJsonObject& args) { (void)args; return QString("%1 has no acts").arg(name()); }
};

#endif // APPSCREEN_H
