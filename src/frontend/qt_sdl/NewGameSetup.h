/*
    Duotone: the new-game setup page (GPL-3.0, same as melonDS).

    Before the professor's introduction a new game waits (src/code/save/new_game.cpp, mailbox
    IRONNEWG) while this page lets the player turn four features off for the save, once and for
    good: affixes and rarity, the level cap, the battle panel's numbers, Pick four; and how the
    story starts (2026-12-02): the story, "Skip the intro" (free at home) or "Veteran" (starter
    and partner picked here, start on Route 19). The answer is
    written into the game's mailbox; the game stores it in story variable 0x4066 (bits =
    "off" switches, bit 15 = chosen), which the panel and the save screen read back.
    Below the four, outside the presets, the Pocket Dimension's own switch (bit 7, an "on" switch):
    unfinished (its WIP tag), so off unless turned on; there only when the game says it is built
    with it (IRONNEWG v4 `offers`).
    docs/SAVE_BLOCK.md "New-game settings", docs/DEBUGGING.md "New-game setup page".

    The prologue (2026-12-10, card 9692tdep; docs/EMULATOR_OPENING.md "The prologue in the new
    game"): after Start the page hands over to the opening (OpeningScreen) playing the prologue,
    where the player picks Nate or Rosa; only then does the answer go, with the pick (`gender`) and
    `prologue` = 1 (IRONNEWG v3). Later, while the game waits at the new game's first event
    (state Flight), the opening plays the flight to Mom (opening/to_mom.json) if there is one.
    IRON_OPENING=0: no prologue and no flight. With no prologue pick and no test character
    (IRON_NEW_GAME_CHARACTER) the page hands over to its "Nate or Rosa" picker (CharacterPicker.h,
    phase Picking), which it forwards its input, paint and state to.

    Threads: every call is made with the battle panel's mutex held. update() and pad() run on the
    emulator thread, paint() / press() / lift() / typeKey() on the GUI thread.
*/
#ifndef NEWGAMESETUP_H
#define NEWGAMESETUP_H

#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>

#include "DsRam.h"
#include "CharacterPicker.h"
#include "MenuScroll.h"
#include "PageScroll.h"
#include "PlayerArt.h"
#include "UiPage.h"
#include "UiScroll.h"

class AppShellHost;
class OpeningScreen;
class RomArt;
class UiPrompts;
struct NewGameView;
class QJsonArray;

// The page's drawing, shared with its picker (CharacterPicker): a canvas of fixed units scaled to
// fit the window (on a phone, clear of the cutout and the corners), the pixel font with a shadow
namespace NewGamePage
{
constexpr qreal LandW = 1024, LandH = 576;   // the landscape canvas
struct Canvas
{
    QPointF o; qreal s = 1;
    QRectF r(qreal x, qreal y, qreal w, qreal h) const { return QRectF(o.x() + x * s, o.y() + y * s, w * s, h * s); }
};
bool PhoneLayout();   // the phone's layout (Android, IRON_PHONE_LAYOUT)
Canvas Fit(int winW, int winH, qreal w, qreal h);
void Text(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, qreal scale, const QColor& c);
QJsonArray RectJson(const QRectF& r);
}

class NewGameSetup
{
public:
    NewGameSetup(const AppShellHost& host, OpeningScreen& opening) : host(host), opening(opening) {}

    // The settings bits (src/code/save/new_game.cpp, iron_level_cap.h IRON_SETTING_*; append-only;
    // Duotone's tests/test_save_block.py checks every one against the game's header).
    // The play bits (`Play`: iron_level_cap.h IRON_SETTING_PLAY) are not on this page: the app sets
    // them while the player plays (PlayBitWrites), in the story variable; the game's save block takes
    // them into record 2 at each save (save_block.cpp syncPlayBits).
    enum : melonDS::u16 { NoAffixes = 1, NoLevelCap = 2, NoNumbers = 4, NoPickFour = 8, Known = 0xF,
                          StartHouse = 0x10, StartVeteran = 0x20, Starts = 0x30,
                          PickFourTaught = 0x40,   // Pick four's "Played VGC-style battles before?" was answered (PickLesson.h)
                          FollowerOff = 0x100,     // the Options' "Follower" is off (0 = on: every older save)
                          Play = PickFourTaught | FollowerOff,   // every play bit: the OR of the named ones
                          PocketOn = 0x80,         // the Pocket Dimension is in this game (an "on" switch)
                          Chosen = 0x8000 };
    static constexpr int Features = 4;
    // the story variable in the event work (0x4066 = Works[0x66]) and, in a .sav, the event work
    // block (first copy; Works[431] u16 then the flag bytes: checked on the dev save 2026-12-01)
    static constexpr melonDS::u32 SettingsVar = 0x4066;   // IRON_SETTINGS_VAR (src/events_vars.json)
    static constexpr melonDS::u32 VarOffset = (SettingsVar - 0x4000) * 2, SaveEventWork = 0x1FF00;

