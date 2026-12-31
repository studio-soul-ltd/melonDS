/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): choosing.
    Which targets a move may have, the highlight, and every press, tap, key and controller button on
    the battle's own screens (the Bag / Pokemon panel's parts: BattlePanelSide.cpp).
    Members of BattlePanel (BattlePanel.h).
*/

#include <algorithm>
#include <cmath>
#include <functional>

#include <QPainterPath>

#include "BattlePanel.h"
#include "IronDebug.h"
#include "EmuInstance.h"
#include "NDS.h"
#include "SpriteCredits.h"
#include "BattlePanelParts.h"

void BattlePanel::allowTargets(State& s) const
{
    if (directBallItem >= 0)   // a Poke Ball (direct controls): the foes the game says it may go to
    {
        for (int i = 0; i < Targets6; i++)
        {
            const int pos = i < 2 && s.targets[i].valid ? directPos(i) : 0xFF;
            s.allowed[i] = pos < 8 && (s.ballFoes >> pos & 1);
        }
        return;
    }
    const Reached reached = reachedBy(s, chosenMove);
    std::copy(reached.begin(), reached.end(), s.allowed);
}

// Which of the field positions a move can target (the game's own target screen
// only offers these). Target kinds are the move data's, from battle_data.tsv.
BattlePanel::Reached BattlePanel::reachedBy(const State& s, u16 move) const
{
    std::string kind;
    const std::optional<MoveInfo> it = moveOf(move);
    if (move && it) kind = it->target;
    if (s.triple) return reachedInTriple(s, kind);
    Reached reached{};
    int self = 2 + (s.chooser & 1), partner = 2 + ((s.chooser & 1) ^ 1);
    // a tag / link battle: our own Pokemon's slot is tagSelf (readTargets: 2, or 3 on the partner's
    // game, as the game's buttons are laid out), the partner's the other
    if (ram.tagLayout) { self = ram.tagSelf; partner = 5 - ram.tagSelf; }
    for (int i = 0; i < 4; i++)
    {
        bool ok = s.targets[i].valid;
        if (kind == "self") ok = ok && i == self;   // Growth, Swords Dance, Protect...
        else if (kind == "user_side" || kind == "user_party") ok = ok && (i == self || i == partner);   // Tailwind, Aromatherapy
        else if (kind == "ally") ok = ok && i == partner;
        else if (kind == "self_or_ally") ok = ok && (i == self || i == partner);
        // a random foe (Outrage, Thrash, Petal Dance): the game's target screen lights only the
        // user's own button, and a tap on it confirms the move (a foe's button is dead there: the
        // report "Outrage can only target the user", seen in a test window 2026-12-01, Engine 11)
        else if (kind == "random_foe") ok = ok && i == self;
        else if (kind == "adjacent_foe") ok = ok && i < 2;
        else ok = ok && i != self;   // any other Pokemon
        reached[i] = ok;
    }
    return reached;
}

// A random foe's move lights only its user on the target screen (above), but goes to the one foe there is.
bool BattlePanel::usedOnOnlyFoe(u16 move, int foe) const
{
    const std::optional<MoveInfo> info = moveOf(move);
    return reachedBy(state, move)[foe] || (info && info->target == "random_foe");
}

int BattlePanel::targetOf(int id) const
{
    for (int t = 0; t < Targets6; t++)
        if (state.targets[t].valid && state.targets[t].id == id) return t;
    return -1;
}

std::vector<int> BattlePanel::fieldOrder(bool ours) const
{
    if (state.triple) return ours ? std::vector<int>{2, AllyCentre, 3} : std::vector<int>{0, FoeCentre, 1};
    return ours ? std::vector<int>{2, 3} : std::vector<int>{0, 1};
}

std::vector<int> BattlePanel::foesThenOurs() const
{
    std::vector<int> all = fieldOrder(false);
    const std::vector<int> ours = fieldOrder(true);
    all.insert(all.end(), ours.begin(), ours.end());
    return all;
}

// Triple battles: which of our three is choosing (0 left, 1 right, 2 centre: ourActive). The
// game's chooser byte counts the Pokemon choosing this turn in field order (left, centre, right;
// seen 0, 1, 2 in the forest triple), so fainted ones are skipped. The battle view's field after
// the message holder points at the Pokemon whose "What will X do?" is up: exact, but only once
// the menu is ready (at a new turn's main menu sub-states 1-3 it still points at last turn's
// last Pokemon, seen 2026-11-28), so it's used then.
int BattlePanel::tripleChooser(NDS* nds, int byte, bool settled, const std::function<bool(u32)>& alive)
{
    if (ram.messageHolder && settled)
    {
        u32 cur = Rd32(nds, ram.messageHolder + MessageFromRecordPtr);
        for (int k = 0; k < 3; k++) if (cur && cur == ram.ourActive[k]) return k;
    }
    static const int byOrder[3] = {0, 2, 1};   // field order -> chooser position
    int n = 0;
    for (int f = 0; f < 3; f++)
    {
        int k = byOrder[f];
        if (!alive(ram.ourActive[k])) continue;
        if (n++ == byte) return k;
    }
    return 0;
}

