/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): the Bag and Pokemon panels (from the right edge).
    Members of BattlePanel (BattlePanel.h).
*/

#include <algorithm>
#include <cmath>

#include <QFont>
#include <QLinearGradient>
#include <QPainterPath>

#include "BattlePanel.h"
#include "EmuInstance.h"
#include "GameData.h"
#include "MenuIcons.h"
#include "NDS.h"
#include "PanelStyle.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "BattlePanelParts.h"
#include "BattlePanelDraw.h"
#include "BattleDraw.h"

using namespace BattleDraw;

// --- the Bag and Pokemon panels (the user's BagCats / BagItems / PartyPanel / PartyPicked) ------
//
// On the wide battle screen Bag and Pokemon open a dark panel that slides in from the right (220
// ms) over the battle; the battle dims behind it, our HP boxes stay on top. The player's colour
// (Nate Duo Blue, Rosa Duo Pink: the save's player block +0x21) is the outline, the title, the top
// line, the picked tile / item / Pokemon and the main button. The panels read our party (the game's
// party order) and the battle's bag (BtlSetup +0x78, on the engine) and then DRIVE THE GAME'S OWN
// SCREENS underneath with taps, never shown (`drive`, docs/BATTLE_ENGINE.md "Bag and Pokemon
// panels"): Bag -> the pocket, the page (6 items a page, the bag's order), the item, USE (110, 172),
// a party plate for an item that goes on a Pokemon; Pokemon -> the plate, SHIFT (128, 100). So the
// game's rules stay (an item it refuses, a Pokemon that can't come in) and the engine gets the
// choice the usual way. Summary and the PP items (Ether, Max Ether, Leppa Berry: a move to pick)
// hand over to the game's own screen (the window shows the touch screen, as before).
//
// Battle bag screen (found 2026-12-01 in a test window): pockets HP/PP (63, 41), Poke Balls
// (190, 41), Status (63, 112), Battle Items (190, 112); a pocket lists the bag's items with that
// pocket bit in the bag's order, 6 a page at (65 | 190, 35 | 85 | 135), next page (60, 172).
// Party screen: plates (66 + 126 (k % 2), 26 + 48 (k / 2)) in party order; a plate's detail page:
// SHIFT (128, 100), SUMMARY (51, 172), CHECK MOVES (154, 172).

namespace
{
const int SideBagPocket[4][2] = {{190, 41}, {63, 41}, {63, 112}, {190, 112}};   // Poke Balls, HP / PP, Status, Battle Items
const int SideBagCell[6][2] = {{65, 35}, {190, 35}, {65, 85}, {190, 85}, {65, 135}, {190, 135}};
bool PpItem(int item) { return item == 38 || item == 39 || item == 154; }   // Ether, Max Ether, Leppa Berry: a move to pick
constexpr int SideItemIds = 60;      // SideItem + a category's place (the ids up to SideUse)
bool IsSideItem(int id) { return id >= SideItem && id < SideItem + SideItemIds; }
}

void BattlePanel::sideOpen(Side which) { sideStart(which, nullptr, false); }

void BattlePanel::sideCameUp(Side which, BattleSide* from)
{
    host.messageTaps().cameUp();
    sideStart(which, from, true);
}

void BattlePanel::sideStart(Side which, BattleSide* from, bool byItself)
{
    sideByItself = byItself;
    sidePanel = which;
    sideFrom = from;
    sideCat = -1;
    sidePage = 0;
    sideItem = -1;
    sideMon = -1;
    sideUseItem = 0;
    sideCursor = 0;
    sidePadUsed = lastInputPad;   // (opened with the controller: its highlight shows at once; a tap: not until a press)
    sideOpenMs = host.clock().nowMs();
    sideSliding = true;
    if (which == Side::Bag) sideReopenLast();
    host.redraw();
}

// The Bag opens where the last item used was (Playwright 2026-12-20: "reopen the Bag -> on the
// Potion again"): its category and page, it picked, the highlight on it. Gone from the bag (the
// last one used): the categories, as always.
void BattlePanel::sideReopenLast()
{
    if (sideLastCat < 0 || !sideLastItem) return;
    for (int i = 0; i < state.bagCount[sideLastCat]; i++)
        if (state.bag[sideLastCat][i].item == sideLastItem)
        {
            sideCat = sideLastCat;
            sidePage = i / SidePageItems;
            sideItem = i;
            sideCursorOn(SideItem + i);
            return;
        }
}

// The controller's highlight on the part `id` (sideCursor is its place among the parts now).
void BattlePanel::sideCursorOn(int id)
{
    const auto hits = sidePadHits();
    for (int k = 0; k < int(hits.size()); k++)
        if (hits[k].second == id) { sideCursor = k; return; }
}

// A Pokemon picked: the highlight goes on to Switch in, so A sends it in (it can't come in: the
// highlight stays on it, to walk on from).
void BattlePanel::sidePickMon(int k)
{
    sideMon = k;
    sideCursorOn(SideMon + k);
    sideCursorOn(SideSwitch);   // (not among the parts when it can't come in)
}

