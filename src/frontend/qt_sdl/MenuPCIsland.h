/*
    Duotone: the PC page's island view (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md
    "4b's decisions" 1, 2 and "Built: the island screen (piece 4b-1)").

    With the Pocket Key (the store's head says `island`), the island is a place of its own, drawn
    over the whole window (piece 4b-3: no page frame round it): the store's places as floating
    plates with their Pokemon, drawn by IslandView.h, and over it the title, List and Leave, the
    message line and the strip. The PC page opens it with its Island button (Leave then says
    "Back to PC"); the Pocket Key opens the PC straight onto it (Leave closes it; the card says
    "To Battle Box" when opened as the Battle Box, 4b-2's strip is then its team). It is the PC page's
    second view (decision 1: one PC session, the game's PC side running under it): everything it
    does to a Pokemon goes through the page (PcView, MenuPCWindow.h), the same way the page's own
    windows do, and its windows (Details, Release, Move to) open on the page's window stack.

      the camera   a drag on the ground pans (the ground under the finger follows it), the
                   wheel zooms about the middle (a pinch, about the fingers: the gestures' C calls);
      selected     the card's Pokemon, the pad's and the one held: a white outline that pulses,
                   round its own shape (the island's shader: duo_island_select; a strip row's icon:
                   DrawMonIconSelected); a Pokemon the player puts down on the island lands with a
                   poof (duo_island_poof, once it is there);
      the aim      (piece 4b-4) while one is carried, what is under the finger (a drag) or the
                   pad's marker is asked of the island each tick: the island Pokemon a drop there
                   would swap with is outlined in Duotone's blue, and so is the carried one (its
                   strip icon, or itself on the island): "blue means these two swap"; else a blue
                   ring on the ground marks the free spot where it would stand (duo_island_marker);
      a tap        on a Pokemon: its card beside it (its short summary, Details / To party / Move /
                   Release; decision 2); on a tree or rock with no Pokemon in front: the land's
                   card (MenuPCIslandLand.h: who can clear it; piece 4c-1); on a machine: its card
                   (MenuPCIslandFactory.h: piece 4c-2; a crate's and a plant's, 4c-3b); on the
                   house: the Crate Terminal (4c-3b); anywhere else: the cards close;
      away         (4c-3b branch 3) opening the island, the "While you were away" card when the
                   store says it is due (MenuPCIslandAway.h: the counts since the player last
                   looked, Collect all); while it is closed and the island shows, the store is told
                   the player is looking;
      Build        (piece 4c-2) the top bar's button: the machines and crates on offer; one
                   chosen is placed by the next tap on cleared land (or the pad's marker and A:
                   whether it fits is said beside the marker); B stops placing;
      the strip    the party (opened as the Battle Box: its team) along the bottom, always on
                   screen (decision 3). A drag that starts on a Pokemon (the island's or the
                   strip's) carries it; a tap on a party Pokemon picks it up (and To party with a
                   full party, or the card's Move, picks the island's up): the next tap puts it
                   down. Put down on a party row: there (a swap, or the party's end); on the
                   island, MenuPCIslandDrop.h's one rule (piece 4b-4, Duotone ADR 0004): a party
                   Pokemon on an island one swaps with it (and stands where it stood), an island
                   one on another of its Place trades spots with it (PcView::tradeSpots), let go
                   on itself or within half a tile of where it stood nothing moves; else it stands
                   **exactly there** (the free spot nearest the point, duo_island_free_spot). The
                   page's rules hold (its moves: PcView::moveTo, PcView::placeAt); a Pokemon on
                   its way is drawn faded where it was (the island's and the strip's);
      the pad      (decision 4) the focus walks the Pokemon on screen and the strip, the camera
                   following it; A: a Pokemon's card, or a party Pokemon picked up; L / R zoom out
                   / in; Y the list; B puts the carried one back, closes the card, or leaves.
                   While one is carried (piece 4b-4, Playwright's choice): up from the strip (and
                   the card's Move pressed with A, at the Pokemon) shows the ground marker, which
                   the D-pad / stick moves freely in half-tile steps, the camera following it near
                   the edges; down past the island's bottom goes back to the strip; A puts the
                   carried one down as the marker shows (MenuPCIslandDrop.h: the ring, or the blue
                   pair);
      List         the store's page (search, sort: MenuPC's list view); its close comes back here.

    The island is built again whenever what it shows changes (the layout, not a nickname or an
    item), keeping the camera. A Pokemon the store has no spot for (a deposit, a catch, the list's
    Move, a store from before 4b-4) stands on an automatic one, which the page then asks the store to
    remember (one quiet step per layout: PcView::rememberSpots), so nobody moves when another
    comes or goes. It is stopped whenever it isn't drawn: the list shown, the PC closed,
    or the screen hidden under the page (Menu::hidden: a battle, the title).
*/
#ifndef MENUPCISLAND_H
#define MENUPCISLAND_H

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <vector>

