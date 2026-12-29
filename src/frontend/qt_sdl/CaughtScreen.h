/*
    Duotone: the caught screen (GPL-3.0, same as melonDS; docs/MENUS.md "The caught screen").

    The lead (2026-12-03): "When you catch a Pokemon it goes to the Pokedex, but the Pokedex screen
    is outdated and looks really bad. And so does having to use the touch screen to name the
    Pokemon. Fix that so it's all ONE screen."

    What the game does after a catch (found 2026-12-03 in a test window, a wild Patrat and a Master
    Ball on the engine; all of it still inside the battle's own proc: the battle overlay stays
    loaded, the battle panel's client is gone):
      1. the battle's closing ("Gotcha! Patrat was caught!", EXP), then BtlSetup +0xA8 = 5 (caught)
         with +0xAC = the caught one's place in the foe's party (BtlSetup +0x28, a PokeParty:
         u32 capacity, u32 count, 220-byte records);
      2. a Pokemon new to the Pokedex: the old 2D Pokedex page on the top screen ("Pokedex
         registration completed.", number, category, height / weight, the entry), waits for A;
      3. "Give a nickname to the caught Patrat?" with Yes / No on the touch screen (A = Yes);
      4. Yes: the game's name entry ("Patrat's nickname?", its keyboard on the touch screen; the
         same namein proc as the starter's nickname: setup mode 1 + species);
      5. the Pokemon goes to the party or, with six, to the PC; then the field.
    The battle panel hides the battle's own layers while the battle overlay is loaded and the text
    overlay was off then (it only runs outside battle), so steps 2-4 showed as a flat teal top
    screen with the game's touch screen keyboard below: what the lead saw.

    This screen covers the whole window from step 2 to the end and drives the game underneath:
      - Starting: the card shows at once; the game runs at full speed with no sound (turbo) while A
        is pressed through the Pokedex page and the question (A = Yes) until the name screen is up;
      - Naming: the text overlay reads the game's name screen as for the starter (TextUI is on
        meanwhile: frameEnabled()); typing becomes taps on the game's own keyboard; the cry plays;
        an empty name = no nickname (the game's rule), so "Keep name" = clear + OK, "Done" = OK;
      - Finishing: the name screen closed: the card says where the Pokemon went (the party or the
        PC, from the party count when it was caught), A is pressed through the game's last lines at
        full speed until the battle overlay unloads.
    What the player sees is three calm steps (2026-12-08, Playwright's pick of the mock-ups, card
    3yqchjbp), whatever the game underneath is at:
      1. Caught!: the sprite, name, sex, tier, level, type, NEW (a new Pokedex entry only), the
         Unova number and category, the affixes in a line; Give a nickname / Details / Done (Done =
         keep the species' name);
      2. Details: the summary card's tabs Info / Stats / Moves / Affixes; on Affixes each affix is
         a row that opens its description (battle_data.tsv's A lines, AffixScreens::affixOf);
      3. Nickname: a PC gets a text box with the species' name shown selected (typing replaces
         it: the game's name starts empty) and no keys until the controller is used (then the
         name card's keys under the box); a phone gets our keys ten across (NameKeyboard's flat
         phone keys, as every name screen on a phone: flat keys in the card; the symbols page
         leads to a page of the game's pictures) with Done / Keep name beside them; only these
         keys type (a tap on the name box does nothing: no phone keyboard).
    Keys typed or A / Done pressed while Starting are kept and replayed when the name screen comes.
    Game-code battles (IRON_ENGINE_BATTLES=0) go the same way (same procs). IRON_NO_CAUGHT=1 = off
    (the game's own screens, as before).

    Data: the caught Pokemon's record and battle_data.tsv's names, types, abilities, affixes and
    form sprites through the game data reader (GameData.h), the ROM's own Pokedex text (a/0/0/2: 464 categories, 442 entries,
    451 heights, 471 weights by Pokedex index; a/0/9/7 #0 the form chain; a/0/1/6 #826 Unova
    numbers), the sprite through PokeSprite (the summary card's renderer). NEW = its caught bit in
    the game's Pokedex (save data in RAM: party pointer GameData +0x194 = save +0x18E00; Pokedex
    save +0x21400, caught bits +8) was clear when the battle started (species <= 672; past that the
    tag shows when the game showed its registration page... not detected: no tag).

    Threads: frame() / pad() on the emulator thread, paint() / click() / typeKey() on the GUI
    thread, all with AppShell's mutex held.
*/
#ifndef CAUGHTSCREEN_H
#define CAUGHTSCREEN_H