void BattlePanel::sideUnpickMon()
{
    const int was = sideMon;
    sideMon = -1;
    sideCursorOn(SideMon + was);
}

// The parts the controller walks (the panel's tap areas that do something), in reading order
std::vector<std::pair<QRectF, int>> BattlePanel::sidePadHits() const
{
    std::vector<std::pair<QRectF, int>> hits;
    for (const auto& h : sideHits()) if (h.second >= 0) hits.push_back(h);
    return hits;
}

// The Bag's picked item is there to be used (its category open, still in the bag)
bool BattlePanel::sideUseReady() const
{
    return sidePanel == Side::Bag && sideCat >= 0 && sideItem >= 0 && sideItem < state.bagCount[sideCat];
}

// The controller's highlight picks the item it is on (Playwright 2026-12-20: "hover selects"):
// its description shows, and A goes to Use rather than using it.
void BattlePanel::sidePickHovered()
{
    if (sidePanel != Side::Bag || sideCat < 0) return;
    const int id = sideCursorId();
    if (IsSideItem(id)) sideItem = id - SideItem;
}

int BattlePanel::sideCursorId() const
{
    const auto hits = sidePadHits();
    return sideCursor >= 0 && sideCursor < int(hits.size()) ? hits[sideCursor].second : -1;
}

// A tap (or A on the controller's highlight) on a panel's part.
void BattlePanel::sideAction(int id)
{
    const Side game = sidePanel;
    auto openGame = [&](int action) {   // the game's own Bag (1) / party screen (2), hidden
        queueWait(HandlerMain, SubMainReady);
        queueTap(TapAction[action]);
        drive.clear();
        drive.push_back({2, 0, 0, 240});
        driveHidden = true;
    };
    auto tap = [&](int x, int y, int after) { drive.push_back({0, x, y, after}); };
    if (game == Side::Outside)   // an outside panel's parts; a tap outside it does nothing (it must be answered)
    {
        if (id != SideOutside) sideFrom->sideAction(id);
        host.redraw();
        return;
    }
    if (id == SideUse && sideUseReady())
    {   // (the Bag opens on it next time: sideReopenLast)
        sideLastCat = sideCat;
        sideLastItem = state.bag[sideCat][sideItem].item;
    }
    if (state.direct && directSide(id)) { host.redraw(); return; }   // direct battle controls: the game's own setters
    if (id == SideOutside || id == SideClose) { sidePanel = Side::None; sideUseItem = 0; host.redraw(); return; }
    // (each step puts the controller's highlight on what comes next: sideCursorOn; Playwright
    // 2026-12-20, not back on the first part)
    if (game == Side::Bag && sideCat < 0 && id >= SideCat && id < SideCat + 4)
    {
        sideCat = id - SideCat; sidePage = 0; sideItem = -1;
        sideCursorOn(SideItem);   // its first item
    }
    else if (game == Side::Bag && (id == SidePrev || id == SideNext))
    {
        const int pages = std::max(1, (state.bagCount[std::max(0, sideCat)] + SidePageItems - 1) / SidePageItems);
        const int dir = id == SideNext ? 1 : -1;
        if (sidePage + dir >= 0 && sidePage + dir < pages) sidePage += dir;   // a page of this category, then the next category
        else { sideCat = (sideCat + dir + 4) % 4; sidePage = dir > 0 ? 0 : std::max(0, (state.bagCount[sideCat] + SidePageItems - 1) / SidePageItems - 1); }
        sideItem = -1;
        sideCursorOn(id);   // (stays on the arrow)
    }
    else if (game == Side::Bag && id == SideBack)
    {
        const int left = sideCat;
        sideCat = -1; sideItem = -1;
        sideCursorOn(SideCat + left);   // the tiles, on the one it left
    }
    else if (game == Side::Bag && IsSideItem(id)) { sideItem = id - SideItem; sideCursorOn(SideUse); }   // picked: on Use, nothing used yet
    else if (id == SideUse && sideUseReady())
    {
        const int item = state.bag[sideCat][sideItem].item;
        const bool onMon = sideCat == 1 || sideCat == 2;   // HP / PP and Status items go on a Pokemon
        if (onMon && !sideUseItem) { sideUseItem = item; sidePanel = Side::Mon; sideMon = -1; sideCursor = 0; host.redraw(); return; }
        openGame(1);
        tap(SideBagPocket[sideCat][0], SideBagPocket[sideCat][1], 70);
        for (int pg = 0; pg < sideItem / 6; pg++) tap(60, 172, 40);
        tap(SideBagCell[sideItem % 6][0], SideBagCell[sideItem % 6][1], 70);
        tap(110, 172, 60);   // USE
        drive.push_back({4});
        sidePanel = Side::None;
    }
    else if (game == Side::Mon && id >= SideMon && id < SideMon + 6)
    {
        const int k = id - SideMon;
        if (sideUseItem)   // an item from the Bag panel: on this Pokemon
        {
            const int item = sideUseItem;
            int cat = -1, idx = -1;
            for (int c = 1; c <= 2 && idx < 0; c++)
                for (int i = 0; i < state.bagCount[c]; i++) if (state.bag[c][i].item == item) { cat = c; idx = i; break; }
            if (idx < 0) { sidePanel = Side::None; sideUseItem = 0; host.redraw(); return; }
            openGame(1);
            tap(SideBagPocket[cat][0], SideBagPocket[cat][1], 70);
            for (int pg = 0; pg < idx / 6; pg++) tap(60, 172, 40);
            tap(SideBagCell[idx % 6][0], SideBagCell[idx % 6][1], 70);
            tap(110, 172, 100);   // USE: the game's party screen asks which Pokemon
            tap(66 + 126 * (k % 2), 26 + 48 * (k / 2), 60);
            drive.push_back({PpItem(item) ? 3 : 4});   // (an Ether: the game's move list, on the touch screen)
            sidePanel = Side::None;
            sideUseItem = 0;
        }
        else if (sideMon == k) sideUnpickMon();
        else sidePickMon(k);
    }
    else if (game == Side::Mon && id == SideBack)
    {
        if (sideUseItem) { sideUseItem = 0; sidePanel = Side::Bag; sideCursorOn(SideItem + sideItem); }   // back to the Bag, on the item
        else if (sideMon >= 0) sideUnpickMon();
        else sidePanel = Side::None;
    }
    else if (game == Side::Mon && (id == SideSwitch || id == SideSummary) && sideMon >= 0)
    {
        const int k = sideMon;
        openGame(2);
        tap(66 + 126 * (k % 2), 26 + 48 * (k / 2), 70);
        if (id == SideSwitch) { tap(128, 100, 60); drive.push_back({4}); }
        else { tap(51, 172, 30); drive.push_back({3}); }   // Summary: the game's own screen
        sidePanel = Side::None;
    }
    host.redraw();
}