// Triple battles: who can reach whom. Columns as the player sees the field (0 left, 1 centre,
// 2 right) on both sides; a Pokemon reaches the foes in its own column and the next ones (the
// centre reaches all three) and the allies next to it (left and right aren't next to each
// other). Spread moves hit exactly those (their target screen lights them all: any of them
// picks the move); moves with no choice (the user's side, the field, a random foe) leave every
// Pokemon that is there selectable, as in a double.
int BattlePanel::panelColumn(int i)
{
    static const int col[6] = {0, 2, 0, 2, 1, 1};
    return col[i];
}

BattlePanel::Reached BattlePanel::reachedInTriple(const State& s, const std::string& kind) const
{
    Reached reached{};
    static const int allySlot[3] = {2, 3, AllyCentre};   // chooser position -> panel slot
    const int self = allySlot[s.chooser >= 0 && s.chooser < 3 ? s.chooser : 0];
    const int c = panelColumn(self);
    for (int i = 0; i < Targets6; i++)
    {
        const bool foe = isFoe(i);
        const int d = std::abs(panelColumn(i) - c);
        const bool foeNear = foe && d <= 1, allyNear = !foe && d == 1;
        bool ok = s.targets[i].valid;
        if (kind == "self") ok = ok && i == self;
        else if (kind == "user_side" || kind == "user_party") ok = ok && !foe;
        else if (kind == "ally") ok = ok && allyNear;
        else if (kind == "self_or_ally") ok = ok && (i == self || allyNear);
        else if (kind == "adjacent_foe" || kind == "all_adjacent_foes") ok = ok && foeNear;
        else if (kind == "random_foe" || kind == "foe_side") ok = ok && foe;
        else if (kind == "adjacent" || kind == "all_adjacent") ok = ok && (foeNear || allyNear);
        else ok = ok && i != self;   // the field, everyone, counter, or a move picked on the touch screen
        reached[i] = ok;
    }
    return reached;
}

bool BattlePanel::cursorUsable(int i) const
{
    const State& s = state;
    if (i == CursorBack) return s.mode == Moves || s.mode == Targets || (s.mode == Actions && s.canBack);
    if (i == CursorShift) return s.mode == Moves && s.canShift;
    if (i == CursorMega) return s.mode == Moves && s.canMega;
    if (i < 0 || i >= (s.mode == Targets && s.triple ? Targets6 : 4)) return false;
    switch (s.mode)
    {
    case Actions: return !actionOff(i);   // (a VS battle: no Bag; direct controls: the game's verdict)
    case Moves:   return s.canUse(i);
    case Targets: return s.allowed[i];
    case GiveUp:
    case UseNext: return i < 2;
    default:      return false;
    }
}

int BattlePanel::requestFor(int button) const
{
    switch (state.mode)
    {
    case Actions: return ReqAction + button;
    case Targets: return ReqTarget + button;
    case GiveUp:
    case UseNext: return ReqAnswer + button;
    default:      return ReqMove + button;
    }
}

int BattlePanel::describedMove() const
{
    if (state.mode != Moves) return -1;
    const int slot = heldMove() >= 0 && heldShown ? heldMove() : describeCursor || battleUpright ? state.cursor : -1;
    return slot >= 0 && slot < 4 && state.moves[slot].id ? slot : -1;
}

void BattlePanel::describeMove(int slot, bool picked)
{
    const bool described = describedMove() == slot;
    movePicked = picked || (described && movePicked);   // (the mouse over a picked move leaves it picked)
    if (described) return;
    cursor = state.cursor = slot;
    describeCursor = true;
    host.redraw();
}

// Where no move ever asks for a target (State::noTargets), nothing else shows the damage before
// the move is sent: the first press (tap, click, number key, A) describes the move and the next on
// it uses it. One already described (the mouse over it, the controller's highlight) is used at once,
// and so is an Ether's: it attacks nobody. In a double, a move that asks for its target shows the
// damage there; one that doesn't (Earthquake, Protect) is sent at once.
void BattlePanel::pickMove(int slot)
{
    if (state.noTargets && state.etherMember < 0 && !movesAtOnce && describedMove() != slot) describeMove(slot, true);
    else requests.push_back(ReqMove + slot);
}

// While a target is chosen every box is one. Where no move asks for a target, a foe's is once a move is
// picked; one the mouse only passed over isn't, so the box still opens the details then (a wrong move
// can't be taken back, details can).
bool BattlePanel::boxAims(int target) const
{
    if (state.mode == Targets) return true;
    return isFoe(target) && state.noTargets && state.etherMember < 0 && movePicked && describedMove() >= 0;
}