#include "OverlayClock.h"
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "AffixLines.h"
#include "duo_engine.h"
#include "PocketWarnings.h"
#include "PokeSprite.h"
#include "TextUI.h"
#include "types.h"

class AppShellHost;
struct AppView;
struct SummaryView;
namespace melonDS { class NDS; }

class CaughtScreen
{
public:
    CaughtScreen(const OverlayClock& clock, AppShellHost& host, TextUI& text);
    ~CaughtScreen();
    // the new look's details: a Pokemon as the Summary shows it, all but its affixes (AffixScreens::viewOf)
    std::function<SummaryView(const DuoMon& record, int moveFocus)> summaryOf;
    void load(const std::string& romDir);
    // Emulator thread, every frame. inBattle = the battle panel's client is up (the battle's own
    // menus), battleLoaded = the battle overlay is in RAM, onField = back on the map; playerState = the field's player state
    // (0 = not known); text = the text overlay (its name screen), after its frame().
    // goes = where the game would put a Pokemon away now: the Pocket Dimension's store, the PC, or
    // the PC and why (PocketKeeper::whereNow; read as the battle starts, beside the party's count).
    void frame(melonDS::NDS* nds, bool inBattle, bool battleLoaded, bool onField, melonDS::u32 playerState, TextUI& text,
               PocketWarnings::Goes goes, bool affixesNow);
    // Emulator thread. A Pokemon just went to the game's box instead of the store (PocketWarnings::
    // tellToBox asks): with a full party, while this screen is up or has just gone, it is the
    // catch's, and the screen says so (true); else it is another arrival's (a gift, a trade: the
    // map's note says it)
    bool wentToBox(PocketWarnings::Goes why);
    // the text overlay should run while this screen does (it reads the name screen)
    bool frameEnabled() const { return phase != Idle && phase != Done; }
    bool shown() const { return phase == Starting || phase == Naming || phase == Finishing; }
    // full speed, no sound: while the game's own screens are walked through underneath
    bool turbo() const { return phase == Starting || (phase == Finishing && finishFrames > 40); }
    // Emulator thread: the DS buttons while shown (active low). On the nickname step with the
    // name screen up they play our keys (TextUI's controller); else they move round the step's
    // buttons. None reach the game; our own presses of A are added.
    void pad(melonDS::u32& mask, TextUI& text);
    // GUI thread. The new look where it is on (CaughtScreenLook.h), else the Duo look, the same for both players. Its tap areas (and the keys') are set
    // as it paints; a recording's or a test's picture keeps the window's (saveHits / restoreHits)
    void paint(QPainter& p, const AppView& v, TextUI& text);
    void saveHits(TextUI& text) { savedHits = hits; savedField = fieldRect; savedKeys = text.namingKeyboard().keys; }
    void restoreHits(TextUI& text) { hits = savedHits; fieldRect = savedField; text.restoreKeyRects(savedKeys); }
    // the screen's backdrop over `r` (the recorder's picture of the touch screen: the game's name
    // screen is under the screen there)
    void paintBackdrop(QPainter& p, const QRectF& r) const;
    bool click(int x, int y, TextUI& text);   // true = ours (every touch is, while shown)
    void drag(int x, int y, TextUI& text);
    void release(int x, int y, bool lost, TextUI& text);
    bool scrollStick(float y);                // the right stick: the new look's details on a phone
    // Emulator thread, when it changes: the affix numbers' key (AppShellHost::affixKey)
    void setAffixKey(const AffixLines::Key& k) { if (k == affixKey) return; affixKey = k; asked.setHeld(k.held); ver++; }
    bool typing() const { return shown() && step == Step::Name; }   // the nickname
    bool typeKey(const QString& s, int qtKey, TextUI& text);
    int takeCry() { int c = cryReq; cryReq = 0; return c; }
    QJsonObject state() const;
    melonDS::u32 version() const { return ver; }
    bool animating() const { return shown(); }

private:
    class NewLook;   // (CaughtScreenLook.h)