// The drive (emulator thread): the taps on the game's hidden Bag / party screen, one at a time.
void BattlePanel::runDrive(EmuInstance* inst, NDS* nds, const State& s)
{
    if (drive.empty()) return;
    Drive& d = drive.front();
    switch (d.kind)
    {
    case 0:   // a tap: 6 frames down, 6 up; done once the touch screen has turned to another page
              // (>= 25 % of its pixels differ from before the tap: a pressed button's flash alone is
              // ~15 %) and then settled for 16 frames (< 8 % a frame: its page has come in; the
              // party screen's icons never stop moving; a tap while the game is still sliding a page
              // in is missed, 2026-12-01: the item right after the pocket)
              // and `n` frames passed; unchanged after 120 frames it's made again (3 tries).
              // Counted in pixels, not a hash: the bag's cursor frame pulses.
    {
        if (d.timer == 0) driveWatch.reset();
        driveWatch.sample(nds);
        if (d.timer == 0 && getenv("IRON_DRIVE_LOG")) fprintf(stderr, "drive tap %d,%d try %d\n", d.x, d.y, d.tries);
        if (d.timer < 6) inst->touchScreen(d.x, d.y);
        else inst->releaseScreen();
        ++d.timer;
        const bool changed = driveWatch.ok && driveWatch.changed >= 25;
        if (d.timer > 12 && changed && driveWatch.quietFrames >= 16 && d.timer >= 12 + d.n) { drive.pop_front(); return; }
        if (d.timer >= 132 && !changed) { if (++d.tries >= 3) drive.pop_front(); else d.timer = 0; }
        else if (d.timer >= 400) drive.pop_front();   // (a screen that never stands still)
        return;
    }
    case 1:
        if (++d.timer >= d.n) drive.pop_front();
        return;
    case 2:   // the game's Bag / party screen is up, and has come in: it takes no touch for a while
              // after its handler appears (a tap 40 frames on was lost, 2026-12-01), so 70 frames
              // and its picture settled for 20 (quietFrames: the party screen's icons keep moving)
        if (SubMenuHandler(s.screen))
        {
            if (d.timer == 0) driveWatch.reset();
            driveWatch.sample(nds);
            if (++d.timer >= 70 && driveWatch.quietFrames >= 20) drive.pop_front();
        }
        else if (--d.n <= 0) { drive.clear(); driveHidden = false; host.redraw(); }   // never came: give up
        return;
    case 3:   // hand over to the game's own screen (the window shows the touch screen)
        drive.pop_front();
        driveHidden = false;
        showGameScreen();
        host.redraw();
        return;
    case 4:   // done: the game runs the turn; still on its Bag / party screen after 1.5 s (it
              // refused: "can't be used", a Pokemon that can't come in) = hand it to the player
        if (!SubMenuHandler(s.screen) || s.mode == Actions) { drive.clear(); driveHidden = false; host.redraw(); return; }
        if (++d.timer >= 90) { d.kind = 3; d.timer = 0; }
        return;
    default:
        drive.pop_front();
        return;
    }
}