    // The game's save-block mailbox (Duotone's src/mailboxes/IRONSAVE.json) once a save is loaded, 0
    // when it isn't found: main RAM is searched at most every 2 s until it is
    static melonDS::u32 SaveMailbox(melonDS::NDS* nds);
    // This save's settings from RAM (Engine 12): record 2 of our save block as the game's IRONSAVE
    // mailbox reports it (+0x58 bits, +0x5C source, 0 = not read yet; src/code/save/save_block.cpp),
    // else story variable 0x4066 (the record's mirror): event work = *(GameData + 0x1AC), GameData =
    // the player state (the zone mailbox) - 0x114. The play bits always from the variable (their
    // live copy: the record has them only as of the last save). 0 = everything on (also before the
    // map is known).
    static melonDS::u16 CurrentSettings(melonDS::NDS* nds, melonDS::u32 playerState);
    // The play bits' one writer (the app shell owns one): changes asked for while playing (Pick
    // four's question answered: on; Settings > Game "Show the pick-four tutorial again": off), kept
    // until the emulator thread has written them into the story variable, for the save to keep at
    // its next save (save_block.cpp syncPlayBits). Only bits within Play are ever written. What is
    // asked belongs to the game it was asked in: clear() drops it when another game takes its place
    // (AppShell::forgetGame: a boot, a save state loaded), so it never lands in another save.
    class PlayBitWrites
    {
    public:
        // `bits` on or off (a later ask for the same bit wins)
        void ask(melonDS::u16 bits, bool on);
        bool pending() const { return on || off; }
        // the settings as they will read once what is asked is written
        melonDS::u16 over(melonDS::u16 settings) const { return melonDS::u16((settings | on) & ~off); }
        // Emulator thread: writes what is asked into the story variable (one read, one write of
        // over(it)). false = no game's variable to write (no map known yet): everything stays
        // asked, for a later frame.
        bool write(melonDS::NDS* nds, melonDS::u32 playerState);
        // drops everything asked (nothing is written)
        void clear() { on = off = 0; }

    private:
        melonDS::u16 on = 0, off = 0;   // (within Play; never both for one bit)
    };
    // Where CurrentSettings reads them (tests write there): the mailbox's +0x58, else the variable; 0 none
    static melonDS::u32 SettingsAddress(melonDS::NDS* nds, melonDS::u32 playerState);
    // Record 2 in a .sav (the save screen), through the engine library's save-block reader
    // (duo_save_record): the copy save_block.cpp would load (this game's trainer ID, the counter
    // of the newer main copy that holds a game, sealed, checksum right; the newest generation).
    // A save tied to a store (record 3) reads as PocketOn whatever its bit says, as the game reads
    // it (save_block.cpp pocketOn). false = none (the caller then reads the variable).
    static bool SaveRecordSettings(const unsigned char* sav, size_t size, melonDS::u16& bits);
    // "All on" / "Off: Affixes, Level cap", then the Pocket Dimension if on and the start, for the save screen and the logs
    static QString Describe(melonDS::u16 bits, bool shortNames = false);
    static const char* Key(int feature);   // "affixes", "level_cap", "numbers", "pick_four"

