/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).

    Outside battle, the game's top-screen text windows are drawn by the overlay instead:
      message windows  (dialogue, signs, "obtained" messages): the game's message printer
      list menus       (Yes/No, choices, Poke Mart Buy list): the game's BmpMenuList
      Poke Mart        money box and item description
    Each window the overlay draws is cut out of the game's BG layer (GPU2D HideRects), so
    windows it doesn't know stay the game's own. All input still goes to the game: clicks
    and the number keys press the game's D-pad / A for it.
    RAM facts: emulator/text_ui.json in the Duotone repo.
*/

#ifndef TEXTUI_H
#define TEXTUI_H

#include <deque>
#include <functional>
#include <map>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <array>

#include <QImage>
#include <QJsonArray>
#include <QPainter>
#include <QRect>
#include <QString>

#include "IntroDream.h"
#include "NameKeyboard.h"
#include "StarterLook.h"
#include "UiLook.h"

#include "types.h"
#include "FieldPopups.h"



namespace melonDS { class NDS; }

class TextUI
{
    // what the new game's screens, the starters, the fades and the field popups animate by
    // (OverlayClock.h; first: the members below are made with it). The grid's hold stays real.
    const OverlayClock& clock;
public:
    explicit TextUI(const OverlayClock& c) : clock(c), fieldPopups(c) {}
    // Folder with the pixel font (any .otf / .ttf; Duotone assets/). Loaded on first paint.
    void setFontDir(const std::string& dir);

    // Emulator thread, once per frame. enabled = false (battle, another overlay open) shows
    // nothing and gives the game its windows back.
    void frame(melonDS::NDS* nds, bool enabled);
    // Emulator thread, before the keys reach the DS: presses queued by clicks / number keys.
    void gamepad(melonDS::u32& mask);
    // ... those of the game's window that is up: a choice, a shop, the Bag, a name, the starter (active high; 0: none is)
    melonDS::u32 keepsButtons() const;

