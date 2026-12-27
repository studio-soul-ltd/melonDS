/*
    Duotone: the Credits & licences page (GPL-3.0, same as melonDS). A local screen on the menu
    framework (MenuScreens.h, docs/MENUS.md "Credits & licences"): nothing of the game's is behind
    it, so it is opened with MenuScreens::openLocal(51) (Options -> More -> Credits, and the old
    Settings page's Credits row; the old page, SpriteCredits::PaintPage, stays as the fallback where
    a menu screen can't come up: in battle, before the map, IRON_NO_MENUS).

    Three tabs:
      Duotone         tools/release/credits.json's sections as cards (name, by, licence, text, link)
      Sprite artists  left: a search field (type letters: the PC's keyboard, or the on-screen
                      letters for a touch / the controller) over every Pokemon / form that has a
                      credit (battle_data.tsv's V lines, SpriteCredits.h); right: the artists A-Z by
                      role, or the picked Pokemon's front / back credits
      Licences        left: every third-party component with its licence's name; right: its notice
                      and the full licence text(s), scrolling

    Where the words come from (never written here, so the page can't drift from the files):
      a player build   the app's bundle (FirstStart::BundleDir): credits.json (this platform's
                       items), THIRD_PARTY_NOTICES.txt (parsed: "-- name [id]" blocks, "crate:"
                       lines) and LICENSES/ (tools/release/notices.py made all three)
      a developer's    the repository's tools/release/: credits.json (items filtered by platform
                       here), components.json and licences/ (found by walking up from the ROM's
                       folder; IRON_CREDITS_DIR = another folder of either layout, tests)
    Without any of them the page still says the two things it must: a fan project not affiliated
    with Nintendo / Game Freak / Creatures / The Pokemon Company, and the app is a modified melonDS.

    Scrolling is in window pixels and smooth: a drag moves the list / text under the finger, a
    flick keeps it rolling (friction e^-2.6t, as the route Pokedex's lists), the wheel and the
    D-pad ease to their target. Sizes are canvas units (c.u()); a phone's touch targets >= 44 units.

    Its files: MenuCredits.cpp (the data, the buttons, touch and keys, the control port) and
    MenuCreditsPaint.cpp (today's painting). This header is theirs alone.

    Threads: pad() on the emulator thread, the rest on the GUI thread, all under the battle panel's
    mutex (MenuScreens.h).
*/
#ifndef MENUCREDITS_H
#define MENUCREDITS_H

#include "MenuCreditsLook.h"
#include "MenuScreens.h"
#include "MenuScroll.h"
#include "PokeSprite.h"
#include "UiPage.h"
#include "UiScroll.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include <QDateTime>
#include <QImage>
#include <QJsonObject>

// the Credits page's own names
namespace CreditsScreen
{
using namespace melonDS;
using namespace MenuStyle;

enum Tab : int { TabDuotone = 0, TabArtists, TabLicences, TabCount };
const char* const TabNames[TabCount] = {"Duotone", "Sprite artists", "Licences"};
// where the controller is (Sprite artists / Licences): the search field, the list, the right
// pane, the on-screen letters
enum Zone : int { ZField = 0, ZList, ZPane, ZKeys };

// The two lines the page always carries (the bottom strip, every tab)
extern const char* const FanLine;
extern const char* const EmuLine;

inline qint64 NowMs() { return QDateTime::currentMSecsSinceEpoch(); }

// A list / text that scrolls smoothly (window pixels)
struct Scroll
{
    qreal pos = 0, target = 0, vel = 0, max = 0;
    qint64 at = 0, stickMs = 0, pushedAt = 0;
    bool loose = false;   // the stick moved it: it has yet to come to rest (the new look's)
    void reset() { pos = target = vel = 0; }
    void by(qreal d)
    {
        if (!moving()) at = NowMs();   // (the move starts now: step() goes by real time since)
        vel = 0;
        target = std::clamp(target + d, 0.0, std::max<qreal>(0, max));
    }
    void jump(qreal v) { vel = 0; pos = target = std::clamp(v, 0.0, std::max<qreal>(0, max)); }
    bool moving() const { return vel != 0 || std::abs(target - pos) > 0.5 || loose; }
    // the stick that doesn't walk, every frame, `seen` pixels in sight: as MenuScroll's. true = it moved
    bool stick(float y, qint64 ms, qreal seen)
    {
        const qreal was = pos, went = y * seen * MenuScroll::StickViews * std::clamp<qint64>(ms - stickMs, 0, 100) / 1000;
        stickMs = ms;
        if (y == 0) return false;
        pushedAt = NowMs();
        loose = true;
        jump(pos + went);
        return pos != was;
    }
    bool pushed() const { return NowMs() - pushedAt < 60; }
    void rest(qreal place) { by(place - target); loose = false; }
    // the movement since the last paint, by real time (a window that paints seldom still arrives)
    void step(qreal slowest)
    {
        const qint64 now = NowMs();
        const qreal dt = std::clamp((now - at) / 1000.0, 0.0, 10.0);
        at = now;
        max = std::max<qreal>(0, max);
        if (vel != 0)
        {
            // (the exact distance of a speed dying off as e^-2.6t, whatever the gap between paints)
            pos += vel * (1 - std::exp(-2.6 * dt)) / 2.6;
            vel *= std::exp(-2.6 * dt);
            if (pos <= 0 || pos >= max || std::abs(vel) < slowest) vel = 0;
            pos = std::clamp(pos, 0.0, max);
            target = pos;
        }
        else
        {
            target = std::clamp(target, 0.0, max);
            pos += (target - pos) * (1 - std::exp(-16 * dt));
            if (std::abs(target - pos) <= 0.5) pos = target;   // (there now, not in the next paint: nobody asks for one any more)
            pos = std::clamp(pos, 0.0, max);
        }
    }
};

struct Block   // one piece of a scrolling column
{
    enum Kind { Heading, Card, Note, Dim } kind = Card;
    QString title, tag, sub, text, link;
    bool wide = false;   // a card that takes the whole width (else cards pair up in two columns)
    // as a row of the new look (credits.json's "row"; what it leaves out is the card's: AsRow)
    struct { QString name, value, licence, help; bool shown = true; } row;
};
struct Mon { int species = 0, form = 0; QString name, formName; };
struct Component
{
    QString name, licence, home, version, how, notice;
    QStringList files;   // licence / copyright files (full paths), read when picked
    bool whole = false;  // the notices file itself (shown as it is)
};

class MenuCredits : public Menu
{
public:
    bool read(const MenuReader& r) override { nds = r.nds; return true; }
    void tick(MenuHost& h) override;
    void opened() override;