#include <QByteArray>
#include <QElapsedTimer>
#include <QTransform>
#include <QJsonObject>
#include <QPainter>
#include <QPointF>
#include <QRectF>

#include "IslandView.h"
#include "MenuPCIslandAway.h"
#include "MenuPCIslandCard.h"
#include "MenuPCIslandDrop.h"
#include "MenuPCIslandFactory.h"
#include "MenuPCIslandLand.h"
#include "MenuPCIslandMember.h"
#include "MenuPCWindow.h"
#include "MenuScreens.h"

namespace PcPage
{
class PcIsland
{
public:
    // What the island's input asks of the page: nothing more, the list (List, Y), the PC closed (B
    // or Escape with nothing open)
    enum class Asked { Nothing, List, Leave };
    // Its hit ids (the page adds them to its own under its offset): the List button, the strip's
    // six rows, the Pokemon on screen (by their place in the answer's list), and between them
    // the cards' (MenuPCIslandCard.h) (the cards' and the strip's panels take taps too: what is
    // behind them isn't tapped through)
    enum : int { List = 1, Leave = 2, Build = 3, StripPanel = 19, StripIds = 20, MemberIds = 1000 };
    static bool isStrip(int id) { return id >= StripIds && id < StripIds + 6; }
    // the island's hit ids kept apart, in order: its buttons, the Pokemon's card's, the strip's,
    // the land card's, the factory's, the away card's, then the Pokemon on screen
    static_assert(Build < MemberCard::Panel && MemberCard::NewMoves < StripPanel, "the Pokemon's card's ids sit between the buttons and the strip");
    static_assert(StripIds + 6 <= LandCard::Panel, "the strip's ids end before the land card's");
    static_assert(LandCard::Back < FactoryCards::Panel, "the land card's ids end before the factory's");
    static_assert(FactoryCards::CrateConfirm < AwayCard::Panel, "the factory's ids end before the away card's");
    static_assert(AwayCard::Done < MemberIds, "the away card's ids end before the Pokemon's");
    // the island's two areas: its picture (the whole window, a phone's cutout included) and its
    // controls (to the window's edges; a phone: clear of its cutout), which the page's windows
    // over the island share (MenuPC::paintIsland)
    static QRectF PictureArea(const MenuStyle::Canvas& c) { return c.screen; }
    static QRectF ControlsArea(const MenuStyle::Canvas& c) { return c.phone ? c.safe : c.window; }

    explicit PcIsland(PcView& view) : view(view) { clock.start(); }
    ~PcIsland() { stop(); }
    PcIsland(const PcIsland&) = delete;
    PcIsland& operator=(const PcIsland&) = delete;

    // shown (the island built from the store as it is, on the cart the emulator holds); emulator
    // thread (MenuPC::tick)
    void show(MenuHost& host);
    bool shown() const { return link != nullptr; }
    // the page closes, shows the list or isn't drawn (Menu::hidden): the island is freed, its card
    // closed and the carried Pokemon put back (built again when shown again)
    void stop();
    // once a tick: a new store revision builds the island again; the Pokemon on their way are
    // faded; a pick's answer opens the card, or puts the carried Pokemon down
    void tick(MenuHost& host, int storeRevision);
    // still drawing (the Pokemon breathe): the page keeps painting
    bool animating() const { return shown(); }