    bool isVisible();
    // changes whenever what the overlay shows changes, apart from the field popups' own animation:
    // its ticks go to `popups` (read under the same lock). While only those change, the OpenGL
    // view repaints just popupRect() (card fqe2x193; AppShell::pictureChanges)
    melonDS::u32 version(melonDS::u32& popups);
    QRect popupRect(int w, int h) { return fieldPopups.animRect(w, h); }
    void paint(QPainter& p, int winW, int winH);   // GUI thread; the window shows the top screen
    // the same, with every box and panel inside `safe` (the window less the on-screen
    // controls on Android); the intro's backdrop still fills the window. keep: the player's window (AppView::keeps)
    void paint(QPainter& p, int winW, int winH, const QRectF& safe, bool keep);
    bool click(int x, int y);                      // window coordinates; true if used
    bool key(int digit);                           // 1-9: pick that row of the open menu
    bool wantsPoint(int x, int y);                 // a menu row is there
    // GUI thread: a key typed while the name screen is up (text = what it types). true = used
    bool typing() const;                           // the name screen is up
    bool typeKey(const QString& text, int qtKey);
    // the pointer click() took moved / was lifted; mouse wheel (+ = down). Shop and bag grids
    // scroll by dragging; a card is picked when lifted without a drag, held it shows the item.
    void drag(int x, int y);
    void release(int x, int y);
    void wheel(int steps);
    // tests (control port naming_pad): DS buttons as the controller would press them on the
    // name keyboard (each held 3 frames, then 3 up; the control port's own presses reach the
    // game after the overlay has read the buttons)
    void namingPadTest(melonDS::u32 buttons);
    // tests (control port state): the name keyboard (NameKeyboard::Info)
    NameKeyboard::Info namingKeyboard();
    // the keys' tap areas put back after a picture of another size (the caught screen's restoreHits)
    void restoreKeyRects(const NameKeyboard::Rects& keys);
    // The caught screen (CaughtScreen.h, docs/MENUS.md "The caught screen") draws the name keyboard
    // in its own layout (the device's keys, as on every name screen: NameKeyboard.h).
    // paintNameKeys only paints them in `area` (painting thread; tap areas as for the name card;
    // an empty area = none to tap). namingText: the name typed so far (len characters of max;
    // false = no name screen); namingFocusOK: the controller's key put on OK (or the first key:
    // a phone's flat keys have no OK), its highlight shown (`pad`) or not.
    void paintNameKeys(QPainter& p, QRectF area);
    bool namingText(QString& name, int& len, int& max);
    bool namingUp();   // a name screen is up (GameFacts::naming)
    // Whether what is up over the map lies along the foot in the new look: a talk, a sign, an item's window, a
    // choice, the starter's or the gift's. False: along the top, or today's look; empty: nothing is up
    std::optional<bool> boxAtFoot();
    void namingFocusOK(bool pad);
    // The name screen as the new look shows it (NamingScreen.h): name = the game's codes, not look-alikes; gender -1:
    // not chosen in this run. With a painter set, it draws the whole screen in today's place, fades included: `paint`
    // calls it with this object's lock held, so it calls nothing of this object's. keysLeft: the game hasn't typed
    // everything yet, so `name` can still change
    struct NamingShown { bool up = false; QString question, name; int most = 0, species = 0, gender = -1; bool rival = false, keysLeft = false; };
    using NamingPainter = std::function<void(QPainter& p, int winW, int winH, const NamingShown& shown)>;
    NamingShown namingShown();
    bool sceneFades();   // one scene is still becoming another (the text's own fades: PickFade)
    void setNamingPainter(NamingPainter painter);   // none: today's look
    // the event editor's "skip the introduction" (control port state): the boy / girl part
    // (choosing = waiting for Left / Right / A) and the name screen (whose name, typed so far)
    // who: 0 the boy / girl part, 1 the player alone, 2 Hugh (the rival's screens); cmd = the intro
    // script's current command (0 = none seen; tests find where the script is with it)
    struct IntroInfo { bool intro = false, choosing = false, input = false; int sel = 0, who = 0;
                       melonDS::u32 cmd = 0;
                       QRectF rivalRect; int rivalScale = 0;   // Hugh as last painted on his screens (window coordinates)
                       // Juniper's dream (IntroDream.h): up, its backdrop is the prologue's town (not the stand-in),
                       // Juniper and her Pokemon, and the player alone (their battle sprite, IntroDream::paintFigure),
                       // as last painted (window coordinates; empty: not on screen) and their scale
                       bool dream = false, dreamTown = false; QRectF juniperRect, pokemonRect, playerRect;
                       int juniperScale = 0, pokemonScale = 0, playerScale = 0;
                       double genderK[2] = {0, 0};             // boy / girl screen: each character's size as last painted (device pixels per picture pixel; fractional mid-tween)
                       std::vector<std::array<double, 3>> genderLog;   // ...the last paints' (ms, size 0, size 1) (tests: the tween frame by frame)
                       QRectF area, message, keyboard;          // as last painted: the text's area, the message box, the name keyboard (window coordinates; tests)
                       std::vector<std::pair<QRectF, int>> buttons;   // the intro's big buttons as last painted (window coordinates; 0 Boy, 1 Girl, 2 OK, 3 Yes, 4 No; tests)
                       bool naming = false, rival = false; int species = 0; QString name;
                       QRectF done;                             // a phone's name card's Done as last painted (empty: none; tests)
                       // the starter's / the gift's choice screen (tests): set 0 starter / 1 gift, -1 none; sel = its cursor; step = the starter's psel step / the gift's phase
                       int choiceSet = -1, choiceSel = 0, choiceStep = 0; bool choiceChosen = false, choiceOpen = false, choiceNo = false, choiceWaits = false; };   // (choiceNo: No is lit; choiceWaits: Starter::waits)
    IntroInfo introInfo();
    // emulator thread, after frame(): the touch the overlay wants on the bottom screen this
    // frame (name screen typing): 1 = press at x, y; 0 = release; -1 = leave it to the player
    int touchRequest(int& x, int& y);
    // a choice screen is up (the starter's or the gift's, boy / girl): the phone hides its on-screen
    // controls; swipes move the choice, taps (acted on when lifted) pick
    bool selectionScreen();
    // the new game's start: the intro's screens, the professor's talk between them (its work is
    // live) and the names typed there (not a Pokemon's nickname); AppShell gives them one area
    bool introStage();
    bool tapAnywhere();                   // A when a message is waiting (no menu, shop or bag up)
    bool messageAt(int x, int y);         // (x, y) is on the box of such a message: click() takes it as A
    QString dialogue();                   // the message(s) on the screen now as plain text (the event editor's debug mode)
    QStringList menuRows();               // the menu's rows now (choices, Yes / No)
    // the field popups (FieldPopups.h): Yes / No, lists, the item card, the Pocket note in the
    // Duotone look; playerState = the zone mailbox's (set each frame before frame())
    FieldPopups& popups() { return fieldPopups; }
    // state.popups: FieldPopups::state() + card_rect (the item card in window pixels, last paint)
    QJsonObject popupsState()
    {
        QJsonObject o = fieldPopups.state();
        std::lock_guard<std::mutex> lock(mutex);
        o["card_rect"] = QJsonArray{popupCardRect.x(), popupCardRect.y(), popupCardRect.width(), popupCardRect.height()};
        return o;
    }
    FieldPopups::Hint controlHint = [](int) { return KeyBindings::Hint(); };   // what to press, for the new look (the shell's)
    void setPlayerState(melonDS::u32 ps) { playerStateNow = ps; }
    // the town behind Juniper's dream: OpeningScreen::townPicture(), each frame (emulator thread)
    void setDreamTown(const QImage& town) { std::lock_guard<std::mutex> lock(mutex); dream.setTown(town); }
    // A shop's talk (2026-12-03, the lead: "only our text system in the shop"): our shop page is up
    // or the clerk's script still runs after it (AppShell latches it). Meanwhile the game's
    // text window, its frame and the speech tail (the top screen's BG1-3 + OBJ) are hidden whole;
    // the lines are drawn in our own box, without the reach toward the tail
    void setShopTalk(bool on) { shopTalkExt = on; }
    bool shopOpener() const { return shopOpenerNow; }   // a clerk's / the dealer's opening line is up
    // a choice is up on the map: one of the game's menus (Yes / No, a list, drawn by us or the
    // field popups), the shop's list or the bag. The place banner holds off meanwhile (it never
    // covers a choice: PlaceBanner::Frame::choiceUp)
    bool choiceUp();
    bool talkUp();   // a talk's, a sign's or an item's box is up (PlaceBanner::Frame::talkUp)
    // tests (state "game_menu"): the game's menu window now (valid, BMPWIN frame / x / y / w / h in
    // tiles) and how many menus set up but not drawn yet have their place cut out ahead
    QJsonObject gameMenuState();
    // the follower Pokemon's portrait (FollowerCard) stands at the last one; and tests
    // (the control port's state "text_boxes"; tools/debug/text_boxes.py): each message box as
    // last painted: the box (window px), the game's window it stands for (window px), the font's
    // pixel size, the line height, each line's width, the style (0 speech, 1 sign), the text
    // more: the red arrow was drawn (waiting for A); look: drawn in the new look (SpeechLook)
    struct PaintedMessage { QRectF box, game; int fontPx = 0; qreal lineH = 0; std::vector<qreal> lineW; int style = 0; QString text; bool more = false, look = false; };
    std::vector<PaintedMessage> paintedMessages();
    // draws a 1x sprite frame `k` device pixels per DS pixel (sharp, whole pixels), its top left
    // snapped to the device pixel grid
    static void DrawSprite(QPainter& p, const QImage& img, QPointF topLeft, int k, qreal dpr);

private:
    struct Run { QString text; int color = 0; };          // color 0 = normal, 1 = highlight
    using Line = std::vector<Run>;
    static std::vector<Line> WrapLines(const std::vector<Line>& in, const QFontMetricsF& fm, qreal maxW);
    struct Box { int frm = 0, x = 0, y = 0, w = 0, h = 0, firstTile = 0; };   // GFL BMPWIN, in tiles
    enum Style { Speech, Sign };
    struct Message { melonDS::u32 win = 0; Box box; std::vector<Line> lines; bool more = false; int style = Speech;
                     bool panel = false;      // panel: drawn along the bottom of the shop / bag
                     melonDS::u32 buf = 0, pos = 0;   // a printer's: its text buffer, how far it printed (units)
                     int scrollPx = 0;        // mid-scroll ({scroll}): DS pixels the lines have moved up (1-15);
                                              // lines then holds one more than the box: the top one going out
                     bool cardHidden = false; };      // the field popups' item card stands in for it (no box)
    struct Menu
    {
        bool valid = false;
        Box box;
        std::vector<QString> items;
        std::vector<int> prices;    // shop list: price per row, -1 none
        std::vector<int> itemIds;   // shop list: item id per row, -1 none
        std::vector<int> owned;     // shop list: how many of it are in the bag
        int top = 0, rows = 0, cursor = 0;
    };
    struct Shop
    {
        bool valid = false;
        Box moneyBox, descBox, qtyBox[2];
        int money = 0;
        bool showMoney = false, showDesc = false;
        // the game's "how many?" windows (quantity, price) are open: the list stops above them
        // (tile row `clipRow`) so they show, and the description isn't drawn over them
        bool qtyOpen = false;
        int clipRow = 24;
        // "how many?": item, unit price, quantity (shop +0x224 / +0x228 / u16 +0x230), and how
        // many are in the bag (-1 unknown)
        int qtyItem = 0, unitPrice = 0, qty = 0, inBag = -1;
        std::vector<int> gridIdx;   // list rows shown as grid cells, in order (not Cancel)
        // the clerk's message window (+0x1A4, text in the STRBUF at +0x1C0): printed at once, so
        // no printer is left to find it by; open when its tiles left of the description are drawn
        Message msg;
        bool hasMsg = false, msgOpen = false;   // drawn where the description goes (right of the icon)
    };
    // The bag (overlay 142; RAM facts in emulator/text_ui.json "bag"): drawn as a grid on the
    // top screen in the steps the overlay knows (browsing, the item menu, selling)
    enum BagStep { BagBrowse, BagMenu, BagQty, BagConfirm, BagOther };
    struct Bag
    {
        bool valid = false;
        bool sell = false;               // opened by the Poke Mart's Sell
        int pocket = 0, cursor = 0;      // pocket 0 Items, 1 Medicine, 2 TMs, 3 Berries, 4 Key, 5 Free Space
        int step = BagBrowse;
        std::vector<int> ids, counts;    // the pocket, in the game's order
        int selItem = 0, qty = 0, money = 0;
        std::vector<QString> menu;       // the item menu / Yes-No (task menu) when open
        int menuCursor = 0;
    };
    // New game: boy or girl (intro overlay 294) and the name screen (namein)
    // choosing: the boy / girl step (both shown); input: it waits for keys (not mid-animation)
    // who: 0 the boy / girl choice, 1 "Your name is ..., right?", 2 the rival's "..., right?"
    // pre: the lead-in ("Are you a boy? Or a girl?" before the choice): both shown, nothing picked
    struct Intro { bool valid = false; bool choosing = false, input = false, pre = false; int sel = 0, who = 0; melonDS::u32 cmd = 0; bool cut = false; };   // cmd: the script's current command; cut: the ROM has the choice cut (Juniper's dream is only then)
    // set 0: the starter (psel); set 1: the second partner (Bianca's support gift, a script
    // menu + messages + Yes/No: msg = her current message, yesNo = the game's Yes/No cursor)
    struct Starter { bool valid = false; int set = 0; int step = 0, sel = 0; bool chosen = false; int white = 0, black = 0;   // white / black: the game's fade, 0-16
                     std::vector<std::vector<Run>> msg; bool more = false; int yesNo = 0;
                     bool waits = false;   // the gift: its menu isn't there to press yet (after No, she still speaks)
                     bool rosa = false; };   // rosa: the player is Rosa (player status +0x1D): Yes / No in her colours
    struct Naming { bool valid = false; QString name, codes; int len = 0; int max = 7; int page = 0; int gender = -1; bool rival = false; int species = 0; bool cut = false; };   // cut: the intro's, as last read (Intro::cut)   // species: a Pokemon's nickname; len: characters (name may show one as two: "Zz")
    struct State
    {
        Intro intro;
        Starter starter;
        Naming naming;
        Bag bag;
        std::vector<Message> messages;
        Menu menu;       // any other menu (Yes / No, choices)
        Menu shopList;   // the Poke Mart's Buy list, drawn as a grid
        Shop shop;
        const RomArt* look = nullptr;   // the map's text in the new look (UiLook::Screen::Popups); null: today's
        std::optional<int> tail;        // ... and where the game's speech tail points, DS pixels from the left
        bool cardAwaits = false;   // the item card waits for its message (FieldPopups::awaitsMessage, this frame)
    };
    struct Item { QString name, desc; int price = 0; };