    enum Phase { Idle, Starting, Naming, Finishing, Done };
    enum class Step { Caught, Details, Name };   // what the player sees (the top's three steps)
    // what the player asked for before the name screen was up: done when it comes
    enum class Ask { None, Done, Keep };
    struct Mon
    {
        bool valid = false, shiny = false;
        int species = 0, form = 0, gender = 0, level = 0, nature = 0, ability = 0, item = 0, rarity = 0, veteranType = -1;
        int hp = 0, stats[6] = {}, moves[4] = {}, pp[4] = {}, ppUps[4] = {};   // stats: HP, Atk, Def, Spe, SpA, SpD (the game's)
        DuoMon record{};                                 // all of it as read (AffixStats.h)
        std::vector<AffixLines::Line> affixes;           // prefixes first
        QString mewsMove;                                // "Taught by Mew": which move, in which one's place ("" without)
        int affixCount() const { return int(affixes.size()); }
    };
    // a tap area as last painted and what it does
    enum class Hit { Nickname, Details, Done, Back, Keep, Tab, Affix };
    struct HitRect { QRectF r; Hit what; int index = 0; };   // index: Tab = which tab, Affix = which affix

    bool affixesOn = true;   // (the new-game settings: affixes off)
    bool readMon(melonDS::NDS* nds, melonDS::u32 at, Mon& m) const;
    melonDS::u32 findSetup(melonDS::NDS* nds, melonDS::u32* header) const;
    void loadRom(const melonDS::u8* rom, melonDS::u32 len);
    void sayMewsMove(melonDS::NDS* nds, Mon& m) const;
    QString speciesName(int sp) const;
    int dexIndex(int species, int form) const;
    int unovaNumber() const;          // the regional number, 0 = none (the National one is shown)
    QString category() const;         // "the Devious Pokemon"
    static const QString& Line(const std::vector<QString>& v, int i);   // a text file's line i ("" past its end)
    static const char* NatureName(int nature);
    void start(melonDS::NDS* nds, melonDS::u32 setup);
    void nextCatch(melonDS::NDS* nds);   // a wild double's next catch (Duotone's catches.cpp)
    void sendKeep(TextUI& text, bool keep);
    void nameScreenUp(TextUI& text, int len);   // Starting -> Naming

    // the steps (CaughtScreen.cpp: input; CaughtScreenPaint.cpp: drawing)
    void go(Step s, bool byPad, TextUI& text);   // show a step (byPad: the controller did it)
    void finish(TextUI& text, Ask a);  // Done / Keep name: now, or when the name screen comes
    void press(Hit h, int index, TextUI& text, bool byPad);
    void navigate(melonDS::u32 pressed, TextUI& text);   // the controller on steps 1 / 2 (active high)
    int detailItems() const;          // step 2's controller places: the affix rows (Affixes tab), then 2 buttons
    void setTab(int t);
    void typeEarly(int qtKey, const QString& s);   // a key typed before the name screen: kept, and shown
    QString nameShown(bool& typed) const;          // the box's text (typed: the player's, else the species')

    bool toPC() const { return partyBefore >= 6; }   // or the store: `goes`
    QString waitingWords() const;     // what happens once the player is done
    void lifted(bool lost);           // the touch let go (an affix held)
    void paintToday(QPainter& p, int winW, int winH, bool phone, TextUI& text);
    void paintCaught(QPainter& p, const QRectF& card, qreal s, bool phone);
    void paintDetails(QPainter& p, const QRectF& card, qreal s, bool phone);
    void paintName(QPainter& p, const QRectF& card, qreal s, bool phone, bool keys, TextUI& text);
    void paintInfo(QPainter& p, const QRectF& area, qreal s);
    void paintStats(QPainter& p, const QRectF& area, qreal s);
    void paintMoves(QPainter& p, const QRectF& area, qreal s);
    void paintAffixes(QPainter& p, const QRectF& area, qreal s, bool phone);
    void paintNumbersHelp(QPainter& p, const QRectF& r, qreal s);
    void paintSprite(QPainter& p, const QRectF& box, qreal s, qint64 ms) const;
    // a button: primary = the step's main one (Duo blue rim); its tap area noted
    void button(QPainter& p, const QRectF& r, qreal s, const QString& label, bool primary, Hit what, int index = 0);
    bool focused(Hit what, int index = 0) const;   // the controller's place is on it