    // ---- loading (either thread, under the panel's mutex) ---------------------------------------
    void ensure(MenuHost& h);

    // the Pokemon the search field leaves: every one, or the names / forms holding the letters
    // (names that start with them first)
    void filter();
    void setQuery(const QString& q);
    void pickMon(int resultIndex);
    void pickLicence(int i);
    void setTab(int t);

    // one Pokemon's credits as blocks (the right pane)
    std::vector<Block> monBlocks(const Mon& m) const;

    // ---- the buttons (emulator thread) ----------------------------------------------------------
    static constexpr int KeyCols = 7, KeyCount = 28;   // A-Z, delete, Done
    static QString keyLabel(int i) { return i < 26 ? QString(QChar('A' + i)) : i == 26 ? QString("⌫") : QString("Done"); }
    void pressKey(int i);
    void pad(MenuHost& h, const MenuPad& p) override;

    // ---- drawing (GUI thread) -------------------------------------------------------------------
    struct Hits
    {
        QRectF tabs[TabCount], close, panel, field, clear, all;   // today's look alone (the new one's: targets)
        QRectF list, pane, body;                                  // what scrolls, in both looks
        std::vector<std::pair<int, QRectF>> rows;   // (result / component index, rect) of the rows drawn
        std::vector<QRectF> keys;
    };

    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override;
    // the new look (MenuCreditsPage.cpp: what it shows and what a tap does; its painting: MenuCreditsLook.h)
    static const RomArt* look(MenuHost& h);
    void paintLook(QPainter& p, const Canvas& c, const RomArt& art, MenuHost& h, bool keep);
    // today's look (MenuCreditsPaint.cpp)
    void paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    static void segment(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const QRectF& r, const QString& label, bool chosen, qreal px);
    // Blocks laid out in a column `w` wide: each block's rect (y from 0); returns the height.
    qreal layBlocks(QPainter& p, const Canvas& c, const std::vector<Block>& bs, qreal w, bool twoCols, std::vector<QRectF>& out) const;
    // The blocks in `view` (clipped), scrolled; keeps the scroll's limit
    void paintBlocks(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const QRectF& view, const std::vector<Block>& bs, bool twoCols,
                     Scroll& s, qreal headCut = 0) const;
    static QColor mixText(const Theme& t);   // a card's body text: a little softer than its title
    static void scrollBar(QPainter& p, const Canvas& c, const Theme& t, const QRectF& track, const Scroll& s, qreal viewH);
    // the PC icon's first frame (GameData: the one icon cache)
    static QImage monIcon(MenuHost&, int species);
    // a list row's card: picked = the player's selection (fill + the travelling rim)
    static void rowCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, bool picked, bool rim);

    // the licence text of the picked component: its lines, laid out for a width
    struct Doc
    {
        struct Line { int kind; QString s; };   // 0 text, 1 a heading (a file's name, the component), 2 dim
        std::vector<Line> lines;
        std::vector<qreal> y, hgt;
        qreal total = 0, w = -1, k = -1;
    };
    void buildDoc(int i);
    void layDoc(QPainter& p, const Canvas& c, qreal w);

    bool animating() override;