    void scan(melonDS::NDS* nds);
    bool windowOpen(melonDS::NDS* nds, const Box& b, int columns = 32) const;
    bool readBox(melonDS::NDS* nds, melonDS::u32 win, Box& b) const;
    bool readMessage(melonDS::NDS* nds, melonDS::u32 printer, Message& m) const;
    bool readSign(melonDS::NDS* nds, melonDS::u32 msgbg, Message& m) const;
    // A printer just past a scroll's code and its new line (readMessage; card m8grx434): waiting =
    // it waits for A there, scrolledPx = how far the box has moved up toward the new line since.
    // (No member initialisers: clang refuses them in a default argument inside the class; {} is all zero.)
    struct ScrollAt { bool waiting; int scrolledPx; };
    void parseText(melonDS::NDS* nds, melonDS::u32 start, melonDS::u32 len, melonDS::u32 end, bool firstPage, Message& m,
                   ScrollAt scroll = {}) const;
    bool readMenu(melonDS::NDS* nds, melonDS::u32 ml, Menu& m, Shop& shop) const;
    void hide(melonDS::NDS* nds, const State& s);
    static QString signature(const State& s);
    void paintBox(QPainter& p, const QRectF& r, int style = Speech) const;
    void paintLine(QPainter& p, const Line& line, QPointF pos) const;
    QRectF frameRect(const Box& b, int winW, int winH) const;
    void choose(int index);   // queue presses: move the game's cursor to `index`, then A
    QFont pixelFont(int unit) const;   // the pixel font, `unit` window pixels per font pixel
    int fontUnit(qreal sy) const;      // unit that gives about the game's text height

