/*
    Duotone: the Moves page: changing moves at any time (GPL-3.0, same as melonDS). Duotone's
    docs/MOVES_SCREEN.md "The app"; GLOSSARY.md "Moves screen"; mock-up: the Moves screen canvas,
    anytime artboard 3, agreed with Playwright 2026-12-09.

    Our party screen's "Moves" action (MenuParty.cpp) and the summary card's "Change moves" button
    (AffixScreens) ask for it (MovesPage::Ask); the Pocket Dimension's island card asks for a stored
    Pokemon with a new move from work (askStored: the "!", Duotone docs/POCKET_DIMENSION.md Q19d). Left the four known moves (pick a slot), right "Can
    learn": every level-up move at or below its level, its earlier evolutions' included, newest
    first (MovesRom::learnable). A on a row (or a tap) puts it into the picked slot: an empty
    one at once, a known move only after the question "X forgets Y and learns Z." (Learn / Back,
    under the slots: away from the list, so a double click never answers it; Playwright
    2026-12-28). With full PP (the ROM's move data a/0/2/1 +5) and no PP Ups (duo_record_set_move, written into every
    copy of the record in main RAM, as the summary card's reorder does; a stored Pokemon's record
    is the store's, written back through the store: where a record lives is MovesHome.h); B
    closes. Not in a battle,
    and not while a move offer is open (Moves::step closes it).

    An App screen of its own, not one of the menus' pages: the summary card that opens it is drawn
    over the game's own summary screen, where the menus can't open a page (Playwright 2026-12-10).
    It takes the menus' parts instead: their look (MenuStyle), their held-button repeat
    (MenuPadRepeat) and their list scrolling (MenuScroll: follows the finger, flicks, settles).

    Threads: step() / buttons() on the emulator thread, paint and taps on the GUI thread, all with
    the shell's mutex held. A swap made on the GUI thread is queued and written by the next step().
*/
#ifndef MOVESPAGE_H
#define MOVESPAGE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "AppScreen.h"
#include "MenuPad.h"
#include "MenuScroll.h"
#include "MovesHome.h"
#include "MovesRom.h"
#include "types.h"

class PocketKeeper;
struct SummaryView;

class MovesPage : public AppScreen
{
public:
    MovesPage(AppShellHost& host, const MovesRom& rom);
    ~MovesPage() override;

    // the new look's name plate and the picture's credit, as the Summary has them (AppShell: AffixScreens::viewOf)
    std::function<SummaryView(const DuoMon& record, int moveFocus)> summaryOf;
    void cartGoes();   // nothing of the ROM is read again

    // Open over whatever is up (our party screen, the summary card) for the party record at
    // `record` (220 bytes, in main RAM; 0 = the party's `slot` as found in RAM), its place `slot`
    // in the party; `pick` = a move to put the list's cursor on (0 none). Taken by the next
    // step() (outside a battle only). Any thread holding the shell's lock (MenuParty and the
    // summary card reach it through the shell: AppShell's MenuScreens / AffixScreens hooks).
    void ask(melonDS::u32 record, int slot, int pick = 0) { request = Request{true, PartyHome{record, slot}, pick}; }
    // The same for the Pocket Dimension's stored Pokemon `member` (its store member id), the
    // cursor on `pick`; it opens only while the store is open (setPocket), and then marks its
    // level-ups from work seen (the island's "!" goes). The asker keeps its record still
    // meanwhile (the PC page: no step on it, MenuPC::openNewMoves; the page covers the PC page
    // while up, so none starts).
    void askStored(melonDS::u32 member, int pick) { request = Request{true, StoredHome{member}, pick}; }
    // The store a stored Pokemon's record is read from and written to (AppShell, each frame
    // before step(): the window's PocketKeeper; null: none)
    void setPocket(PocketKeeper* k) { keeper = k; }

    // Emulator thread, every frame: opens on an Ask, closes in a battle or with an offer open,
    // writes the queued swaps, follows the record (PP used meanwhile; the Pokemon gone from its
    // home: closed)
    // A record the game has half open is waited for: the opening, the page and its swaps stay as they
    // are for up to PartyInPlay::Patience frames.
    void step(melonDS::NDS* nds, const PartyInPlay& inPlay, bool offerOpen);
    bool up() const { return isOpen; }
    void close();

