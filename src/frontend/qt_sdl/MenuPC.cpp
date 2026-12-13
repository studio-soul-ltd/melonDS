/*
    Duotone: the Pokemon storage PC in the Duotone look (GPL-3.0, same as melonDS). A screen on the
    menu framework (MenuScreens.h, docs/MENUS.md "Pokemon storage"), from the lead's approved
    mock-ups (Design canvas "Duotone PC (Pokemon storage) mockups", 2026-12-03):

      the party (or, opened as Battle Box, the Battle Box's team) on the left, the 6 x 5 box in the
      middle, the picked Pokemon's details and actions always on the right (no pop-up menu);
      one tap picks, a second tap picks it up to move, a drag moves at once, a hold shows details;
      a box space shows a rarity as an outline in the tier's colour + its letter (T / G / C / L) and
      a held item as a small diamond (the tier word and the affixes: the details only);
      box options (jump / rename / wallpaper) are tabs of one window; Search dims what doesn't
      match, across every box, and the jump tiles count the matches per box;
      the PC switches on (a beam opening up) and off (an old TV) at the start and on Close.

    The middle is a grid (MenuPCGrid.h): the game's boxes, or, while the Pocket Dimension's store
    serves the live game, the store's Places in pages of 16 (then the Battle Box, then any game
    box still holding Pokemon), with "Sort" for the box options. The page itself doesn't know
    which it shows. Every answer to the game, and the store steps among them (the game's half
    through the hand, then the store's: MenuPCStore.h), go through PcSteps (MenuPCSteps.h). What
    was read from the game: MenuPCGame.h. Search, on the store, opens the results page (its own
    window: MenuPCResults.h); on the game's boxes it dims what doesn't match. The windows
    (MenuPCWindows.h, MenuPCResults.h): one at a time, over the page or over the results page
    (WindowStack, MenuPCWindowStack.h); this page is the view they act through (PcView).

    The game's side (src/code/menu/pc_screen.h) runs our proc in place of the box app's (overlay
    255) when a PC's "Someone's PC" opens storage; every change is a command it carries out with the
    game's own box / party / Bag functions and the box app's rules. Its data (the mailbox's +0x40
    block for screen 100, PcData):
      +0x00 u8 part (1), +0x01 u8 mode (0 Deposit, 1 Withdraw, 2 Move, 3 Items, 4 Battle Box),
      +0x02 u8 boxes open, +0x03 u8 the Battle Box is locked, +0x04 GameData, +0x08 the party on the
      left (220-byte Pokemon after u32 capacity, u32 count), +0x0C the player's party, +0x10 the
      box save's block 0 (+4 names: 24 x 0x28 bytes, +0x3C4 wallpapers), +0x14 box 0's records
      (30 x 136 bytes), +0x18 the distance between boxes, +0x1C the Bag, +0x20 the Battle Box,
      +0x24 the param, +0x28 serial (a new opening), +0x2C changes (+1 each), +0x30 u8 the box on
      show, +0x31 u8 the last change's kind, +0x32 u16 the item it put in the Bag, +0x34 the
      player's info (+0x1D sex), +0x38 money / badges.
*/
#include "MenuScreens.h"

#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "AffixScreens.h"
#include "GameData.h"
#include "MenuGadgets.h"
#include "MenuIcons.h"
#include "MenuPCDraw.h"
#include "MenuPCFilters.h"
#include "MenuPCGame.h"
#include "MenuPCGrid.h"
#include "MenuPCIsland.h"
#include "MenuPCResults.h"
#include "MenuPCWindow.h"
#include "MenuPCWindowStack.h"
#include "MenuPCWindows.h"
#include "MenuPCSteps.h"
#include "MenuPCStore.h"
#include "MenuScroll.h"
#include "NDS.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace MenuGadgets;
using namespace PcPage;   // Mon, the game's side, the grids, the steps (MenuPCGame.h, MenuPCGrid.h, MenuPCSteps.h)

namespace
{
// the game's side (pc_screen.h): its commands, refusals and results are IronMailbox::Menu's (IRONMENU_reader.h)
using PcStore::PlaceParty;
const qint64 HoldMs = 450, OnMs = 560, OffMs = 760;

u16 R16(const u8* p) { return u16(p[0] | p[1] << 8); }

QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

// Hit ids (lift / the controller's focus)
enum : int { HitCell = 0, HitParty = 100, HitAction = 200, HitPrev = 300, HitNext = 301, HitSearch = 302, HitOptions = 303,
             HitClose = 304, HitName = 305, HitOv = 1000, HitIsland = 100000 };
// the open window's ids (HitOv + its own; a results page's rows reach past 1000) and the island's
bool IsWindowHit(int id) { return id >= HitOv && id < HitIsland; }
enum Action : int { ActMove = 0, ActItem, ActMark, ActRelease, ActDetails, ActGame, ActCount };
const char* ActionNames[ActCount] = {"Move", "Item", "Marking", "Release", "Details", "Game's PC"};
// the windows' numbers for the control port (state's "overlay", act "overlay"; the tests name them)
enum Overlay : int { OvNone = 0, OvDetails, OvRelease, OvItem, OvMarks, OvOptions, OvSearch, OvSwap, OvSort, OvResults, OvMoveTo };

class MenuPC : public Menu, public PcView
{
public:
    MenuPC() { clock.start(); }