    Phase phase = Idle;
    Step step = Step::Caught;
    melonDS::u32 ver = 0;
    melonDS::u32 setupAddr = 0;     // the battle's BtlSetup (data), found once per battle
    melonDS::u32 setupHdr = 0;      // its heap block's header (u16 0x5544 = in use)
    int scanFrames = 0;
    bool wasLoaded = false;
    std::vector<melonDS::u8> caughtBefore;   // the Pokedex's caught bits when the battle started
    int partyBefore = -1;           // the party's count then (6 = the PC, or the store: toStore)
    // with six: where it goes (the Pocket Dimension's store, the PC, or the PC because of the
    // store: PocketWarnings's words), as predicted when the battle started, put right if the
    // store sends it to the box after all (wentToBox)
    PocketWarnings::Goes goes = PocketWarnings::Goes::NoStore;
    int sinceShown = 1 << 20;       // frames since the screen was last up (wentToBox's window)
    // wentToBox's window after the screen goes: the deposit lands as the battle ends and its bit
    // reaches the shell a frame late, while any arrival that isn't the catch (a gift, a trade)
    // needs far longer than 1.5 s after a battle to come
    static constexpr int ClaimFrames = 90;
    Mon mon;
    int shownPlace = -1;            // the foe party place of the catch shown (BtlSetup +0xAC)
    bool isNew = false;
    int startFrames = 0, finishFrames = 0, pressTimer = 0, namingFrames = 0, readTries = 0;
    bool pressA = false;
    QString finalName;              // what the name screen read last
    int nameLen = 0, nameMax = 10;
    // input made before the name screen was up: replayed into it (qt key, text), and the name it
    // makes (shown in the box meanwhile)
    std::deque<std::pair<int, QString>> early;
    QString earlyName;
    Ask ask = Ask::None;
    melonDS::u32 lastMask = 0xFFF;
    melonDS::u32 heldOff = 0;       // buttons held when the nickname step opened: our keys never see them (active high)
    int tab = 0;                    // step 2: 0 Info, 1 Stats, 2 Moves, 3 Affixes
    // step 2's Affixes: the affix whose words show (-1 none). A press opens it, another shows its
    // numbers, the next closes it; held, it shows the numbers until it is let go
    int openAffix = 0;
    void pressAffix(int index, bool held);
    AffixLines::Key affixKey;       // the numbers' key now
    AffixLines::Asked asked;        // whose numbers show
    bool stepOnLift = false;        // the touch on an open affix goes on to its next state, if it was a tap
    int focus = 0;                  // the controller's place on step 1 (0-2) / step 2 (detailItems())
    bool padUsed = false;           // the controller moved last (its place shows)
    int cryReq = 0;
    const OverlayClock& overlay;    // (OverlayClock.h: the spinners; first, `clock` is made from it)
    OverlayClock::Timer clock;      // the screen's animation (sprite loop, slide in)

    // data (the game data reader, the ROM)
    bool loaded = false;
    const melonDS::u8* rom = nullptr;
    std::vector<melonDS::u16> chain, regional;
    std::vector<QString> categories, entries, heights, weights;
    PokeSprite sprites;
    PokeSprite::Anim front, back;
    bool spriteOk = false;

    // tap areas (window pixels, as last painted)
    std::vector<HitRect> hits;
    QRectF fieldRect;
    std::vector<HitRect> savedHits;   // (saveHits / restoreHits)
    QRectF savedField;
    std::vector<std::pair<QRectF, int>> savedKeys;

    std::unique_ptr<NewLook> look;
};

#endif