    std::string fontDir;
    static std::optional<Item> itemOf(int item);
    static QString itemName(int item);           // ... its name, or its number
    void paintIcon(QPainter& p, int item, const QRectF& area);   // whole-pixel scale, centred
    void paintShop(QPainter& p, int winW, int winH, int unit);
    void paintBag(QPainter& p, int winW, int winH, int unit);
    void paintIntro(QPainter& p, int winW, int winH);
    void paintGender(QPainter& p, int winW, int winH);   // the boy / girl screen, styled like the game's
    // Hugh's screens (2026-12-03, the lead: the game's own stretched red strip with a big blurry
    // Hugh cut off at its foot "looks so awful"): the professor asking his name, his name card and
    // "Hugh? Did I get that right?" on our own animated red backdrop (paintRivalBackdrop: a deep
    // red gradient, a slowly drifting checker, soft light bands, the intro's white lines), Hugh's
    // battle front from the ROM standing whole in the middle (his battle intro once, sliding up
    // and fading in), pixel-sharp at a whole-pixel scale, feet above the message box.
    void paintRival(QPainter& p, int winW, int winH);
    void paintRivalBackdrop(QPainter& p, int winW, int winH, long long now);
    // Juniper's dream (IntroDream.h): her own talk (who 3), the player alone (who 1) and the
    // player's name card are on it, only when the ROM has the choice cut (an uncut ROM keeps its
    // old screens: the game's talk, the checkered panel, the blue name card); DreamScene says so
    // for a state (the scene fade asks it of the old one too)
    static bool DreamScene(const State& s)
    {
        return (s.intro.valid && s.intro.cut && (s.intro.who == 3 || s.intro.who == 1))
            || (s.naming.valid && s.naming.cut && !s.naming.rival && !s.naming.species);
    }
    bool dreamScene() const { return DreamScene(state) && !namingPainted(); }
    void paintDreamBackdrop(QPainter& p, int winW, int winH);
    void paintDream(QPainter& p, int winW, int winH);   // her talk: the backdrop and Juniper
    IntroDream dream;                                   // painting thread, mutex held (setDreamTown: the emulator thread, under it too)
    QRectF juniperRect, pokemonRect;                    // as last painted (tests)
    int juniperScale = 0, pokemonScale = 0;
    bool rivalScene() const { return (state.intro.valid && state.intro.who == 2) || (state.naming.valid && state.naming.rival && !namingPainter); }
    QImage rivalBase, rivalTile;                  // painting thread: the backdrop's gradient + vignette, one checker tile (per window size)
    qreal rivalTileDpr = 0;
    QRectF rivalSprite;                           // Hugh as last painted (window coordinates; tests)
    int rivalScale = 0;                           // ...device pixels per DS pixel
    double genderAlpha[2] = {1, 1};               // painting thread: each bust's brightness (fades)
    // The characters' grow / shrink on the boy / girl screen (2026-12-03, the lead: it snapped on
    // the phone): a timed tween (GenderTweenMs, eased out) of each one's size relative to its
    // resting size (1 nobody picked, 1.22 picked, 0.9 the other), started when the pick changes,
    // reversed from where it is on a quick tap back. Sizes close to a whole number of device pixels
    // per picture pixel are drawn at that whole number (pixel-sharp, also at the tween's ends: no
    // snap on landing); others smoothly from a copy blown up to the next whole size (genderBig).
    static constexpr int GenderTweenMs = 240;
    double genderSFrom[2] = {1, 1}, genderSTo[2] = {1, 1}, genderSNow[2] = {1, 1};
    long long genderSStartMs[2] = {0, 0};
    double genderK[2] = {0, 0};                   // each one's size as last drawn (device pixels per picture pixel; tests)
    std::deque<std::array<double, 3>> genderLog;  // the last 120 paints' (ms, size 0, size 1) (tests)
    QImage genderBig[2];                          // the picture at ceil(size), nearest neighbour
    qint64 genderBigKey[2] = {0, 0};
    int genderBigK[2] = {0, 0};
    double genderTint = 0.0;                      // painting thread: band colour, 0 blue (boy) .. 1 pink (girl)
    double genderSplit = 0.5;                     // painting thread: where the two sides meet (the picked side widens)
    std::map<int, QImage> bustCache;              // painting thread: busts scaled once per window size
    int bustCacheH = 0;
    // starter choice (psel, Bianca's gift): see readStarter / paintStarter
    std::vector<melonDS::u32> pselGraphics;       // candidate heap blocks (scan())
    melonDS::u32 pselWork = 0;
    bool pselChosen = false;                      // Yes was picked (the steps after it)
    bool pselBacking = false;                     // No was picked: on the way back to the choice
    bool pselOpening = false;                     // the game's opening (Bianca, on the bottom screen) is running
public:
    bool starterOpening() { std::lock_guard<std::mutex> lock(mutex); return pselOpening; }
private:
    bool readStarter(melonDS::NDS* nds, Starter& st);
    void tellStarterCursor(melonDS::NDS* nds, const Starter& st);   // writes to the game (TextUIStarterPresses.cpp)
    bool readPartner(State& s);                   // the support gift, from the menu and messages
    int partnerPhase = 0, partnerSel = 0, partnerIdle = 0, partnerAutoA = 0, partnerMenuFor = 0;   // 0 none, 1 choosing, 2 explaining, 3 Yes/No, 4 received, 5 her reply; MenuFor: frames its list menu has been up
    void loadStarterImages(int set);
    int starterImgSet = -1;
    void paintStarter(QPainter& p, int winW, int winH);
    double starterHappyFor(long long now);
    std::array<int, 3> starterFramesAt(long long now, bool first);
    void paintStarterLook(QPainter& p, int winW, int winH, const RomArt& art);   // the new look (TextUIStarterLook.cpp)
    UiLook::Sideways starterLook{UiLook::Screen::Starter};
    const RomArt* starterArt = nullptr;          // painting thread: this paint's look (null: today's)
    StarterLook::Motion starterMotion;           // painting thread: the new look's way from one state to the next
    int starterShownSel = 0;                     // ... and whose words it last had: MORE shuts when it moves on
    double starterW[3] = {1, 1, 1}, starterScale[3] = {1, 1, 1}, starterAlpha[3] = {1, 1, 1}, starterTint[3] = {34, 88, 170};
    long long starterLastMs = 0;
    bool starterAnimating = false;
    long long happyStartMs = 0;                  // painting thread: Yes was picked (the chosen one's happy shake)
    static constexpr double HappySecs = 0.9;
    // painting thread: the description box (left side, middle; 2026-12-05, the lead): the one shown
    // (set * 4 + sel, -1 none), the one before it and when it changed: it fades out, then the new one in
    int descShown = -1, descPrev = -1;
    double descRoom = 0;                         // painting thread: 0..1, how far the description card is in (eased; the panels make room for it)
    long long descChangeMs = 0;
    // the description card is folded behind a round button (2026-12-05, the lead): open or not
    // (a tap on the button or Y; kept for both screens), and Y held (one toggle per press)
    bool descOpen = false, descYHeld = false;
    QImage starterImg[3];                         // the first frame, 8x (the nickname card)
    // The three Pokemon's idle loops (2026-12-03, the lead: "animate the starter Pokemon"): their
    // battle fronts' whole idle loop at 1x (every frame the size of the loop's box, so the feet stay
    // put), drawn scaled with sharp pixels; starterSil = the same frames as dark silhouettes (the
    // ones not picked). Each plays all the time, a little out of step with the others.
    std::vector<QImage> starterFrames[3], starterSil[3];
    std::vector<QRect> starterDrawn[3];          // what each frame fills of that box (the first: standing)
    std::vector<int> starterDur[3];
    int starterTotal[3] = {0, 0, 0};
    long long starterLoopMs = 0;                  // painting thread: when the screen opened (the loops' clock)
    long long starterNextMs = 0;                  // the next frame change of any loop: version() changes then (0 = not shown)
    std::vector<std::pair<QRectF, int>> starterRects;   // window coordinates: 0-2 panels, 10 Yes, 11 No, 20 the description's button, 30 nothing (the new look's window)
    QImage checkerCache;                          // painting thread: the checkered panel, drawn once per window size
    long long genderLastMs = 0;
    bool genderAnimating = false;                 // a fade is running: version() keeps changing
    void paintNaming(QPainter& p, int winW, int winH);
    void paintNamingBackdrop(QPainter& p, int winW, int winH);
    qreal paintNamingWho(QPainter& p, const QRectF& box, bool centred);
    QString namingQuestion() const;
    NamingShown namingShownNoLock() const;
    NamingPainter namingPainter;
    bool namingPainted() const { return state.naming.valid && namingPainter; }   // its own ground: not the dream, nor Hugh's red
    bool readIntro(melonDS::NDS* nds, Intro& in);
    bool readNaming(melonDS::NDS* nds, Naming& nm);
    void namingInput(melonDS::NDS* nds);           // emulator thread: typed keys -> taps (NameKeyboard::tapGame)
    std::vector<melonDS::u32> introCmds, nameinGraphics, nameinSetups;   // candidate heap blocks (scan())
    melonDS::u32 introWork = 0, nameinWork = 0;
    int lastGender = -1;                           // chosen in the intro (0 boy, 1 girl)
    melonDS::u32 lastIntroCmd = 0;                 // the intro's last command (whose name is being entered)
    bool introCut = false;                         // the intro last read had the choice cut (Intro::cut; the name screens carry it)
    Intro introShown;                              // the last intro screen drawn, held through the script's
    int introHold = 0;                             // jumps between screens (frames left)
    QRectF safeRect;                               // the safe area (window coordinates; empty = all of it)
    QPointF safeOff;                               // where the safe area starts (paint offset)
    bool fullBackdrop = false;                     // paintNaming: the caller filled the backdrop
    void paintArea(QPainter& p, int winW, int winH);
    void paintMessages(QPainter& p, int winW, int winH, const QFont& font);
    // The same, the answers and the field popups in the new look (TextUILookView.cpp)
    void paintLook(QPainter& p);
    UiRoom phoneRoom() const;
    std::optional<qreal> talkBoxTop(QPainter& p) const;
    SpeechLook::Placed paintSpeech(UiPage& page, const RomArt& art, const Message& m, bool tail);
    PaintedMessage paintedAs(const UiPage& page, const RomArt& art, const Message& m, const SpeechLook::Placed& at) const;
    bool rowsHidden() const;                     // some of the game's rows had no room
    int middleRow() const;                       // the item in the middle of those that had
    int menuWalkTo(int from, int rows) const;    // `rows` on from there, in the list
    bool ownAnswers() const { return state.look || fieldPopups.on(); }   // the game's menu is drawn as our popup
    void paintGameMenu(QPainter& p, int winW, int winH, int unit, const QFont& font);
    bool introAfterNaming = false;                 // held from the name screen: the intro comes back a moment later
    int kbClosed = 99;                             // emulator thread: frames since the name screen was last up (> 30: the next is a new one)
    std::deque<std::pair<int, int>> taps;          // bottom-screen taps to make
    int tapTimer = 0;
    bool overlayTouching = false;
    std::map<int, QImage> portraits;               // painting thread: 0 Nate, 1 Rosa, 2 Hugh (from romPortrait)
    // The new-game screens' pictures, rendered from the running ROM (PokeSprite.h; no official
    // art shipped, docs/legal/art_inventory.md): the trainers' battle fronts (Nate, Rosa, Hugh)
    // and the starters' / gifts' battle fronts, enlarged with sharp pixels. Rendered once per ROM
    // on the emulator thread (renderRomPictures, ~10 ms), handed over under the mutex; the
    // painting thread picks a new set up in syncRomPictures (mutex held).
    const melonDS::u8* romPicsFor = nullptr;
    QImage romPortrait[3], romMon[2][3];
    // The trainers' whole battle intro (sequence 0: played once, then its last frame held;
    // 2026-12-02, the lead: the first frame showed Nate crouched mid-move). Frames at 1x, all the
    // size of the sequence's box, so a character stays put while it plays. romTrainer = emulator
    // thread, trainerAnim = painting thread (syncRomPictures).
    // originX = the feet's column in each frame (PokeSprite's origin; the throw pose reaches out to
    // one side, so a character is centred on its feet, not on its box)
    struct TrainerAnim { std::vector<QImage> frames; std::vector<int> dur; int total = 0, originX = 0; };
    TrainerAnim romTrainer[3], trainerAnim[3];
    // the starters' / gifts' front idle loops at 1x ([set][i], as romMon; originX unused):
    // romMonAnim = emulator thread, monAnim = painting thread (syncRomPictures)
    TrainerAnim romMonAnim[2][3], monAnim[2][3];
    // The starters' / gifts' evolutions and level-up moves from the running ROM (the description
    // card, 2026-12-05): each stage (the Pokemon itself first) with how it's reached (the game's
    // method + parameter: 4 = level, 8 = use an item, ...) and its battle front's first frame at
    // 1x, trimmed; the learnset as (level, move) pairs in the ROM's order. romMore = emulator
    // thread, monMore = painting thread (syncRomPictures), as the pictures.
    struct MonStage { int species = 0, method = 0, param = 0; QImage pic; };
    struct MonMore { std::vector<MonStage> evo; std::vector<std::pair<int, int>> learn; };
    MonMore romMore[2][3], monMore[2][3];
    // Nate's / Rosa's picture from the game's own intro (PokeSprite::introArt: the texture the
    // game shows when Juniper asks "Are you a boy or a girl?", 128 x 256, trimmed to the figure;
    // 2026-12-02, the lead), cut to a portrait for the player's name card (Playwright,
    // 2026-12-10: their art there, the face only: head and shoulders; the intro screens show
    // their battle sprite, as Hugh's). Null = the ROM lacks it: the battle sprite on the card too
    // (as Hugh's card).
    QImage romIntroArt[2], introArt[2];
    QImage namePortrait[2];
    QRectF playerRect;   // the player alone as last painted (introInfo: state dream.player, for tests)
    int playerScale = 0;
    // Juniper's own picture from the intro (PokeSprite::introProfessor: [0] her throw, [1] her
    // empty-handed pose, [2] her idle loop) and the Pokemon she sends out (its battle front),
    // handed to the dream in syncRomPictures
    PokeSprite::Anim romJuniper[3], romJuniperPokemon;
    // Plays a trainer's intro once from when its key (who / which side is picked) changes or the
    // screen comes back after a gap; painting thread.
    struct PlayOnce
    {
        int key = -1000;
        long long start = 0, last = 0;
        long long elapsed(int k, long long now)
        {
            if (k != key || now - last > 300) { key = k; start = now; }
            last = now;
            return now - start;
        }
    };
    PlayOnce playGender, playAlone, playCard;
    PlayOnce playDream, dreamUp;   // Juniper's entrance (again after a gap, as Hugh's); the dream's bloom
    long long spriteUntilMs = 0;   // a trainer's intro is playing until then: version() keeps changing
    // trainer `who`'s frame `ms` into its intro (< 0: the last, the standing pose); null = none.
    // Arms spriteUntilMs while it plays.
    const QImage* trainerFrame(int who, long long ms, long long now);
    static QImage HeadAndShoulders(const QImage& figure);   // the name card's portrait from the intro art
    int romPicsVer = 0, romPicsUsed = 0;
    void renderRomPictures(melonDS::NDS* nds);
    void renderDreamPictures(melonDS::NDS* nds);   // Juniper and her Pokemon: when the intro is first seen
    const melonDS::u8* dreamPicsFor = nullptr;     // ...for this ROM
    void syncRomPictures();
    std::vector<std::pair<QRectF, int>> introRects;   // painting thread
    QRectF namingDone;                             // painting thread: a phone's name card's Done (empty: none)
    // the boy / girl screen's touch buttons (painting thread, window coordinates): 0 Boy, 1 Girl,
    // 2 OK; 3 Yes, 4 No (any Yes / No during the intro, drawn large instead of the game's menu)
    std::vector<std::pair<QRectF, int>> introButtons;
    void paintIntroButtons(QPainter& p, int winW, int winH);
    bool introYesNo() const;              // the intro is asking Yes / No
    int introPending = -1;                // a tap made mid-animation: 0 Left, 1 Right, 2 A (sent when it waits for keys)
    void introTap(int code);
    bool selectionNoLock() const;
    bool clickAt(int x, int y);           // a tap (mutex held)
    void selectionSwipe(int dir);         // +1 the next one (finger moved left), -1 the previous
    struct { bool on = false; QPointF start, last; } selPress;   // a finger down on a choice screen
    int paintW = 0;                       // painting thread: the window width (swipe distance)
    qreal panelScale(int winH) const;     // window pixels per shop / bag panel unit
    void paintPanelMessage(QPainter& p, const QRectF& r, const Message& m, int unit);