    // What the page puts over the island: the title and its line (top left), Leave's label (top
    // right), List beside it or not (opened from the PC's page, Leave is the way back to it), the
    // message line (bottom left) and the hint (bottom right; empty: none)
    struct Chrome
    {
        QString title, sub, leave, line, hint;
        bool list = true;
    };
    // over the whole window (the picture: `c.screen`; the controls: `c.safe`); its rects (its own
    // ids) into `rects` while `keep`
    void paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const Chrome& chrome, bool keep, bool padShown,
               WinRects& rects);
    // the frame's line while nothing else is said: what a tap does, or where the carried one goes
    QString hint() const;
    // The input while it shows (and no window is over it), in the page's pixels. The page keeps
    // only its frame's Close (and the windows'): everything else is the island's.
    //   a touch: press() on one of its ids (-1: none); a drag past `slop` from where it began
    //   carries the Pokemon it began on, else looks around (true: redraw); the lift (on one of its
    //   ids, -1: none) puts the carried one down, else is a tap unless it was a drag (dragging())
    void press(QPointF at, int id);
    // the touch was taken away: no tap, and a Pokemon dragged goes back
    void lost();
    bool drag(QPointF from, QPointF to, qreal slop);
    bool dragging() const { return touch.is != Touch::Is::Tap; }
    // the touch is looking around (a drag that carries nothing)
    bool looking() const { return touch.is == Touch::Is::Look; }
    Asked lift(int id, QPointF at);
    // the wheel: zoom about the middle
    void wheel(int notches);
    // the controller; `first`: the first press since the pad was hidden (it only shows the focus)
    Asked pad(const MenuPad& pd, bool first);
    // B / Escape: the carried one put back, else the card closes, else the PC does
    Asked back();
    // the control port: a drag of `by` page pixels
    void pan(QPointF by);
    // `key` picked up (To party with a full party: the party Pokemon tapped next swaps with it);
    // refused (said) while it is on its way
    void hold(int key);

    // the control port's state: {area (the picture's: the whole window), status, progress, layout, frames, members [{id, key, place,
    // rect, spot [x, z], foot [x, z] (where its feet are on the land now, tiles)}] (as the window painted them: their hit ids), places [{place, rect, house (its house's box; null: off the picture)}],
    // machines [{id, rect (the box a tap picks it by: its middle picks it)}], strip [{row, key, rect, faded (as the next paint draws it)}], faded [ids on their way now], faded_drawn [ids the island
    // was given], carried, carry ("nothing" / "held" / "dragged" / "dropping"), focus {on ("nothing" /
    // "member" / "strip" / "aim" / "button" / "control"), n}, marked (the card's button drawn as
    // the pad's focus: only while the pad shows; -1: none), badges (the member ids drawn with the
    // "!": new moves from work), clear_rect (the picture above the strip),
    // card, card_rect, land_card (LandCard::state, null when closed), factory (FactoryCards::state),
    // away (AwayCard::state: the "While you were away" card),
    // fits (while a machine is placed by the pad: the words beside the marker), selected, selected_drawn,
    // poof_waiting, aim ([x, y] or null), aimed {member,
    // place, x, z} (under the aim), swap_with (-1: none), swap_drawn, marker_drawn ({place, x, z} or
    // null), poofs, zoom} (the page's pixels)
    QJsonObject state() const;

private:
    // What the pad's focus is on: a Pokemon (its store id), a strip row, the ground marker (Aim:
    // while one is carried), one of the card's buttons (its id) or List / Leave (Control: its id)
    struct Focus
    {
        enum class On { Nothing, Member, Strip, Aim, Button, Control } on = On::Nothing;
        qint64 n = -1;
        bool operator==(const Focus& o) const { return on == o.on && n == o.n; }
    };
    // what the pad may walk, as last painted (the page's pixels)
    struct Target
    {
        Focus focus;
        QRectF rect;
    };
    // The Pokemon carried: held (a tap or A picked it up: the next tap / A puts it down), dragged
    // (under the touch), or dropping (put down on the ground: the picture's pick says where)
    struct Carry
    {
        enum class Is { Nothing, Held, Dragged, Dropping } is = Is::Nothing;
        int key = -1;       // its key (a party row's, a stored one's)
        u32 pid = 0;        // and its Pokemon's (a party row's key moves on as the party closes up)
        QPointF at;         // Dragged: under the touch (the page's pixels)
        PlaceSpot from;     // an island one: where it stood (none: a party one)
    };
    // The touch: a tap until it goes past the slop, then a look around, a carry, or dead (its
    // Pokemon went mid-drag: nothing till the lift)
    struct Touch
    {
        enum class Is { Tap, Look, Carry, Dead } is = Is::Tap;
        int key = -1;       // the Pokemon it began on (as painted then), -1: none
        QPointF last;       // its last point (a look pans by each step)
    };
    // The pick asked of the picture (its number: the answer says it back) and what it is for: a
    // card (a Pokemon's, the land's, a machine's), the carried one put down, the machine being
    // placed put there
    struct PickAsked
    {
        enum class For { Card, Drop, Place };
        int number = 0;     // 0: none
        For is = For::Card;
        QPointF at;         // where (the page's pixels: a card opens beside it)
    };