    // ---- reading -------------------------------------------------------------------------------
    bool read(const MenuReader& r) override
    {
        if (r.d8(PcData::OffPart) != 1) return false;
        const u32 mainSave = r.d32(PcData::OffMainSave), box0 = r.d32(PcData::OffBox0), stride = r.d32(PcData::OffBoxStride), party = r.d32(PcData::OffParty);
        if (!MenuReader::ram(mainSave) || !MenuReader::ram(box0) || !MenuReader::ram(party) || stride < u32(Slots * BoxedSize)) return false;
        const int open = std::clamp<int>(r.d8(PcData::OffBoxCount), 1, Boxes);
        const u32 serialNow = r.d32(PcData::OffSerial), changesNow = r.d32(PcData::OffChanges);
        game.mode = r.d8(PcData::OffMode);
        game.locked = r.d8(PcData::OffLocked) != 0;
        bag = r.d32(PcData::OffBag);
        playerInfo = r.d32(PcData::OffPlayerInfo);
        if (serialNow != serial)
        {
            // a new opening: everything fresh, the PC switches on
            serial = serialNow;
            listShown = false;   // (with the island open, a new opening shows it first)
            game.boxCount = open;
            boxGrid.setBox(r.d8(PcData::OffCurBox));
            selected = -1; held = -1; windows.closeAll(); focus = HitCell; message.clear();
            onAt = clock.elapsed(); offAt = -1; leaving = false; lastChanges = changesNow;
            dirty = true;
            steps.restart(); storeGrid.restart(); closeWanted = false;
        }
        game.hand = r.d32(PcData::OffHand);
        game.battleBoxAt = game.mode == ModeBattleBox ? 0 : r.d32(PcData::OffBattleBox);
        game.boxCount = open;
        if (changesNow != lastChanges)
        {
            lastChanges = changesNow;
            steps.gameDone(r, game.hand);   // (a step in flight: its game half went through; tick does the store's)
            const int kind = r.d8(PcData::OffLastKind), item = r.d16(PcData::OffLastItem);
            message = doneLine;
            if ((kind == 2 || kind == 3 || kind == 4) && item) message += QString(" The %1 went into the Bag.").arg(Db().itemName(item));
            doneLine.clear();
            dirty = true;
        }
        if (dirty || ++refresh >= 30)
        {
            refresh = 0;
            dirty = false;
            std::vector<u8> raw(Slots * BoxedSize);
            for (int b = 0; b < Boxes; b++)
            {
                if (b >= open) { for (Mon& m : game.boxes[b]) m = Mon(); continue; }
                r.read(box0 + u32(b) * stride, raw.data(), int(raw.size()));
                for (int s = 0; s < Slots; s++) game.boxes[b][s] = ReadMon(raw.data() + s * BoxedSize, false);
                u16 name[20];
                r.read(mainSave + 4 + u32(b) * 0x28, name, 40);
                const QString n = GameData::Name(name, 20);
                game.names[b] = n.isEmpty() ? QString("Box %1").arg(b + 1) : n;
                game.walls[b] = r.rd8(mainSave + 0x3C4 + b) % Wallpapers;
            }
            const int count = std::min<int>(r.rd32(party + 4), 6);
            std::vector<u8> pr(PartySize);
            for (int i = 0; i < 6; i++)
            {
                if (i >= count) { game.left[i] = Mon(); continue; }
                r.read(party + 8 + u32(i) * PartySize, pr.data(), PartySize);
                game.left[i] = ReadMon(pr.data(), true);
            }
            game.leftCount = count;
            for (int s = 0; s < PcStore::BattleBoxSlots; s++)
            {
                if (!MenuReader::ram(game.battleBoxAt)) { game.battleBox[s] = Mon(); continue; }
                r.read(game.battleBoxAt + u32(s) * BoxedSize, raw.data(), BoxedSize);
                game.battleBox[s] = ReadMon(raw.data(), false);
            }
            storeGrid.gameChanged();
            // a Pokemon picked up that isn't there any more (released, moved by an answer) is let go
            if (held >= 0 && !monAt(held)) held = -1;
            readBag(r);
            if (MenuReader::ram(playerInfo)) playerName = r.name(playerInfo);
            redrawWanted = true;
        }
        return true;
    }
    void readBag(const MenuReader& r)
    {
        bagItems.clear();
        if (!MenuReader::ram(bag)) return;
        // the pockets a Pokemon can hold from: items (0x000, 310), medicine (0x7D8, 48), berries (0x898, 64)
        const u32 off[3] = {0x000, 0x7D8, 0x898};
        const int pocketSlots[3] = {310, 48, 64};
        for (int k = 0; k < 3; k++)
        {
            std::vector<u8> raw(pocketSlots[k] * 4);
            r.read(bag + off[k], raw.data(), int(raw.size()));
            for (int i = 0; i < pocketSlots[k]; i++)
            {
                const int it = R16(&raw[i * 4]), n = R16(&raw[i * 4 + 2]);
                if (it == 0 || n == 0) continue;
                if ((it >= 137 && it <= 148) || (it >= 492 && it <= 500)) continue;   // Mail; the ones nothing can hold
                bagItems.push_back({it, n});
            }
        }
    }
    void opened() override {}
    void tick(MenuHost& host) override
    {
        Db().load(host.dataDir());
        if (redrawWanted) { redrawWanted = false; host.redraw(); }
        // the switch-off finished: close (the game ends the box app, back to the map)
        if (offAt >= 0 && clock.elapsed() - offAt >= OffMs && !leaving)
        {
            leaving = true;
            host.answer(IronMailbox::Menu::CmdClose);
            return;
        }
        // a step's game half went through: its store half (MenuPCSteps.h), then the store again
        if (auto d = steps.finishConfirmed(host, storeGrid, game)) stepEnded(*d);
        const StoreGrid::Polled polled = storeGrid.poll(host);
        if (polled == StoreGrid::Polled::Switched) { selected = held = -1; windows.closeAll(); }   // (the other grid: its keys and windows mean nothing here)
        if (polled != StoreGrid::Polled::Same)
        {
            if (held >= 0 && !monAt(held)) held = -1;   // a Pokemon picked up that left the store is let go
            redrawWanted = true;
        }
        // the island (the Pocket Key): shown in place of the page until List; built again as the store changes
        if (onIsland() && offAt < 0 && !leaving) { island.show(host); island.tick(host, storeGrid.generation()); }
        else island.stop();
        windows.tick(monAt(selected) != nullptr);   // (a window about a Pokemon that has gone closes; a row gone: review S2)
        if (closeWanted && !steps.pending()) { closeWanted = false; if (steps.handHeld()) close(host); else if (offAt < 0) offAt = clock.elapsed(); }
        if (offAt >= 0) return;
        const PcSteps::Next n = steps.next(host, storeGrid, game);
        if (n.sent == PcSteps::Sent::Dropped) { message = n.message; doneLine.clear(); redrawWanted = true; return; }   // (its line never applies: review R1)
        if (n.sent == PcSteps::Sent::Store) { stepEnded(n.done); return; }
        if (n.sent != PcSteps::Sent::Game) return;
        const PcSteps::Answer& a = n.answer;
        if (a.cmd == CmdPcGame || a.cmd == CmdPcBack) { leaving = true; if (a.cmd == CmdPcGame) host.showGameScreen(); }
        host.answer(a.cmd, a.a0, a.a1, a.a2);
    }
    // what the page does about a step's end (PcSteps::Done)
    void stepEnded(const PcSteps::Done& d)
    {
        storeGrid.touch();
        redrawWanted = true;
        if (d.dropDone) doneLine.clear();
        if (d.say) message = d.message;
        if (d.select >= 0) selected = d.select;
    }
    bool keepWhileWaiting() const override { return !leaving; }
    void hidden() override { island.stop(); }   // (a battle, the title, the game closed the PC: no island drawing unseen)
    bool animating() override
    {
        const qint64 now = clock.elapsed();
        const ShownList l = windows.list();
        return (onAt >= 0 && now - onAt < OnMs + 40) || offAt >= 0 || held >= 0 || pressOn || (l.scroll && l.scroll->moving()) || island.animating();
    }

    // ---- places ------------------------------------------------------------------------------------
    static bool isParty(int place) { return PcStore::isParty(place); }
    // the middle: the store's pages while it serves the live game, else the game's boxes (MenuPCGrid.h)
    PcGrid& grid() { return storeGrid.serving() ? static_cast<PcGrid&>(storeGrid) : boxGrid; }
    const PcGrid& grid() const override { return storeGrid.serving() ? static_cast<const PcGrid&>(storeGrid) : boxGrid; }
    const Mon* monAt(int key) const
    {
        if (const Mon* m = grid().own(key)) return m;
        return game.monAt(key);
    }
    int placeOfHit(int hit) const
    {
        if (hit >= HitCell && hit < HitCell + Slots) return grid().keyAt(hit - HitCell);
        if (hit >= HitParty && hit < HitParty + 6) return int(PlaceParty) + hit - HitParty;
        return -1;
    }
    // a command on a Pokemon; refused: the line for "it went through" goes (review R2)
    void sendOn(u16 cmd, int key, u32 a1 = 0, u32 a2 = 0)
    {
        if (!grid().sendOn(steps, cmd, key, a1, a2, message)) doneLine.clear();
    }

    // ---- search ------------------------------------------------------------------------------------
    int matchesIn(int b) const { int n = 0; for (const Mon& m : game.boxes[b]) n += filters.matches(m) ? 1 : 0; return n; }
    // Search (Y, the button): the grid's own way (PcGrid::search): the store's results page, or
    // the filters over the game's boxes (they dim what doesn't match)
    void openSearch()
    {
        if (grid().search() == PcGrid::Search::List) { windows.open(results, ResultsWindow::Filters); results.open(); return; }
        windows.open(search, 1);
    }