// A move that doesn't go there (Protect at a foe) isn't used, as on the target screen.
void BattlePanel::aimAtBox(int target)
{
    if (state.mode == Targets)
    {
        if (state.allowed[target]) requests.push_back(ReqTarget + target);
        return;
    }
    if (usedOnOnlyFoe(state.moves[describedMove()].id, target)) pickMove(describedMove());
}

const char* BattlePanel::ModeName(Mode m)
{
    static const char* names[] = {"hidden", "actions", "moves", "targets", "give_up", "use_next"};
    return names[int(m)];
}

// D-pad: every screen is a 2x2 grid (0 1 / 2 3); Back sits above it on the right (Up from the
// top row), Down from Back goes back into the grid.
void BattlePanel::moveCursor(int dx, int dy)
{
    auto pick = [&](std::initializer_list<int> order) {
        for (int i : order) if (cursorUsable(i)) { cursor = i; return true; }
        return false;
    };
    int c = cursor;
    describeCursor = true;
    movePicked = state.mode == Moves;
    if (Asks(state.mode)) { cursor = dx + dy > 0 ? 1 : 0; return; }   // (the second answer: beside or under the first)
    if (!battleUpright && state.mode == Actions)
    {
        // sideways: Fight (0) the big circle in the corner, Run (3) above it, Pokemon (2) and
        // Bag (1) the bars left of it, Pokemon on top
        static const int nav[4][4] = {   // left, right, up, down
            {2, -1, 3, -1},   // Fight
            {-1, 0, 2, -1},   // Bag
            {-1, 0, 3, 1},    // Pokemon
            {2, -1, -1, 0}};  // Run
        // (Back sits in Run's place on a later Pokemon's menu: the game's Run is Back there)
        const int from = c == CursorBack ? 3 : c >= 0 && c < 4 ? c : 0, dir = dx < 0 ? 0 : dx > 0 ? 1 : dy < 0 ? 2 : 3;
        const int to = nav[from][dir];
        if (c != CursorBack && (c < 0 || c > 3)) pick({0});
        else if (to == 3 && state.canBack) cursor = CursorBack;
        else if (to >= 0 && cursorUsable(to)) cursor = to;
        else if (to == 1 && dir == 3) {}   // (Bag off in a VS battle)
        return;
    }
    if (!battleUpright && state.mode == Moves)
    {
        // sideways: the four pills in a column (top to bottom), the big circle (Mega) right of
        // them, Back (and a triple's Shift left of it) above the circle
        if (c >= 0 && c < 4)
        {
            if (dy)
            {
                for (int i = c + dy; i >= 0 && i < 4; i += dy) if (cursorUsable(i)) { cursor = i; return; }
                if (dy < 0) pick({CursorShift, CursorBack});
            }
            else if (dx > 0) pick({CursorMega, CursorBack});
            return;
        }
        if (c == CursorMega) { if (dx < 0) pick({lastMoveRow, 0, 1, 2, 3}); else if (dy < 0) pick({CursorBack}); return; }
        if (c == CursorBack) { if (dy > 0) pick({CursorMega, 0, 1, 2, 3}); else if (dx < 0) pick({CursorShift, 0, 1, 2, 3}); return; }
        if (c == CursorShift) { if (dx > 0) pick({CursorBack}); else if (dy > 0 || dx < 0) pick({0, 1, 2, 3}); return; }
        pick({0, 1, 2, 3});
        return;
    }
    if (!battleUpright && state.mode == Targets && targetsByCircle && !state.triple)
    {
        // sideways, the targets next to the circle: the pills in a column (foes, the ally), Back above
        std::vector<int> rows;
        for (int i : {0, 1, 2, 3}) if (cursorUsable(i)) rows.push_back(i);
        auto at = std::find(rows.begin(), rows.end(), c);
        if (c == CursorBack) { if ((dy > 0 || dx < 0) && !rows.empty()) cursor = rows.front(); return; }
        if (at == rows.end()) { if (!rows.empty()) cursor = rows.front(); return; }
        if (dy > 0 && at + 1 != rows.end()) cursor = *(at + 1);
        else if (dy < 0) cursor = at == rows.begin() ? CursorBack : *(at - 1);
        else if (dx > 0) cursor = CursorBack;
        return;
    }
    // the description strip's buttons, right to left: Back, Shift (a triple's side Pokemon), Mega
    if (c == CursorBack && dx < 0) { pick({CursorShift, CursorMega}); return; }
    if (c == CursorShift)
    {
        if (dx > 0) cursor = CursorBack;
        else if (dx < 0) pick({CursorMega});
        else if (dy > 0) pick({0, 1, 2, 3});
        return;
    }
    if (c == CursorMega)
    {
        if (dx > 0) pick({CursorShift, CursorBack});
        else if (dy > 0) pick({0, 1, 2, 3});
        return;
    }
    if (state.mode == Targets && state.triple)   // a triple's target grid: 3x2 like the field
    {
        static const int grid[2][3] = {{0, FoeCentre, 1}, {2, AllyCentre, 3}};
        if (c == CursorBack) { if (dy > 0) pick({1, FoeCentre, 0, 3, AllyCentre, 2}); return; }
        int row = -1, col = -1;
        for (int y = 0; y < 2; y++) for (int x = 0; x < 3; x++) if (grid[y][x] == c) { row = y; col = x; }
        if (row < 0) { pick({FoeCentre, 1, 0, AllyCentre, 2, 3}); return; }
        if (dx)   // the next usable one that way, skipping greyed-out ones
            for (int x = col + dx; x >= 0 && x < 3; x += dx) if (cursorUsable(grid[row][x])) { cursor = grid[row][x]; return; }
        if (dy > 0 && row == 0) pick({grid[1][col], grid[1][1], grid[1][0], grid[1][2]});
        if (dy < 0)
        {
            if (row == 1) { if (!pick({grid[0][col], grid[0][1], grid[0][0], grid[0][2]})) pick({CursorBack}); }
            else pick({CursorBack});
        }
        return;
    }
    if (c == CursorBack) { if (dy > 0) pick({1, 0, 3, 2}); return; }
    if (c < 0 || c > 3) { pick({0, 1, 2, 3}); return; }
    if (dx) { int o = (c / 2) * 2 + (1 - c % 2); if (cursorUsable(o)) cursor = o; }
    if (dy > 0 && c < 2) pick({c + 2, 2 + (1 - c % 2)});
    if (dy < 0)
    {
        if (c >= 2) pick({c - 2, 1 - (c - 2) % 2});
        else pick({CursorBack});
    }
}