// The controller on a panel: the D-pad walks its parts (the nearest one that way; on the Bag's
// items it picks the one it is on), A presses (on an item: to Use), B goes back (from Use to its
// item) / closes.
void BattlePanel::sidePad(u32 pressed)
{
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
    if (sidePanel == Side::Outside) { sideFrom->sidePad(pressed); return; }   // (its own walk)
    const auto hits = sidePadHits();
    if (hits.empty()) return;
    int c = std::clamp(sideCursor, 0, int(hits.size()) - 1);
    const int dx = (pressed & Right) ? 1 : (pressed & Left) ? -1 : 0, dy = (pressed & Down) ? 1 : (pressed & Up) ? -1 : 0;
    if ((dx || dy || (pressed & BtnA)) && !sidePadUsed) { sidePadUsed = true; host.redraw(); return; }   // the first press shows where the highlight is
    if (dx || dy)
    {
        const QPointF from = hits[c].first.center();
        qreal best = 1e18;
        int pick = c;
        for (int i = 0; i < int(hits.size()); i++)
        {
            const QPointF v = hits[i].first.center() - from;
            const qreal along = dx ? v.x() * dx : v.y() * dy, across = dx ? std::abs(v.y()) : std::abs(v.x());
            if (along <= 1) continue;
            const qreal score = along + 2.5 * across;
            if (score < best) { best = score; pick = i; }
        }
        if (pick != c) { sideCursor = pick; sidePickHovered(); host.redraw(); }
        return;
    }
    // A presses the highlighted part, B goes back (from Use: to its item); sideAction puts the
    // highlight where the step leads (else it stays where it was; that part gone: the first), and
    // on the Bag's items it picks
    const int at = hits[c].second;
    int id = -1;
    if (pressed & BtnA) id = hits[c].second;
    else if (pressed & BtnB && sidePanel == Side::Bag && hits[c].second == SideUse) { sideCursorOn(SideItem + sideItem); host.redraw(); return; }
    else if (pressed & BtnB) id = sidePanel == Side::Bag ? (sideCat >= 0 ? SideBack : SideClose) : SideBack;
    if (id < 0) return;
    sideCursor = -1;
    sideAction(id);
    if (sideCursor < 0) { sideCursor = 0; sideCursorOn(at); }
    sidePickHovered();
}

// The panels' layout (canvas units of the sideways battle screen, 1024 x 576): where every part
// is, for the paint and for taps alike.
BattlePanel::SideGeom BattlePanel::sideGeom(const Dock& d, qreal slide) const
{
    const qreal k = d.k;
    SideGeom g;
    g.panel = d.rt(584, 20, 420, 536).translated(slide, 0);
    auto P = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(g.panel.x() + x * k, g.panel.y() + y * k, w * k, h * k); };
    for (int c = 0; c < 4; c++) g.cats[c] = P(22 + (c % 2) * 195, 62 + (c / 2) * 164, 181, 150);
    g.catClose = P(22, 460, 376, 56);
    const qreal cw = (376 - 30) / 4.0;
    for (int i = 0; i < 12; i++) g.items[i] = P(22 + (i % 4) * (cw + 10), 54 + (i / 4) * 90, cw, 80);
    g.desc = P(22, 326, 262, 104);
    g.use = P(294, 326, 104, 104);
    g.prev = P(22, 442, 56, 44);
    g.close = P(88, 442, 244, 44);
    g.next = P(342, 442, 56, 44);
    const bool picked = sideMon >= 0 && !sideUseItem;
    const qreal mw = (380 - 10) / 2.0, mh = picked ? 86 : 118;
    for (int i = 0; i < 6; i++) g.mons[i] = P(20 + (i % 2) * (mw + 10), 56 + (i / 2) * (mh + 10), mw, mh);
    g.box = P(20, 344, 380, 62);
    g.switchIn = P(20, 452, 180, 50);
    g.summary = P(210, 452, 90, 50);
    g.back = P(310, 452, 90, 50);
    g.monClose = P(20, 452, 380, 50);
    return g;
}

// What can be tapped on the panel now (state: the view, the items, the party), in reading order
// (the controller walks it), then the panel itself (-1: a tap there does nothing).
std::vector<std::pair<QRectF, int>> BattlePanel::sideParts(const SideGeom& g) const
{
    std::vector<std::pair<QRectF, int>> hits;
    if (sidePanel == Side::Bag && sideCat < 0)
    {
        for (int c = 0; c < 4; c++) hits.push_back({g.cats[c], SideCat + c});
        hits.push_back({g.catClose, SideClose});
    }
    else if (sidePanel == Side::Bag)
    {
        const int n = state.bagCount[sideCat];
        for (int i = 0; i < 12; i++)
            if (sidePage * SidePageItems + i < n) hits.push_back({g.items[i], SideItem + sidePage * SidePageItems + i});
        if (sideItem >= 0 && sideItem < n) hits.push_back({g.use, SideUse});
        hits.push_back({g.prev, SidePrev});
        hits.push_back({g.close, SideClose});
        hits.push_back({g.next, SideNext});
    }
    else if (sidePanel == Side::Mon)
    {
        for (int i = 0; i < 6; i++) if (state.party[i].valid && !state.party[i].egg) hits.push_back({g.mons[i], SideMon + i});
        if (sideMon >= 0 && !sideUseItem)
        {
            if (state.direct ? directMonOk(sideMon) : state.party[sideMon].able()) hits.push_back({g.switchIn, SideSwitch});
            hits.push_back({g.summary, SideSummary});
            hits.push_back({g.back, SideBack});
        }
        else hits.push_back({g.monClose, SideBack});
    }
    else if (sidePanel == Side::Outside)
        for (const auto& h : sideFrom->sideParts(g.panel, g.panel.width() / 420)) hits.push_back(h);
    if (sideUp()) hits.push_back({g.panel, -1});
    return hits;
}

