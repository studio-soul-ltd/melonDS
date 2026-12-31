/*
    Duotone: the co-op page (GPL-3.0, same as melonDS). docs/COOP.md (rooms, local co-op, play
    over the internet), docs/MENUS.md "App screens in the shell".

    Feature menu -> Co-op. Not in a room: Host a game on this Wi-Fi, Games nearby, Join by address,
    Create / Join room on the relay (coop.txt's address). In a room: its code and who's the host,
    the room's settings (only the host changes them; both games follow them), the partner's VS
    battle (Engine 5), a host's addresses to copy, Leave room / Stop hosting. Views: 0 the main
    list, 1 the room code's keyboard, 2 games nearby, 3 the address keypad.

    An App screen (AppScreen.h; Refactor 6b step 6, entry 18 of the shell's list, AppShell::screens):
    every tap and every DS button is its own while it is open. Owned by the App shell, which walks
    it with the rest of the list. The co-op session is the
    shell's (a reference here); so are coop.txt (config()) and the GUI thread's clipboard for a
    controller's Paste (pasteLater(): the shell reads it on the GUI thread and calls paste() under
    its lock). Like the Settings page it takes the shell's raw button edges (AppButtons).

    In the new look (UiLook "coop") the page is Black 2's C-Gear, a device over the map: CoopGearPage.cpp
    (what it shows, its cursor, its touch) and CoopGearLook.h (its painting, and what each thing that can be
    tapped is called). The items, what they do, the typing and the session stay the same: both looks' taps
    end in tap(). Which look is on is asked once a frame (buttons(), open()).

    Threads: buttons() on the emulator thread, paint() / press() / key() / state() on the GUI
    thread, all with the shell's mutex held.
*/
#ifndef COOPPAGE_H
#define COOPPAGE_H

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include <QJsonArray>
#include <QRect>

#include "IronCoop.h"
#include "AppScreen.h"
#include "CoopGearLook.h"
#include "FastForward.h"
#include "types.h"

class CoopPage : public AppScreen
{
public:
    CoopPage(AppShellHost& host, CoopSession& session) : host(host), coop(session) {}
    const char* name() const override { return "coop_page"; }
    // coop.txt's relay address and the player's name (the shell's CoopSession settings file)
    std::function<void(std::string& address, std::string& name)> config;
    // Paste from a controller (the emulator thread): the shell reads the clipboard on the GUI
    // thread later and calls paste() with its lock held
    std::function<void()> pasteLater;
    // the window's fast forward, and a new speed for it (one of FastForward::Steps), kept in the settings
    std::function<const FastForward*()> fastForward;
    std::function<void(int step)> pickSpeed;
    // a place's name by its number (the route Pokedex's; empty: none it knows)
    std::function<QString(int zone)> placeName;

    bool isOpen() const { return openNow; }
    // open at a view (0 main, 1 code, 2 games nearby, 3 address), the cursor on the first item
    void open(int at = 0);
    void close() { openNow = false; }
    // tests (control coop page): open or closed at a view, the games nearby listed afresh
    void setPage(bool on, int at) { open(at); openNow = on; games.clear(); gamesAge = 0; }
    int pageView() const { return view; }
    const QString& typedAddress() const { return addr; }
    // the games nearby are wanted (the session looks for them only meanwhile)
    bool wantsFinder() const { return openNow && (view == 2 || view == 3 || (view == 1 && !manualAddr.empty())); }

    // --- the App screen interface (AppScreen.h) ---
    bool visible() const override { return openNow; }
    bool takesEveryTap() const override { return true; }   // (while open: visible())
    // every view shows the connection: the room code, this machine's Wi-Fi / Tailscale address,
    // the games nearby with theirs, the address being typed. The player's alone (AppAudience): a
    // video leaves the whole page out and shows the field under it (card a172xi85)
    bool privateToPlayer() const override { return true; }
    bool hidesControls(const AppView&) const override { return true; }   // played by touch: tap, Close
    // Emulator thread: every DS button is the page's while it's open (it redraws every frame: a
    // room being created / joined)
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    // a touch (window pixels) on an item: it acts (left half: back a step); always taken while open.
    // In the new look it acts when the finger is lifted on it
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    // the keyboard on the code / address views: true = taken
    bool typing() const override { return openNow && !help && (view == 1 || view == 3); }   // the room code, the address
    bool key(int qtKey, const QString& text) override;
    void paint(QPainter& p, const AppView& v) override;
    // (its items' rects: a picture of another size keeps the window's)
    void saveHits() override { savedRects = rects; }
    void restoreHits() override { rects = savedRects; }
    // Paste on the address keypad: the clipboard's address, or a notice (PastedAddress)
    void paste(const QString& clip);
    // Paste takes (spaces and a trailing newline trimmed): "a.b.c.d" or "a.b.c.d:port", each part
    // 0-255, the port 1-65535; anything else = "" (nothing pasted)
    static QString PastedAddress(const QString& clip);
    // coop.txt's relay address until somebody sets one (AppShell::coopConfig writes it)
    static constexpr const char* UnsetRelay = "127.0.0.1:7777";
    // tests (control coop page_choose): as a tap on the item whose label starts with `want`
    QString choose(const QString& want);
    // control port state.coop_items: each item's label, value, enabled and where it was painted
    QJsonArray itemsJson() const;