    // --- AppScreen ---
    const char* name() const override { return "moves_page"; }
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool visible() const override { return isOpen; }
    bool covers() const override { return isOpen; }
    bool takesEveryTap() const override { return isOpen; }
    bool hidesControls(const AppView& v) const override { (void)v; return isOpen; }
    AppArea area() const override { return AppArea::Window; }
    melonDS::u32 version() const override { return ver; }
    bool animating() override;
    void beginPaint(const AppView& v) override;
    void paint(QPainter& p, const AppView& v) override;
    void saveHits() override { savedHits = hits; }
    void restoreHits() override { hits = savedHits; }
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool wheel(int steps) override;
    bool key(int qtKey, const QString& text) override;

    // the control port (Moves.h puts the parts' fields together under state.moves_screen)
    const MovesMon& mon() const { return who; }
    void addState(QJsonObject& o) const;    // its own keys: rows, slot_pick, zone, row_cursor, ask, scroll, toast, writes, ids
    QJsonArray hitsJson() const;            // the page's parts as last painted ([x, y, w, h, id] each)
    QString act(const QJsonObject& a) override;   // anytime, pick, swap, scroll, close, pad; "" done, else why not

    // the page's tap ids (state "ids": tests read them): apart, so no row can be read as another
    // part (rows took 800-1055 and Close was 900: a tap on Close was row 100's, 2026-12-10)
    static constexpr int HitSlot = 700, HitClose = 900, HitLearn = 901, HitBack = 902, HitRow = 1000, HitRows = 256;
    static_assert(HitSlot + 4 <= HitClose && HitBack < HitRow, "tap ids apart");

private:
    class NewLook;                          // (MovesPageLook.h)

    void open(const MovesMon& m, int pick);
    void applySwaps(const MovesWhere& w);
    void take(const MovesWhere& w, bool busy);   // the Ask: opens the page on it
    void refused();                              // a swap that couldn't be written: says so
    void pickRow(int row);                  // a row pressed: into an empty slot at once, else the question
    void swapIn(int row);                   // row's move into the picked slot
    bool asking() const { return askRow >= 0; }
    void answer(bool learn);                // the question's Learn / Back
    QString askLine() const;                // "X forgets Y and learns Z."
    bool isFree(int slot) const;            // empty, and no swap waits for it
    int freeSlot() const;                   // the first free slot (-1: none)
    bool canLearn(int row) const;           // a row of the list, and not a move it knows
    bool toastUp() const;
    void tapped(int id);
    void onPad(const MenuPad& p);
    void paintPage(QPainter& p, const AppView& v);

    AppShellHost& host;
    const MovesRom& rom;
    PocketKeeper* keeper = nullptr;
    bool isOpen = false;
    MovesHome home;                         // where who lives (the party, the store)
    MovesMon who;
    std::vector<MoveRow> rows;
    int slotPick = 0;                       // the slot a row goes into (opens on the first empty one)
    int zone = 0;                           // the controller: 0 the slots, 1 the list
    int rowCursor = 0;
    int askRow = -1;                        // the row the question is about (-1: none asked)
    qint64 askedAt = 0;                     // since when
    bool tooSoon() const { return asking() && host.clock().nowMs() - askedAt < DoublePressMs; }
    bool askOnLearn = true;                 // the controller's place in it: Learn, else Back
    bool padUsed = false;                   // the controller moved last (its focus shows)
    MenuScroll list;                        // the "Can learn" list's scroll (rows)
    MenuPadRepeat pad;
    std::vector<std::pair<int, int>> swaps; // (slot, move) waiting for step()
    QString toast;                          // the last change ("Pignite forgot Ember and learned Smog.")
    bool toastRefused = false;              // it says what went wrong
    qint64 toastAt = -1;   // (overlay clock ms: AppShellHost::clock)
    int writes = 0, writeFails = 0;
    int unread = 0;                         // frames in a row the record was half open
    struct Request { bool want = false; MovesHome home; int pick = 0; int waited = 0; };
    Request request;                        // ask()'s, waiting for step()
    static constexpr qint64 ToastMs = 6500; // the last change's line on screen

    // the window as last painted
    struct Hit { QRectF r; int id; };
    std::vector<Hit> hits, savedHits;
    QRectF listRect;                        // the list's area (drag / wheel)
    int pressId = -1;
    melonDS::u32 ver = 1;
    std::unique_ptr<NewLook> look;
};

#endif