// An upright window's battle area holds the panel whole, in its middle: the canvas (sideGeom's) that puts it there.
BattlePanel::Dock BattlePanel::dockUprightSide(const QSizeF& area)
{
    Dock d;
    d.k = std::min(area.width() / 460, area.height() / 576);
    d.W = area.width() / 2 + (1024 - 584 - 420 / 2) * d.k;
    d.H = area.height();
    return d;
}

// The tap areas in window pixels: the window's battle area as paint() lays it out (battleOff = its
// top left; sideways FullArea less 0.4 of the corner margin), at the panel's resting place.
std::vector<std::pair<QRectF, int>> BattlePanel::sideHits() const
{
    if (!sideUp() || paintWin.isEmpty()) return {};
    const bool upright = paintWin.height() > paintWin.width();
    if (upright && sidePanel == Side::Outside) return {};   // (its owner shows it: showsSide)
    const qreal cm = TouchControls::CornerMargin() * 0.4;
    const QRectF area = upright ? uprightArea(paintWin.width(), paintWin.height())
                                : TouchControls::FullArea(paintWin.width(), paintWin.height()).adjusted(cm, cm, -cm, -cm);
    const QPoint off = area.topLeft().toPoint();
    const QSize clear(int(area.width()), int(area.height()));
    const RomArt* look = upright || sidePanel == Side::Outside ? nullptr : UiLook::For(UiLook::Screen::Battle, PhoneLayout());
    auto hits = look ? lookSideHits(*look, QRectF(-off, QSizeF(paintWin)), clear) : sideParts(sideGeom(upright ? dockUprightSide(clear) : dockWide(clear.width(), clear.height()), 0));
    for (auto& h : hits) h.first.translate(off);
    // On a phone a part's tap area is at least a fingertip (44 units) tall: the panels' bottom rows
    // (Close, Back, Switch in) are drawn 33-37 tall at 869 x 400. The area grows into the free
    // space below it, then above it, never into another part nor past the panel; the drawing stays.
    if (PhoneLayout())
    {
        const qreal Finger = 44;
        QRectF panel;
        for (const auto& h : hits) if (h.second < 0) panel = h.first;
        for (size_t i = 0; i < hits.size(); i++)
        {
            QRectF& r = hits[i].first;
            if (hits[i].second < 0 || r.height() >= Finger) continue;
            // the nearest other part below / above that shares some of its width
            qreal floorY = panel.isEmpty() ? r.bottom() + Finger : panel.bottom(), ceilY = panel.isEmpty() ? r.top() - Finger : panel.top();
            for (size_t j = 0; j < hits.size(); j++)
            {
                const QRectF& o = hits[j].first;
                if (j == i || hits[j].second < 0 || o.right() <= r.left() || o.left() >= r.right()) continue;
                if (o.top() >= r.bottom()) floorY = std::min(floorY, o.top());
                if (o.bottom() <= r.top()) ceilY = std::max(ceilY, o.bottom());
            }
            const qreal need = Finger - r.height();
            const qreal down = std::clamp<qreal>(floorY - r.bottom(), 0, need);
            r.setBottom(r.bottom() + down);
            r.setTop(r.top() - std::clamp<qreal>(r.top() - ceilY, 0, need - down));
        }
    }
    return hits;
}