    QJsonObject state() const override;   // open, view, cursor, code, address; look, and in the new one gearState()'s
    QString act(const QJsonObject& args) override;

private:
    // config()'s answer, or address and name left as they are when the shell set none
    void readConfig(std::string& address, std::string& name) const { if (config) config(address, name); }
    void readRelaySet();                 // relaySet, from coop.txt: as the page opens (it paints every frame)
    enum CoopAction { CoopCreate, CoopJoin, CoopCancel, CoopLeave, CoopClose, CoopWild, CoopRoller, CoopTrainers, CoopFF,
                      CoopKey, CoopDelete, CoopDoJoin, CoopBack,
                      CoopHostLan, CoopNearby, CoopAddress, CoopLanJoin, CoopAddrKey, CoopAddrDelete, CoopAddrNext, CoopAddrPaste, CoopCopyWifi, CoopCopyTail,
                      CoopVs, CoopVsAccept, CoopVsDecline };
    struct CoopItem { CoopAction action; QString label, value; bool enabled = true; QChar key; int index = -1; };
    std::vector<CoopItem> itemList() const;
    void activate(int index, int dir);
    int speedStep() const { return FastForward::StepOf(fastForward ? fastForward()->fps() : FastForward::Speed().fps); }
    void joinGame(const CoopSession::LanGame& g);

    bool typeKey(const QString& text, int qtKey);

    // What an item is called (CoopGearLook.h), and a tap or A on what has that name, in either look.
    // dir: a setting's way (today's look: its left half goes back)
    QString itemName(const CoopItem& it) const;
    void tap(const QString& name, int dir = +1);

    // --- the new look (CoopGearPage.cpp) ---
    void readLook();                     // which look is on, for this frame
    CoopGearLook::Page page() const;
    CoopGearLook::View gearView() const;
    CoopGearLook::Bar roomBar(const CoopSession::Status& cs, const QString& about, bool addresses) const;
    void gearButtons(melonDS::u32 pressed);
    void settle();                       // the cursor on something that is there: after what may have changed the page
    void pickGo() { picked = "coop.go"; moved = true; }   // what was typed or found is whole: the cursor on the green cell
    void paintGear(QPainter& p, const AppView& v);
    QJsonObject gearState() const;

    AppShellHost& host;
    CoopSession& coop;
    bool openNow = false;
    int view = 0, cursor = 0;
    const RomArt* art = nullptr;         // the new look's parts, or null: today's look
    bool relaySet = false;               // coop.txt names a relay: the page has its two relay buttons
    QString code;                        // the code being typed
    QString addr;                        // view 3: the address being typed ("192.168.1.20", ":port" optional)
    int copied = 0;                      // 1 / 2 = the Wi-Fi / Tailscale address was just copied (the row says so for 2 s)
    qint64 copiedAt = 0;
    std::string manualAddr;              // view 1 after view 3: the room code is for this address (not coop.txt's relay)
    std::vector<CoopSession::LanGame> games;   // games nearby, as last listed (refreshed ~4 times a second)
    int gamesAge = 0;
    std::vector<QRect> rects;            // where each item was painted (taps)
    std::vector<QRect> savedRects;       // (saveHits / restoreHits)

    // --- the new look ---
    UiTargets targets;                   // what can be tapped, as the window last showed it
    CoopGearLook::Page shownPage = CoopGearLook::Page::Ways;
    bool help = false;                   // the ? page, over whatever the page was
    QString picked;                      // what the cursor is on, by its name
    bool pointed = true;                 // the cursor shows: not after a touch, until a button moves it
    bool moved = false;                  // ... by the player's hand, on this page
    QString told;                        // a setting just tapped: the bar says what it is for a moment (real time)
    qint64 toldAt = 0;
    std::string myName;                  // coop.txt's, as the page opened
    CoopGearLook::Figure partner;
};

#endif