    // ---- the view the windows act through (PcView, MenuPCWindow.h) ---------------------------------
    const Mon* picked() const override { return monAt(selected); }
    int pickedKey() const override { return selected; }
    void pick(int key) override { selected = key; }
    void command(u16 cmd, u32 a1, u32 a2, const QString& done) override { doneLine = done; sendOn(cmd, selected, a1, a2); }
    void give(int it, bool swap, const QString& done) override
    {
        doneLine = done;
        lastGiven = it;   // (a refusal's swap question names it: WhyPcHolding)
        sendOn(CmdPcGive, selected, u32(it), swap ? 1 : 0);
    }
    // To party: the party's end (MenuPCSteps: as it is when the step is sent); with a full party it
    // is picked up, and the party Pokemon tapped next swaps with it (the page's own move)
    void toParty(int key) override
    {
        const Mon* m = monAt(key);
        if (!m) return;
        if (game.leftCount < 6) { moveTo(key, int(PlaceParty) + game.leftCount); return; }
        windows.closeAll();
        if (onIsland()) showList();   // (the swap is picked on the list: it shows the Pokemon held)
        selected = held = key;
        message = QString("The party is full. Pick who swaps with %1.").arg(monName(*m));
    }
    void moveToPlace(int key, int place) override { moveTo(key, PcStore::seatKey(place, 0)); }
    void goToPage(int n) override { grid().goTo(steps, n); }
    void setOrder(PcStore::Order o) override { storeGrid.setOrder(steps, o); }
    // a box's name: two commands of four characters each (0xFFFF past its end; pc_screen.h), shown
    // at once (the next read brings the game's)
    void renameBox(int box, const QString& name) override
    {
        u16 ch[8];
        for (int i = 0; i < 8; i++) ch[i] = i < name.size() ? name[i].unicode() : 0xFFFF;
        doneLine = QString("Box renamed %1.").arg(name);
        steps.send(CmdPcRename, u32(box), ch[0] | u32(ch[1]) << 16, ch[2] | u32(ch[3]) << 16);
        steps.send(CmdPcRename, u32(box) | 1u << 8, ch[4] | u32(ch[5]) << 16, ch[6] | u32(ch[7]) << 16);
        game.names[box] = name;
    }
    void setWallpaper(int box, int wallpaper) override
    {
        doneLine = "Wallpaper changed.";
        steps.send(CmdPcWallpaper, u32(box), u32(wallpaper));
        game.walls[box] = wallpaper;
    }
    void say(const QString& m) override { message = m; }
    void openWindow(Win w) override
    {
        if (w == Win::Details) windows.open(details, 1, true);
        else if (w == Win::Release) { if (canOpen(w)) windows.open(release, 1, true); }
        else if (w == Win::MoveTo) windows.open(moveToWin, MoveToWindow::Back, true);
        else if (w == Win::Search) windows.open(search, 1, true);
    }
    bool canOpen(Win w) const override { return w != Win::Release || actionEnabled(ActRelease); }
    QString toPartyLabel() const override { return game.mode == ModeBattleBox ? "To Battle Box" : "To party"; }
    void closeWindow() override { windows.close(); }
    void closeToFresh() override { windows.closeToFresh(); }

    // the window a control-port number names (nullptr: none), and the open one's number
    PcWindow* numbered(int n) const
    {
        for (const auto& [o, w] : windowNumbers) if (o == n) return w;
        return nullptr;
    }
    int overlayNumber() const
    {
        for (const auto& [o, w] : windowNumbers) if (w == windows.top()) return o;
        return OvNone;
    }

    // ---- layout ------------------------------------------------------------------------------------
    struct Layout
    {
        Frame f;
        QRectF leftPanel, mid, right, header, prev, next, name, search, options, grid;
        QRectF party[6], cells[Slots], actions[ActCount], details;
        QRectF dialog;
        int cellCount = Slots;
    };
    Layout layout(const Canvas& c) const
    {
        Layout L;
        L.f = MakeFrame(c);
        const QRectF b = L.f.body;
        const qreal leftW = c.u(c.phone ? 236 : 196), rightW = c.u(c.phone ? 330 : 268), gap = c.u(16);
        L.leftPanel = QRectF(b.left(), b.top(), leftW, b.height());
        L.right = QRectF(b.right() - rightW, b.top(), rightW, b.height());
        L.mid = QRectF(L.leftPanel.right() + gap, b.top(), L.right.left() - gap - L.leftPanel.right() - gap, b.height());
        const qreal hh = c.u(c.phone ? 48 : 40);
        L.header = QRectF(L.mid.left(), L.mid.top(), L.mid.width(), hh);
        const qreal bw = c.u(c.phone ? 50 : 42), ow = c.u(c.phone ? 92 : 80);
        L.options = QRectF(L.header.right() - ow, L.header.top(), ow, hh);
        L.search = QRectF(L.options.left() - c.u(8) - ow, L.header.top(), ow, hh);
        L.prev = QRectF(L.header.left(), L.header.top(), bw, hh);
        L.next = QRectF(L.search.left() - c.u(8) - bw, L.header.top(), bw, hh);
        L.name = QRectF(L.prev.right() + c.u(6), L.header.top(), L.next.left() - c.u(6) - L.prev.right() - c.u(6), hh);
        L.grid = QRectF(L.mid.left(), L.header.bottom() + c.u(10), L.mid.width(), L.mid.bottom() - L.header.bottom() - c.u(10));
        // the grid's shape: a game box's 6 x 5, or the store page's (MenuPCStore.h Page)
        const int cols = grid().cols(), rows = grid().rows();
        L.cellCount = std::min(cols * rows, int(Slots));
        const qreal cw = L.grid.width() / cols, ch = L.grid.height() / rows, inset = c.u(4);
        for (int s = 0; s < L.cellCount; s++)
            L.cells[s] = QRectF(L.grid.left() + (s % cols) * cw + inset, L.grid.top() + (s / cols) * ch + inset, cw - 2 * inset, ch - 2 * inset);
        // the party: a title row, then six rows
        const qreal top = L.leftPanel.top() + c.u(34), rh = (L.leftPanel.bottom() - top) / 6;
        for (int i = 0; i < 6; i++) L.party[i] = QRectF(L.leftPanel.left() + c.u(6), top + i * rh + c.u(3), L.leftPanel.width() - c.u(12), rh - c.u(6));
        // the right: details on top, the actions (2 columns x 3) at the bottom
        const qreal bh = c.u(c.phone ? 52 : 40), bg = c.u(8);
        const qreal actTop = L.right.bottom() - 3 * bh - 2 * bg - c.u(10);
        const qreal aw = (L.right.width() - c.u(20) - bg) / 2;
        for (int i = 0; i < ActCount; i++)
            L.actions[i] = QRectF(L.right.left() + c.u(10) + (i % 2) * (aw + bg), actTop + (i / 2) * (bh + bg), aw, bh);
        L.details = QRectF(L.right.left(), L.right.top(), L.right.width(), actTop - c.u(10) - L.right.top());
        const qreal dw = std::min(L.f.panel.width() - c.u(80), c.u(c.phone ? 760 : 640)), dh = std::min(L.f.panel.height() - c.u(60), c.u(c.phone ? 440 : 400));
        L.dialog = QRectF(L.f.panel.center().x() - dw / 2, L.f.panel.center().y() - dh / 2, dw, dh);
        return L;
    }

