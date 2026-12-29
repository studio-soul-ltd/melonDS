/*
    Duotone: Options, its page's class (GPL-3.0, same as melonDS). One class with its data, input and
    state in MenuOptions.cpp (what the page is and does: its head), today's look in MenuOptionsPaint.cpp and the new
    one in MenuOptionsLook.cpp (which one: UiLook.h). paint() is the one way into a look. This header is these files' alone.
*/
#pragma once

#include "MenuScreens.h"

#include <QStringList>
#include <vector>

#include "MenuOptionsLook.h"
#include "MenuScroll.h"
#include "UiLook.h"
#include "UiScroll.h"

// the Options page's own names (only its files include this header; what the rest of the emulator
// needs of it: MenuOptions.h)
namespace OptionsScreen
{
using namespace melonDS;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

enum Tab : int { TabGame = 0, TabBattle, TabSound, TabVideo, TabControls, TabMore, TabCount };
const char* const TabNames[TabCount] = {"Game", "Battle", "Sound", "Video", "Controls", "More"};
const char* const TabKeys[TabCount] = {"game", "battle", "sound", "video", "controls", "more"};

// An Action row: done in place (the old Settings page's row, through MenuOptionsBridge::change), or
// after the menu has closed (AppShell::menuActivate's numbers)
enum : int { InPlace = -1 };

class MenuOptions : public Menu
{
public:
    // One row of the page. Kinds: Choice = a segment per value; Level = 0-100 in tens (- bar +);
    // Step = ◀ value ▶ through `opts`; Action = one button; Locked = the new-game settings (greyed).
    enum Kind { Choice, Level, Step, Action, Locked };
    struct Row
    {
        QString key, label, note, help;
        Kind kind = Choice;
        QStringList opts;
        int value = 0;               // the option shown as chosen (Level: 0-100)
        bool enabled = true;
        int game = -1;               // a game option (OptTextSpeed ...)
        std::vector<int> gameValues; // segment -> the game's value
        int oldTab = -1, oldRow = -1;// a Duotone setting: the old Settings page's row
        bool toggle = false;         // (Duotone) one change flips it, whichever way
        int page = InPlace;          // (Action) menuActivate's number once the menu has closed, or InPlace
        QString done;                // (Action, in place) what the page says once it's done
        // the new look's, where it isn't the same in capitals: its name, its values; and why the row is locked
        QString caps, tag;
        QStringList capsOpts;
    };

    // ---- reading (emulator thread) -------------------------------------------------------------
    bool read(const MenuReader& r) override;

    // (also after each change of the game's: a new question follows it; keep the place)
    void opened() override { pendingSet = false; more.opened(); }

    // ---- the rows ------------------------------------------------------------------------------
    std::vector<Row> rows(int tab) const;
    bool set(MenuHost& h, const Row& r, int to);
    void activate(MenuHost& h, const Row& r);

    // ---- the buttons (emulator thread) ---------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override;
    void setTab(int t);

    // ---- drawing (GUI thread) ------------------------------------------------------------------
    struct Hit { int row; int seg; QRectF r; };   // seg: the segment / -1 minus / +1 plus (Level, Step) / 0 the button (Action)
    struct Hits
    {
        QRectF tabs[TabCount], close, panel, body, bar;
        std::vector<QRectF> rowRects;
        std::vector<Hit> controls;
        qreal rowStep = 1;
    };
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override;
    // ---- today's look (MenuOptionsPaint.cpp) ----------------------------------------
    void paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    void paintRow(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const Row& r, int index, const QRectF& rr, bool focused,
                  Hits& H) const;

    // ---- the new look (MenuOptionsLook.h) --------------------------------------------------------
    void paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    static OptionRow rowOf(const Row& r);
    QString helpNow(const std::vector<Row>& rs) const;
    std::vector<UiPrompt> prompts(const std::vector<Row>& rs) const;
    void keepPlaces(const UiPage& page, const std::vector<Row>& rs);

    // ---- what is tapped, by name: the one thing the two looks tell the rest of the page ----------------
    // "options.tab.<key>", "options.back" (the X menu), "options.close" (the map; the new look's), "options.away" (beside
    // the page); a row's: "options.row.<key>", "options.set.<key>.<n>", "options.less.<key>", ".more", ".next", ".do",
    // "options.level.<key>.<0 to 100>" (a finger let go along its "options.bar.<key>")
    static QString targetOf(const Row& r, int seg);   // of a Hit
    QString tappedToday(QPointF from, QPointF to) const;
    QString tappedInLook(QPointF from, QPointF to);
    void tap(MenuHost& h, const QString& name);
    int lastFocus(int n) const { return phoneLayout || look ? n - 1 : n; }   // n: today's Close button, beside the last row

    // ---- touch (GUI thread) --------------------------------------------------------------------
    // the rows follow the finger (MenuScroll: docs/MENUS.md "Scrolling"; a sideways drag on a
    // volume bar is not a scroll)
    void press(MenuHost& h, QPointF at) override { targets.press(at); if (!pendingSet && sc.press(at, lastHits.body, more.grip(lastHits.bar))) h.redraw(); }
    void drag(MenuHost& h, QPointF, QPointF to) override;
    void lost(MenuHost& h) override { targets.lost(); sc.letGo(); h.redraw(); }
    void wheel(MenuHost& h, int steps) override { sc.wheel(steps); h.redraw(); }
    bool scrollStick(MenuHost& h, float y) override;   // the new look, where there is more than shows
    bool animating() override { return sc.moving(); }
    void lift(MenuHost& h, QPointF from, QPointF to) override;
    bool key(MenuHost& h, int qtKey, const QString&) override;
    bool numberKey(MenuHost& h, int digit) override;
    void refused(int why) override;

    // ---- control port --------------------------------------------------------------------------
    QJsonObject state() const override;
    QString act(MenuHost& h, const QJsonObject& a) override;

private:
    u32 results = 0;   // the game's changes carried out (OptionsData +0x08)
    u16 bits = 0, settings = 0;
    bool haveBits = false;
    QString name, message;
    int tab = TabGame, focus = 0;
    MenuScroll sc;   // the rows' scroll (rows)
    UiScroll more;   // on a phone: the sign that they scroll
    const RomArt* look = nullptr;   // the new look's parts while it is on, else null: asked once a frame (read()), the answer for all of the page
    bool buttonsNew = false;        // the on-screen buttons have their new look: their row is Button look, else Stick look. Asked with `look`
    bool battleNew = false;         // the battle has its new look: no "HP box size" row. Asked with `look`
    UiTargets targets;              // the new look's, as last painted
    bool pendingSet = false;
    bool phoneLayout = false, lastCanvasPhone = false;
    Hits lastHits;
    std::vector<Row> lastRows;
};
}  // namespace OptionsScreen