    // Emulator thread, every frame: finds the game's question, writes attach / the answer (after
    // the prologue), and plays the flight to Mom when the game waits for it. It
    // never stops watching (MailboxWatch, DsRam.h): whenever the live mailbox is asking and not yet
    // answered, the page shows (at power-on, and again after every reset: the game's own soft reset,
    // which the emulator never sees, and System → Reset), so it needs no idea of when a boot starts.
    // inField = a zone has been known (RouteDex keeps the last one, so it stays true after a reset):
    // only the full-RAM scans slow down. true = what shows changed.
    bool update(melonDS::NDS* nds, bool inField);   // once a frame
    // the page, or the picker after it (Picking: no prologue picked the character)
    bool shown() const { return watch.box != 0 && (phase == Showing || phase == Picking); }
    // Emulator thread: the DS buttons (active low) while shown. Up / Down pick a preset, Right goes
    // into the rows in Custom (A flips one), then the Pocket Dimension's row (in every preset) and
    // on to Start, Left back, START = Start.
    void pad(melonDS::u32 mask);
    // keepRects false: a picture of another size (a screenshot, the recorder)
    void paint(QPainter& p, int winW, int winH, bool keepRects = true);
    void press(int x, int y);
    void drag(int x, int y);
    void lift(int x, int y);
    // The new look on a phone shows only a part of its two columns: they scroll (Duotone docs/UI_LOOK_BUILD.md).
    // stick: the one that doesn't walk (AppScreen::scrollStick), true = it is the page's
    bool stick(float y);
    bool moving() const { return shown() && art && (column.moving() || rules.moving()); }
    // PC keyboard: arrows as the D-pad, Space / A-like = A, Enter = Start; numberKey: 1-3 presets. true = taken.
    bool typeKey(const QString& text, int qtKey);
    bool numberKey(int digit);
    // control port: state.new_game, and new_game_pick {"preset": "duotone|black2|custom", "off": [...],
    // "pocket": true, "mode": "story|house|veteran", "starter": "snivy|tepig|oshawott", "partner": "scraggy|mienfoo|cleffa", "start": true}
    QJsonObject state() const;
    QString testPick(const QJsonObject& args);
    melonDS::u32 version() const { return ver + picker.version() + runnerStep(); }

private:
    // Prologue: Start was pressed, the opening plays (the answer waits for its pick); Picking: no
    // prologue picked (none, or it failed), so the plain picker asks "Nate or Rosa"; Flight: the
    // opening plays the flight to Mom while the game waits at its first event
    enum Phase { Looking, Showing, Prologue, Answered, Flight, Picking };
    // the layout the user picked (2026-12-01, mockup "C · Presets + custom"): three presets on the
    // left (Duotone = everything on, the default; Closer to Black 2 = all four off; Custom), the
    // features on the right ("In this game", switches in Custom), an explanation, Start
    enum Preset { PresetDuotone = 0, PresetBlack2 = 1, PresetCustom = 2, Presets = 3 };
    enum Area { AreaPresets = 0, AreaRows = 1, AreaStart = 2, AreaMode = 3, AreaPocket = 4 };
    // how the story starts (the "Start" rows under the presets; Veteran shows two more: starter, partner)
    enum Mode { ModeStory = 0, ModeHouse = 1, ModeVeteran = 2, Modes = 3 };
    melonDS::u16 modeBits() const { return mode == ModeHouse ? melonDS::u16(StartHouse) : mode == ModeVeteran ? melonDS::u16(StartVeteran) : 0; }
    int modeRows() const { return mode == ModeVeteran ? 3 : 1; }
    void pickIn(int modeRow, int i);   // row 0 the start, 1 the starter, 2 the partner
    melonDS::u32 picksWord() const { return melonDS::u32(starter + 1) | melonDS::u32(partner + 1) << 8; }
    void defaultsFromEnv();
    bool ask(melonDS::NDS* nds);      // the live box waits: show the page (or answer the skip-intro boot)
    bool follow(melonDS::NDS* nds);   // the page is up: the game gave up, or Start was pressed
    bool prologueOver(melonDS::NDS* nds);   // the prologue played: the answer goes with its pick
    bool flight(melonDS::NDS* nds);   // the game waits for the flight to Mom, or it is playing
    bool answerOrPick(melonDS::NDS* nds);   // no prologue pick: the test's character, else the picker
    bool picking(melonDS::NDS* nds);  // the picker is up: the game gave up, or the pick was confirmed
    // the answer (picks, and from v3 the character and whether the prologue played), `answer` last
    void answer(melonDS::NDS* nds, melonDS::u32 settings, melonDS::u32 gender, bool prologue);
    melonDS::u32 settingsWord() const;   // the page's answer: the switches, the start, Chosen
    void drop();   // the question is gone: back to Looking (and the prologue / flight stopped)
    bool v3(melonDS::NDS* nds) const;   // the live box has `gender`, `prologue`, `flight`
    melonDS::u16 bits() const { return preset == PresetDuotone ? 0 : preset == PresetBlack2 ? melonDS::u16(Known) : customOff; }
    void choose(int preset);
    void toggle(int i);
    void togglePocket();
    melonDS::u16 pocketBits() const { return pocketOffered && pocket ? melonDS::u16(PocketOn) : 0; }
    int belowRows() const { return pocketOffered ? AreaPocket : AreaStart; }   // the controller: under the list
    void start();
    void move(int dx, int dy);
    void activate();
    bool follows(melonDS::NDS* nds, bool inField);       // update()'s: what the game asks and does
    struct Place { QString name; QRectF rect; };
    std::vector<Place> places() const;                   // today's look: what can be tapped, by the new look's names
    QString nameAt(QPointF at) const;                    // ... and what of it is there
    QRectF rectOf(const char* key) const;                // where a thing is, in either look
    void act(const QString& name);                       // it was tapped
    QString explanation() const;
    void paintScreen(QPainter& p, int winW, int winH);
    void paintPocketRow(QPainter& p, const QRectF& r);
    // the new look (NewGameSetupView.cpp; Duotone docs/UI_LOOK_BUILD.md)
    const RomArt* look() const;                          // null: today's
    void readArt(melonDS::NDS* nds);                     // emulator thread: Nate and Rosa from this game, once
    melonDS::u32 runnerStep() const;                     // the picker's runner: which of his pictures is due
    void paintLook(QPainter& p, int winW, int winH, bool keep);
    void toTop();                                        // both columns, as the page comes up
    void bringIntoView(const QString& name);             // what has that name (none: nothing moves)
    NewGameView view() const;
    QString cursorName() const;                          // what the controller is on, as the page names it
    UiPrompts prompts() const;