    // ---- touch (GUI thread) ---------------------------------------------------------------------
    // What can be tapped has a name, the same in both looks (MenuCreditsLook.h lists the new one's); the new
    // look asks its targets for it, today's its rects. tap() alone knows what a name does.
    bool newPainted() const { return !targets.rect("credits.page").isEmpty(); }
    QString rowName(int i) const;                           // "credits.mon.12": the shown tab's row i
    std::vector<std::pair<QString, QRectF>> todayPlaces() const;   // today's rects, in the order they are asked
    void tap(MenuHost& h, const QString& name);
    struct Drag
    {
        bool on = false, moved = false;
        QPointF from;
        Scroll* s = nullptr;
        qreal start = 0;
        // the finger's last places (for the flick's speed)
        struct Sample { qint64 ms; qreal y; } samples[6] = {};
        int count = 0;
    };
    Scroll* scrollAt(const QPointF& at);
    void press(MenuHost& h, QPointF at) override;
    void drag(MenuHost& h, QPointF from, QPointF to) override;
    void wheel(MenuHost& h, int steps) override;
    void lift(MenuHost& h, QPointF from, QPointF to) override;
    void lost(MenuHost& h) override;
    bool scrollStick(MenuHost& h, float y) override;   // the new look's: the side the D-pad is on

    // The PC's keyboard: while the search field is open its letters type (the key never reaches
    // the DS's buttons); else Esc closes, 1-3 pick a tab, "/" opens the search.
    bool typing() const override { return tab == TabArtists && keysOpen; }   // the search

    bool key(MenuHost& h, int qtKey, const QString& text) override;
    bool numberKey(MenuHost& h, int digit) override;

    // ---- control port ---------------------------------------------------------------------------
    QJsonObject state() const override;
    // menu_act: {"act": "tab", "to": n | key}, {"act": "search", "text": "viv"}, {"act": "pick",
    // "index": n} (a result) or {"species", "form"}, {"act": "all"}, {"act": "licence", "index": n |
    // "name": "..."}, {"act": "scroll", "by": px | "to": px}, {"act": "keys", "on": bool}, {"act": "back"}
    QString act(MenuHost& h, const QJsonObject& a) override;

private:
    // ---- the new look (MenuCreditsPage.cpp) ----
    struct DuoLine { const Block* block; bool heading; };   // the Duotone tab's rows: every block that is one
    void choose(int row);                                   // one of them
    void openSearch(MenuHost& h);                           // the letters: today's own, a computer's keys, or the keyboard that slides up
    bool searchOver(MenuHost& h) const;                     // that keyboard is up
    void allArtists();                                      // Y, and the cross in the new look's search
    int listCount() const;                                  // the shown tab's rows, in sight or not
    int listPicked() const;                                 // the one that is picked; -1: none
    Scroll& listScroll() { return tab == TabDuotone ? sDuotone : tab == TabArtists ? sMons : sLics; }
    void follow(const RomArt& art, const UiPage& page);            // the scrolling, once for each paint of the window; view() only reads it
    CreditsLook::View view(const RomArt& art, MenuHost& h, int high);
    CreditsLook::Row rowOf(int i) const;
    const CreditsLook::Column& column(const RomArt& art);
    CreditsLook::Column monColumn(const RomArt& art, const Mon& m) const;
    CreditsLook::Column licenceColumn(const RomArt& art, const Component& c);
    CreditsLook::Column artistsColumn(const RomArt& art) const;
    UiTargets targets;                       // as last painted; empty with today's look
    bool duo = false;                        // the new look is on: asked once a frame (tick())
    std::map<const Scroll*, UiScroll> signs;  // that each scrolls, on a phone
    UiScroll& signOf(const Scroll& s) { return signs[&s]; }
    std::optional<UiRoom> room;              // as last painted: the keyboard over the page is as large
    qreal gridUnit = 1;                      // window pixels in one of its grid's, which the scroll places count in
    std::vector<DuoLine> duoLines;
    int duoSel = -1;
    std::unique_ptr<CreditsLook::Column> shownColumn;   // laid out for `columnOf`
    std::pair<int, qint64> columnOf = {-1, -1};
    // the picked Pokemon's battle sprites, read from the ROM (tick(): the emulator thread)
    melonDS::NDS* nds = nullptr;             // (tick() only, right after read())
    PokeSprite sprites;
    const melonDS::u8* spriteRom = nullptr;
    int spritesOf = -1;                      // one of mons
    QImage spriteFront, spriteBack;

    // the data
    bool loaded = false;
    int layout = 0;       // 1 a bundle, 2 the repository's tools/release, 0 nothing found
    QString dir;
    std::vector<Block> duotone, artists;
    std::vector<Mon> mons;
    std::vector<Component> components;
    // what shows
    int tab = TabDuotone, zone = ZList;
    QString query;
    bool keysOpen = false;
    int keyAt = 0;
    std::vector<int> results;   // indexes into mons
    int monSel = -1, monCursor = 0, licSel = 0;
    Scroll sDuotone, sMons, sMonPane, sLics, sLicPane;
    bool showCursor = false;    // the next paint brings the controller's row into view
    bool wheelPane = true;      // the wheel turns the right pane (else the list): the one last touched
    Doc doc;
    int docKey = -1;
    qreal lastK = 1;
    Hits hits;
    Drag grab;
    QJsonObject flick;
};
}  // namespace CreditsScreen

#endif
