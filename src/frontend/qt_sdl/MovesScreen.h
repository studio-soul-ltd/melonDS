/*
    Duotone: the Moves screen (GPL-3.0, same as melonDS). Duotone's docs/MOVES_SCREEN.md "The app";
    GLOSSARY.md "Moves screen", "Move offer"; mock-ups: the Moves screen canvas (battle artboards 1,
    2, 5; anytime 3; around it 4), all agreed with Playwright 2026-12-09.

    One screen for a move offer and for changing moves at any time:
      - A move offer: the game would ask "forget which move?" (a battle's level-up, Rare Candy, a TM,
        an evolution, a tutor). The game's side (src/code, the IRONMOVE mailbox: src/mailboxes/
        IRONMOVE.json -> IRONMOVE_reader.h, namespace IronMailbox::Move) publishes the offer and
        asks; we attach at once (attach = ask), show the screen, and answer with `choice` (0-3 =
        forget that slot and learn the move, 4 = don't learn it) then answer = ask (last). The game
        writes the move with its own code and messages and sets done = answer.
        Where it shows has one owner, the battle panel: while it paints the wide battle the offer is
        its side panel (BattleSide.h: BattlePanel::showsSide; the Bag / Pokemon panels' place, slide
        and dim, our HP boxes on top; it asks the side* methods below). Whenever it
        doesn't (the field, an upright window, the game's own screen up in battle: never the game's
        hidden touch screen) it is this App screen: the same panel as a card in the middle of the
        window over the dimmed game. So an offer is always drawn by one of the two.
        What shows is worked out from the mailbox every frame, not from a change of `ask`: an offer
        attached but not answered (a save state loaded mid-offer, say) opens again.
        Controls: the D-pad walks the four known moves (2 x 2), A = Learn (forget the selected
        one), B = Skip; taps on a move, Learn, Skip.
      - Anytime (no offer): our party screen's "Moves" action (MenuParty.cpp) and the summary card's
        "Change moves" button (AffixScreens) ask for it (MovesScreen::AskAnytime). Left the four
        known moves (pick a slot), right "Can learn": every level-up move at or below its level, its
        earlier evolutions' included, newest first (the game data reader's duo_learnable over the
        running ROM's a/0/1/6, a/0/1/8, a/0/1/9). A on a row (or a tap) puts it into the picked slot
        at once with full PP (the ROM's move data a/0/2/1 +5) and no PP Ups (duo_record_set_move,
        written into every copy of the record in main RAM, as the summary card's reorder does); B
        closes. Not in a battle.
      - The first Skip per save shows a line for a moment: "<move> skipped. You can learn it any
        time: Party > Moves." Story variable 0x4080 (src/events_vars.json) = 1 once shown.

    Off: IRON_NO_MOVES_SCREEN=1, control `moves {"act": "enable", "on": false}` (offers are declined:
    the game's own screens run).

    Threads: step() / buttons() on the emulator thread (RAM), paint and taps on the GUI thread, all
    with the shell's mutex held. Answers and writes made on the GUI thread are queued and written by
    the next step().
*/
#ifndef MOVESSCREEN_H
#define MOVESSCREEN_H

#include <QElapsedTimer>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <functional>
#include <utility>
#include <vector>

#include "AppScreen.h"
#include "BattleSide.h"
#include "DsRam.h"
#include "MenuScreens.h"
#include "types.h"

class MovesScreen : public AppScreen, public BattleSide
{
public:
    // battleShows: the battle panel shows the battle's offer itself (BattlePanel::showsSide)
    MovesScreen(AppShellHost& host, std::function<bool()> battleShows);

    // Anytime: open over whatever is up (our party screen, the summary card) for the party record
    // at `record` (220 bytes, in main RAM), its place `slot` in the party; `pick` = a move to put
    // the list's cursor on (0 none). Taken by the next step() (outside a battle only). Any thread
    // holding the shell's lock (MenuParty, AffixScreens).
    static void AskAnytime(melonDS::u32 record, int slot, int pick = 0);

