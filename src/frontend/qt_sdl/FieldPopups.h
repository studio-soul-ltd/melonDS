/*
    Duotone: the field popups (GPL-3.0, same as melonDS). Mock-ups build/mockups/C/field.html,
    README "Field popups"; notes docs/MENUS.md "Field popups".

    On the map (outside battle) the text overlay (TextUI) asks this file to draw, in the Duotone
    look and the player's colours (MenuStyle::ForPlayer):
      - the game's Yes / No (a bmp_menulist.c menu whose two rows read YES / NO): two big buttons,
        stacked on the right on a desk, side by side in the middle on a phone
      - the game's other list menus (script choices: the dev room's shelves, tutors, elevators):
        a list card of rows
      - an item found / received: a card with the item's picture (the ROM's, build/item_icons),
        name, how many and its pocket, above the game's own message (which stays)
      - the Pocket Dimension's note: a Pokemon went to the game's PC box instead of the store (a gift,
        a trade: not a catch, whose screen says it), with why (PocketWarnings.h's words): a small
        card at the top for 5 s from the moment it is first drawn on the map, then it fades
      - Bianca's question before her Poke Ball lesson on Route 19 (src/events/bianca_lesson.py:
        "Shall I show you how it's done, or are you raring to go?" + the game's Yes / No): two tall
        cards, "Watch Bianca" (Yes: her sprite from the ROM, trainer front 38) and "I know how"
        (No: a Poke Ball), side by side on a desk and a phone (Left / Right walk them)
    The game's own menu logic stays: the cursor is the game's (TextUI walks it with Up / Down and
    presses A, as before; every DS button still reaches the game's menu), so these only draw. The
    speech boxes stay TextUI's white look (the lead's decision of 2026-11-26).

    How the item card knows: the bag in RAM (GameData + 0x190 -> 614 {u16 item, u16 count}
    slots, the five pockets in a row) is summed per item every map frame; a count that rises
    while a message shows (or the next one does within ~1.5 s) is an item got. Not in a shop, the
    bag or right after one (the shop's buying adds items too); a frame missed (battle, another
    screen) only takes the counts again. Language-free: no text is matched.

    Off (Settings, Game "Duotone popups" = Duotone.FieldPopups; control field_popups): TextUI
    draws the menus as before (the game's white look), no cards.

    Threads: frame() on the emulator thread, the paint* / state calls on the GUI thread; the
    shared bits under this object's own mutex. TextUI calls paintMenu with its own mutex held.
*/
#ifndef FIELDPOPUPS_H
#define FIELDPOPUPS_H

#include <array>
#include <atomic>
#include <functional>
#include <mutex>
#include <optional>
#include <vector>

#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include "FieldPopupsLook.h"
#include "KeyBindings.h"
#include "OverlayClock.h"
#include "types.h"

namespace melonDS { class NDS; }

class FieldPopups
{
    const OverlayClock& clock;   // the cards' and notes' animations (OverlayClock.h; first: the members below may use it)
public:
    explicit FieldPopups(const OverlayClock& c) : clock(c) {}
    // the setting (default on); any thread
    bool on() const { return enabled.load(); }
    void setOn(bool v) { enabled = v; }

    // An item another screen tells of as it comes into the Bag (a run's toast): the next frame() makes no card of it.
    // Emulator thread, before that frame()
    void toldElsewhere(melonDS::u16 item) { told.push_back(item); }

    // Emulator thread, every frame TextUI reads the map's text (not on the name / intro screens).
    // messages = each message on the screen as plain text; shop / bag = the Poke Mart's list or
    // the bag is up (their items don't count as found)
    // waiting = per message: printed to its end, waiting for A (TextUI's Message::more)
    struct FrameIn { QStringList messages; std::vector<bool> waiting; bool shop = false, bag = false; };
    // Returns, per message, whether the item card stands in for it (the game's "You found / You
    // received X!": TextUI then draws no speech box for it, the card is all there is; Playwright's
    // request, 2026-12-05). The next line ("Nate put the X in the ... Case.", the giver's next words)
    // shows in its box again and the card goes.
    std::vector<bool> frame(melonDS::NDS* nds, melonDS::u32 playerState, const FrameIn& in);
    // Emulator thread, after frame(): the card is up and its message hasn't come yet (the bag's
    // count rises a few frames before the game opens its "You got X!" window). TextUI cuts the
    // message window's place out meanwhile, so the game's own window never shows for the frame it
    // opens in, before TextUI reads it and the card hides it (card 71b6kvvq)
    bool awaitsMessage() const { return enabled && card.on && !card.messageSeen; }