    // ---- painting ----------------------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override
    {
        Db().load(host.dataDir());
        const Theme& t = host.theme();
        const Layout L = layout(c);
        const qint64 now = clock.elapsed();
        if (keep) { lastCanvas = c; kept = L; hits.clear(); keptSize = c.screen.size().toSize(); }

        // the CRT: on = a beam opening into the picture; off = the picture squeezed to a line, then a dot
        qreal sy = 1, sx = 1, flash = 0, beam = 0;
        bool crt = false;
        if (offAt >= 0)
        {
            const qreal tt = (now - offAt) / 1000.0;
            crt = true;
            if (tt < 0.28) { const qreal k = tt / 0.28; sy = std::max(0.006, 1 - k * k); flash = k * 0.6; }
            else if (tt < 0.50) { sy = 0.006; sx = std::max(0.02, 1 - (tt - 0.28) / 0.22); flash = 0.8; beam = 1; }
            else { sy = 0.006; sx = 0.02 * std::max(0.0, 1 - (tt - 0.50) / 0.26); beam = std::max(0.0, 1 - (tt - 0.50) / 0.26); flash = 0; }
        }
        else if (onAt >= 0 && now - onAt < OnMs)
        {
            const qreal tt = (now - onAt) / 1000.0;
            crt = true;
            if (tt < 0.16) { sy = 0.006; sx = std::max(0.02, tt / 0.16); beam = 1; }
            else { const qreal k = std::min(1.0, (tt - 0.16) / 0.30); sy = std::max(0.006, 1 - (1 - k) * (1 - k)); flash = std::max(0.0, 0.9 - (tt - 0.16) / 0.40); }
        }
        if (crt)
        {
            const qreal dimK = offAt >= 0 ? std::max(0.0, 1 - (now - offAt) / qreal(OffMs)) : std::min(1.0, (now - onAt) / 200.0);
            MenuStyle::Dim(p, c, 0.8 * dimK);
            if (sy <= 0.01)
            {
                // just the beam: a thin line in the Duotone blue -> pink, glowing
                const QPointF mid = L.f.panel.center();
                const qreal w = L.f.panel.width() * sx;
                QLinearGradient g(mid.x() - w / 2, 0, mid.x() + w / 2, 0);
                g.setColorAt(0, QColor(Duo::Blue.red(), Duo::Blue.green(), Duo::Blue.blue(), int(255 * beam)));
                g.setColorAt(0.5, QColor(255, 255, 255, int(255 * beam)));
                g.setColorAt(1, QColor(Duo::Pink.red(), Duo::Pink.green(), Duo::Pink.blue(), int(255 * beam)));
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                for (int i = 3; i >= 0; i--)
                {
                    const qreal h = c.u(2) + i * c.u(5);
                    p.setOpacity((i == 0 ? 1.0 : 0.18) * beam);
                    p.fillRect(QRectF(mid.x() - w / 2, mid.y() - h / 2, w, h), g);
                }
                p.restore();
                return;
            }
            p.save();
            const QPointF mid = L.f.panel.center();
            p.translate(mid);
            p.scale(sx, sy);
            p.translate(-mid);
        }
        paintPage(p, c, t, L, keep && !crt);
        if (crt)
        {
            // scanlines and the flash
            p.save();
            p.setClipRect(L.f.panel);
            for (qreal y = L.f.panel.top(); y < L.f.panel.bottom(); y += c.u(4)) p.fillRect(QRectF(L.f.panel.left(), y, L.f.panel.width(), c.u(1.5)), QColor(0, 0, 0, 60));
            if (flash > 0) p.fillRect(L.f.panel, QColor(235, 240, 255, int(200 * flash)));
            p.restore();
            p.restore();
        }
    }

    // the island in place of the page (MenuPCIsland.h), its windows over it
    void paintIsland(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, bool keep)
    {
        PaintFrame(p, c, t, L.f, "Pokemon Storage", t.title, "The Pocket Dimension",
                   message.isEmpty() ? QString("Tap a Pokemon to see it.") : message,
                   c.phone ? QString() : "Drag: look around · wheel: zoom · tap: a Pokemon · List: search and sort", focus == HitClose && padShown);
        if (keep) hits.push_back({HitClose, L.f.close});
        WinRects rects;
        island.paint(p, c, t, L.f.body, keep, padShown, focus - HitIsland, rects);
        if (keep) for (const auto& [id, r] : rects) hits.push_back({HitIsland + id, r});
        paintWindows(p, c, t, L, keep);
    }
    void paintWindows(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, bool keep)
    {
        windows.paint(p, c, t, L.f.panel, L.dialog, keep, padShown, monAt(selected) != nullptr);
        if (keep) for (const auto& [id, r] : windows.rects()) hits.push_back({HitOv + id, r});
    }

    void paintPage(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, bool keep)
    {
        if (onIsland()) { paintIsland(p, c, t, L, keep); return; }
        const Mon* sel = monAt(selected);
        const QString who = playerName.isEmpty() ? QString("Someone's PC") : playerName + "'s Pokemon";
        const QString sub = game.mode == ModeBattleBox ? QString("Battle Box%1").arg(game.locked ? " · locked" : "") : grid().where(who);
        QString msg = message;
        if (msg.isEmpty())
        {
            if (held >= 0) { const Mon* h = monAt(held); msg = h ? QString("Moving %1. Pick where it goes.").arg(monName(*h)) : QString(); }
            else if (sel) msg = QString("%1 is picked. Tap it again to move it.").arg(monName(*sel));
            else msg = "Pick a Pokemon.";
        }
        PaintFrame(p, c, t, L.f, "Pokemon Storage", t.title, sub, msg,
                   c.phone ? QString() : "Tap: pick · again: move · drag: move · hold: details · L/R box · Y search · START options",
                   focus == HitClose && padShown);
        if (keep) hits.push_back({HitClose, L.f.close});

        // ---- the party / the Battle Box
        Card(p, c, L.leftPanel, t);
        Font(p, c, 13);
        Text(p, QRectF(L.leftPanel.left() + c.u(12), L.leftPanel.top() + c.u(6), L.leftPanel.width() - c.u(24), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter,
             game.mode == ModeBattleBox ? "BATTLE BOX" : "PARTY", t.textDim);
        Text(p, QRectF(L.leftPanel.left() + c.u(12), L.leftPanel.top() + c.u(6), L.leftPanel.width() - c.u(24), c.u(24)), Qt::AlignRight | Qt::AlignVCenter,
             QString("%1/6").arg(game.leftCount), t.textDim);
        for (int i = 0; i < 6; i++)
        {
            const int place = int(PlaceParty) + i;
            const QRectF r = L.party[i];
            if (keep) hits.push_back({HitParty + i, r});
            paintSlot(p, c, t, r, place, true, HitParty + i);
        }

        // ---- the box
        const PcGrid::Pill pill = grid().pill();
        const Wall& wall = Walls[pill.wall];
        Button(p, c, L.prev, t, "◀", true, focus == HitPrev && padShown);
        Button(p, c, L.next, t, "▶", true, focus == HitNext && padShown);
        Button(p, c, L.search, t, filters.any() ? "Search •" : "Search", true, (focus == HitSearch && padShown) || windows.top() == &search, false, 15);
        Button(p, c, L.options, t, grid().options() == PcGrid::Options::Sort ? "Sort ▾" : "Box ▾", true, (focus == HitOptions && padShown) || windows.top() == &options, false, 15);
        {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath path;
            path.addRoundedRect(L.name, c.u(10), c.u(10));
            QLinearGradient g(L.name.topLeft(), L.name.topRight());
            g.setColorAt(0, wall.top);
            g.setColorAt(1, wall.bottom);
            p.fillPath(path, g);
            p.setPen(QPen(t.frame, c.u(1.5)));
            p.drawPath(path);
            p.restore();
            Font(p, c, 18);
            if (pill.count.isEmpty()) Text(p, L.name, Qt::AlignCenter, pill.name, White);
            else
            {
                // a store page: its name on the left, its count against the room on the right (in
                // the warning colour when over: decision 3)
                const QRectF in = L.name.adjusted(c.u(14), 0, -c.u(14), 0);
                Text(p, in, Qt::AlignLeft | Qt::AlignVCenter, pill.name, White);
                Text(p, in, Qt::AlignRight | Qt::AlignVCenter, pill.count, pill.over ? Duo::Amber : White);
            }
            if (focus == HitName && padShown) Focus(p, c, L.name, c.u(10), t);
        }
        if (keep) { hits.push_back({HitPrev, L.prev}); hits.push_back({HitNext, L.next}); hits.push_back({HitName, L.name});
                    hits.push_back({HitSearch, L.search}); hits.push_back({HitOptions, L.options}); }
        {
            // the wallpaper
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath path;
            path.addRoundedRect(L.grid, c.u(16), c.u(16));
            QLinearGradient g(L.grid.topLeft(), L.grid.bottomLeft());
            g.setColorAt(0, wall.top);
            g.setColorAt(1, wall.bottom);
            p.fillPath(path, g);
            p.setClipPath(path);
            // a soft pattern: diagonal light bands
            p.setPen(Qt::NoPen);
            for (qreal x = L.grid.left() - L.grid.height(); x < L.grid.right(); x += c.u(46))
            {
                QPainterPath band;
                band.moveTo(x, L.grid.bottom());
                band.lineTo(x + c.u(18), L.grid.bottom());
                band.lineTo(x + c.u(18) + L.grid.height(), L.grid.top());
                band.lineTo(x + L.grid.height(), L.grid.top());
                p.fillPath(band, QColor(255, 255, 255, 12));
            }
            p.restore();
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(t.frame, c.u(2)));
            p.drawPath(path);
            p.restore();
        }
        for (int s = 0; s < L.cellCount; s++)
        {
            if (keep) hits.push_back({HitCell + s, L.cells[s]});
            const int key = grid().keyAt(s);
            if (key < 0) { paintPastCapacity(p, c, L.cells[s]); continue; }
            paintSlot(p, c, t, L.cells[s], key, false, HitCell + s);
        }

        // ---- the details and the actions
        Card(p, c, L.right, t);
        paintDetailsShort(p, c, t, L.details, sel);
        for (int i = 0; i < ActCount; i++)
        {
            const bool en = actionEnabled(i);
            const bool danger = i == ActRelease;
            Button(p, c, L.actions[i], t, i == ActMove && held >= 0 ? QString("Put down") : QString(ActionNames[i]), en,
                   focus == HitAction + i && padShown, i == ActMove && en, c.phone ? 16 : 14, danger && en ? ReleaseFill : QColor());
            if (keep) hits.push_back({HitAction + i, L.actions[i]});
        }

        // the Pokemon being moved, following the finger / the focus
        if (held >= 0)
        {
            const Mon* h = monAt(held);
            QPointF at = dragAt;
            if (!pressOn)
            {
                const int fp = placeOfHit(focus);
                QRectF r = fp >= 0 ? rectOf(L, fp) : QRectF();
                at = r.isEmpty() ? QPointF(-1, -1) : QPointF(r.center().x(), r.top() - c.u(6));
            }
            if (h && at.x() >= 0)
            {
                const qreal bob = std::sin(clock.elapsed() / 180.0) * c.u(3);
                const qreal sz = c.u(c.phone ? 64 : 56);
                p.save();
                p.setOpacity(0.92);
                const QImage& img = Db().icon(h->species);
                if (!h->egg && !img.isNull()) MenuIcons::Draw(p, QRectF(at.x() - sz / 2, at.y() - sz / 2 + bob, sz, sz), img);
                else DrawEgg(p, QRectF(at.x() - sz / 4, at.y() - sz / 3 + bob, sz / 2, sz * 0.6));
                p.restore();
            }
        }

        paintWindows(p, c, t, L, keep);
    }