    PocketIsland::Answer answerNow() const;
    // a point of the page in the picture's pixels (as the window shows it)
    QPointF inPicture(QPointF at) const { return toPage.inverted().map(at); }
    // the cards, in the list's order (MenuPCIslandCard.h: a tap's pick is offered in it, they
    // tick and paint in it, B asks them from its end): a new card is a member below, its place in
    // cardsOf's one list and CardCount one more (the compiler stops a count that differs)
    static constexpr std::size_t CardCount = 4;
    std::array<IslandCard*, CardCount> cards() { return cardsOf<IslandCard>(*this); }
    std::array<const IslandCard*, CardCount> cards() const { return cardsOf<const IslandCard>(*this); }
    // the one list, for both: `K` is IslandCard or const IslandCard (listOf's array is as long as
    // the cards it is given: another length than CardCount doesn't convert)
    template <typename K, typename Self>
    static std::array<K*, CardCount> cardsOf(Self& self) { return listOf<K>(self.member, self.factory, self.land, self.away); }
    template <typename K, typename... Card>
    static std::array<K*, sizeof...(Card)> listOf(Card&... k) { return {&k...}; }
    // the card that owns hit id `id` (null: none)
    IslandCard* owner(int id);
    // carries out what a card's button (a tap, `byPad`: A) asked next (its act()'s Then): the
    // pad's focus let go, a Pokemon picked up, placing begun (with A, the pad's marker shown at once)
    void doNext(const IslandCard::Then& next, bool byPad);
    // what is under `at`, for a card or a put-down (tick() acts on its answer); a newer pick
    // replaces an older one (a put-down it replaces is put back). false: nothing asked (no
    // island, or no picture yet: a tap then would be answered seconds later)
    bool pick(QPointF at, PickAsked::For why);
    // what a pick's (and the aim's) answer depends on, into the Ask (the lock held): the carried
    // Pokemon and the machine being placed. tick() and pick() both write it, so a drag pressed and
    // let go between two ticks is picked knowing what it carries
    void askForPicks(PocketIsland::Ask& ask) const;
    // a card's pick in flight is forgotten (a carry began, or the pad opened another card)
    void forgetCardPick() { if (asked.is == PickAsked::For::Card) asked = {}; }
    // a card over the island the player opened (one that doesn't give way: the away card gives
    // way to it); any card at all (the away card too): the pad walks its buttons
    bool openedCardShows() const;
    bool anyCardOpen() const;
    // the cards closed, placing stopped
    void closeCards();
    // Build's panel, below its button (the other cards closed, placing stopped)
    void openBuild();
    // `key` picked up (`how`: held, or dragged); false (and said) when there is none or it is on
    // its way
    bool takeUp(int key, Carry::Is how);
    void putBack() { carry = {}; }
    // the strip's row `row` tapped (or A on it): the carried one put there, else its Pokemon held
    void tapStrip(int row);
    // the carried one put down by a touch (a lift, a tap) on `id` at `at`: a strip row, else the
    // ground the picture's pick finds; on a button, a panel or outside the picture: put back
    void putDown(int id, QPointF at);
    // ---- carrying (MenuPCIslandDrop.cpp)
    // the carried one as the drop's rule needs it (PlanDrop)
    Carried carried() const;
    // `c` (the carry just ended) put down at `at` (the page's pixels) as `plan` says (PlanDrop's:
    // the same rule the aim was shown with)
    void carryOut(const Carry& c, const DropPlan& plan, QPointF at);
    // where the ring shows for `plan` while aiming: where the carried one would stand (an island
    // one that wouldn't move: where it stands); none: hidden (a pair, or off the Places)
    PlaceSpot markerFor(const DropPlan& plan) const;
    // the pad's walk (dx, dy) to the nearest target that way; none: the camera looks that way
    void walk(int dx, int dy);
    // where the carried one (or the machine being placed) is aimed (the page's pixels): under the
    // dragging finger, or the pad's marker; none: not carried, or held without the marker (a tap
    // puts it down)
    std::optional<QPointF> aimPoint() const;
    // where the pad's marker starts, up from strip row `row` (as painted; empty: the middle): on
    // the nearest Place's ground (the page's pixels)
    QPointF aimStart(const QRectF& row) const;
    // the pad's marker shown at `at` (the page's pixels), the focus on it
    void aimAt(QPointF at);
    // the pad's marker moved a half-tile step (dx, dy): the camera follows it near the edges; down
    // past the island's bottom, the strip's row under it
    void moveAim(int dx, int dy);
    // the camera follows the focused Pokemon (it stays clear of the edges and the strip): how far
    // it moved the picture (the page's pixels)
    QPointF follow(const QRectF& r);
    // the focused target's rect as painted (empty: none)
    QRectF focusRect() const;
    // the island Pokemon selected now (store ids): the card's, the pad's, the one held
    std::vector<quint32> selectedIds() const;
    // a put-down on the island: `key`'s Pokemon lands at `spot` with a poof, once the island drawn
    // is the newest layout and shows it there (review B1; 4b-4: at that spot, not where it stood)
    void poofWhenThere(int key, PlaceSpot spot);
    bool onItsWay(int key) const { return std::find(ways.begin(), ways.end(), key) != ways.end(); }
    // the strip's row drawn faded: its Pokemon on its way (`on`: PcView::onTheirWay's keys), or
    // dragged
    bool rowFaded(int row, const std::vector<int>& on) const;
    QString nameOf(int key) const;