    // GUI thread. `area` = where TextUI paints (the safe area on a phone, its own coordinates),
    // full = the whole window's size (the canvas unit comes from it), msgs = the speech boxes as
    // drawn this paint. Returns the rows' rects (top to bottom; Yes then No) for TextUI's taps.
    struct MenuView { QStringList items; int top = 0, rows = 0, cursor = 0; };
    std::vector<QRectF> paintMenu(QPainter& p, const QRectF& area, QSizeF full, const MenuView& m,
                                  const std::vector<QRectF>& msgs);
    // Emulator thread (any time): the Pocket Dimension's note (PocketWarnings::BoxNoteTitle /
    // BoxNoteLine); a second one before the first has gone takes its place. With the setting off,
    // nothing (the game's own "sent to the PC" line stays). An empty title: the line alone, in a lower box
    void boxNote(const QString& title, const QString& line);
    // ... a note of the app's own, longer up, shown whatever the setting. It waits for the Pocket's to go,
    // and comes back after one that takes its place
    void appNote(const QString& title, const QString& line);
    // Each frame: whether something covers the app's note (a battle, a choice, a menu). Its time stands still then
    void hideAppNote(bool on);
    // the item card and the Pocket Dimension's note (drawn under the menus, over the map)
    // returns the item card's rect (empty: none), for TextUI's taps
    QRectF paintCards(QPainter& p, const QRectF& area, QSizeF full, const std::vector<QRectF>& msgs,
                      const std::function<QImage(int)>& icon, const std::function<QString(int)>& name);
    // The same two in the new look (FieldPopupsLook.h), on a page as big as the window: every rect is in
    // the window's units. clear = what the talk leaves free; ball = a Poke Ball's picture (Bianca's question);
    // said = the game's words the item card stands in for
    using Hint = std::function<KeyBindings::Hint(int action)>;
    std::vector<QRectF> paintMenu(UiPage& page, const RomArt& art, const MenuView& m, const FieldPopupsLook::Clear& clear,
                                  const QImage& ball, const Hint& hint);
    QRectF paintCards(QPainter& p, UiPage& page, const RomArt& art, const FieldPopupsLook::Clear& clear, const UiLine& said,
                      const std::function<QImage(int)>& icon, const std::function<QString(int)>& name);
    bool playsRosa() const { std::lock_guard<std::mutex> g(lock); return rosa; }
    bool asksBianca() const { std::lock_guard<std::mutex> g(lock); return askBianca; }   // her lesson's question is up
    bool showsCards() const;            // a card or note is up (or fading): the panel is drawn
    // the picture changes by itself (the card's turning rays, a fade), or once more after it went
    // (a clean last picture): TextUI's animation tick
    bool animating() const;
    // where the cards were painted last (device pixels of a w x h picture; empty when the last
    // paint was another size, e.g. a screenshot): the OpenGL view repaints only this rect while
    // nothing but the cards moves (Screen.cpp, card fqe2x193)
    QRect animRect(int w, int h) const;
    // Screen.cpp: the paint on this thread is such a part (a picture of only that rect): it
    // records nothing (the rect, what was shown)
    static void SetPartialPaint(bool on);
    static bool PartialPaintOn();
    bool horizontalYesNo() const { return yesNoSideways.load(); }   // phone: Left / Right walk it
    static bool IsYesNo(const QStringList& items);
    void shiftRects(QPointF d) { std::lock_guard<std::mutex> g(lock); if (rectsFresh) for (QRectF& r : lastRects) r.translate(d); rectsFresh = false; }   // TextUI: safe area -> window
    // control port: state.popups
    QJsonObject state() const;

private:
    std::atomic<bool> enabled{true};
    std::atomic<bool> yesNoSideways{false};
    mutable std::mutex lock;

    // ROM facts (emulator thread; read once per ROM)
    const melonDS::u8* romFor = nullptr;
    std::vector<melonDS::u8> pocketOf;  // per item: 0 Items, 1 Medicine, 2 TMs & HMs, 3 Berries, 4 Key Items
    void loadRom(melonDS::NDS* nds);
    QImage biancaPic;                   // Bianca's battle front (trainer sprite 38), its standing frame

    // Bianca's lesson question is on the screen (its words, AskWords: emulator thread, under lock)
    bool askBianca = false;
    int asksShown = 0;
    bool askWasUp = false;
    std::vector<QRectF> paintAsk(QPainter& p, const QRectF& area, QSizeF full, const MenuView& m,
                                 const std::vector<QRectF>& msgs, const QImage& bianca, bool rosa);