    QRectF rectOf(const Layout& L, int place) const
    {
        if (isParty(place)) return L.party[place - PlaceParty];
        for (int s = 0; s < L.cellCount; s++) if (grid().keyAt(s) == place) return L.cells[s];
        return QRectF();
    }

    // a seat past a Place's capacity (its page goes on to a multiple of 16): greyed
    void paintPastCapacity(QPainter& p, const Canvas& c, const QRectF& r)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.fillPath(RoundPath(r, c.u(12)), QColor(6, 8, 12, 150));
        p.setPen(QPen(QColor(255, 255, 255, 30), c.u(1), Qt::DashLine));
        p.drawPath(RoundPath(r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), c.u(10)));
        p.restore();
    }

    // one place: a box space or a party row
    void paintSlot(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int place, bool row, int hit)
    {
        const Mon* m = monAt(place);
        const bool isSel = place == selected, isHeld = place == held;
        const bool dim = filters.any() && !(m && filters.matches(*m));
        p.save();
        if (dim && m) p.setOpacity(0.28);
        if (row)
        {
            MenuStyle::Tile(p, c, r, c.u(12), t, m != nullptr, isSel);
        }
        else if (m || isSel)
        {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath path;
            path.addRoundedRect(r, c.u(12), c.u(12));
            p.fillPath(path, QColor(10, 12, 18, m ? 110 : 60));
            p.restore();
            if (isSel) DrawSelection(p, RoundPath(r, c.u(12)), c.u(3), t);
        }
        if (m)
        {
            // the rarity outline + its letter
            if (m->rarity > 0)
            {
                const QColor tc = AffixScreens::TierColor(m->rarity);
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(tc, c.u(2.5)));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), c.u(10), c.u(10));
                const QRectF tag(r.left() + c.u(3), r.top() + c.u(3), c.u(16), c.u(16));
                QPainterPath tp;
                tp.addRoundedRect(tag, c.u(5), c.u(5));
                p.fillPath(tp, tc);
                p.restore();
                Font(p, c, 11);
                Text(p, tag, Qt::AlignCenter, QString(QChar(TierLetter[m->rarity])), QColor(16, 18, 24));
            }
            const qreal isz = row ? std::min(r.height() - c.u(4), c.u(48)) : std::min(r.width(), r.height()) * 0.86;
            const QRectF ib = row ? QRectF(r.left() + c.u(4), r.center().y() - isz / 2, isz, isz)
                                  : QRectF(r.center().x() - isz / 2, r.center().y() - isz / 2, isz, isz);
            if (!isHeld || pressOn == false)
            {
                p.save();
                if (isHeld) p.setOpacity(p.opacity() * 0.3);
                DrawMonIcon(p, ib, *m);
                p.restore();
            }
            if (m->item)
            {
                // the held item: a small diamond
                const qreal d = c.u(6);
                const QPointF cpt(r.right() - c.u(9), r.bottom() - c.u(9));
                QPainterPath dp;
                dp.moveTo(cpt.x(), cpt.y() - d);
                dp.lineTo(cpt.x() + d, cpt.y());
                dp.lineTo(cpt.x(), cpt.y() + d);
                dp.lineTo(cpt.x() - d, cpt.y());
                dp.closeSubpath();
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                p.fillPath(dp, Duo::Amber);
                p.setPen(QPen(QColor(30, 24, 10), c.u(1)));
                p.drawPath(dp);
                p.restore();
            }
            if (row)
            {
                const QRectF tr(ib.right() + c.u(6), r.top() + c.u(4), r.right() - ib.right() - c.u(12), r.height() - c.u(8));
                Font(p, c, c.phone ? 15 : 14);
                Text(p, QRectF(tr.left(), tr.top(), tr.width(), tr.height() / 2), Qt::AlignLeft | Qt::AlignVCenter, monName(*m), t.text);
                Font(p, c, 11);
                QString line = m->egg ? QString() : QString("Lv. %1").arg(m->level);
                if (m->maxHp > 0 && !m->egg) line += QString("   %1/%2").arg(m->hp).arg(m->maxHp);
                Text(p, QRectF(tr.left(), tr.center().y(), tr.width(), tr.height() / 2), Qt::AlignLeft | Qt::AlignVCenter, line,
                     m->hp == 0 ? Danger : t.textDim);
            }
        }
        else if (row)
        {
            Font(p, c, 12);
            Text(p, r, Qt::AlignCenter, "—", t.textDim);
        }
        p.restore();
        if (padShown && focus == hit) Focus(p, c, r, c.u(12), t);
    }

    bool actionEnabled(int a) const
    {
        const Mon* m = monAt(selected);
        if (a == ActGame) return true;
        if (a == ActMove) return m != nullptr || held >= 0;
        if (!m) return false;
        if (a == ActRelease) return !m->egg;
        if (a == ActItem) return !m->egg;
        return true;
    }

    // the right-hand column's head: the picked Pokemon at a glance
    void paintDetailsShort(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Mon* m)
    {
        const qreal pad = c.u(14);
        const QRectF in = r.adjusted(pad, pad, -pad, -pad);
        if (m) { PaintMonShort(p, c, t, in, *m); return; }
        Font(p, c, 14);
        Text(p, in, Qt::AlignCenter | Qt::TextWordWrap, held >= 0 ? "Pick a space to put it in." : "Nothing picked.", t.textDim);
    }

    // ---- doing things ------------------------------------------------------------------------------
    void tapPlace(MenuHost& host, int place)
    {
        message.clear();
        if (held >= 0)
        {
            if (place == held) { held = -1; host.redraw(); return; }
            moveTo(held, place);
            held = -1;
            host.redraw();
            return;
        }
        const Mon* m = monAt(place);
        if (place == selected && m) held = place;   // the second tap: pick it up
        else selected = place;
        host.redraw();
    }
    void moveTo(int from, int to)
    {
        const Mon* m = monAt(from);
        if (!m || from == to) return;
        const Mon* other = monAt(to);
        const QString dest = grid().destination(from, to);
        doneLine = other ? QString("%1 and %2 swapped places.").arg(monName(*m)).arg(monName(*other))
                 : !dest.isEmpty() ? QString("%1 went to %2.").arg(monName(*m)).arg(dest)
                                   : QString("Moved %1.").arg(monName(*m));
        if (!grid().move(steps, from, to, doneLine, message)) { doneLine.clear(); return; }
        // the one moved stays picked where it lands (into an empty party row: the party's end)
        selected = isParty(to) && !other ? int(PlaceParty) + std::min(isParty(from) ? game.leftCount - 1 : game.leftCount, 5) : to;
    }
    void action(MenuHost& host, int a)
    {
        if (!actionEnabled(a)) return;
        const Mon* m = monAt(selected);
        message.clear();
        if (a == ActMove) { held = held >= 0 ? -1 : selected; }
        else if (a == ActItem) { windows.open(item, 1); item.open(); }
        else if (a == ActMark && m) { windows.open(marks, 1); marks.open(m->marks); }
        else if (a == ActRelease) windows.open(release, 1);
        else if (a == ActDetails) windows.open(details, 1);
        else if (a == ActGame) steps.send(CmdPcGame);
        host.redraw();
    }
    // the grid's page n (wrapping): L / R, the wheel, the arrows, a jump
    void goTo(MenuHost& host, int n)
    {
        grid().goTo(steps, n);
        host.redraw();
    }
    // the pill / Options / START: the grid's own window (the box options, or Sort); `jump` = the
    // box options open on Jump (the pill)
    void openOptions(bool jump)
    {
        if (grid().options() == PcGrid::Options::Sort) { windows.open(sort, sort.open()); return; }
        const int f = options.open(jump);
        windows.open(options, f);
    }
    // The island (the Pocket Key) or the list over it: the island shown, it taking the input (no
    // window over it), and the one way to go to each
    bool onIsland() const { return storeGrid.islandOpen() && !listShown; }
    bool islandInput() const { return onIsland() && !windows.any(); }
    void showList()
    {
        listShown = true;
        island.stop();   // (built again when it shows again)
    }
    void showIsland()
    {
        windows.closeAll();
        held = -1;       // (a Pokemon held on the list is let go: the island has no hand)
        listShown = false;
    }
    // what the island's input asked (PcIsland::Asked)
    void islandAsked(MenuHost& host, PcIsland::Asked a)
    {
        if (a == PcIsland::Asked::List) showList();
        else if (a == PcIsland::Asked::Close) close(host);
        host.redraw();
    }
    // The page's Close / B / Escape: from the list back to the island, else the PC closes
    void back(MenuHost& host)
    {
        if (storeGrid.islandOpen() && listShown) { showIsland(); host.redraw(); return; }
        close(host);
    }
    // Close: never while the hand holds the only copy of a Pokemon, and only once every step has
    // ended (a give-back may still be queued: the next opening clears the hand; review R1)
    void close(MenuHost& host)
    {
        windows.closeAll();
        held = -1;
        if (steps.handHeld()) { message = "A Pokemon is held in the PC: it can't close now. Please report this."; host.redraw(); return; }
        if (steps.pending()) closeWanted = true;
        else if (offAt < 0) offAt = clock.elapsed();
        host.redraw();
    }

    // ---- input -------------------------------------------------------------------------------------
    int hitAt(QPointF pt) const
    {
        for (auto it = hits.rbegin(); it != hits.rend(); ++it)
            if (it->second.contains(pt)) return it->first;
        return -1;
    }
    void press(MenuHost& host, QPointF at) override
    {
        if (const ShownList l = windows.list(); l.scroll && l.scroll->press(at, l.rect)) host.redraw();
        pressOn = true;
        dragAt = at;
        pressMs = clock.elapsed();
        dragging = false;
        if (islandInput()) island.press(at);
        (void)host;
    }
    void drag(MenuHost& host, QPointF from, QPointF to) override
    {
        const QPointF last = dragAt;
        dragAt = to;
        if (islandInput())
        {
            if (offAt < 0 && island.drag(from, to, lastCanvas.u(14))) host.redraw();
            return;
        }
        if (const ShownList l = windows.list(); l.scroll && l.scroll->drag(to)) { host.redraw(); return; }
        if (!dragging && QLineF(from, to).length() > lastCanvas.u(14) && !windows.any() && offAt < 0)
        {
            const int place = placeOfHit(hitAt(from));
            if (place >= 0 && monAt(place)) { dragging = true; held = place; selected = place; }
        }
        if (dragging) host.redraw();
    }
    void lift(MenuHost& host, QPointF from, QPointF to) override
    {
        pressOn = false;
        if (const ShownList l = windows.list(); l.scroll && l.scroll->lift(to)) { host.redraw(); return; }   // (a scroll of a list: no tap)
        padShown = false;
        if (offAt >= 0 || (onAt >= 0 && clock.elapsed() - onAt < OnMs)) { dragging = false; return; }
        const int a = hitAt(from), b = hitAt(to);
        lastTap = QString("hit %1/%2 overlay %3 held %4 dragging %5 hits %6").arg(a).arg(b).arg(overlayNumber()).arg(held).arg(dragging).arg(hits.size());
        if (islandInput())
        {
            // (the frame's Close is the page's; a drag that ends on it is no tap)
            islandAsked(host, b == HitClose && !island.dragging() ? PcIsland::Asked::Close : island.lift(b >= HitIsland ? b - HitIsland : -1, to));
            return;
        }
        if (dragging)
        {
            dragging = false;
            const int target = placeOfHit(b);
            if (target >= 0 && target != held) moveTo(held, target);
            held = -1;
            host.redraw();
            return;
        }
        if (a < 0 || a != b)
        {
            if (windows.any() && a < 0 && b < 0) { windows.tapOutside(to); host.redraw(); }
            return;
        }
        if (windows.any()) { if (IsWindowHit(a)) { windows.tap(a - HitOv); host.redraw(); } return; }
        const int place = placeOfHit(a);
        if (place >= 0)
        {
            if (clock.elapsed() - pressMs >= HoldMs && monAt(place) && held < 0) { selected = place; windows.open(details, 1); host.redraw(); return; }
            tapPlace(host, place);
            return;
        }
        if (a >= HitAction && a < HitAction + ActCount) { action(host, a - HitAction); return; }
        if (a == HitPrev) goTo(host, grid().page() - 1);
        else if (a == HitNext) goTo(host, grid().page() + 1);
        else if (a == HitName) openOptions(true);
        else if (a == HitSearch) openSearch();
        else if (a == HitOptions) openOptions(false);
        else if (a == HitClose) back(host);
        host.redraw();
    }
    void wheel(MenuHost& host, int notches) override
    {
        if (!windows.wheel(notches) && !windows.any())
        {
            if (onIsland()) island.wheel(notches);
            else goTo(host, grid().page() + (notches > 0 ? 1 : -1));
        }
        host.redraw();
    }
    bool key(MenuHost& host, int qtKey, const QString& text) override
    {
        if (windows.key(qtKey, text)) { host.redraw(); return true; }
        if (windows.any() || qtKey != Qt::Key_Escape) return false;
        if (held >= 0) held = -1;
        else if (islandInput()) { islandAsked(host, island.back()); return true; }
        else back(host);
        host.redraw();
        return true;
    }

    // the controller: the focus walks the rects on screen (MenuGadgets::Navigate)
    void pad(MenuHost& host, const MenuPad& pd) override
    {
        if (!pd.any() || offAt >= 0) return;
        if (onAt >= 0 && clock.elapsed() - onAt < OnMs) return;
        if (windows.pad(pd, padShown)) { host.redraw(); return; }
        if (islandInput()) { islandAsked(host, island.pad(pd)); return; }
        if (pd.l || pd.r) { goTo(host, grid().page() + (pd.r ? 1 : -1)); return; }
        if (pd.y) { openSearch(); host.redraw(); return; }
        if (pd.start) { openOptions(false); host.redraw(); return; }
        if (pd.x) { if (monAt(selected)) windows.open(details, 1); host.redraw(); return; }
        if (pd.select) { steps.send(CmdPcGame); return; }
        if (pd.b)
        {
            if (held >= 0) held = -1;
            else back(host);
            host.redraw();
            return;
        }
        if (pd.dx || pd.dy)
        {
            if (!padShown) padShown = true;
            else
            {
                std::vector<QRectF> rects;
                std::vector<int> ids;
                for (const auto& [id, r] : hits) if (id < HitOv) { ids.push_back(id); rects.push_back(r); }
                int at = int(std::find(ids.begin(), ids.end(), focus) - ids.begin());
                if (!ids.empty()) focus = ids[Navigate(rects, at < int(ids.size()) ? at : 0, pd.dx, pd.dy)];
                const int place = placeOfHit(focus);
                if (place >= 0 && held < 0) selected = place;
            }
            host.redraw();
            return;
        }
        if (pd.a)
        {
            padShown = true;
            const int place = placeOfHit(focus);
            if (place >= 0)
            {
                if (held >= 0) { if (place != held) moveTo(held, place); held = -1; }
                else if (monAt(place)) { selected = place; held = place; }
                else selected = place;
            }
            else if (focus >= HitAction && focus < HitAction + ActCount) action(host, focus - HitAction);
            else if (focus == HitPrev) goTo(host, grid().page() - 1);
            else if (focus == HitNext) goTo(host, grid().page() + 1);
            else if (focus == HitSearch) openSearch();
            else if (focus == HitOptions || focus == HitName) openOptions(false);
            else if (focus == HitClose) back(host);
            host.redraw();
        }
    }

    void refused(int why) override
    {
        doneLine.clear();
        if (steps.refused(why))
        {
            // a give-back refused: the hand holds the only copy (MenuPCSteps.h)
            message = "A Pokemon is held in the PC: please don't close it, and report this.";
            redrawWanted = true;
            return;
        }
        const Mon* m = monAt(selected);
        switch (why)
        {
        case WhyPcPartyFull: message = "Your party's full!"; break;
        case WhyPcLastMon: message = "That's your last Pokemon that can fight!"; break;
        case WhyPcBagFull: message = "The Bag is full."; break;
        case WhyPcMail: message = "Please remove the Mail first (the game's own PC can)."; break;
        case WhyPcEgg: message = m && m->egg ? "That can't be done with an Egg." : "Eggs can't go in the Battle Box."; break;
        case WhyPcKyurem: message = "You can't release the fused Kyurem."; break;
        case WhyPcLocked: message = "Your Battle Box is locked. You cannot move your Pokemon."; break;
        case WhyPcHolding: swapItem.open(lastGiven); windows.open(swapItem, 2); message.clear(); break;
        case WhyPcNoItem: message = "That item can't be held here."; break;
        case WhyPcName: message = "That name can't be used."; break;
        default: message = QString("The game didn't take that (reason %1).").arg(why); break;
        }
        redrawWanted = true;
    }

    // ---- the control port --------------------------------------------------------------------------
    QJsonObject state() const override
    {
        const int curBox = boxGrid.box();
        QJsonObject o{{"mode", game.mode}, {"box", curBox}, {"boxes", game.boxCount}, {"locked", game.locked}, {"selected", selected}, {"held", held},
                      {"overlay", overlayNumber()}, {"message", message}, {"focus", focus}, {"ov_focus", windows.focus()}, {"scroller", item.scrolled().json()}, {"queue", steps.queued()},
                      {"search", QJsonObject{{"text", filters.text}, {"tier", filters.tier}, {"type", filters.type}}}, {"party_count", game.leftCount},
                      {"crt", offAt >= 0 ? "off" : (onAt >= 0 && clock.elapsed() - onAt < OnMs) ? "on" : "none"}, {"serial", int(serial)}, {"last_tap", lastTap}};
        auto monJson = [&](const Mon& m) {
            QJsonArray pre, suf;
            for (int a : m.prefixes) pre.append(a);
            for (int a : m.suffixes) suf.append(a);
            return QJsonObject{{"species", m.species}, {"name", monName(m)}, {"level", m.level}, {"item", m.item}, {"egg", m.egg},
                               {"rarity", m.rarity}, {"marks", m.marks}, {"pid", double(m.pid)}, {"hp", m.hp}, {"prefixes", pre}, {"suffixes", suf}};
        };
        QJsonArray party, cells, names_, counts;
        for (int i = 0; i < 6; i++) party.append(game.left[i].valid ? QJsonValue(monJson(game.left[i])) : QJsonValue());
        for (int s = 0; s < Slots; s++) cells.append(game.boxes[curBox][s].valid ? QJsonValue(monJson(game.boxes[curBox][s])) : QJsonValue());
        for (int b = 0; b < game.boxCount; b++) { names_.append(game.names[b]); counts.append(game.monsIn(b)); }
        o["party"] = party;
        o["cells"] = cells;
        o["names"] = names_;
        o["counts"] = counts;
        o["wallpaper"] = game.walls[curBox];
        QJsonArray matchCounts;
        for (int b = 0; b < game.boxCount; b++) matchCounts.append(matchesIn(b));
        o["matches"] = matchCounts;
        QJsonObject rects;
        for (const auto& [id, r] : hits) rects[QString::number(id)] = RectJson(r);
        o["rects"] = rects;
        QJsonArray bagJ;
        for (const auto& [it, n] : bagItems) bagJ.append(QJsonArray{it, n});
        o["bag"] = bagJ;
        // Store mode for tests (StoreGrid::state) and the step in flight
        if (storeGrid.serving())
        {
            QJsonObject st = storeGrid.state(monJson);
            st["in_flight"] = steps.busy();
            st["hand_held"] = steps.handHeld();
            QJsonArray found;
            for (int key : results.rows()) found.append(key);
            st["results"] = found;   // (the results page's rows: every member when no filter is set)
            st["results_scroller"] = results.scrolled().json();
            o["store"] = st;
        }
        else o["store"] = QJsonValue();
        // the island (the Pocket Key): "island" while it shows, "list" for the store's page over it
        o["view"] = onIsland() ? "island" : storeGrid.islandOpen() ? "list" : "page";
        o["island"] = island.shown() ? QJsonValue(island.state()) : QJsonValue();
        return o;
    }
    // menu_act: {"act": "tap", "id": hit id} (as a tap, through the same code), {"act": "move", "from", "to"},
    // {"act": "release" | "take", "place"}, {"act": "give", "place", "item", "swap"}, {"act": "mark", "place", "marks"},
    // {"act": "rename", "box", "name"}, {"act": "wallpaper", "box", "wallpaper"}, {"act": "box", "to"},
    // {"act": "search", "text", "tier", "type"}, {"act": "close" | "back" | "game"};
    // Store mode (places are keys: MenuPCStore.h; state's "store"): {"act": "page", "to"},
    // {"act": "order", "order": "arrival" | "dex" | "level" | "type" | "name"}, {"act": "results"}
    // (Search's results page), {"act": "result", "key", "do"}, {"act": "move_to", "place"}
    QString act(MenuHost& host, const QJsonObject& a) override
    {
        const QString w = a["act"].toString();
        auto place = [&](const char* k) { return u32(a[k].toInt()); };
        // taps go where the page is drawn now: a window that isn't shown (a headless test window)
        // paints only for pictures, so the places kept could be an older page's (an overlay since
        // closed). Paint once off screen at the window's size first, keeping the places.
        if ((w == "tap" || w == "hold" || w == "drag") && !keptSize.isEmpty())
        {
            QImage img(keptSize, QImage::Format_ARGB32_Premultiplied);
            QPainter p(&img);
            paint(p, lastCanvas, host, true);
        }
        if (w == "tap")
        {
            const int id = a["id"].toInt();
            QRectF r;
            for (const auto& [hid, hr] : hits) if (hid == id) r = hr;
            if (r.isEmpty()) return "no such tap target on screen";
            press(host, r.center());
            lift(host, r.center(), r.center());
            return {};
        }
        if (w == "hold")
        {
            const int id = a["id"].toInt();
            QRectF r;
            for (const auto& [hid, hr] : hits) if (hid == id) r = hr;
            if (r.isEmpty()) return "no such target";
            press(host, r.center());
            pressMs -= HoldMs + 10;
            lift(host, r.center(), r.center());
            return {};
        }
        if (w == "drag")
        {
            QRectF r1, r2;
            for (const auto& [hid, hr] : hits) { if (hid == a["from"].toInt()) r1 = hr; if (hid == a["to"].toInt()) r2 = hr; }
            if (r1.isEmpty() || r2.isEmpty()) return "no such targets";
            press(host, r1.center());
            drag(host, r1.center(), r2.center());
            lift(host, r1.center(), r2.center());
            return {};
        }
        // (keys, MenuPCStore.h: a move goes the way a drag's would)
        if (w == "move") { moveTo(a["from"].toInt(), a["to"].toInt()); return {}; }
        // (these pick the place first, as a tap would: a refusal's question (the swap) is about it)
        if (w == "release") { selected = int(place("place")); held = -1; sendOn(CmdPcRelease, selected); return {}; }
        if (w == "take") { selected = int(place("place")); sendOn(CmdPcTake, selected); return {}; }
        if (w == "give")
        {
            selected = int(place("place"));
            lastGiven = a["item"].toInt();
            sendOn(CmdPcGive, selected, u32(lastGiven), a["swap"].toBool() ? 1 : 0);
            return {};
        }
        if (w == "mark") { sendOn(CmdPcMark, int(place("place")), u32(a["marks"].toInt())); return {}; }
        if (w == "page" || w == "box") { goTo(host, a["to"].toInt()); return {}; }
        if (w == "order")
        {
            const PcStore::Order o = PcStore::orderNamed(a["order"].toString());
            if (!storeGrid.serving() || PcStore::OrderKeys[int(o)] != a["order"].toString()) return "no Store, or no such order";
            storeGrid.setOrder(steps, o);
            return {};
        }
        if (w == "results") { if (!storeGrid.serving()) return "no Store"; openSearch(); host.redraw(); return {}; }
        if (w == "result")
        {
            // a results row's action as its button would ({"key", "do": "party" | "move" | "release"
            // | "details"}); "move" then {"act": "move_to", "place"}
            using R = ResultsWindow;
            const std::vector<int>& rowsNow = results.rows();
            const int key = a["key"].toInt(-1);
            if (windows.top() != &results || std::find(rowsNow.begin(), rowsNow.end(), key) == rowsNow.end()) return "the results page isn't up, or no such row";
            const QString d = a["do"].toString();
            const R::Row button = d == "party" ? R::RowParty : d == "move" ? R::RowMove : d == "release" ? R::RowRelease : d == "details" ? R::RowTap : R::RowStride;
            if (button == R::RowStride) return "do: party, move, release or details";
            if (button == R::RowRelease && monAt(key)->egg) return "an Egg can't be released";
            // (the focus on that row's button, as the pad's A on it: what a window closing gives back)
            const int row = int(std::find(rowsNow.begin(), rowsNow.end(), key) - rowsNow.begin());
            windows.setFocus(R::idOf(row, button));
            results.act(key, button);
            host.redraw();
            return {};
        }
        if (w == "move_to")
        {
            const int place = a["place"].toInt(-1);
            if (windows.top() != &moveToWin) return "no Move window";
            if (!moveToWin.canTake(selected, place))
                return "that Place can't take it (its own Place, a full one, or none)";
            moveToWin.hit(MoveToWindow::PlaceIds + place);
            host.redraw();
            return {};
        }
        if (w == "rename") { boxGrid.setBox(a["box"].toInt(boxGrid.box())); options.rename(a["name"].toString()); return {}; }
        if (w == "wallpaper") { steps.send(CmdPcWallpaper, u32(a["box"].toInt(boxGrid.box())), u32(a["wallpaper"].toInt())); return {}; }
        if (w == "search") { filters.text = a["text"].toString(); filters.tier = a["tier"].toInt(-1); filters.type = a["type"].toInt(-1); host.redraw(); return {}; }
        if (w == "overlay")
        {
            const int which = a["which"].toInt();
            if (PcWindow* win = numbered(which)) windows.open(*win, 1);
            else windows.closeAll();
            if (a.contains("tab")) options.setTab(a["tab"].toInt());
            host.redraw();
            return {};
        }
        if (w == "close") { close(host); return {}; }
        // the island's camera as a drag / the wheel would ({"pan": [dx, dy]} page pixels, {"zoom":
        // notches}), and List / back ({"view": "list" | "island"})
        if (w == "island")
        {
            if (!storeGrid.islandOpen()) return "no island (the Pocket Key)";
            if (a.contains("view")) { if (a["view"].toString() == "list") showList(); else showIsland(); host.redraw(); return {}; }
            if (!onIsland()) return "the island isn't shown";
            const QJsonArray pan = a["pan"].toArray();
            if (pan.size() == 2) island.pan(QPointF(pan[0].toDouble(), pan[1].toDouble()));
            if (a.contains("zoom")) island.wheel(a["zoom"].toInt());
            host.redraw();
            return {};
        }
        if (w == "back") { steps.send(CmdPcBack); return {}; }
        if (w == "game") { steps.send(CmdPcGame); return {}; }
        return "unknown act (tap, hold, drag, move, release, take, give, mark, rename, wallpaper, box, page, order, results, result, move_to, search, overlay, close, back, game, island)";
    }