bool BattlePanel::hitFF(int x, int y) const
{
    if (ffRect.isEmpty()) return false;
    const QPointF c = ffRect.center();
    const qreal r = ffRect.width() / 2 + (battleUpright ? 4 : touchSlop());
    return std::hypot(x - c.x(), y - c.y()) <= r;
}

bool BattlePanel::onFast(int x, int y) const
{
    return lookShown && !battleUpright ? nearBattleButton(x, y) == FastButton : hitFF(x, y);
}

// How far off a battle button a tap may land and still count (window pixels): a fingertip is
// ~9 mm (~44 units on a phone), and the phone's buttons are drawn smaller than that (Run's disc
// 38 units, the Bag / Pokemon bars 36); a mouse gets a few pixels.
qreal BattlePanel::touchSlop() const
{
    return PhoneLayout() ? 22 : 6;
}

// The battle button a tap at (x, y) means: the one under it, else (sideways) the nearest within
// touchSlop() (by its outline's bounding box; ties to the nearer centre); held upright the rows
// touch each other, so only the one under it. 0-5 = the grid / moves / targets, 10 Back, 11 Shift,
// 12 Mega, FastButton in the new look (it stands on FIGHT!'s corner there, and its slop would take
// FIGHT!'s taps; today's look asks hitFF first), BoxButton + target an HP box a move can be aimed
// at (boxAims); -1 none.
int BattlePanel::nearBattleButton(int x, int y) const
{
    const QPointF pt(x, y);
    int best = -1;
    qreal bestD = 1e9, bestC = 1e9;
    auto consider = [&](int id, const QPainterPath& sh, const QRect& r) {
        const bool in = sh.isEmpty() ? r.contains(x, y) : sh.contains(pt);
        const QRectF b = sh.isEmpty() ? QRectF(r) : sh.boundingRect();
        if (b.isEmpty()) return;
        qreal dist = 0;
        if (!in && sh.isEmpty())
            dist = std::hypot(std::max({b.left() - pt.x(), 0.0, pt.x() - b.right()}), std::max({b.top() - pt.y(), 0.0, pt.y() - b.bottom()}));
        else if (!in)   // the distance to the shape's outline (a disc, a pill, a bar with Fight's circle cut out)
        {
            dist = 1e9;
            for (const QPolygonF& poly : sh.toFillPolygons())
                for (int i = 0; i + 1 < poly.size(); i++)
                {
                    const QPointF a0 = poly[i], d0 = poly[i + 1] - poly[i];
                    const qreal len2 = d0.x() * d0.x() + d0.y() * d0.y();
                    const qreal t = len2 > 0 ? std::clamp(((pt.x() - a0.x()) * d0.x() + (pt.y() - a0.y()) * d0.y()) / len2, 0.0, 1.0) : 0;
                    dist = std::min(dist, std::hypot(a0.x() + t * d0.x() - pt.x(), a0.y() + t * d0.y() - pt.y()));
                }
        }
        const qreal c = std::hypot(b.center().x() - pt.x(), b.center().y() - pt.y());
        if (dist < bestD || (dist == bestD && c < bestC)) { best = id; bestD = dist; bestC = c; }
    };
    const Mode m = state.mode;
    if (Asks(m))
        for (int i = 0; i < 2; i++) consider(i, buttonShapes[i], buttonRects[i]);
    const bool boxesOnly = onBoxes() && !battleUpright;   // (no other buttons for the targets)
    if (m == Actions || m == Moves || (m == Targets && !boxesOnly))
        for (int i = 0; i < (m == Targets ? Targets6 : 4); i++)
        {
            if (m == Moves && !state.moves[i].id) continue;
            if (m == Targets && !state.allowed[i]) continue;
            consider(i, buttonShapes[i], buttonRects[i]);
        }
    if (m == Moves || m == Targets)
        for (const auto& [r, id, ours] : hpBoxRects)
            if (const int t = targetOf(id); t >= 0 && boxAims(t)) consider(BoxButton + t, QPainterPath(), r.toAlignedRect());
    if (m == Moves || m == Targets || (m == Actions && state.canBack)) consider(10, backShape, backRect);
    if (m == Moves && state.canShift) consider(11, shiftShape, shiftRect);
    if (m == Moves && state.canMega) consider(12, megaShape, megaRect);
    if (lookShown && !battleUpright && !ffRect.isEmpty())
    {
        QPainterPath circle;
        circle.addEllipse(ffRect);
        consider(FastButton, circle, ffRect.toAlignedRect());
    }
    return bestD <= (battleUpright ? 0 : touchSlop()) ? best : -1;
}