    PcView& view;
    std::shared_ptr<PocketIsland::Link> link;
    int revision = -1;
    int layoutNumber = 0;               // the newest layout asked for (state: layout_asked; the one drawn: layout)
    QByteArray shownLayout;              // the last layout asked for (the same again isn't built)
    QByteArray shownWalks;               // the carriers' walks last sent (the same again isn't sent)
    int walkStep = -1;                   // the island clock's step the walks were last asked at
    int pickNumber = 0;                  // the last pick's number
    PickAsked asked;                     // the pick waiting for its answer
    // the cards (cards(): their order)
    MemberCard member;                   // the Pokemon's (decision 2)
    FactoryCards factory;                // Build, placing, a machine's card (piece 4c-2)
    LandCard land;                       // the land's card (a tree, a rock: piece 4c-1)
    AwayCard away;                       // "While you were away" (4c-3b branch 3)
    Carry carry;
    Touch touch;
    std::vector<int> ways;               // the keys on their way (PcView::onTheirWay), this tick
    Focus focus;                         // the pad's
    QPointF aimPad;                      // the pad's marker (the page's pixels), while focus is Aim
    PocketIsland::Under aimed;           // what the island answered for the aim (last tick)
    DropPlan aimPlan;                    // and what a drop there would do (the blue pair, the ring)
    int settledLayout = 0;               // the last layout whose automatic spots were sent
    QElapsedTimer clock;                 // the selection's pulse; how long a landing waits
    // A Pokemon put down on the island, waiting to land (its poof): its PID, the spot it goes to,
    // when (forgotten after PoofWaitMs: the store refused, or it was taken away). Two at most: a
    // trade of spots lands both.
    struct Landing
    {
        u32 pid = 0;
        PlaceSpot spot;
        qint64 since = 0;
    };
    std::vector<Landing> landings;
    int poofNumber = 0;                  // the last poof asked (the Ask's number)
    // as the window painted last (the page's pixels: what input meets)
    QRectF shownArea;                    // the picture's area
    QRectF shownControls;                // the controls' area
    QRectF clearArea;                    // its part above the strip (the camera keeps the focus in it)
    QTransform toPage;                   // the picture's pixels to the page's
    std::vector<PocketIsland::OnScreen> membersShown;   // the Pokemon (their hit ids: MemberIds + index)
    std::array<QRectF, 6> stripShown;    // the strip's rows
    std::vector<Target> targets;         // the pad's
    int markedShown = -1;                // the card's button marked as the pad's focus (-1: none)
    std::vector<quint32> badgesShown;    // the Pokemon drawn with the "!" (their member ids)
};
}  // namespace PcPage

#endif
