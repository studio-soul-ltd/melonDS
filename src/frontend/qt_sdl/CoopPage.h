/*
    Duotone: the co-op page (GPL-3.0, same as melonDS). docs/COOP.md (rooms, local co-op, play
    over the internet), docs/MENUS.md "App screens in the shell".

    Feature menu -> Co-op. Not in a room: Host a game on this Wi-Fi, Games nearby, Join by address,
    Create / Join room on the relay (coop.txt's address). In a room: its code and who's the host,
    the room's settings (only the host changes them; both games follow them), the partner's VS
    battle (Engine 5), a host's addresses to copy, Leave room / Stop hosting. Views: 0 the main
    list, 1 the room code's keyboard, 2 games nearby, 3 the address keypad.

    An App screen (Refactor 6, branch 2): its own file and state on the App screen interface,
    owned by the App shell (BattlePanel). The co-op session is the shell's (a reference here);
    so are coop.txt (config()) and the GUI thread's clipboard for a controller's Paste
    (pasteLater(): the shell reads it on the GUI thread and calls paste() under its lock). Like
    the Settings page it takes the shell's raw button edges (buttons()), not MenuPad's repeats.

    Threads: buttons() on the emulator thread, paint() / touch() / typeKey() / state() on the GUI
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
#include "MenuScreens.h"
#include "types.h"

class CoopPage : public Menu
{
public:
    explicit CoopPage(CoopSession& session) : coop(session) {}
    // coop.txt's relay address and the player's name (the shell's CoopSession settings file)
    std::function<void(std::string& address, std::string& name)> config;
    // Paste from a controller (the emulator thread): the shell reads the clipboard on the GUI
    // thread later and calls paste() with its lock held
    std::function<void()> pasteLater;

    bool isOpen() const { return openNow; }
    // open at a view (0 main, 1 code, 2 games nearby, 3 address), the cursor on the first item
    void open(int at = 0);
    void close() { openNow = false; }
    // tests (control coop page): open or closed at a view, the games nearby listed afresh
    void setPage(bool on, int at) { openNow = on; view = std::clamp(at, 0, 3); cursor = 0; games.clear(); gamesAge = 0; }
    int pageView() const { return view; }
    const QString& typedAddress() const { return addr; }
    // the games nearby are wanted (the session looks for them only meanwhile)
    bool wantsFinder() const { return openNow && (view == 2 || view == 3 || (view == 1 && !manualAddr.empty())); }

    // Emulator thread: the DS buttons' presses this frame (active high); every button is the
    // page's while it's open (it redraws every frame: a room being created / joined)
    void buttons(melonDS::u32 pressed);
    // a touch (window pixels) on an item: it acts (left half: back a step)
    void touch(int x, int y);
    // the keyboard on the code / address views: true = taken
    bool typeKey(const QString& text, int qtKey);
    // Paste on the address keypad: the clipboard's address, or a notice (PastedAddress)
    void paste(const QString& clip);
    // Paste takes (spaces and a trailing newline trimmed): "a.b.c.d" or "a.b.c.d:port", each part
    // 0-255, the port 1-65535; anything else = "" (nothing pasted)
    static QString PastedAddress(const QString& clip);
    // tests (control coop page_choose): as a tap on the item whose label starts with `want`
    QString choose(const QString& want);
    // control port state.coop_items: each item's label, value, enabled and where it was painted
    QJsonArray itemsJson() const;

    bool read(const MenuReader&) override { return openNow; }
    void pad(MenuHost&, const MenuPad&) override {}   // (buttons(): the raw edges)
    void paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool keep) override;
    void lift(MenuHost&, QPointF, QPointF) override {}
    QJsonObject state() const override;   // open, view, cursor, code, address
    QString act(MenuHost& host, const QJsonObject& args) override;

private:
    // config()'s answer, or address and name left as they are when the shell set none
    void readConfig(std::string& address, std::string& name) const { if (config) config(address, name); }
    enum CoopAction { CoopCreate, CoopJoin, CoopCancel, CoopLeave, CoopClose, CoopWild, CoopRoller, CoopTrainers, CoopFF,
                      CoopKey, CoopDelete, CoopDoJoin, CoopBack,
                      CoopHostLan, CoopNearby, CoopAddress, CoopLanJoin, CoopAddrKey, CoopAddrDelete, CoopAddrNext, CoopAddrPaste, CoopCopyWifi, CoopCopyTail,
                      CoopVs, CoopVsAccept, CoopVsDecline };
    struct CoopItem { CoopAction action; QString label, value; bool enabled = true; QChar key; int index = -1; };
    std::vector<CoopItem> itemList() const;
    void activate(int index, int dir);
    void joinGame(const CoopSession::LanGame& g);

    CoopSession& coop;
    bool openNow = false;
    int view = 0, cursor = 0;
    QString code;                        // the code being typed
    QString addr;                        // view 3: the address being typed ("192.168.1.20", ":port" optional)
    int copied = 0;                      // 1 / 2 = the Wi-Fi / Tailscale address was just copied (the row says so for 2 s)
    qint64 copiedAt = 0;
    std::string manualAddr;              // view 1 after view 3: the room code is for this address (not coop.txt's relay)
    std::vector<CoopSession::LanGame> games;   // games nearby, as last listed (refreshed ~4 times a second)
    int gamesAge = 0;
    std::vector<QRect> rects;            // where each item was painted (taps)
};

#endif