void BattlePanel::pressTapA(bool onMessage)
{
    tapA = 4;
    tapAOnMessage = onMessage && !state.engineEnding;   // (the closing: A whatever the message)
    tapAMsg = MessageHash(state);
    host.messageTaps().tapped();
}

void BattlePanel::holdTick()
{
    if (heldButton < 0) return;
    const bool box = heldButton >= BoxButton;
    if (!host.game().inBattle || !(box ? boxAims(heldButton - BoxButton) : state.mode == Moves)) { letGo(); return; }
    if (heldShown || std::chrono::steady_clock::now() - heldSince < std::chrono::milliseconds(HoldMs)) return;
    if (box)
    {
        const int id = state.targets[heldButton - BoxButton].id;
        if (hasDetails(id)) openAffixPopup(id);   // (today's look has none of a plain Pokemon: the hold still uses nothing)
    }
    heldShown = true;   // held long enough: show its details
    host.redraw();
}

void BattlePanel::letGo()
{
    if (heldShown && heldButton >= BoxButton) openAffixPopup(-1);   // (a box's details go with the finger)
    heldButton = -1;
    heldShown = false;
}

// A press on the Bag / Pokemon panel while it's open: its part under the finger, else the nearest
// within a fingertip, else nothing on the panel itself; outside it closes it. Always taken.
// Moved out of AppShell::click (Refactor 6b step 4).
bool BattlePanel::pressSidePanel(int x, int y)
{
    // (it opened by itself under a finger still on the last message; one the player opened answers at
    // once: the action menu before it started the guard too)
    if (sideByItself && host.messageTaps().meantForMessage()) return true;
    const auto hits = sideHits();   // (from the window's size: never the last paint's)
    for (const auto& [r, id] : hits)
        if (id >= 0 && r.contains(x, y)) { sideAction(id); return true; }
    // a fingertip just off a part (the phone's bottom row is ~30 units tall): the nearest
    // part within touchSlop(), else the panel itself does nothing, outside it closes it
    int best = -1;
    qreal bestD = touchSlop();
    for (const auto& [r, id] : hits)
    {
        if (id < 0) continue;
        const qreal dx = std::max({r.left() - x, 0.0, x - r.right()}), dy = std::max({r.top() - y, 0.0, y - r.bottom()});
        const qreal dd = std::hypot(dx, dy);
        if (dd <= bestD) { best = id; bestD = dd; }
    }
    if (best >= 0) { sideAction(best); return true; }
    for (const auto& [r, id] : hits)
        if (id < 0 && r.contains(x, y)) return true;
    sideAction(900);   // (SideOutside: outside the panel closes it)
    return true;
}

// Engine 9: a press on an HP box with a rarity opens / closes its affix pop-up (true = taken); a
// press elsewhere closes an open pop-up and goes on. Not asked for a box a move can be aimed at
// (boxAims). Moved out of AppShell::click.
bool BattlePanel::pressHpBox(int x, int y)
{
    for (const auto& [r, id, ours] : hpBoxRects)
    {
        if (!r.contains(x, y) || !hasDetails(id)) continue;
        openAffixPopup(affixPopup == id && !detailsHovered ? -1 : id);
        host.redraw();
        return true;
    }
    if (affixPopup >= 0) { openAffixPopup(-1); host.redraw(); }   // (a tap elsewhere closes it and goes on as usual)
    return false;
}