    const AppShellHost& host;
    OpeningScreen& opening;         // plays the prologue and the flight (OpeningScreen.h)
    MailboxWatch watch;             // the live IRONNEWG (DsRam.h)
    Phase phase = Looking;
    int preset = PresetDuotone;
    melonDS::u16 customOff = 0;     // Custom's switches (bits above)
    bool pocketOffered = false;     // the game has the Pocket Dimension (IRONNEWG `offers`): its row shows
    bool pocket = false;            // its switch (no preset touches it)
    bool startPressed = false;      // Start: the answer goes to the game on the next frame
    int area = AreaPresets, row = 0;   // what the controller is on (row: a feature in Custom)
    bool padShown = false;          // the highlight shows after the first D-pad / A press
    melonDS::u32 prevPressed = 0;
    int repeatDir = 0, repeatFrames = 0;
    QString pressed;                // what a finger went down on (today's look; the new one's: targets)
    melonDS::u32 ver = 1;
    int mode = ModeStory, starter = 1, partner = 1;   // (Tepig, Mienfoo)
    int modeRow = 0;                // AreaMode: which of its rows the controller is on
    melonDS::u32 character = 0;     // IRON_NEW_GAME_CHARACTER (NewGameGender): GenderBoy / GenderGirl / GenderNone
    melonDS::u32 gender = 0;        // the answer's character (state; NewGameGender)
    bool prologuePlayed = false;    // the answer said the prologue played (state)
    CharacterPicker picker;         // phase Picking: "Nate or Rosa" (its own screen and input)

    // the layout, window pixels (set by paint)
    qreal scale = 1;
    QRectF presetRects[Presets], rowRects[Features], pocketRect, startRect, cardRect, modeRects[3][3];
    bool upright = false;

    UiTargets targets;              // the new look's places, and its touch
    PageScroll column;              // its left column on a phone ...
    MenuScroll rules;               // ... and the rules on the right, each with its sign, and where it was last painted
    UiScroll moreColumn, moreRules;
    QRectF columnAt, rulesAt;
    const RomArt* art = nullptr;    // the page is in the new look, with these parts; null: today's
    PlayerArt players;
    const void* playersFrom = nullptr;   // the ROM they were read from
    QImage logo;                    // (the GUI thread's)
    bool logoTried = false;
};

#endif