    // the bag's counts per item (emulator thread)
    std::array<melonDS::u16, 1024> counts{};
    bool haveCounts = false;
    std::vector<melonDS::u16> told;     // items added to the Bag that another part tells of (toldElsewhere)
    melonDS::u32 lastFrame = 0;
    int shopCool = 0;                   // frames since a shop / the bag was up (no cards meanwhile)

    struct Card
    {
        bool on = false;
        int item = 0, count = 0, total = 0, pocket = -1;
        int kind = -1;                  // 0 found, 1 received, -1 not known yet (from the message)
        bool messageSeen = false;
        bool standsIn = false;          // it stood in for a message (frame(): the speech box hidden)
        bool waiting = false;           // that message waits for A (the card shows "A" / a tap)
        int quiet = 0, age = 0;         // frames with no message / since it began
        qint64 startMs = 0, endMs = 0;  // when it came / went (wall clock: fades)
    } card;
    struct Note
    {
        QString title, line;
        bool on = false;
        qint64 cameMs = 0;              // when boxNote() gave it
        qint64 startMs = 0;             // first drawn (0: not yet: it waits for the map)
        bool app = false;               // the app's own (appNote)
        qreal height = 0;               // its box as last painted, in the layout's units (state)
    } note;
    std::optional<Note> laterNote;      // the app's, while the Pocket's is up
    qint64 hiddenAt = 0;                // since when hideAppNote is on (0: it isn't)
    int notesShown = 0;                 // tests: how many came
    int notesDropped = 0;               // ... and how many went unseen (dropStaleNote, a replaced one)
    // (under lock) a note that can no longer be drawn goes; one never drawn is counted and logged
    void dropStaleNote(qint64 now);
    void noteDropped(const char* why);
    // (under lock) waiting to be drawn (for at most NotePendingMs: a long shop or bag, the setting
    // turned off meanwhile, drop it) or drawn and not yet faded out; never with the setting off
    bool noteUp(qint64 now) const;
    bool noteHidden() const { return note.app && hiddenAt; }
    qint64 noteAge(qint64 now) const { return (noteHidden() ? hiddenAt : now) - (note.startMs ? note.startMs : note.cameMs); }   // ms since it was first drawn, or came
    void addNote(const Note& n);
    bool rosa = false;
    melonDS::u32 playerState = 0;       // (tests: state.popups.player_state)
    int cardsShown = 0;                 // tests: how many came

    // What paintCards draws now, and how solid (the note's time starts here, at its first whole paint)
    struct Up { Card card; Note note; bool cardUp = false, noteUp = false, rosa = false; qreal cardAlpha = 0, noteAlpha = 0; };
    Up cardsUp(qint64 now);
    // ... and what it drew: drawn = all of it (painter's units), noteHigh = the note's height in its layout's
    // units, moves = the card's picture goes on moving once it is solid
    void cardsDrawn(QPainter& p, const Up& up, const QRectF& drawn, qreal noteHigh, bool moves);
    void menuDrawn(const std::vector<QRectF>& rects, const char* kind, int cursor, bool inWindow);

    // GUI thread: what paintMenu drew last (state())
    QString lastKind;
    std::vector<QRectF> lastRects;
    int lastCursor = -1;
    bool lastInLook = false;            // it was the new look's paint
    bool rectsFresh = false;            // drawn this paint, not yet moved to window coordinates
    qint64 lastPaintMs = 0;             // when paintMenu last drew (state: menu_ms; real time, a test's wait)

    // what paintCards drew last (animating(), animRect())
    bool paintedVisible = false;
    QRect paintedRect;                  // device pixels
    QSize paintedDev;                   // the picture's size
    bool paintedStill = false;          // the card as it was painted stays so until it goes
    UiLine lastSaid;                    // the words it stood in for (it still shows them while it fades out)
    qint64 lastSaidOf = 0;              // ... which card's (its startMs)
    qint64 paintedKey = 0;              // which card / note it was (cardsKey: another one = paint it all)
    qint64 cardsKey(qint64 now) const;  // (under lock)
    // the card's rays drawn once (half resolution; turned and scaled when drawn): any paint thread
    std::mutex raysLock;
    QImage raysPic;
    qreal raysKey = -1;                 // its radius in picture pixels
    // paint time per part (GUI / render thread; state paint_ms = sums + counts; IRON_POPUP_TIMING=1
    // also prints averages): 0 the card's rays, 1 the card (panel, ring, icon), 2 its text,
    // 3 a Yes / No, 4 a list (card fqe2x193)
    static constexpr int TimeParts = 5;
    double paintSum[TimeParts] = {}, paintMax[TimeParts] = {};
    int paintN[TimeParts] = {};
    void notePaint(int part, double ms);
};

#endif