// Whose bars the mouse is on (-1 nobody's), while they show their details to a mouse
int BattlePanel::barsAt(QPoint at) const
{
    if (!lookShown || battleUpright || !host.game().inBattle || sideUp() || gameScreenUp() || driveHidden) return -1;
    for (const auto& [r, id, ours] : hpBoxRects)
        if (r.contains(at)) return id;
    return -1;
}

void BattlePanel::hoverBars(int id)
{
    if (id == barsHover.id) return;
    barsHover.id = id;
    barsHover.since = host.clock().nowMs();
    barsHover.waiting = true;
}

void BattlePanel::hoverEnds()
{
    barsHover.here = false;
    hoverBars(-1);
}

void BattlePanel::hoverTick()
{
    if (barsHover.here)   // (under a resting mouse one goes and another comes in: its details only if a controller wasn't used last)
    {
        const int under = barsAt(barsHover.at);
        hoverBars(under == barsHover.id || !lastInputPad ? under : -1);
    }
    if (!barsHover.waiting || host.clock().nowMs() - barsHover.since < (barsHover.id >= 0 ? HoverOpenMs : HoverCloseMs)) return;
    barsHover.waiting = false;
    if (affixPopup >= 0 && !detailsHovered) return;   // (a tap's or L's stay)
    if (affixPopup == barsHover.id) return;
    openAffixPopup(barsHover.id);
    detailsHovered = affixPopup >= 0;
    host.redraw();
}

// Sprite credits (SpriteCredits.h): a press on a battle sprite while choosing (not on a button,
// an HP box or the text box, which come first) is held: after HoldMs its card shows, and goes
// when let go (release()). Settings, Game "Hold a sprite to see its artists" off: press() doesn't
// ask.
bool BattlePanel::pressSprite(int x, int y)
{
    if (state.mode == Hidden || battleUpright) return false;
    // (>> and the round button sit over the foes' corner: a tap there is theirs (the round button
    // is asked before the battle panel: AppShell::click, D10), 2026-12-03: the
    // first >> tap of a battle started a hold on a foe's sprite instead; an HP box only counts
    // while a move can be aimed at it (nearBattleButton): else a tap on it does nothing and our own
    // back sprite, under our HP boxes, could never be held)
    // (the message box only once it's half faded in: a box still fading out over our sprite took
    // the hold on Windows, where a hidden window paints, and so fades, slowly)
    const bool textBoxUp = wideTextRect.contains(x, y) && (state.mode != Actions || msgAlpha >= 0.5);
    bool onPart = nearBattleButton(x, y) >= 0 || textBoxUp || hitFF(x, y);
    for (int i = 0; i < 4 && !onPart; i++) onPart = hitButton(i, x, y);
    for (const QPainterPath* sh : {&backShape, &shiftShape, &megaShape}) onPart = onPart || sh->contains(QPointF(x, y));
    bool inverted = false;
    const QPointF ds = topScreen.inverted(&inverted).map(QPointF(x, y));
    if (onPart || !inverted) return false;
    for (const CreditSprite& c : creditSprites)
        if (c.ds.adjusted(-4, -4, 4, 4).contains(ds))
        {
            spriteHold = SpriteHold();
            spriteHold.on = true;
            spriteHold.at = std::chrono::steady_clock::now();
            spriteHold.who = c;
            return true;
        }
    return false;
}

// The battle's own taps, last of press() (BattleApp.cpp): >>, a tap through a message (A), the
// buttons (a move acts when lifted: release()). true = taken.
// Moved out of AppShell::click.
bool BattlePanel::pressBattle(int x, int y)
{
    if (!sideUp() && !driveHidden && onFast(x, y))   // >> : the same toggle as Tab / Space / the on-screen >>
    {
        if (ffLocked) ffHintUntil = host.clock().nowMs() + 2200;   // a co-op guest: the room's host decides
        else if (inst) inst->ironFFToggleReq = true;
        host.redraw();
        return true;
    }
    if (state.mode == Hidden)
    {
        // a tap on the battle screen while a message is up: A (moves the text on); the engine's
        // closing: A whatever the message
        if (overlayVisible || faintShown || (!state.showMessage && !state.engineEnding)) return false;
        pressTapA(state.showMessage);
        return true;
    }
    // the message just gave way to the action menu (its buttons still fading up from dim) while
    // the player taps through messages: a tap now was meant for the message, not for Fight under
    // the finger; it does nothing (a first tap on a menu that has just come up still acts)
    if (state.mode == Actions && host.messageTaps().meantForMessageOnMenu()) return true;
    // "Use the next Pokemon?" came up in the place of "... fainted!": the same
    if (state.mode == UseNext && host.messageTaps().meantForMessage()) return true;
    const int b = nearBattleButton(x, y);
    if (b >= BoxButton || (state.mode == Moves && b >= 0 && b < 4))   // acts when lifted (release()); held, it shows its details
    {
        heldButton = b;
        heldShown = false;
        heldSince = std::chrono::steady_clock::now();
        return true;
    }
    if (!battleUpright)   // the sideways screen: the button under the finger, else the nearest within a fingertip
    {
        if (b < 0) return false;
        if (b == 10) { requests.push_back(ReqBack); return true; }
        if (b == 11) { requests.push_back(ReqShift); return true; }
        if (b == 12) { requests.push_back(ReqMega); return true; }
        requests.push_back(requestFor(b));
        return true;
    }
    if ((state.mode == Moves || state.mode == Targets || (state.mode == Actions && state.canBack)) && hitBack(x, y)) { requests.push_back(ReqBack); return true; }
    if (state.mode == Moves && state.canShift && hitShift(x, y)) { requests.push_back(ReqShift); return true; }
    if (state.mode == Moves && state.canMega && hitMega(x, y)) { requests.push_back(ReqMega); return true; }
    for (int i = 0; i < (state.mode == Targets ? Targets6 : 4); i++)
    {
        if (!hitButton(i, x, y)) continue;
        requests.push_back(requestFor(i));
        return true;
    }
    return false;
}

