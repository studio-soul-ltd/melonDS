/*
    Duotone: Options, its page's class (GPL-3.0, same as melonDS). One class with its data, input and
    state in MenuOptions.cpp (what the page is and does: its head) and today's look in MenuOptionsPaint.cpp.
    paint() is the one way into a look. This header is these files' alone.
*/
#pragma once

#include "MenuScreens.h"

#include <QStringList>
#include <vector>

#include "MenuScroll.h"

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
    };

    // ---- reading (emulator thread) -------------------------------------------------------------
    bool read(const MenuReader& r) override;

    // (also after each change of the game's: a new question follows it; keep the place)
    void opened() override { pendingSet = false; }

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

    // ---- touch (GUI thread) --------------------------------------------------------------------
    // the rows follow the finger (MenuScroll: docs/MENUS.md "Scrolling"; a sideways drag on a
    // volume bar is not a scroll)
    void press(MenuHost& h, QPointF at) override { if (!pendingSet && sc.press(at, lastHits.body, lastHits.bar)) h.redraw(); }
    void drag(MenuHost& h, QPointF, QPointF to) override { if (sc.drag(to)) h.redraw(); }
    void wheel(MenuHost& h, int steps) override { sc.wheel(steps); h.redraw(); }
    bool animating() override { return sc.moving(); }
    void lift(MenuHost& h, QPointF from, QPointF to) override;
    void lost(MenuHost& h) override { sc.letGo(); h.redraw(); }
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
    bool pendingSet = false;
    bool phoneLayout = false, lastCanvasPhone = false;
    Hits lastHits;
    std::vector<Row> lastRows;
};
}  // namespace OptionsScreen