    // Emulator thread, every frame (AppShell::frame): the mailbox, queued answers and writes.
    // playerState = the field's player state (0 off the map): the hint's story variable.
    void step(melonDS::NDS* nds, melonDS::u32 playerState);

    // --- the battle's side panel (BattleSide.h: BattlePanel shows it, AppShell hands us to it) ---
    static constexpr int PartBase = 600;   // its tap ids: PartBase + slot (0-3), PartLearn, PartSkip
    static constexpr int PartLearn = PartBase + 10, PartSkip = PartBase + 11;
    bool wantsSide() const override;       // a battle's offer waits for the player (BattlePanel opens its panel for it when it can)
    // co-op (docs/MOVES_SCREEN.md "Co-op"): a battle's offer waiting for us: its Pokemon's species
    // and name as shown (the partner's battle says "<us> is choosing a move for <name>"); false and
    // species 0 when none. Any thread holding the shell's lock.
    bool coopOffer(int& species, QString& name) const;
    // what can be tapped, in panel units of the side panel `panel` at scale k (window pixels)
    std::vector<std::pair<QRectF, int>> sideParts(const QRectF& panel, qreal k) const override;
    // the panel's content (its frame, dim and slide are the battle panel's); accent = the player's
    void paintSide(QPainter& p, const QRectF& panel, qreal k, const QColor& accent, const QColor& light, bool rosa) override;
    void sideAction(int id) override;      // a tap on a part (sideParts' ids)
    void sidePad(melonDS::u32 pressed) override;   // the DS buttons just pressed (active high)

    // --- AppScreen ---
    const char* name() const override { return "moves"; }
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool visible() const override;
    bool covers() const override { return cardUp(); }
    bool takesEveryTap() const override { return cardUp(); }
    bool hidesControls(const AppView& v) const override { (void)v; return cardUp(); }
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
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    // one move the Pokemon knows: id, PP now, max PP (PP Ups counted)
    struct Known { int move = 0, pp = 0, maxPp = 0; };
    // the Pokemon the screen is about
    struct Mon
    {
        bool valid = false;
        melonDS::u32 record = 0, pid = 0;   // its party record (main RAM), its PID (the record is still it)
        int slot = 0, species = 0, form = 0, level = 0;
        QString name;
        Known known[4];
    };
    // one "Can learn" row (duo_learnable): the move, the level, the earlier evolution (0 its own)
    struct Row { int move = 0, level = 0, from = 0; };
    enum class Mode { None, Offer, Anytime };
    struct Offer
    {
        melonDS::u32 ask = 0;               // its stamp (the mailbox's ask)
        int where = 0, move = 0, item = 0, battleId = 0xFF;
        bool pretend = false;               // a test's offer (act "offer"): no mailbox to answer
        int answered = -1;                  // the choice made (-1 none yet)
        bool sent = false;                  // ... and written into the mailbox
    };

    bool offerUp() const;                   // an offer waits for the player's answer
    bool cardUp() const;                    // this App screen draws the Moves card / page now

    // the mailbox (MovesScreen.cpp)
    bool boxLive(melonDS::NDS* nds, melonDS::u32 a) const;
    void mailbox(melonDS::NDS* nds);        // every frame: close, attach, open (from the mailbox's state)
    void openOffer(melonDS::NDS* nds, melonDS::u32 box);
    void readOffer(melonDS::NDS* nds, melonDS::u32 box);
    void writeAnswer(melonDS::NDS* nds);
    bool readMon(melonDS::NDS* nds, melonDS::u32 record, int slot, Mon& m) const;
    void loadRom(melonDS::NDS* nds);
    int basePp(int move) const;             // the ROM's move data a/0/2/1 +5 (0 = unknown)
    void buildList();                       // anytime: the "Can learn" rows for `mon`
    void applySwaps(melonDS::NDS* nds);     // anytime: the queued swaps into the record
    void hintStep(melonDS::NDS* nds, melonDS::u32 playerState);
    melonDS::u32 findParty(melonDS::NDS* nds) const;