// Engine 9: in battle L walks the affix pop-ups of the Pokemon with a rarity, then closes them; the
// game never sees L meanwhile. mask: the DS's keys, active low. Moved out of AppShell::gamepad
// (Refactor 6b step 4).
void BattlePanel::padAffixWalk(u32& mask)
{
    // Engine 9: in battle L walks the affix pop-ups of the Pokemon with a rarity, then closes
    const u32 L = 1u << 9;
    if (walksAffixes())
    {
        if (~mask & affixPadLast & L)
        {
            const bool keep = detailsHovered;   // (the mouse opened these: L keeps them, the next L walks on)
            std::vector<int> ids;
            for (const Mon& m : state.targets)
                if (m.valid && hasDetails(m.id)) ids.push_back(m.id);
            auto at = std::find(ids.begin(), ids.end(), affixPopup);
            openAffixPopup(keep ? affixPopup : ids.empty() ? -1 : at == ids.end() ? ids.front() : (at + 1 == ids.end() ? -1 : *(at + 1)));
            host.redraw();
        }
        affixPadLast = mask;
        mask |= L;   // (the battle has no use for L)
    }
    else affixPadLast = mask;
}

// A tap on the battle screen (pressTapA) pressing A for the game. Moved out of AppShell::gamepad.
void BattlePanel::padTapA(u32& mask)
{
    const u32 BtnA = 1 << 0;
    // a tap on the battle screen: A down 2 frames, up 2. A tap on a message presses only while that
    // message is up: when it ended meanwhile (the menu came, the next message) the press is
    // dropped, so a tap through a battle's last message never picks Fight on the menu after it
    if (tapA > 2 && tapAOnMessage
        && (state.mode != Hidden || !state.showMessage || state.subMenu || state.replace || MessageHash(state) != tapAMsg))
    {
        IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "tap A dropped: its message ended (mode %d)", int(state.mode));
        tapA = 0;
    }
    if (tapA > 0) { if (tapA > 2) mask &= ~BtnA; tapA--; }
}

u32 BattlePanel::keepsButtons() const
{
    if (!host.game().inBattle) return 0;
    const u32 cursorKeys = DsButton::A | DsButton::B | DsButton::Right | DsButton::Left | DsButton::Up | DsButton::Down;
    return (sideUp() || driveHidden || state.mode != Hidden ? cursorKeys : 0) | (walksAffixes() ? DsButton::L : 0);
}