private:
    PcGame game;                    // what was read from the game (MenuPCGame.h)
    GameBoxGrid boxGrid{game};      // the middle: the game's boxes, or
    StoreGrid storeGrid{game};      // the store's pages while it serves (MenuPCGrid.h)
    PcSteps steps;                  // every answer to the game, and the store steps (MenuPCSteps.h)
    std::vector<std::pair<int, int>> bagItems;
    u32 bag = 0, playerInfo = 0, serial = 0xFFFFFFFF, lastChanges = 0;
    QString playerName, message, doneLine;
    bool dirty = true, redrawWanted = false;
    int refresh = 0;
    int selected = -1, held = -1, focus = HitCell;
    int lastGiven = 0;              // the item last given (the swap question's, WhyPcHolding)
    PcFilters filters;              // Search's (MenuPCFilters.h)
    // the windows (MenuPCWindows.h, MenuPCResults.h; their numbers: numbered()) and the one open
    DetailsWindow details{*this};
    ReleaseWindow release{*this};
    ItemWindow item{*this, bagItems};
    MarksWindow marks{*this};
    OptionsWindow options{*this, game, boxGrid, filters};
    SearchWindow search{*this, filters};
    SwapItemWindow swapItem{*this};
    SortWindow sort{*this, storeGrid};
    ResultsWindow results{*this, storeGrid, filters};
    MoveToWindow moveToWin{*this, storeGrid};
    const std::pair<Overlay, PcWindow*> windowNumbers[OvMoveTo] = {
        {OvDetails, &details}, {OvRelease, &release}, {OvItem, &item},   {OvMarks, &marks},     {OvOptions, &options},
        {OvSearch, &search},   {OvSwap, &swapItem},   {OvSort, &sort},   {OvResults, &results}, {OvMoveTo, &moveToWin}};
    WindowStack windows;
    PcIsland island{*this};         // the island view (MenuPCIsland.h)
    bool listShown = false;         // with the island open: the store's page shown over it (List)
    bool padShown = false, pressOn = false, dragging = false, leaving = false;
    bool closeWanted = false;       // Close pressed while a step ran: the switch-off waits for it
    QPointF dragAt;
    qint64 pressMs = 0, onAt = -1, offAt = -1;
    QString lastTap;       // (tests: what the last lift met)
    QSize keptSize;        // the window's size (logical) at the last painting that kept its places (act's repaint)
    QElapsedTimer clock;
    std::vector<std::pair<int, QRectF>> hits;
    Canvas lastCanvas;
    Layout kept;
};
}  // namespace

DUO_MENU_SCREEN(ScreenPC, "pc", MenuPC);