    // input
    void choose(int choice);                // an offer's answer: 0-3 learn over that slot, 4 skip
    void moveSel(int dx, int dy);           // the offer's 2 x 2 walk
    void anyPad(int dx, int dy, bool a, bool b);
    void swapIn(int row);                   // anytime: row's move into the picked slot
    void closeAnytime();
    void ensureVisible();

    // drawing (MovesScreenPaint.cpp)
    void paintCard(QPainter& p, const AppView& v);       // an offer away from the battle's side panel
    void paintAnytime(QPainter& p, const AppView& v);
    void paintHint(QPainter& p, const AppView& v);
    QString sayLine() const;                // "X forgets Y and learns Z."

    AppShellHost& host;
    std::function<bool()> battleShows;      // BattlePanel::showsSide
    bool enabled = true;
    Mode mode = Mode::None;
    Offer offer;
    Mon mon;
    int sel = 0;                            // the offer's selected slot (0-3)
    bool padUsed = false;                   // the controller moved last (its glow shows on the card it is on)

    // anytime
    std::vector<Row> rows;
    int slotPick = 0;                       // the slot a row goes into
    int zone = 0;                           // the controller: 0 the slots, 1 the list
    int rowCursor = 0;
    qreal scroll = 0;                       // the list's scroll (rows)
    int pickMove = 0;                       // the move AskAnytime asked to show first
    std::vector<std::pair<int, int>> swaps; // (slot, move) waiting for step()
    QString toast;                          // the last change ("Pignite forgot Ember and learned Smog.")
    qint64 toastAt = -1;
    int writes = 0, writeFails = 0;

    // the hint after the first Skip
    int hintVar = -1;                       // story variable 0x4080 as last read (-1 unknown)
    int hintWrite = -1;                     // the value to write into the variable once the field is known (-1 none)
    QString hintText;
    qint64 hintAt = -1;

    // the mailbox: the live IRONMOVE (DsRam.h)
    MailboxWatch watch;
    int offers = 0, declined = 0;

    // the ROM's files (the running cart's, read in place: PokeSprite::RomFile)
    const melonDS::u8* rom = nullptr;
    const melonDS::u8* personal = nullptr; melonDS::u32 personalLen = 0;
    const melonDS::u8* learnsets = nullptr; melonDS::u32 learnsetsLen = 0;
    const melonDS::u8* evolutions = nullptr; melonDS::u32 evolutionsLen = 0;
    std::vector<melonDS::u8> movePp;        // a/0/2/1's PP per move

    // requests for the emulator thread
    bool pretendWant = false;
    int pretendSlot = 0, pretendMove = 0, pretendWhere = 2;
    bool anytimeTestWant = false;
    int anytimeTestSlot = 0;

    // the window as last painted
    struct Hit { QRectF r; int id; };       // ids: PartBase.. (offer), HitSlot + slot, HitClose, HitRow + row
    // the anytime page's tap ids: apart, so no row can be read as another part (rows took 800-1055
    // and Close was 900: a tap on Close was row 100's and did nothing, 2026-12-10)
    static constexpr int HitSlot = 700, HitClose = 900, HitRow = 1000, HitRows = 256;
    static_assert(PartSkip < HitSlot && HitSlot + 4 <= HitClose && HitClose < HitRow, "tap ids apart");
    std::vector<Hit> hits, savedHits;
    QRectF listRect;                        // anytime: the list's area (drag / wheel)
    qreal rowH = 40;                        // anytime: a row's height as painted (window px)
    int pressId = -1;
    QPoint pressAt;
    qreal pressScroll = 0;
    bool dragging = false;
    melonDS::u32 heldPrev = 0;
    int repeatFrames = 0;
    QElapsedTimer clock;
    qint64 openedAt = 0;
    melonDS::u32 ver = 1;
};

#endif