    // Bag
    bool readBag(melonDS::NDS* nds, Bag& b);
    bool bagWorkValid(melonDS::NDS* nds, melonDS::u32 w) const;
    void bagInput(melonDS::u32& mask);    // emulator thread, mutex held
    melonDS::u32 bagWork = 0;
    int bagScanTimer = 0, bagOtherFrames = 0;
    Bag lastBag;                          // shown through short unknown steps (animations)
    int bagSel = -1, bagPocketSeen = -1, bagTargetPocket = -1, bagMenuTarget = -1;
    bool bagPendingA = false, bagHeldA = false;
    melonDS::u32 bagHeld = 0;
    int bagHoldFrames = 0, bagSettle = 0;
    int bagTopRow = 0;                    // painting thread
    std::vector<std::pair<QRectF, int>> bagCells, bagTabs, bagMenuRows;   // painting thread

    // Poke Mart grid (see gridInput)
    int gridCols = 4, bagCols = 4;        // columns painted (the D-pad moves by them)
    static constexpr int MaxCols = 8;     // shop / bag grid: card size in panel units, at most 8 across
    static constexpr qreal CardW = 46, CardH = 50;
    mutable qreal boxRadius = -1;         // paintBox: a fixed corner radius (window pixels) when >= 0
    bool gridActive() const;
    int gridOfCursor() const;
    void gridInput(melonDS::u32& mask);   // emulator thread, mutex held
    // The presses of the starter choice that the game would lose (TextUIStarterPresses.cpp)
    bool starterKeeps() const;   // the new look: what is pressed now is kept until the gift's menu is there
    void keepStarterPresses(melonDS::u32& mask, melonDS::u32 pad);
    void starterInput(melonDS::u32& mask);   // emulator thread, mutex held: the Yes / No highlight
    int starterYesNo = 0;                 // 0 Yes, 1 No (the overlay's own highlight)
    melonDS::u32 starterLastPad = 0xFFF;
    bool starterSwapA = false;            // A is being held as B (No highlighted)
    int gridSel = -1;                     // selected cell (index into shop.gridIdx)
    bool gridPendingA = false, gridHeldA = false;
    melonDS::u32 gridHeld = 0;
    int gridHoldFrames = 0, gridSettle = 0;
    int gridTopRow = 0;                   // painting thread: first grid row shown
    // a scrolling grid (shop, bag): first row shown, fractional while dragged
    struct Scroller { qreal pos = 0; int lastSel = -2; qreal pitch = 1; qreal maxTop = 0; QRectF area; };
    Scroller gridScroll, bagScroll;
    // the pointer on a grid: a tap (lifted in place), a drag (scrolls) or a hold (item details)
    // a touch on a game list menu longer than its window: decided when lifted (a tap picks the
    // row, a drag scrolls); the drag sets where the game's cursor should walk to (menuWalk, one
    // Up / Down press at a time in gamepad) so the game's own window shows the rows dragged to
    struct MenuPress { bool on = false, dragged = false; int index = -1; QPointF start; int startTop = 0, middle = 0; qreal pitch = 1; } menuPress;   // middle: rowsHidden's, else unused
    int menuWalk = -1;
    bool menuPickA = false;               // choose() with the field popups: A once menuWalk arrives
    int menuCursorFor(int top) const;
    struct GridPress { bool on = false, bag = false, dragged = false, held = false; int cell = -1; QPointF start; qreal startPos = 0;
                       std::chrono::steady_clock::time_point at; } press;   // (at: real time, a hold is a finger's)
    int lastBagPocket = -1;
    int holdItem = 0;                     // item shown by a held card (0 none)
    void tapCell(bool bag, int cell);
    void scrollGrid(Scroller& sc, int rowsAll, int rowsShown, int selRow);   // selRow = the selection's row (-1 none)
    void paintItemPopup(QPainter& p, const QRectF& area, int item, qreal s, const QString& extra);
    std::vector<std::pair<QRectF, int>> gridRects;   // cell rect, cell index
    bool fontTried = false;
    QString fontFamily;                // empty: no pixel font, use the default font