void BattlePanel::paintSidePanel(QPainter& p, const Dock& d)
{
    const qreal k = d.k;
    const QColor acc = theme().you;      // (the player theme: STYLE.md)
    const QColor accHi = theme().light;
    const QColor tileBg(31, 36, 48), line(53, 61, 80);
    const qint64 now = host.clock().nowMs();
    const qreal t = std::clamp<qreal>((now - sideOpenMs) / 220.0, 0, 1), e = 1 - (1 - t) * (1 - t) * (1 - t);
    if (picture != AppPicture::Recording) sideSliding = t < 1;
    const SideGeom g = sideGeom(d, (1 - e) * (420 * k + 40 * k));
    const QRectF panel = g.panel;
    auto P = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(panel.x() + x * k, panel.y() + y * k, w * k, h * k); };
    // the tap areas, in reading order (the controller walks it); the highlight = the cursor's one
    const std::vector<std::pair<QRectF, int>> hits = [&] { auto h = sideParts(g); if (!h.empty()) h.pop_back(); return h; }();
    if (picture == AppPicture::Window && t >= 1) sideDrawn = sideParts(g);   // (at rest: what a tap should hit)
    if (sidePanel == Side::Outside && sideFrom->drawsFrame()) { sideFrom->paintSide(p, panel, k, acc, accHi, playerSex == 1); return; }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath pp = RoundBox(panel, 20 * k);
    p.fillPath(pp.translated(-12 * k, 0), QColor(0, 0, 0, 90));
    WShape(p, pp, QColor(24, 27, 37), acc, 2 * k, 0);
    p.save();
    p.setClipPath(pp);
    QLinearGradient top(panel.topLeft(), panel.topRight());
    top.setColorAt(0, acc);
    top.setColorAt(1, accHi);
    p.fillRect(QRectF(panel.x(), panel.y(), panel.width(), 4 * k), top);
    p.restore();
    if (sidePanel == Side::Outside)   // an outside panel: its own content and highlight (BattleSide.h)
    {
        sideFrom->paintSide(p, panel, k, acc, accHi, playerSex == 1);
        p.restore();
        return;
    }
    const QString who = playerSex == 1 ? QString("Rosa") : QString("Nate");
    // main = the gender-coloured gradient (Use, Switch in); else a dark button with a neutral
    // outline, `edge` = the accent outline (the mock's Close); `glyph` = the label in the accent (◀ ▶)
    auto button = [&](const QRectF& r, const QString& label, bool main, bool on, qreal px, bool edge = false, bool glyph = false) {
        QPainterPath b = RoundBox(r, 14 * k);
        if (main && on)
        {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0, acc.lighter(115));
            g.setColorAt(1, acc.darker(150));
            p.fillPath(b.translated(0, 3 * k), WRing);
            WShape(p, b, g, acc, 2 * k, 0);
        }
        else WShape(p, b, tileBg, on && (main || edge) ? acc : line, 2 * k, 0);
        WText(p, r, Qt::AlignCenter, label, px * k, on ? (main ? QColor(Qt::white) : glyph ? acc : Duo::Text) : Duo::Dim);
    };
    auto iconAt = [&](const QImage& img, QPointF c, qreal size, const QRect& src) {   // whole device pixels
        if (img.isNull()) return;
        // its drawing's centre on c (MenuIcons::DrawCentred: the frames aren't centred on it)
        const int sc = std::max(1, int(std::lround(size * DeviceScale(p) / src.width())));
        MenuIcons::DrawCentred(p, c, sc, img, src);
    };

    if (sidePanel == Side::Bag && sideCat < 0)   // BagCats: the four categories
    {
        WText(p, P(22, 14, 200, 34), Qt::AlignLeft | Qt::AlignVCenter, "Bag", 28 * k, acc);
        WText(p, P(198, 14, 200, 34), Qt::AlignRight | Qt::AlignVCenter, who, 13 * k, Duo::Dim);
        for (int c = 0; c < 4; c++)
        {
            const QRectF r = g.cats[c];
            QPainterPath tp = RoundBox(r, 16 * k);
            WShape(p, tp, tileBg, line, 2 * k, 0);
            const QPointF ic(r.center().x(), r.y() + 52 * k);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 22));
            p.drawEllipse(ic, 26 * k, 26 * k);
            iconAt(GameData::ItemIcon(SideCatIcon[c]), ic, 40 * k, QRect(0, 0, 32, 32));
            WText(p, QRectF(r.x(), r.y() + 86 * k, r.width(), 26 * k), Qt::AlignCenter, SideCatNames[c], 19 * k, Duo::Text);
            WText(p, QRectF(r.x(), r.y() + 112 * k, r.width(), 20 * k), Qt::AlignCenter,
                  state.bagCount[c] ? QString("%1 kind%2").arg(state.bagCount[c]).arg(state.bagCount[c] == 1 ? "" : "s") : QString("empty"), 12 * k, Duo::Dim);
        }
        button(g.catClose, "Close", false, true, 20, true);
    }
    else if (sidePanel == Side::Bag)   // BagItems: a category's items
    {
        const int c = sideCat, n = state.bagCount[c], pages = std::max(1, (n + SidePageItems - 1) / SidePageItems);
        WText(p, P(22, 12, 80, 32), Qt::AlignLeft | Qt::AlignVCenter, "Bag", 24 * k, acc);
        WText(p, P(80, 12, 220, 32), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("· ") + SideCatNames[c], 18 * k, Duo::Text);
        WText(p, P(258, 12, 140, 32), Qt::AlignRight | Qt::AlignVCenter, pages > 1 ? QString("%1/%2  %3").arg(sidePage + 1).arg(pages).arg(who) : who, 13 * k, Duo::Dim);
        for (int i = 0; i < 12; i++)
        {
            const int idx = sidePage * SidePageItems + i;
            const QRectF r = g.items[i];
            QPainterPath tp = RoundBox(r, 14 * k);
            if (idx >= n)
            {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(43, 49, 66), 2 * k, Qt::DashLine));
                p.drawPath(tp);
                continue;
            }
            const State::BagEntry& b = state.bag[c][idx];
            const bool sel = idx == sideItem;
            if (sel) WGlow(p, tp, QColor(acc.red(), acc.green(), acc.blue(), 160), 8 * k);
            WShape(p, tp, tileBg, sel ? acc : line, (sel ? 3 : 2) * k, 0);
            iconAt(GameData::ItemIcon(b.item), QPointF(r.center().x(), r.center().y() - 4 * k), 40 * k, QRect(0, 0, 32, 32));
            WText(p, r.adjusted(0, 0, -7 * k, -4 * k), Qt::AlignRight | Qt::AlignBottom, QString::fromUtf8("×%1").arg(b.count), 12 * k, QColor(200, 207, 220));
        }
        // the description and Use
        const QRectF db = g.desc;
        WShape(p, RoundBox(db, 14 * k), tileBg, line, 2 * k, 0);
        const bool have = sideItem >= 0 && sideItem < n;
        if (have)
        {
            const State::BagEntry& b = state.bag[c][sideItem];
            QString name = GameData::ItemName(b.item);
            if (name.isEmpty()) name = QString("Item %1").arg(b.item);
            const qreal nw = WTextWidth(p, name, 17 * k);
            WText(p, QRectF(db.x() + 13 * k, db.y() + 8 * k, nw + 2, 22 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 17 * k, Duo::Text);
            WText(p, QRectF(db.x() + 19 * k + nw, db.y() + 8 * k, 60 * k, 22 * k), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("×%1").arg(b.count), 12 * k, Duo::Dim);
            WText(p, db.adjusted(13 * k, 34 * k, -13 * k, -6 * k), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                  GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, b.item), 13 * k, Duo::Dim);
        }
        else WText(p, db.adjusted(13 * k, 0, -13 * k, 0), Qt::AlignLeft | Qt::AlignVCenter, n ? "Pick an item." : "Nothing here.", 15 * k, Duo::Dim);
        button(g.use, "Use", true, have && (!state.direct || directItemUsable(state.bag[c][sideItem].item)), 22);
        button(g.prev, QString::fromUtf8("◀"), false, true, 20, false, true);
        button(g.close, "Close", false, true, 19, true);
        button(g.next, QString::fromUtf8("▶"), false, true, 20, false, true);
    }
    else   // PartyPanel / PartyPicked (or "use <item> on which?")
    {
        const bool picked = sideMon >= 0 && !sideUseItem;
        WText(p, P(20, 12, 200, 34), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("Pokémon"), 26 * k, acc);
        QString sub = state.replace ? (state.replCount > 1 ? QString("Send in %1 of %2").arg(state.replPicked + 1).arg(state.replCount) : QString("Send in which?"))
                    : sideUseItem ? QString("Use %1 on which?").arg(!GameData::ItemName(sideUseItem).isEmpty() ? GameData::ItemName(sideUseItem) : QString("it"))
                    : picked ? who : QString("Choose one to send in");
        WText(p, P(180, 12, 220, 34), Qt::AlignRight | Qt::AlignVCenter, sub, 13 * k, Duo::Dim);
        for (int i = 0; i < 6; i++)
        {
            const State::Card& cd = state.party[i];
            const QRectF r = g.mons[i];
            QPainterPath tp = RoundBox(r, 16 * k);
            if (!cd.valid)
            {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(43, 49, 66), 2 * k, Qt::DashLine));
                p.drawPath(tp);
                continue;
            }
            const Mon& m = cd.m;
            const bool fainted = m.hp == 0, sel = i == sideMon;
            p.save();
            if (cd.egg || (fainted && !sideUseItem)) p.setOpacity(p.opacity() * 0.5);
            else if (picked && !sel) p.setOpacity(p.opacity() * 0.55);
            if (sel)
            {
                WGlow(p, tp, QColor(acc.red(), acc.green(), acc.blue(), 160), 10 * k);
                QLinearGradient g(r.topLeft(), r.bottomRight());
                g.setColorAt(0, Mix(tileBg, acc, 0.22));
                g.setColorAt(1, tileBg);
                WShape(p, tp, g, acc, 3 * k, 0);
            }
            else WShape(p, tp, tileBg, line, 2 * k, 0);
            // icon (the PC icon's first frame) in a round badge, name, level
            const QPointF ic(r.x() + 29 * k, r.y() + 27 * k);
            p.setPen(QPen(QColor(255, 255, 255, 64), 2 * k));
            p.setBrush(QColor(255, 255, 255, 16));
            p.drawEllipse(ic, 17 * k, 17 * k);
            iconAt(GameData::MonIconSheet(cd.egg ? GameData::EggIcon(0) : m.species), ic, 34 * k, QRect(0, 0, 32, 32));
            if (cd.egg)   // that it is one, and nothing else about it
            {
                WText(p, QRectF(r.x() + 54 * k, r.y() + 18 * k, r.width() - 64 * k, 18 * k), Qt::AlignLeft | Qt::AlignVCenter, "Egg", 16 * k, Duo::Text);
                p.restore();
                continue;
            }
            const QString name = displayName(m.species, m.nick);
            WText(p, QRectF(r.x() + 54 * k, r.y() + 9 * k, r.width() - 64 * k, 18 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 16 * k, Duo::Text);
            WText(p, QRectF(r.x() + 54 * k, r.y() + 27 * k, 80 * k, 15 * k), Qt::AlignLeft | Qt::AlignVCenter, QString("Lv%1").arg(m.level), 12 * k, Duo::Dim);
            // a tag: in battle, else the tier
            const QString tier = affixInfo.count(m.id) ? TierName(affixInfo.at(m.id).rarity) : QString();
            const QString tag = cd.out ? QString("IN BATTLE") : tier.toUpper();
            if (!tag.isEmpty())
            {
                const qreal tw = WTextWidth(p, tag, 10 * k) + 12 * k;
                const QRectF tr(r.right() - 10 * k - tw, r.y() + 8 * k, tw, 15 * k);
                p.fillPath(Pill(tr), cd.out ? Mix(tileBg, acc, 0.35) : QColor(42, 58, 90));
                WText(p, tr, Qt::AlignCenter, tag, 10 * k, cd.out ? accHi : TierColor(affixInfo.count(m.id) ? affixInfo.at(m.id).rarity : 0), false);
            }
            const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 0.f;
            const QRectF bar(r.x() + 12 * k, r.y() + 50 * k, r.width() - 24 * k, 7 * k);
            p.fillPath(RoundBox(bar, 3.5 * k), QColor(39, 45, 59));
            if (frac > 0) p.fillPath(RoundBox(QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 3.5 * k), HpColour(frac));
            static const char* st[6] = {"", "PAR", "SLP", "FRZ", "BRN", "PSN"};
            static const QColor stc[6] = {QColor(), QColor(232, 192, 32), QColor(160, 160, 170), QColor(96, 196, 232), QColor(240, 120, 60), QColor(200, 140, 255)};
            const QRectF hr(r.x() + 12 * k, bar.bottom() + 4 * k, r.width() - 24 * k, 15 * k);
            if (fainted) WText(p, hr, Qt::AlignRight | Qt::AlignVCenter, "fainted", 12 * k, Duo::Dim);
            else
            {
                const QString hp = QString("%1/%2").arg(m.hp).arg(m.maxHP);
                const bool hasSt = m.status >= 1 && m.status <= 5;
                const qreal sw = hasSt ? WTextWidth(p, QString::fromUtf8(" · ") + st[m.status], 12 * k) : 0;
                WText(p, hr.adjusted(0, 0, -sw, 0), Qt::AlignRight | Qt::AlignVCenter, hp, 12 * k, Duo::Dim);
                if (hasSt) WText(p, hr, Qt::AlignRight | Qt::AlignVCenter, QString::fromUtf8(" · ") + st[m.status], 12 * k, stc[m.status]);
            }
            p.restore();
        }
        if (picked)
        {
            const State::Card& cd = state.party[sideMon];
            const bool can = state.direct ? directMonOk(sideMon) : cd.able();
            // who it replaces: the Pokemon choosing now (the game's party screen swaps that one)
            const QRectF box = g.box;
            WShape(p, RoundBox(box, 14 * k), tileBg, line, 2 * k, 0);
            const Mon& ch = state.targets[ram.tagLayout ? ram.tagSelf : (state.triple && state.chooser == 2) ? AllyCentre : 2 + (state.chooser & 1)];
            const QString line1 = !cd.valid ? QString() : cd.out ? QString("%1 is in battle already.").arg(displayName(cd.m.species, cd.m.nick))
                                : cd.m.hp == 0 ? QString("%1 can't battle.").arg(displayName(cd.m.species, cd.m.nick))
                                : state.replace ? QString("%1 goes in.").arg(displayName(cd.m.species, cd.m.nick))   // (the game doesn't say for whom)
                                : QString("%1 replaces %2.").arg(displayName(cd.m.species, cd.m.nick)).arg(ch.valid ? displayName(ch.species, ch.nick) : QString("the one choosing"));
            WText(p, box.adjusted(14 * k, 0, -14 * k, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, line1, 15 * k, can ? Duo::Text : Duo::Dim);
            button(g.switchIn, "Switch in", true, can, 19);
            button(g.summary, "Summary", false, true, 15);
            button(g.back, "Back", false, true, 15);
        }
        else button(g.monClose, sideUseItem ? "Back" : "Close", false, true, 19, true);
    }
    // the controller's highlight
    if (!hits.empty() && sidePadUsed)
    {
        const int c = std::clamp(sideCursor, 0, int(hits.size()) - 1);
        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(accHi, 3 * k));
        p.drawPath(RoundBox(hits[c].first.adjusted(-4 * k, -4 * k, 4 * k, 4 * k), 16 * k));
        p.restore();
    }
    if (driveHidden)   // the game's screen is being driven: a moment
        Spinner(p, panel.center(), 18 * k, host.clock().nowMs(), acc);
    p.restore();
}