// The battle's own buttons, last in the shell's gamepad(): the Bag / Pokemon panel's D-pad, A and B,
// else the battle panel's cursor (each Pokemon's last pick first) and A / B as requests. pressed =
// the keys just pressed; mask = what the game gets (active low). Moved out of AppShell::gamepad.
void BattlePanel::battleButtons(u32 pressed, u32& mask)
{
    const u32 kept = keepsButtons();
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;   // (the DS's keys, active low)
    if (host.game().inBattle && (sideUp() || driveHidden))   // the Bag / Pokemon panel: the D-pad, A and B are its
    {
        if (sideUp() && !driveHidden) sidePad(pressed);
        mask |= kept;
        return;
    }
    if (!host.game().inBattle)
    {
        for (int i = 0; i < 4; i++) { lastMove[i] = lastTarget[i] = -1; lastSpecies[i] = 0; }
    }
    if (!host.game().inBattle || state.mode == Hidden) { cursorMode = Hidden; cursor = -1; return; }
    int who = state.chooser & 3;
    if (state.species != lastSpecies[who])   // a different Pokemon is choosing here now
    {
        lastSpecies[who] = state.species;
        lastMove[who] = lastTarget[who] = -1;
    }
    mask |= kept;   // the panel owns these while it's up

    if (state.mode == Moves && cursor >= 0 && cursor < 4) lastMoveRow = cursor;
    if (state.mode != cursorMode || who != cursorChooser)   // new screen (or Back: an earlier Pokemon's): its first usable button
    {
        cursorMode = state.mode;
        cursorChooser = who;
        describeCursor = lastInputPad;   // (chosen with the controller or its keys: described from the start)
        movePicked = false;
        cursor = -1;
        for (int i : {0, 1, 2, 3, AllyCentre}) if (cursorUsable(i)) { cursor = i; break; }
        if (state.mode == GiveUp) cursor = 1;   // (No: an A too many gives nothing up)
        if (state.mode == Targets)   // prefer a foe (a triple: the centre one first)
            for (int i : {1, 0, FoeCentre}) if (cursorUsable(i)) cursor = i;
        // ...or what this Pokemon picked last turn, so A, A, A repeats it
        int last = state.mode == Moves ? lastMove[who] : state.mode == Targets ? lastTarget[who] : -1;
        if (last >= 0 && cursorUsable(last) && !(state.mode == Moves && state.moves[last].pp == 0))
            cursor = last;
    }
    int before = cursor;
    if (pressed & (BtnA | Up | Down | Left | Right)) lastInputPad = true;
    if (pressed & Up) moveCursor(0, -1);
    if (pressed & Down) moveCursor(0, 1);
    if (pressed & Left) moveCursor(-1, 0);
    if (pressed & Right) moveCursor(1, 0);
    if (pressed & BtnB && (state.mode == Moves || state.mode == Targets || (state.mode == Actions && state.canBack))) requests.push_back(ReqBack);
    else if (pressed & BtnB && state.mode == GiveUp) requests.push_back(ReqAnswer + 1);
    else if (pressed & BtnA && cursorUsable(cursor))
    {
        if (cursor == CursorBack) requests.push_back(ReqBack);
        else if (cursor == CursorShift) requests.push_back(ReqShift);
        else if (cursor == CursorMega) requests.push_back(ReqMega);
        else if (state.mode == Moves) pickMove(cursor);
        else requests.push_back(requestFor(cursor));
    }
    if (cursor != before || state.cursor != cursor) { state.cursor = cursor; host.redraw(); }
}

// A number key in battle (1-9; Backspace comes as 0): a replacement, Back, Mega, Shift, a triple's
// centre target, else 1-4 = the button. true = taken. Moved out of AppShell::key (Refactor 6b step 4).
bool BattlePanel::keyBattle(int digit)
{
    if (state.replace)   // direct controls: a replacement, 1-6 = that party member comes in (as the Pokemon panel's Switch in)
    {
        if (digit < 1 || digit > 6 || !directMonOk(digit - 1)) return false;
        if (sidePanel != Side::Mon) sideOpen(Side::Mon);
        sideMon = digit - 1;
        sideAction(500);   // (SideSwitch)
        return true;
    }
    // 5 (or Backspace, sent as 0): Back on the move list and the target screen, and on a later
    // Pokemon's action menu (the previous Pokemon chooses again)
    if ((digit == 0 || digit == 5) && (state.mode == BattlePanel::Moves || state.mode == BattlePanel::Targets || (state.mode == BattlePanel::Actions && state.canBack)))
    {
        requests.push_back(ReqBack);
        return true;
    }
    if (state.mode == UseNext)   // 1 the next Pokemon, 2 run (no Back: it must be answered)
    {
        if (digit != 1 && digit != 2) return false;
        requests.push_back(ReqAnswer + digit - 1);
        return true;
    }
    if (state.mode == BattlePanel::GiveUp)   // 1 yes, 2 no; Back = no
    {
        if (digit > 2 && digit != 5) return false;
        requests.push_back(ReqAnswer + (digit == 1 ? 0 : 1));
        return true;
    }
    if (state.mode == BattlePanel::Moves && digit == 7)   // Mega Evolution on / off (battles on the engine)
    {
        if (!state.canMega) return false;
        requests.push_back(ReqMega);
        return true;
    }
    if (state.mode == BattlePanel::Moves && digit == 6)   // a triple's side Pokemon: Shift
    {
        if (!state.canShift) return false;
        requests.push_back(ReqShift);
        return true;
    }
    // (a triple's target screen: 1-4 as in a double, 6 / 7 the foe's / our centre)
    if (state.mode == BattlePanel::Targets && state.triple && (digit == 6 || digit == 7))
    {
        int i = digit == 6 ? FoeCentre : AllyCentre;
        if (!state.allowed[i]) return false;
        requests.push_back(ReqTarget + i);
        return true;
    }
    if (digit < 1 || digit > 4) return false;
    int i = digit - 1;
    switch (state.mode)
    {
    case Actions: requests.push_back(ReqAction + i); return true;
    case Moves:   if (!state.moves[i].id) return false; pickMove(i); return true;
    case Targets: if (!state.allowed[i]) return false; requests.push_back(ReqTarget + i); return true;
    default:      return false;
    }
}