    mutable std::mutex mutex;
    State state;                         // snapshot for the GUI
    // scene fades on the new-game screens (painting thread)
    static QString sceneKey(const State& s);
    void paintScene(QPainter& p, int winW, int winH, const QRectF& safe);
    QString fadeKey, fadeOldKey;
    State fadeOld, lastScene;
    qint64 fadeStart = 0;                // (overlay clock ms)
    bool fading = false;
    QString lastSignature;
    melonDS::u32 stateVersion = 1;
    NameKeyboard keyboard{stateVersion};   // the name screens' keys (after stateVersion: it holds a reference)
    melonDS::u32 popupTick = 0;      // FieldPopups::animating() ticks (version()'s `popups`)

    // emulator thread
    std::vector<melonDS::u32> printers, menuLists, signs;   // candidate structs, found by scan()
    int scanTimer = 0;
    // a menu block found by scan() (address -> the frame it was first found): one found in the
    // last PreArmFrames whose window isn't drawn yet has its place cut out already, so the game's
    // own window never shows for the frame it appears in (Bianca's Yes / No, 2026-12-04)
    std::map<melonDS::u32, melonDS::u32> menuFirstSeen;
    std::vector<Box> preArmed;                       // frame(): the boxes cut out ahead (hide())
    int preArmedNow = 0;                             // (gameMenuState; under the mutex)
    melonDS::u32 frameNo = 0;
    static constexpr melonDS::u32 PreArmFrames = 30;
    // the map's system window (the scripts' MsgSystem, every "You found / obtained X!"): 30 x 4 tiles
    // at column 1 on unit A's BG2, at the top or the bottom of the screen (Black 2 overlay 36
    // 0x21A861C). hide() cuts both places out ahead while the item card waits for its message
    // (FieldPopups::awaitsMessage), like the menus above
    static constexpr int FieldSystemBg = 2;
    static constexpr int SystemWindowRows[] = {1, 19};
    std::map<melonDS::u32, Message> lastText;        // last text seen per message window
    Message introQuestion; bool introQuestionValid = false;   // the intro's last line, kept under its Yes / No
    std::deque<melonDS::u32> presses;                // DS buttons to press (1 << bit)
    int pressTimer = 0;
    bool hidden = false;                             // HideRects set on the top engine
    // Poke Mart: BG1 (text), BG2 (window frames) and OBJ (icon, cursor) hidden on the top engine:
    // the overlay draws the whole shop (grid, details, money, messages, Yes / No). The bag hides
    // every layer of the top screen.
    static constexpr melonDS::u32 ShopLayers = 0x0200 | 0x0400 | 0x1000;
    static constexpr melonDS::u32 ShopTalkLayers = 0x0200 | 0x0400 | 0x0800 | 0x1000;   // BG1-3 + OBJ: all but the field's 3D
    bool shopTalkExt = false;             // AppShell: our shop page up / the clerk's script after it
    bool shopOpenerNow = false;           // this frame's messages hold a shop's opening line
    bool shopTalkNow = false;             // either: the game's text layers hidden whole (hide())
    static constexpr melonDS::u32 BagLayers = 0x1F00;
    static constexpr melonDS::u32 IntroLayers = 0x0100 | 0x0400 | 0x0800 | 0x1000;   // 3D portraits, backdrop, sprites (not the message)
    melonDS::u32 layersHidden = 0;        // DISPCNT bits this overlay set in HideLayers

    // GUI thread: where things were drawn (window coordinates)
    std::vector<QRectF> rowRects;                    // visible menu rows, top to bottom
    std::vector<QRectF> messageRects;
    QRectF popupCardRect;                            // the field popups' item card (taps: OK)
    // a tap on the item card that stands in for a message (or anywhere): A, again every 30 frames
    // while the same message is still up (an A during the item's fanfare is lost; frame())
    struct CardTap { bool on = false; QString text; int frames = 0; } cardTap;
    bool cardStandsIn() const;                       // a message hidden behind the card (mutex held)
    void startCardTap();                             // (mutex held)
    std::vector<PaintedMessage> painted;   // (paintedMessages; the GUI thread writes, the emulator's reads)
    std::mutex paintedLock;
    FieldPopups fieldPopups;
    melonDS::u32 playerStateNow = 0;
    int paintH = 0;                      // painting thread: the window height (the popups' unit)
};

#endif
