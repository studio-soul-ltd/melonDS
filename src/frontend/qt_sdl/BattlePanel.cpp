/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): the Battle panel's screens.
    The targets and cursor, the battle screen (docked, sideways and upright), the move details,
    HP boxes, affixes and the engine's data, the ability tabs, the Bag / Pokemon side panel and
    the direct controls' screens. Members of BattlePanel (BattlePanel.h), in their own file since
    Refactor 6, branch 5b (BattleScreen.cpp until Refactor 6b's branch 3).
*/

#include <QJsonArray>
#include <QJsonDocument>
#include "IronDebug.h"
#include "IronControl.h"
#include <functional>
#include <QFile>
#include <QDateTime>
#include <algorithm>
#include <cmath>
#include <cstring>

#include <QApplication>
#include <QDir>
#include <QFont>
#include <QMetaObject>
#include <QPainterPath>
#include <QLinearGradient>

#include "AffixHelp.h"
#include "TouchControls.h"
#include "TouchFrame.h"
#include "BattlePanel.h"

#include <QClipboard>
#include <QRegularExpression>
#include <QThread>
#include <QGuiApplication>
#include <QScreen>
#include "IronStickGame.h"
#include "IronEngine.h"
#include "IronFx.h"
#include "IronLeave.h"
#include "PanelStyle.h"
#include "GameData.h"
#include "SpriteCredits.h"
#include "MenuIcons.h"
#include "EmuInstance.h"
#include "Window.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "IRONDIRC_reader.h"
#include "BattlePanelParts.h"
#include "BattleDraw.h"

namespace
{
// Mode GiveUp's two buttons (requestFor: + 0 yes, + 1 no)
const char* const GiveUpLabel[2] = {"Yes", "No"};
const QColor GiveUpColour[2] = {PanelStyle::Duo::Pink, PanelStyle::Duo::Blue};
}

// Which of the 4 field positions the chosen move can target (the game's own target screen
// only offers these). Target kinds are the move data's, from battle_data.tsv.
void BattlePanel::allowTargets(State& s) const
{
    std::string kind;
    const std::optional<MoveInfo> it = moveOf(chosenMove);
    if (chosenMove && it) kind = it->target;
    if (directBallItem >= 0)   // a Poke Ball (direct controls): the foes the game says it may go to
    {
        for (int i = 0; i < Targets6; i++)
        {
            const int pos = i < 2 && s.targets[i].valid ? directPos(i) : 0xFF;
            s.allowed[i] = pos < 8 && (s.ballFoes >> pos & 1);
        }
        return;
    }
    if (s.triple) { allowTargetsTriple(s, kind); return; }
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
        s.allowed[i] = ok;
    }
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

void BattlePanel::allowTargetsTriple(State& s, const std::string& kind) const
{
    static const int allySlot[3] = {2, 3, AllyCentre};   // chooser position -> panel slot
    const int self = allySlot[s.chooser >= 0 && s.chooser < 3 ? s.chooser : 0];
    const int c = panelColumn(self);
    for (int i = 0; i < Targets6; i++)
    {
        const bool foe = i == 0 || i == 1 || i == FoeCentre;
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
        s.allowed[i] = ok;
    }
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
    case Moves:   return s.moves[i].id != 0 && !s.moves[i].locked;
    case Targets: return s.allowed[i];
    case GiveUp:  return i < 2;
    default:      return false;
    }
}

int BattlePanel::requestFor(int button) const
{
    switch (state.mode)
    {
    case Actions: return ReqAction + button;
    case Targets: return ReqTarget + button;
    case GiveUp:  return ReqAnswer + button;
    default:      return ReqMove + button;
    }
}

int BattlePanel::describedMove() const
{
    if (state.mode != Moves) return -1;
    const int slot = movePress >= 0 && moveInfoShown ? movePress : describeCursor || battleUpright ? state.cursor : -1;
    return slot >= 0 && slot < 4 && state.moves[slot].id ? slot : -1;
}

void BattlePanel::describeMove(int slot)
{
    if (describedMove() == slot) return;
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
    if (state.noTargets && state.etherMember < 0 && !movesAtOnce && describedMove() != slot) describeMove(slot);
    else requests.push_back(ReqMove + slot);
}

const char* BattlePanel::ModeName(Mode m)
{
    static const char* names[] = {"hidden", "actions", "moves", "targets", "give_up"};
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
    if (state.mode == GiveUp) { cursor = dx + dy > 0 ? 1 : 0; return; }   // (Yes, then No: beside or under it)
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


// --- drawing, in the style of the game's battle screen -------------------------------------

namespace
{
const char* TypeNames[TypeCount] = {"NORMAL", "FIGHT", "FLYING", "POISON", "GROUND", "ROCK", "BUG", "GHOST",
                                    "STEEL", "FIRE", "WATER", "GRASS", "ELECTR", "PSYCHC", "ICE", "DRAGON",
                                    "DARK", "FAIRY"};

}

using namespace PanelStyle;

namespace
{
// the selection screens' style (TextUI starter / gift screens): dark see-through boxes with a
// coloured outline, white pixel-font text with a soft shadow
void DockBox(QPainter& p, const QRectF& r, const QColor& outline, qreal s, int alpha = 200)
{
    QPainterPath path;
    path.addRoundedRect(r, 7 * s, 7 * s);
    p.fillPath(path, QColor(10, 10, 14, alpha));
    p.setPen(QPen(outline, std::max(1.5, 1.4 * s)));
    p.drawPath(path);
}
void ShadowText(QPainter& p, const QRectF& r, int flags, const QString& t, const QColor& c = QColor(248, 248, 248))
{
    qreal o = std::max(1.0, p.font().pixelSize() / 16.0);
    p.setPen(QColor(0, 0, 0, 160));
    p.drawText(r.translated(o, o), flags, t);
    p.setPen(c);
    p.drawText(r, flags, t);
}
// a 2x2 grid cell: filled rectangle (small corners) in its colour, dimmed when not usable
void DockCell(QPainter& p, const QRectF& r, const QColor& col, qreal s, bool enabled = true)
{
    QPainterPath path;
    path.addRoundedRect(r, 4 * s, 4 * s);
    p.fillPath(path.translated(0, 2 * s), QColor(0, 0, 0, 90));
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor c = enabled ? col : QColor(70, 70, 78);
    g.setColorAt(0, c.lighter(112));
    g.setColorAt(1, c.darker(118));
    p.fillPath(path, g);
    p.setPen(QPen(enabled ? c.lighter(150) : QColor(110, 110, 120), std::max(1.0, 1.0 * s)));
    p.drawPath(path);
}
}


// upright battles: the lower part of the screen as a C-Gear-style panel (black, a metal edge and
// a cyan light line along its top, a faint grid of lines)
void BattlePanel::paintBattleBackdrop(QPainter& p, const QRectF& r)
{
    const QColor cyan(64, 200, 255);
    const qreal u = r.width() / 100.0;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(r.adjusted(0, 0, 0, u * 6), u * 4, u * 4);   // (rounded only at the top)
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, QColor(40, 43, 50));          // opaque: nothing behind it shows through
    g.setColorAt(0.12, QColor(20, 22, 27));
    g.setColorAt(1, QColor(8, 9, 11));
    p.fillPath(shape, g);
    p.setClipPath(shape);
    p.setPen(QPen(QColor(64, 200, 255, 18), 1));
    for (qreal x = r.left() + u * 5; x < r.right(); x += u * 5) p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    for (qreal y = r.top() + u * 5; y < r.bottom(); y += u * 5) p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    p.setClipping(false);
    p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.5, u * 0.4)));
    p.setBrush(Qt::NoBrush);
    p.drawPath(shape);
    QPointF a(r.left() + u * 8, r.top() + u * 1.6), b(r.right() - u * 8, r.top() + u * 1.6);
    p.setPen(QPen(QColor(64, 200, 255, 70), std::max<qreal>(3, u * 1.2), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(a, b);
    p.setPen(QPen(cyan, std::max<qreal>(1.2, u * 0.35), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(a, b);
    p.restore();
}

BattlePanel::Dock BattlePanel::dock(int winW, int winH) const
{
    Dock d;
    const bool portrait = battleUpright;   // (an upright phone: paint() sets it from the window)
    // (upright: the battle's own area under the DS's view: big, filling it)
    d.s = std::max(1.0, portrait ? std::min(winW / 192.0 * 0.85, winH / 240.0) : winH / 192.0 * 0.5);
    d.unit = std::max(1, int(d.s + 0.5));
    const qreal s = d.s;
    d.gap = int(6 * s);
    // the right half of the screen's bottom, so the Pokemon on the left (yours) stay in view;
    // upright: the whole width, under the DS's view (the extra world below it)
    const int w = portrait ? int(winW - 16 * s) : int(std::min<qreal>(winW / 2.0 - 8 * s, 560 * s));
    const int x = winW - int(8 * s) - w;
    const int bottom = winH - int(8 * s);
    // HP boxes: a row per Pokemon on a side (2; a triple 3, each a little lower so it still fits
    // on a phone)
    const int rows = state.triple ? 3 : 2;
    const int gridH = int(2 * 30 * s) + d.gap, descH = int(42 * s), hpH = int(rows * (state.triple ? 38 : 44) * s) + (rows - 1) * d.gap / 2;
    d.grid = QRect(x, bottom - gridH, w, gridH);
    d.desc = QRect(x, d.grid.top() - d.gap - descH, w, descH);
    d.hp = QRect(x, d.desc.top() - d.gap - hpH, w, hpH);
    d.msg = QRect(x, d.desc.top(), w, bottom - d.desc.top());
    return d;
}

// The battle message (the game's text, names filled in), in the description + buttons' place.
void BattlePanel::paintMessage(QPainter& p, const QRect& r, const Dock& d)
{
    // the game's text (names already filled in by the game) as printed so far, a new line as a
    // space (GameData::Plain: codes dropped, the game's own symbols as look-alikes)
    const QString text = GameData::Plain(state.message, state.messageLen, ' ', state.messagePrinted);
    if (text.trimmed().isEmpty()) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    DockBox(p, r, QColor(200, 208, 224), d.s);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    p.setFont(font);
    ShadowText(p, QRectF(r).adjusted(14 * d.s, 8 * d.s, -14 * d.s, -8 * d.s), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, text);
    p.restore();
}

// HP boxes above the description in two columns: ours on the left, the foes on the right.
// Field order in state.targets: foe left, foe right, ally left, ally right.
// A status condition as a small round icon: paralysis a lightning bolt, burn a flame, freeze an
// ice cube, poison a bubble, sleep "z".
static void StatusIcon(QPainter& p, const QRectF& r, int status)
{
    static const QColor fill[6] = {QColor(), QColor(232, 192, 32), QColor(140, 140, 150), QColor(96, 196, 232), QColor(232, 104, 40), QColor(160, 80, 192)};
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = r.width(), x = r.x(), y = r.y();
    p.setPen(QPen(QColor(20, 20, 24, 200), std::max(1.0, w / 12)));
    p.setBrush(fill[status]);
    p.drawEllipse(r);
    p.setPen(Qt::NoPen);
    auto P = [&](qreal fx, qreal fy) { return QPointF(x + fx * w, y + fy * w); };
    QPainterPath g;
    switch (status)
    {
    case 1:   // paralysis: a lightning bolt
        g.moveTo(P(0.58, 0.14)); g.lineTo(P(0.30, 0.56)); g.lineTo(P(0.48, 0.56)); g.lineTo(P(0.40, 0.88));
        g.lineTo(P(0.72, 0.42)); g.lineTo(P(0.53, 0.42)); g.closeSubpath();
        p.fillPath(g, QColor(255, 255, 255));
        break;
    case 2:   // sleep: z
    {
        QPen zp(QColor(255, 255, 255), std::max(1.2, w / 9), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(zp);
        p.setBrush(Qt::NoBrush);
        QPolygonF z; z << P(0.30, 0.30) << P(0.70, 0.30) << P(0.30, 0.70) << P(0.70, 0.70);
        p.drawPolyline(z);
        break;
    }
    case 3:   // freeze: an ice cube (a square with a shine)
    {
        QRectF cube(P(0.27, 0.27), P(0.73, 0.73));
        QPainterPath cp; cp.addRoundedRect(cube, w * 0.07, w * 0.07);
        p.fillPath(cp, QColor(236, 250, 255));
        p.setPen(QPen(QColor(60, 140, 190), std::max(1.0, w / 14)));
        p.drawPath(cp);
        p.drawLine(P(0.36, 0.40), P(0.46, 0.34));
        break;
    }
    case 4:   // burn: a flame
        g.moveTo(P(0.50, 0.14));
        g.cubicTo(P(0.66, 0.36), P(0.80, 0.50), P(0.72, 0.68));
        g.cubicTo(P(0.66, 0.84), P(0.34, 0.86), P(0.28, 0.68));
        g.cubicTo(P(0.22, 0.50), P(0.40, 0.42), P(0.40, 0.30));
        g.cubicTo(P(0.46, 0.38), P(0.50, 0.30), P(0.50, 0.14));
        p.fillPath(g, QColor(255, 236, 120));
        break;
    case 5:   // poison: bubbles
        p.setBrush(QColor(236, 210, 255));
        p.drawEllipse(QRectF(P(0.24, 0.40), P(0.60, 0.76)));
        p.drawEllipse(QRectF(P(0.52, 0.24), P(0.76, 0.48)));
        p.setBrush(QColor(255, 255, 255, 220));
        p.drawEllipse(QRectF(P(0.32, 0.46), P(0.40, 0.54)));
        break;
    }
    p.restore();
}

// ---------------------------------------------------------------------------------------------
// Engine 7: the panel reads the engine (docs/BATTLE_ENGINE.md "Engine 7: the panel reads the
// engine"). In battles on the engine the host works out, when we're asked to choose, everything
// the panel shows about the matchups: duo_link_panel's JSON (IronEngine::PanelJson). Here it goes
// into the State (so a change redraws, like everything else the panel reads):
//  - each Pokemon on the field: its types now, status, stat stages (only while we choose: during
//    a turn the engine is already at the end of it while the game still plays it out);
//  - for each of our moves and each Pokemon on the field: whether the move reaches it, the
//    multiplier (abilities and type changes counted) and the damage range as % of its HP;
//  - the field strip's three lines.
// Nothing here reveals what the player can't see: the host's numbers come from what the player
// knows (a foe's hidden item / EVs / ability are a fair estimate, panel.rs). Battles on the game's
// own code (link battles, IRON_ENGINE_BATTLES=0) keep the RAM path: s.engine stays false.

// The game's battle position of each panel target slot (State::targets): a double / single (foe
// left = the foes' 2nd = 3, foe right = 1, ours 0 / 2) and a triple (foe left 5, foe right 1,
// ally left 0, ally right 4, foe centre 3, ally centre 2: readTargets' order).
static const int EnginePosDouble[6] = {3, 1, 0, 2, -1, -1};
static const int EnginePosTriple[6] = {5, 1, 0, 4, 3, 2};

// "Vise Grip" -> "visegrip" (battler's ids), to check the engine's move slot is the game's.
static QString EngineId(const std::string& name)
{
    QString out;
    for (QChar c : QString::fromStdString(name)) if (c.isLetterOrNumber() && c.unicode() < 128) out += c.toLower();
    return out;
}

// The field strip's words for an engine effect id ("rainweather" -> "Rain"), with its turns left
// or layers.
static QString EngineEffect(const QJsonObject& e)
{
    static const std::map<QString, const char*> names = {
        {"rainweather", "Rain"}, {"heavyrainweather", "Heavy rain"}, {"harshsunlight", "Sun"},
        {"extremelyharshsunlight", "Harsh sun"}, {"sandstormweather", "Sandstorm"}, {"hailweather", "Hail"},
        {"snowweather", "Snow"}, {"strongwinds", "Strong winds"}, {"electricterrain", "Electric Terrain"},
        {"grassyterrain", "Grassy Terrain"}, {"mistyterrain", "Misty Terrain"}, {"psychicterrain", "Psychic Terrain"},
        {"trickroom", "Trick Room"}, {"gravity", "Gravity"}, {"magicroom", "Magic Room"}, {"wonderroom", "Wonder Room"},
        {"mudsport", "Mud Sport"}, {"watersport", "Water Sport"}, {"fairylock", "Fairy Lock"}, {"iondeluge", "Ion Deluge"},
        {"tailwind", "Tailwind"}, {"reflect", "Reflect"}, {"lightscreen", "Light Screen"}, {"auroraveil", "Aurora Veil"},
        {"safeguard", "Safeguard"}, {"mist", "Mist"}, {"stealthrock", "Stealth Rock"}, {"spikes", "Spikes"},
        {"toxicspikes", "Toxic Spikes"}, {"stickyweb", "Sticky Web"}, {"quickguard", "Quick Guard"},
        {"wideguard", "Wide Guard"}, {"luckychant", "Lucky Chant"}, {"craftyshield", "Crafty Shield"},
        {"matblock", "Mat Block"}, {"gmaxsteelsurge", "Steelsurge"}};
    const QString id = e["id"].toString();
    auto it = names.find(id);
    QString t = it != names.end() ? QString::fromUtf8(it->second) : id;
    if (e.contains("layers") && e["layers"].toInt() > 1) t += QString::fromUtf8(" ×%1").arg(e["layers"].toInt());
    if (e.contains("turns") && e["turns"].toInt() > 0) t += QString(" %1").arg(e["turns"].toInt());
    return t;
}

QString BattlePanel::TierName(int rarity)
{
    static const char* names[5] = {"", "Trained", "Gifted", "Champion", "Legendary"};
    return rarity >= 1 && rarity <= 4 ? QString(names[rarity]) : QString();
}

QColor BattlePanel::TierColor(int rarity)
{
    switch (rarity)
    {
    case 1: return PanelStyle::Duo::Green;
    case 2: return PanelStyle::Duo::Blue;
    case 3: return PanelStyle::Duo::Pink;
    case 4: return PanelStyle::Duo::Amber;
    default: return QColor(248, 248, 248);
    }
}

// Level sync (Duotone docs/PARTY_TIER.md "Built: branch 4", decision Q6): a Pokemon above its
// player's level cap battles at the cap, and its HP box says so with a small "Synced" mark, so a
// player knows why their Lv 30 shows Lv 17. Which ones: the engine's host decides (each player's
// own cap; a guest's game gets the host's marks from its side), read with the affixes.
// (the mark is a neutral BattleDraw::Chip: the tier words own the colours)
const QString BattlePanel::SyncedWord = QStringLiteral("SYNCED");

void BattlePanel::applySynced(NDS* nds, State& s)
{
    if (!(s.inBattle || s.battleLoaded))
    {
        syncedIds.clear();
        syncedJson.clear();
        return;
    }
    if (--syncedRefresh <= 0)   // (every 10 frames, as the affixes)
    {
        syncedRefresh = 10;
        std::string j = IronEngine::SyncedJson(nds);
        if (j != syncedJson)
        {
            syncedJson = j;
            syncedIds.clear();
            for (const QJsonValue& v : QJsonDocument::fromJson(QByteArray::fromStdString(j)).array()) syncedIds.insert(v.toInt());
        }
    }
    for (Mon& m : s.targets) m.synced = m.valid && syncedIds.count(m.id) > 0;
}

// Engine 9 (docs/BATTLE_ENGINE.md "Engine 9: affixes"): the host's view of the battle's rarities
// (IronEngine::AffixJson: every Pokemon with a rarity, ours with all its affixes, a foe's once they
// showed themselves). Each Pokemon on the field gets its tier for the HP box, and a send-out message
// ("A wild Lillipup appeared!", "Cheren sent out Herdier!", "Go! Tepig!") gets the tier word before
// the name ("A wild Gifted Lillipup appeared!"). The message is the game's own text, read every frame,
// so the word is put in again each frame (never twice).
void BattlePanel::applyAffixes(NDS* nds, State& s)
{
    if (!(s.inBattle || s.battleLoaded))
    {
        if (!affixInfo.empty()) { affixInfo.clear(); affixJson.clear(); }
        openAffixPopup(-1);
        return;
    }
    if (--affixRefresh <= 0)
    {
        affixRefresh = 10;
        std::string j = IronEngine::AffixJson(nds);
        if (j != affixJson)
        {
            affixJson = j;
            affixInfo.clear();
            for (const QJsonValue& v : QJsonDocument::fromJson(QByteArray::fromStdString(j)).array())
            {
                QJsonObject o = v.toObject();
                AffixInfo a;
                a.rarity = o["rarity"].toInt();
                a.species = (u16)o["species"].toInt();
                a.nickname = o["nickname"].toString();
                a.affixes = AffixLines::ReadView(o["affixes"].toArray(), o["numbers"].toArray(), [](const QString& shown) -> std::optional<AffixLines::Words> {
                    const auto def = AffixScreens::affixByName(shown);
                    if (!def) return std::nullopt;
                    return AffixLines::Words{def->prefix, def->weight, def->name, def->text};
                });
                affixInfo[o["id"].toInt()] = a;
            }
        }
    }
    if (champDemo.champion())   // Bianca's demo: its Purrloin is a Champion (BiancaLesson.h; only the words, no affixes)
    {
        AffixInfo a;
        a.rarity = 3;
        a.species = (u16)champDemo.species();
        affixInfo.emplace(0xFE, a);
    }
    if (affixInfo.empty()) return;
    for (Mon& m : s.targets)
    {
        auto it = m.valid ? affixInfo.find(m.id) : affixInfo.end();
        m.rarity = it != affixInfo.end() ? (u8)it->second.rarity : 0;
    }
    if (!s.showMessage || s.messageLen <= 0) return;
    QString msg = QString::fromUtf16(reinterpret_cast<const char16_t*>(s.message), s.messageLen);
    // (the words are matched with the game's line breaks (0xFFFE) read as spaces: a single battle's
    // "Youngster Pedro sent\nout Herdier!" breaks inside "sent out"; same length, so places match)
    const QString flat = FlatText(msg);
    static const char* sendOut[] = {"appeared", "sent out", "Go! ", "Go for it", "You're in charge", "Get 'em",
                                    "Hang in there", "Do it", "withdrew"};
    bool isSendOut = false;
    for (const char* k : sendOut) isSendOut |= flat.contains(QString::fromUtf8(k));
    if (!isSendOut) return;
    // Whose Pokemon it names: the player's own words ("Go! X!", "Go for it, X!") only ours
    // (client 0: battle IDs 0-5), a trainer's "sent out" / "withdrew" and a wild "appeared" only
    // the others' (card azngzijr: a foe's Gifted Stoutland made our plain one "Go! Gifted Stoutland!")
    const bool playerWords = !flat.contains(QLatin1String("sent out")) && !flat.contains(QLatin1String("withdrew"))
                             && !flat.contains(QLatin1String("appeared"));
    bool changed = false;
    // (two of one name, "Patrat and Patrat": each takes its own place in turn, by battle ID; names
    // come after "sent out" / "Go!": the trainer's own name before them may hold one, "Old Statue Dialga")
    std::map<QString, int> from;
    const int namesFrom = SendOutNamesFrom(flat);
    for (const auto& [id, a] : affixInfo)
    {
        if ((id / 6 == 0) != playerWords) continue;
        QString name = a.nickname.isEmpty() ? displayName(a.species, nullptr) : a.nickname;
        QString tier = TierName(a.rarity);
        if (name.isEmpty() || tier.isEmpty()) continue;
        int at = FlatText(msg).indexOf(name, std::max(from[name], namesFrom));
        if (at < 0) continue;
        bool tagged = false;
        for (int r = 1; r <= 4; r++)
        {
            const QString t = TierName(r) + " ";
            if (at >= t.size() && FlatText(msg).mid(at - t.size(), t.size()) == t) tagged = true;
        }
        if (!tagged)
        {
            msg.insert(at, tier + " ");
            // (the game's printer counts the game's own text: a word put in where it has printed
            // to moves its count on with it, or the end of the message was never shown)
            if (s.messagePrinted >= at) s.messagePrinted += int(tier.size()) + 1;
            at += tier.size() + 1;
            changed = true;
        }
        from[name] = at + name.size();
    }
    if (!changed) return;
    s.messageLen = std::min<int>(msg.size(), 255);
    for (int i = 0; i < s.messageLen; i++) s.message[i] = msg[i].unicode();
}

void BattlePanel::applyEngine(NDS* nds, State& s)
{
    if (!s.inBattle) caughtPlaces = 0;
    if (!ram.engineMons || !s.inBattle) return;
    const int* pos = s.triple ? EnginePosTriple : EnginePosDouble;
    const int n = s.triple ? Targets6 : 4;
    // a foe caught while the other fights on (balls in wild doubles): the game names its place as
    // the ball closes and keeps it there at 0 HP: no HP box (it isn't fainted). As the game has them
    // now, not added up: a state loaded from before a catch takes it back
    if (dirc.addr()) caughtPlaces = Rd8(nds, dirc.addr() + Dirc::OffCaughtFoes);
    for (int i = 0; i < n; i++)
        if (pos[i] >= 0 && (caughtPlaces >> pos[i] & 1) && s.targets[i].hp == 0) s.targets[i].valid = false;
    if (s.mode == Hidden || s.subMenu) return;
    const std::string j = IronEngine::PanelJson(nds);
    if (j.empty()) return;   // (not hosted here, or still being worked out)
    if (j != engineJson)
    {
        engineJson = j;
        engineDoc = QJsonDocument::fromJson(QByteArray::fromStdString(j)).object();
    }
    if (engineDoc.isEmpty()) return;
    const QJsonArray mons = engineDoc["mons"].toArray();
    auto monAt = [&](int p) {
        for (const QJsonValue& v : mons) if (v.toObject()["pos"].toInt() == p) return v.toObject();
        return QJsonObject();
    };
    // the Pokemon on the field as the engine has them now
    for (int i = 0; i < n; i++)
    {
        if (!s.targets[i].valid || pos[i] < 0) continue;
        const QJsonObject m = monAt(pos[i]);
        if (m.isEmpty()) continue;
        const QJsonArray types = m["types"].toArray();
        if (!types.isEmpty())
        {
            s.targets[i].types[0] = u8(types[0].toInt());
            s.targets[i].types[1] = u8(types.size() > 1 ? types[1].toInt() : types[0].toInt());
        }
        const QString st = m["status"].toString();
        s.targets[i].status = st == "par" ? 1 : st == "slp" ? 2 : st == "frz" ? 3 : st == "brn" ? 4 : (st == "psn" || st == "tox") ? 5 : 0;
        const QJsonArray b = m["boosts"].toArray();
        for (int k = 0; k < 7 && k < b.size(); k++) s.targets[i].stages[k] = u8(std::clamp(b[k].toInt() + 6, 0, 12));
    }
    s.engine = true;
    // The new-game settings may have turned the numbers off for this save (NewGameSetup: no field
    // strip, no effectiveness, no damage ranges, no substitute / Disguise tags); what the targets
    // reach still comes from the engine, so the target screen stays right.
    const bool numbers = !(host.game().gameSettings & NewGameSetup::NoNumbers);
    // the field strip: weather / terrain / field-wide, then each side's
    if (numbers)
    {
        const QJsonObject f = engineDoc["field"].toObject();
        QStringList all, sides[2];
        if (f.contains("weather")) all << EngineEffect(f["weather"].toObject());
        if (f.contains("terrain")) all << EngineEffect(f["terrain"].toObject());
        for (const QJsonValue& v : f["field"].toArray()) all << EngineEffect(v.toObject());
        const QJsonArray sa = f["sides"].toArray();
        for (int k = 0; k < 2 && k < sa.size(); k++)
            for (const QJsonValue& v : sa[k].toArray()) sides[k] << EngineEffect(v.toObject());
        auto put = [](char* out, const QStringList& l) {
            const QByteArray u = l.join(QString::fromUtf8(" · ")).toUtf8();
            std::snprintf(out, 96, "%s", u.constData());
        };
        put(s.fieldAll, all);
        put(s.fieldOurs, sides[0]);
        put(s.fieldTheirs, sides[1]);
    }
    // the chooser's moves against each Pokemon on the field (an Ether's list: another Pokemon's, not for attacking)
    if (s.etherMember >= 0) return;
    const int place = s.triple ? (s.chooser == 0 ? 0 : s.chooser == 1 ? 2 : 1) : ram.tagLayout ? 0 : (s.chooser & 1);
    QJsonObject ch;
    for (const QJsonValue& v : engineDoc["choosers"].toArray()) if (v.toObject()["place"].toInt() == place) ch = v.toObject();
    if (ch.isEmpty()) return;
    const QJsonArray moves = ch["moves"].toArray();
    for (int k = 0; k < 4; k++)
    {
        if (!s.moves[k].id) continue;
        QJsonObject em;
        for (const QJsonValue& v : moves) if (v.toObject()["slot"].toInt() == k) em = v.toObject();
        if (em.isEmpty()) continue;
        const std::optional<MoveInfo> mi = moveOf(s.moves[k].id);
        if (mi && EngineId(mi->name) != em["id"].toString()) continue;   // (not the same move: trust nothing)
        // the engine's own refusals greyed as the game's (Taunt, Disable): any rule that disables a
        // move (a dungeon run's No Reset, Hesitant, Off Guard)
        if (em["disabled"].toBool()) s.moves[k].locked = true;
        const bool fixed = em["fixed"].toBool();
        for (const QJsonValue& tv : em["targets"].toArray())
        {
            const QJsonObject t = tv.toObject();
            for (int i = 0; i < n; i++)
            {
                if (pos[i] != t["pos"].toInt()) continue;
                EngineCell& c = s.cells[k][i];
                c.flags = 0;
                if (t["reach"].toBool()) c.flags |= 2;
                if (!numbers) continue;
                if (t["blocked"].toBool()) c.flags |= CellBlocked;
                if (t["disguise"].toBool()) c.flags |= CellDisguise;
                if (t["sub"].toBool()) c.flags |= CellSub;
                if (t["breaks"].toBool()) c.flags |= CellBreaks;
                if (t["can_break"].toBool()) c.flags |= CellCanBreak;
                if (t.contains("eff")) { c.flags |= 32; c.eff4 = s8(std::lround(t["eff"].toDouble() * 4)); }
                if (t.contains("min_pct"))
                {
                    c.flags |= 1;
                    c.minPct10 = u16(std::lround(t["min_pct"].toDouble() * 10));
                    c.maxPct10 = u16(std::lround(t["max_pct"].toDouble() * 10));
                    if (t["ko"].toBool()) c.flags |= 4;
                    if (t["can_ko"].toBool()) c.flags |= 8;
                    if (fixed) c.flags |= 16;
                }
            }
        }
    }
    // the target screen: the Pokemon the chosen move reaches, by the engine's own rule (a
    // damaging move; status moves keep allowTargets' kinds, the user's own slot isn't a target here)
    if (s.mode == Targets)
    {
        int slot = -1;
        for (int k = 0; k < 4; k++) if (chosenMove && s.moves[k].id == chosenMove) slot = k;
        const std::optional<MoveInfo> mi = moveOf(chosenMove);
        // (a random foe's move: the game's screen takes only the user's own button: allowTargets)
        if (slot >= 0 && mi && mi->category != "status" && (s.triple || mi->target != "random_foe"))
        {
            bool any = false;
            for (int i = 0; i < n; i++) any |= (s.cells[slot][i].flags & 2) != 0;
            if (any) for (int i = 0; i < n; i++) s.allowed[i] = s.targets[i].valid && (s.cells[slot][i].flags & 2);
        }
    }
}

// The move list's line for move `slot`: what it does to each Pokemon it reaches (the foes first),
// e.g. "Bronzor x0 · Vaporeon 38-46% · Blastoise x4 74-90%". Empty = nothing to say.
QString BattlePanel::engineRanges(int slot) const
{
    if (slot < 0 || slot > 3) return QString();
    const std::vector<int> order = state.triple ? std::vector<int>{0, FoeCentre, 1, 2, AllyCentre, 3} : std::vector<int>{0, 1, 2, 3};
    QStringList parts;
    for (int i : order)
    {
        const EngineCell& c = state.cells[slot][i];
        if (!state.targets[i].valid || !(c.flags & 2) || !(c.flags & (1 | 32 | CellBlocked | CellDisguise))) continue;
        QString t = displayName(state.targets[i].species, state.targets[i].nick);
        if (c.flags & (CellBlocked | CellDisguise | CellSub)) { parts << t + " " + engineTag(c); continue; }
        const int e = (c.flags & 32) ? c.eff4 : 4;
        if (e == 0) { parts << t + QString::fromUtf8(" ×0"); continue; }
        if (e == 16) t += QString::fromUtf8(" ×4");
        else if (e == 8) t += QString::fromUtf8(" ×2");
        else if (e == 2) t += QString::fromUtf8(" ×½");
        else if (e == 1) t += QString::fromUtf8(" ×¼");
        if (c.flags & 1)
        {
            if (c.flags & 4) t += " KO";
            else if (c.flags & 16 || c.minPct10 == c.maxPct10) t += QString(" %1%").arg(int(c.maxPct10 / 10.0 + 0.5));
            else t += QString::fromUtf8(" %1–%2%").arg(int(c.minPct10 / 10.0 + 0.5)).arg(int(c.maxPct10 / 10.0 + 0.5));
        }
        parts << t;
    }
    return parts.join(QString::fromUtf8(" · "));
}

// A cell's words when a substitute or Disguise is in the way (Engine 7): "x2 breaks sub",
// "x½ 40–48% of sub", "blocked" (a status move the substitute stops), "Disguise" (the first hit
// does nothing); else the effectiveness and range as before.
QString BattlePanel::engineTag(const EngineCell& c)
{
    if (c.flags & CellDisguise) return "Disguise";
    if (c.flags & CellBlocked) return "blocked";
    QString eff;
    if (c.flags & 32)
        switch (c.eff4)
        {
        case 16: eff = QString::fromUtf8("\u00d74 "); break;
        case 8: eff = QString::fromUtf8("\u00d72 "); break;
        case 2: eff = QString::fromUtf8("\u00d7\u00bd "); break;
        case 1: eff = QString::fromUtf8("\u00d7\u00bc "); break;
        case 0: return QString::fromUtf8("\u00d70");
        default: break;
        }
    if (!(c.flags & CellSub) || !(c.flags & 1)) return eff.trimmed();
    if (c.flags & CellBreaks) return eff + "breaks sub";
    const int lo = int(c.minPct10 / 10.0 + 0.5), hi = int(c.maxPct10 / 10.0 + 0.5);
    return eff + (lo == hi ? QString("%1% of sub").arg(hi) : QString::fromUtf8("%1\u2013%2% of sub").arg(lo).arg(hi));
}

// The field strip: a thin box right above the HP boxes, our side's effects on the left (blue),
// the weather / field in the middle, the foes' side on the right (red). Only what is up.
void BattlePanel::paintFieldStrip(QPainter& p, const Dock& d)
{
    const QString all = QString::fromUtf8(state.fieldAll), ours = QString::fromUtf8(state.fieldOurs), theirs = QString::fromUtf8(state.fieldTheirs);
    if (all.isEmpty() && ours.isEmpty() && theirs.isEmpty()) return;
    const qreal s = d.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = p.font();
    PanelStyle::SetGameFont(f, std::max(8, 12 * d.unit));
    p.setFont(f);
    QFontMetricsF fm(f);
    const qreal h = 20 * s;
    QRectF strip(d.hp.x(), d.hp.top() - d.gap / 2.0 - h, d.hp.width(), h);
    // three chips, each only as wide as its text (the middle one centred)
    auto chip = [&](const QString& t, const QColor& col, int align) {
        if (t.isEmpty()) return;
        // (the sides share the width with the middle chip when there is one, else half each)
        const qreal cap = align == Qt::AlignHCenter ? strip.width() / 2.2 : all.isEmpty() ? strip.width() / 2 - 4 * s : strip.width() / 3.2;
        const qreal w = std::min(fm.horizontalAdvance(t) + 16 * s, cap);
        qreal x = align == Qt::AlignLeft ? strip.x() : align == Qt::AlignRight ? strip.right() - w : strip.center().x() - w / 2;
        QRectF r(x, strip.y(), w, h);
        DockBox(p, r, col, s);
        ShadowText(p, r.adjusted(8 * s, 0, -8 * s, 0), Qt::AlignCenter, fm.elidedText(t, Qt::ElideRight, w - 16 * s), QColor(240, 242, 248));
    };
    chip(ours, QColor(72, 136, 232), Qt::AlignLeft);
    chip(all, QColor(200, 208, 224), Qt::AlignHCenter);
    chip(theirs, QColor(224, 80, 64), Qt::AlignRight);
    p.restore();
}

void BattlePanel::paintHPBoxes(QPainter& p, const Dock& d)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = d.s;
    // two columns (ours left, foes right), one row per Pokemon on the field (3 in a triple)
    const int rows = state.triple ? 3 : 2;
    const int gap = d.gap, bw = (d.hp.width() - gap) / 2, vgap = gap / 2, bh = (d.hp.height() - (rows - 1) * vgap) / rows;
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    QFont small = font;
    PanelStyle::SetGameFont(small, std::max(8, 12 * d.unit));

    auto box = [&](const Mon& m, int x, int row, bool ours) {
        if (!m.valid) return;
        QRectF r(x, d.hp.y() + row * (bh + vgap), bw, bh);
        if (picture != AppPicture::Recording) hpBoxRects.push_back({r, m.id, ours});   // (moved into window pixels after paintBattle)
        const QColor side = ours ? QColor(72, 136, 232) : QColor(224, 80, 64);
        DockBox(p, r, side, s);
        QRectF in = r.adjusted(8 * s, 3 * s, -8 * s, -4 * s);
        bool fainted = m.hp == 0;
        QString name = displayName(m.species, m.nick);
        p.setFont(font);
        // rows: name / HP bar / stat stage chips
        const qreal lineH = in.height() * 0.40, barH = in.height() * 0.27;
        QRectF top(in.x(), in.y(), in.width(), lineH);
        QString lv = m.level ? QString("Lv%1").arg(m.level) : QString();
        qreal lvW = QFontMetricsF(small).horizontalAdvance(lv) + 4 * s;
        if (m.synced)   // level sync: the "Synced" mark left of the level (lvW grows to hold it)
        {
            const qreal size = std::max<qreal>(8, 10 * d.unit), w = BattleDraw::ChipWidth(p, SyncedWord, size);
            BattleDraw::Chip(p, QRectF(in.right() - lvW - w, top.center().y() - size * 0.7, w, size * 1.4), SyncedWord, size);
            lvW += w + 4 * s;
        }
        // status: an icon before the level (FNT in words)
        const bool statusIcon = !fainted && m.status >= 1 && m.status <= 5;
        const qreal iconD = std::min(lineH * 0.9, 15 * s);
        qreal tagW = fainted ? QFontMetricsF(small).horizontalAdvance("FNT") + 8 * s : statusIcon ? iconD + 4 * s : 0;
        // Engine 9: the rarity's tier word after the name, in the tier's colour
        const QString tier = TierName(m.rarity);
        qreal tierW = tier.isEmpty() ? 0 : QFontMetricsF(small).horizontalAdvance(tier) + 6 * s;
        QString shown = QFontMetricsF(font).elidedText(name, Qt::ElideRight, in.width() - lvW - tagW - tierW - 4 * s);
        ShadowText(p, top, Qt::AlignLeft | Qt::AlignVCenter, shown, fainted ? QColor(150, 150, 156) : QColor(248, 248, 248));
        if (!tier.isEmpty())
        {
            qreal nameW = QFontMetricsF(font).horizontalAdvance(shown);
            p.setFont(small);
            ShadowText(p, QRectF(top.x() + nameW + 5 * s, top.y(), tierW, top.height()), Qt::AlignLeft | Qt::AlignVCenter, tier,
                       fainted ? QColor(150, 150, 156) : TierColor(m.rarity));
            p.setFont(font);
        }
        p.setFont(small);
        ShadowText(p, top, Qt::AlignRight | Qt::AlignVCenter, lv, QColor(210, 214, 224));
        if (fainted)
        {
            QRectF tr(in.right() - lvW - tagW, top.center().y() - 6 * s, tagW - 3 * s, 12 * s);
            QPainterPath tp;
            tp.addRoundedRect(tr, 3 * s, 3 * s);
            p.fillPath(tp, QColor(110, 110, 110));
            p.setPen(Qt::white);
            p.drawText(tr, Qt::AlignCenter, "FNT");
        }
        else if (statusIcon)
            StatusIcon(p, QRectF(in.right() - lvW - iconD - 2 * s, top.center().y() - iconD / 2, iconD, iconD), m.status);
        // HP bar, and our HP in numbers
        float frac = m.maxHP ? float(m.hp) / m.maxHP : 0;
        QString hpText = ours ? QString("%1/%2").arg(m.hp).arg(m.maxHP) : QString();
        qreal hpW = ours ? QFontMetricsF(small).horizontalAdvance(hpText) + 6 * s : 0;
        QRectF barRow(in.x(), in.y() + lineH, in.width(), barH);
        QRect bar(int(barRow.x()), int(barRow.center().y() - 3 * s), int(barRow.width() - hpW), int(6 * s));
        HPBar(p, bar, frac);
        p.setFont(small);   // (HPBar draws its label in a tiny font)
        if (ours) ShadowText(p, barRow, Qt::AlignRight | Qt::AlignVCenter, hpText, QColor(230, 234, 242));
        // stat stages, as the games count them: +1 .. +6 green, -1 .. -6 red
        static const char* stageNames[7] = {"Atk", "Def", "SpA", "SpD", "Spe", "Acc", "Eva"};
        QFont chipF = small;
        PanelStyle::SetGameFont(chipF, std::max(8, 11 * d.unit));
        p.setFont(chipF);
        QFontMetricsF cfm(chipF);
        const qreal chipH = std::min(in.bottom() - barRow.bottom(), 13 * s);
        qreal cx = in.x();
        for (int k = 0; k < 7 && !fainted; k++)
        {
            int st = int(m.stages[k]) - 6;
            if (!st) continue;
            QString txt = QString("%1%2%3").arg(stageNames[k]).arg(st > 0 ? "+" : QString::fromUtf8("\u2212")).arg(std::abs(st));
            qreal cw = cfm.horizontalAdvance(txt) + 8 * s;
            if (cx + cw > in.right()) break;   // no room: the rest are left out
            QRectF chip(cx, barRow.bottom() + (in.bottom() - barRow.bottom() - chipH) / 2, cw, chipH);
            QPainterPath cp;
            cp.addRoundedRect(chip, chipH / 2, chipH / 2);
            p.fillPath(cp, st > 0 ? QColor(46, 150, 72) : QColor(196, 52, 52));
            ShadowText(p, chip, Qt::AlignCenter, txt, QColor(255, 255, 255));
            cx = chip.right() + 3 * s;
        }
    };
    // ours on the left, foes on the right (their 1st, on the right of the field, first like the
    // game's boxes); a triple in party order: ours left, centre, right, the foe's right, centre, left
    std::vector<const Mon*> foes, ours;
    const std::vector<int> foeOrder = state.triple ? std::vector<int>{1, FoeCentre, 0} : std::vector<int>{1, 0};
    const std::vector<int> ourOrder = state.triple ? std::vector<int>{2, AllyCentre, 3} : std::vector<int>{2, 3};
    for (int i : foeOrder) if (state.targets[i].valid) foes.push_back(&state.targets[i]);
    for (int i : ourOrder) if (state.targets[i].valid) ours.push_back(&state.targets[i]);
    // fewer than the rows: they sit in the lower rows, next to the buttons
    for (size_t i = 0; i < ours.size(); i++) box(*ours[i], d.hp.x(), int(i + rows - ours.size()), true);
    for (size_t i = 0; i < foes.size(); i++) box(*foes[i], d.hp.right() + 1 - bw, int(i + rows - foes.size()), false);
    p.restore();
    paintAffixPopup(p, d);
}

// Engine 9 (docs/BATTLE_ENGINE.md "Engine 9" -> "On the summary, party and battle screens"): the
// affix pop-up above the HP boxes: "Champion Lillipup", then each affix the player may see (ours
// all, a foe's once it showed itself: IronEngine::AffixJson) with what it does (src/affixes.json via
// battle_data.tsv A lines), prefixes blue, suffixes pink; for a foe how many of its tier's count
// have shown.
QString BattlePanel::affixWho(const AffixInfo& a) const
{
    return a.nickname.isEmpty() ? displayName(a.species, nullptr) : GameData::Name(a.nickname);
}

void BattlePanel::openAffixPopup(int id)
{
    if (id != affixPopup || id < 0) { affixAsked.reset(); affixAsked.setPlaces({}); }
    affixPopup = id;
}

bool BattlePanel::affixNumbers(int affix) const { return host.affixKey().held || affixAsked.numbers(affix); }

void BattlePanel::paintAffixPopup(QPainter& p, const Dock& d)
{
    if (affixPopup < 0) return;
    auto it = affixInfo.find(affixPopup);
    if (it == affixInfo.end() || it->second.rarity <= 0) return;
    const AffixInfo& a = it->second;
    const qreal s = d.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont head = p.font(), name = p.font(), text = p.font();
    PanelStyle::SetGameFont(head, 16 * d.unit);
    int nameSize = std::max(8, 13 * d.unit), textSize = std::max(8, 11 * d.unit);
    const qreal pad = 10 * s, colGap = 10 * s;
    static const int lo[5] = {0, 1, 2, 4, 6}, hi[5] = {0, 2, 4, 6, 8};
    const int rar = std::clamp(a.rarity, 1, 4);
    QString foot = affixPopupOurs ? QString() : a.affixes.empty()
        ? QString("No affix shown yet (%1–%2 hidden)").arg(lo[rar]).arg(hi[rar])
        : QString("%1 shown of %2–%3").arg(a.affixes.size()).arg(lo[rar]).arg(hi[rar]);
    // ours: how to see the numbers, in the foot's place
    const bool help = std::any_of(a.affixes.begin(), a.affixes.end(), [](const AffixLines::Line& l) { return l.shown(true).numbers; });
    // The room above the HP boxes: all of it on a PC; on a phone it stops below R / fast forward
    // (the top ~27% of the window's right column). A list that doesn't fit goes into two columns:
    // on a PC the card widens to the left, over the battle; on a phone it becomes a card in the
    // middle of the window (2026-12-01: a Legendary's eight affixes ran off the top of the phone's
    // screen, over R and the menu button); then smaller text.
    const bool phone = PhoneLayout() && picture != AppPicture::Recording;
    // the sideways battle screen: a foe's pop-up under the foes' row (right-aligned, down to the
    // buttons), ours above our row (left-aligned, up to below the round button, top left there)
    const bool wide = d.wide, below = wide && !affixPopupOurs;
    const QRectF anchor = !wide ? QRectF(d.hp) : affixPopupOurs ? d.ourHp : d.foeHp;
    const qreal belowTop = d.foeHp.bottom() + 40 * d.k;
    qreal minTop = phone && !wide ? (d.grid.bottom() + 8 * s) * 0.27 : 0;
    if (wide && !paintWin.isEmpty())
    {
        const int H = paintWin.height(), btn = std::max(24, int(std::max(28, int(H * 0.085)) * 0.75)), m = int(H * 0.03);
        minTop = m + btn + 6 + TouchControls::CornerMargin() * 0.5 - battleOff.y();
    }
    // on a PC the round button sits at the window's top right in battle (RoundMenu): a pop-up that
    // reaches above its bottom keeps left of it (2026-12-01: at a big window two columns reached the
    // top, under it). btnLeft / btnBottom in this painter's coordinates.
    qreal btnLeft = 1e9, btnBottom = -1e9;
    if (!phone && !wide && !paintWin.isEmpty())
    {
        const int H = paintWin.height(), W = paintWin.width();
        const int btn = std::max(24, int(std::max(28, int(H * 0.085)) * 0.75)), m = int(H * 0.03);
        btnLeft = W - btn - m - 6 - battleOff.x();
        btnBottom = m + btn + 6 - battleOff.y();
    }
    const qreal room = below ? d.H - (576 - 300) * d.k - belowTop : anchor.top() - d.gap - minTop;
    QRectF bigCard;   // (the phone's middle card, in this painter's coordinates)
    if (phone && !paintWin.isEmpty())
        bigCard = QRectF(PhoneCard(TouchControls::FullArea(paintWin.width(), paintWin.height()).toRect())).translated(-QPointF(battleOff));
    struct Row { const AffixLines::Shown* shown; QColor col; qreal h; };
    std::vector<Row> rows;
    int cols = 1;
    qreal w = wide ? std::max<qreal>(anchor.width(), 330 * d.k) : d.hp.width(), colW = w - 2 * pad, h = 0;
    const auto wordsHeight = [&](const QString& t) {
        return QFontMetricsF(text).boundingRect(QRectF(0, 0, colW, 10000), Qt::TextWordWrap, t).height();
    };
    auto layout = [&]() {
        PanelStyle::SetGameFont(name, nameSize);
        PanelStyle::SetGameFont(text, textSize);
        colW = (w - 2 * pad - (cols - 1) * colGap) / cols;
        rows.clear();
        for (const AffixLines::Line& l : a.affixes)
        {
            Row r{&l.shown(affixNumbers(int(rows.size()))), l.prefix ? PanelStyle::Duo::Blue : PanelStyle::Duo::Pink, 0};
            r.h = QFontMetricsF(name).height() + AffixLines::WordsHeight(l, wordsHeight) + 6 * s;
            rows.push_back(r);
        }
        h = pad + QFontMetricsF(head).height() + 4 * s;
        for (size_t k = 0; k < rows.size(); k += cols)
        {
            qreal rh = 0;
            for (int c = 0; c < cols && k + c < rows.size(); c++) rh = std::max(rh, rows[k + c].h);
            h += rh;
        }
        if (!foot.isEmpty() || help) h += QFontMetricsF(text).height() + 2 * s;
        h += pad;
    };
    layout();
    bool big = false;
    qreal limit = room;
    if (h > room && rows.size() > 1)
    {
        cols = 2;
        if (!bigCard.isEmpty()) { w = bigCard.width(); limit = bigCard.height(); big = true; }
        // (ours, sideways: it stops before the action buttons and a double's foes, 440 from the right)
        else w = wide ? std::min<qreal>(2 * w, affixPopupOurs ? d.W - 450 * d.k - anchor.left() : d.W - 2 * pad) : std::min<qreal>(2 * d.hp.width(), std::min<qreal>(d.hp.right(), btnLeft) - 8 * s);
        layout();
        while (h > limit && textSize > 8) { textSize--; nameSize = std::max(9, nameSize - 1); layout(); }
    }
    else if (h > room && !bigCard.isEmpty()) { w = bigCard.width(); limit = bigCard.height(); big = true; layout(); }
    QRectF card = big ? QRectF(bigCard.x(), bigCard.center().y() - std::min(h, limit) / 2, w, std::min(h, limit))
                : below ? QRectF(std::max<qreal>(pad, anchor.right() - w), belowTop, w, h)
                : wide ? QRectF(std::min(anchor.left(), d.W - pad - w), std::max<qreal>(minTop, anchor.top() - d.gap - h), w, h)
                       : QRectF(d.hp.right() - w, std::max<qreal>(minTop, d.hp.top() - d.gap - h), w, h);
    if (!big && card.top() < btnBottom && card.right() > btnLeft) card.moveRight(btnLeft);   // (clear of the round button)
    if (picture != AppPicture::Recording) { affixPopupBig = big; affixPopupRect = card.translated(QPointF(battleOff)); }
    std::vector<QRectF> places(rows.size());
    if (big)   // (dim what's behind the middle card)
        p.fillRect(QRectF(-QPointF(battleOff), QSizeF(paintNow.isEmpty() ? paintWin : paintNow)), QColor(0, 0, 0, 120));
    const qreal tw = w - 2 * pad;
    PanelStyle::DuoCard(p, card, 10 * s, 240);
    QPainterPath edge;
    edge.addRoundedRect(card, 10 * s, 10 * s);
    p.setPen(QPen(TierColor(a.rarity), 2 * s));
    p.drawPath(edge);
    qreal y = card.y() + pad;
    const QString who = affixWho(a);
    p.setFont(head);
    const qreal th = QFontMetricsF(head).height();
    ShadowText(p, QRectF(card.x() + pad, y, tw, th), Qt::AlignLeft | Qt::AlignVCenter, TierName(a.rarity), TierColor(a.rarity));
    const qreal tierW = QFontMetricsF(head).horizontalAdvance(TierName(a.rarity) + " ");
    ShadowText(p, QRectF(card.x() + pad + tierW, y, tw - tierW, th), Qt::AlignLeft | Qt::AlignVCenter, who, QColor(248, 248, 248));
    y += th + 4 * s;
    for (size_t k = 0; k < rows.size(); k += cols)
    {
        qreal rh = 0;
        for (int c = 0; c < cols && k + c < rows.size(); c++)
        {
            const Row& r = rows[k + c];
            const qreal x = card.x() + pad + c * (colW + colGap);
            p.setFont(name);
            const qreal nh = QFontMetricsF(name).height();
            ShadowText(p, QRectF(x, y, colW, nh), Qt::AlignLeft | Qt::AlignVCenter, r.shown->name, r.col);
            p.setFont(text);
            AffixLines::PaintWords(QRectF(x, y + nh, colW, r.h - nh), *r.shown, wordsHeight, [&](const QRectF& at, const QString& words, bool split) {
                p.setPen(r.shown->numbers && !split ? PanelStyle::Duo::Text : PanelStyle::Duo::Dim);
                p.drawText(at, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap | Qt::TextDontClip, words);   // (as MenuAffixes.cpp)
            });
            if (a.affixes[k + c].shown(true).numbers) places[k + c] = QRectF(x, y, colW, r.h).translated(QPointF(battleOff));
            rh = std::max(rh, r.h);
        }
        y += rh;
    }
    if (picture != AppPicture::Recording) affixAsked.setPlaces(std::move(places));
    if (help)
        AffixHelp::Paint(p, QRectF(card.x() + pad, y, tw, QFontMetricsF(text).height()), false, AffixLines::HelpFor(host.affixKey(), "an affix"), host.affixKey().pads,
                         [&](const QRectF& at, int flags, const QString& t) { p.setFont(text); p.setPen(PanelStyle::Duo::Dim); p.drawText(at, flags, t); },
                         [&](const QString& t) { return QFontMetricsF(text).horizontalAdvance(t); });
    else if (!foot.isEmpty())
    {
        p.setFont(text);
        p.setPen(PanelStyle::Duo::Dim);
        p.drawText(QRectF(card.x() + pad, y, tw, QFontMetricsF(text).height()), Qt::AlignLeft | Qt::AlignVCenter, foot);
    }
    p.restore();
}

void BattlePanel::paintMoveInfo(QPainter& p, const QRect& areaMax, int slot, int bh)
{
    const Move& m = state.moves[slot];
    const std::optional<MoveInfo> it = moveOf(m.id);
    if (!it) return;
    const MoveInfo& mi = *it;
    // the card is as tall as its contents (header, stats, target line, description), bottom-aligned
    QRect area = areaMax;
    {
        QFont f = p.font();
        const int pad = bh * 0.28;
        int fixed = bh * 0.62 + pad * 0.8 + pad * 0.6 + bh * 0.62 + pad * 0.6 + bh * 0.36 + pad;
        int w = areaMax.width() - 2 * pad, size = std::max(10, int(bh * 0.4)), need = 0;
        for (; size > 7; size--)
        {
            PanelStyle::SetGameFont(f, size);
            need = QFontMetrics(f).boundingRect(QRect(0, 0, w, 10000), Qt::TextWordWrap, QString::fromStdString(mi.desc)).height();
            if (fixed + need <= areaMax.height()) break;
        }
        int h = std::min(areaMax.height(), fixed + need + pad / 2);
        area = QRect(areaMax.x(), areaMax.bottom() - h, areaMax.width(), h);
    }
    const QColor tc = TypeColors[mi.type % TypeCount];
    p.save();
    QPainterPath card;
    qreal rad = bh * 0.3;
    card.addRoundedRect(area, rad, rad);
    p.fillPath(card, QColor(250, 250, 252, 246));
    p.setPen(QPen(tc, std::max(2.0, bh * 0.06)));
    p.drawPath(card);

    QFont font = p.font();
    const int pad = bh * 0.28;
    QRect in = area.adjusted(pad, pad * 0.8, -pad, -pad);
    // header band in the type colour: name, type and category
    int headH = bh * 0.62;
    QRect head(area.x(), area.y(), area.width(), headH + pad * 0.8);
    QPainterPath hp;
    hp.addRoundedRect(head, rad, rad);
    QPainterPath clipBottom;
    clipBottom.addRect(QRectF(head.x(), head.y(), head.width(), head.height()));
    p.fillPath(hp.intersected(card), tc);
    PanelStyle::SetGameFont(font, std::max(10, int(bh * 0.38)));
    p.setFont(font);
    OutlinedText(p, QRect(in.x(), area.y(), in.width(), head.height()), Qt::AlignLeft | Qt::AlignVCenter,
                 QString::fromStdString(mi.name));
    QString cat = mi.category == "physical" ? "Physical" : mi.category == "special" ? "Special" : "Status";
    PanelStyle::SetGameFont(font, std::max(8, int(bh * 0.24)));
    p.setFont(font);
    OutlinedText(p, QRect(in.x(), area.y(), in.width(), head.height()), Qt::AlignRight | Qt::AlignVCenter,
                 QString("%1 · %2").arg(TypeNames[mi.type % TypeCount]).arg(cat));

    // stats: Power, Accuracy, PP (and priority when it isn't 0)
    struct Stat { QString label, value; };
    std::vector<Stat> stats = {
        {"Power", mi.power > 1 ? QString::number(mi.power) : QString::fromUtf8("—")},
        {"Accuracy", mi.accuracy > 100 || mi.accuracy == 0 ? QString::fromUtf8("—") : QString("%1%").arg(mi.accuracy)},
        {"PP", QString("%1/%2").arg(m.pp).arg(m.maxPP ? m.maxPP : mi.pp)},
    };
    if (mi.priority) stats.push_back({"Priority", QString("%1%2").arg(mi.priority > 0 ? "+" : "").arg(mi.priority)});
    int top = head.bottom() + pad * 0.6;
    int sw = in.width() / (int)stats.size(), sh = bh * 0.62;
    for (int i = 0; i < (int)stats.size(); i++)
    {
        QRect c(in.x() + i * sw, top, sw - pad * 0.4, sh);
        QPainterPath cp;
        cp.addRoundedRect(c, sh * 0.2, sh * 0.2);
        p.fillPath(cp, QColor(236, 240, 248));
        PanelStyle::SetGameFont(font, std::max(7, int(bh * 0.2)));
        p.setFont(font);
        p.setPen(QColor(110, 118, 136));
        p.drawText(c.adjusted(0, sh * 0.06, 0, -sh / 2), Qt::AlignCenter, stats[i].label);
        PanelStyle::SetGameFont(font, std::max(9, int(bh * 0.3)));
        p.setFont(font);
        p.setPen(QColor(40, 44, 56));
        p.drawText(c.adjusted(0, sh * 0.42, 0, -sh * 0.04), Qt::AlignCenter, stats[i].value);
    }
    top += sh + pad * 0.6;

    // target, then the description (what the move does)
    static const std::map<std::string, const char*> targets = {
        {"adjacent", "Targets one Pokémon"}, {"self_or_ally", "The user or an ally"}, {"ally", "Targets an ally"},
        {"adjacent_foe", "Targets one foe"}, {"all_adjacent", "Hits all others on the field"},
        {"all_adjacent_foes", "Hits both foes"}, {"user_party", "Affects your side"}, {"self", "Targets the user"},
        {"everyone", "Affects every Pokémon"}, {"random_foe", "Hits a random foe"}, {"field", "Affects the whole field"},
        {"foe_side", "Affects the foes' side"}, {"user_side", "Affects your side"}, {"counter", "Hits back the last attacker"}};
    auto tg = targets.find(mi.target);
    PanelStyle::SetGameFont(font, std::max(8, int(bh * 0.24)));
    p.setFont(font);
    p.setPen(tc.darker(150));
    p.drawText(QRect(in.x(), top, in.width(), bh * 0.32), Qt::AlignLeft | Qt::AlignVCenter,
               QString::fromUtf8(tg != targets.end() ? tg->second : mi.target.c_str()));
    top += bh * 0.36;
    // the description, as large as fits
    QRect desc(in.x(), top, in.width(), in.bottom() - top);
    QString d = QString::fromStdString(mi.desc);
    int size = std::max(10, int(bh * 0.4));
    for (; size > 7; size--)
    {
        PanelStyle::SetGameFont(font, size);
        QFontMetrics fm(font);
        if (fm.boundingRect(desc, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, d).height() <= desc.height()) break;
    }
    p.setFont(font);
    p.setPen(QColor(40, 44, 56));
    p.drawText(desc, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, d);
    p.restore();
}


void BattlePanel::paintBattle(QPainter& p, int winW, int winH)
{
    const Dock d = dock(winW, winH);
    const qreal s = d.s;
    paintHPBoxes(p, d);
    if (state.engine) paintFieldStrip(p, d);   // Engine 7: weather, Trick Room, each side's effects
    if (state.mode == Hidden)
    {
        if (state.showMessage) paintMessage(p, d.msg, d);
        return;
    }

    p.save();   // caller sets the transform: window coordinates (scaled for HiDPI in the GL view)
    p.setRenderHint(QPainter::Antialiasing);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    QFont small = font;
    PanelStyle::SetGameFont(small, std::max(8, 12 * d.unit));
    const int gap = d.gap;
    const int cw = (d.grid.width() - gap) / 2, ch = (d.grid.height() - gap) / 2;
    auto cell = [&](int i) { return QRect(d.grid.x() + (i % 2) * (cw + gap), d.grid.y() + (i / 2) * (ch + gap), cw, ch); };

    // the description strip: what's being chosen, and the highlighted move's details
    QString who = state.species ? displayName(state.species, state.nick) : QString("Pokemon");
    int shown = -1;   // the move described: held, highlighted, else the last one used here, else the first
    if (state.mode == Moves)
    {
        if (movePress >= 0 && movePress < 4 && state.moves[movePress].id) shown = movePress;
        else if (state.cursor >= 0 && state.cursor < 4 && state.moves[state.cursor].id) shown = state.cursor;
        else
        {
            int lm = (state.chooser >= 0 && state.chooser < 4) ? lastMove[state.chooser] : -1;
            shown = lm >= 0 && lm < 4 && state.moves[lm].id ? lm : 0;
        }
    }
    const std::optional<MoveInfo> shownInfo = shown >= 0 ? moveOf(state.moves[shown].id) : std::nullopt;
    const MoveInfo* mi = shownInfo ? &*shownInfo : nullptr;
    const QColor accent = mi ? TypeColors[mi->type % TypeCount] : QColor(200, 208, 224);
    DockBox(p, d.desc, accent.lighter(115), s);
    const bool hasBack = state.mode == Moves || state.mode == Targets || (state.mode == Actions && state.canBack);
    QRect descIn = d.desc.adjusted(int(12 * s), int(5 * s), -int(12 * s), -int(5 * s));
    if (hasBack)
    {
        const int bw = state.canShift ? 60 : 72;   // (with Shift beside it: both a little narrower)
        backRect = QRect(d.desc.right() - int((bw + 8) * s), d.desc.y() + int(7 * s), int(bw * s), d.desc.height() - int(14 * s));
        DockCell(p, backRect, QColor(96, 104, 128), s);
        p.setFont(font);
        ShadowText(p, backRect, Qt::AlignCenter, "Back");
        descIn.setRight(backRect.left() - int(10 * s));
        if (state.canShift)   // a triple's side Pokemon: Shift (to the centre) before Back
        {
            shiftRect = backRect.translated(-backRect.width() - int(8 * s), 0);
            DockCell(p, shiftRect, QColor(200, 150, 40), s);
            ShadowText(p, shiftRect, Qt::AlignCenter, "Shift");
            descIn.setRight(shiftRect.left() - int(10 * s));
        }
        if (state.mode == Moves && state.canMega)   // Mega Evolution: on = bright, off = dim
        {
            QRect left = state.canShift ? shiftRect : backRect;
            megaRect = left.translated(-left.width() - int(8 * s), 0);
            DockCell(p, megaRect, state.megaOn ? QColor(230, 70, 200) : QColor(120, 60, 120), s);
            ShadowText(p, megaRect, Qt::AlignCenter, state.megaOn ? "Mega ✓" : "Mega");
            descIn.setRight(megaRect.left() - int(10 * s));
        }
    }
    const qreal lineH = descIn.height() / 2.0;
    QRectF l1(descIn.x(), descIn.y(), descIn.width(), lineH), l2(descIn.x(), descIn.y() + lineH, descIn.width(), lineH);
    if (state.mode == Moves && mi)
    {
        const Move& m = state.moves[shown];
        p.setFont(font);
        const QString name = QString::fromStdString(mi->name);
        ShadowText(p, l1, Qt::AlignLeft | Qt::AlignVCenter, name, accent.lighter(150));
        // the game's type and category icons (32 x 16 DS pixels) after the name, whole-pixel scale
        qreal x = l1.x() + QFontMetricsF(font).horizontalAdvance(name) + 8 * s;
        const int k = std::max(1, int(l1.height() / 16 + 0.35));
        const QImage icons[2] = {GameData::TypeIcon(mi->type), GameData::CategoryIcon(QString::fromStdString(mi->category))};
        if (TypeSymbols())   // the type: our symbol in its circle (PanelStyle::TypeBadge)
        {
            const qreal br = 8 * k;
            TypeBadge(p, QPointF(x + br, l1.center().y()), br, mi->type);
            x += 2 * br + 3 * s;
        }
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        const std::vector<const QImage*> iconList = TypeSymbols() ? std::vector<const QImage*>{&icons[1]} : std::vector<const QImage*>{&icons[0], &icons[1]};
        for (const QImage* ic : iconList)
        {
            if (ic->isNull()) continue;
            QRectF r(x, l1.center().y() - 8 * k, 32 * k, 16 * k);
            p.drawImage(r, *ic);
            x = r.right() + 3 * s;
        }
        p.restore();
        QStringList bits;
        if (icons[0].isNull())   // no icons exported: say it in words
            bits << QString(TypeNames[mi->type % TypeCount]) << (mi->category == "physical" ? "Physical" : mi->category == "special" ? "Special" : "Status");
        if (mi->power > 1) bits << QString("Pow %1").arg(mi->power);
        bits << (mi->accuracy > 100 || mi->accuracy == 0 ? QString::fromUtf8("Acc —") : QString("Acc %1%").arg(mi->accuracy));
        bits << QString("PP %1/%2").arg(m.pp).arg(m.maxPP ? m.maxPP : mi->pp);
        if (mi->priority) bits << QString("Priority %1%2").arg(mi->priority > 0 ? "+" : "").arg(mi->priority);
        p.setFont(small);
        QRectF stats = l1;
        stats.setLeft(x + 4 * s);
        QString statText = QFontMetricsF(small).elidedText(bits.join(QString::fromUtf8(" · ")), Qt::ElideRight, stats.width());
        ShadowText(p, stats, Qt::AlignRight | Qt::AlignVCenter, statText, QColor(214, 218, 228));
        // the description: a ticker when it doesn't fit (a pause, then it scrolls on in a loop)
        p.setFont(font);
        // Engine 7: what it does to each Pokemon it reaches ("Bronzor x0 · Vaporeon 38-46%"), then
        // what the move is
        const QString ranges = state.engine ? engineRanges(shown) : QString();
        const QString desc = ranges.isEmpty() ? QString::fromStdString(mi->desc)
                                              : ranges + QString::fromUtf8("  \u00b7  ") + QString::fromStdString(mi->desc);
        const qreal textW = QFontMetricsF(font).horizontalAdvance(desc);
        const qint64 now = host.clock().nowMs();
        if (tickerMove != m.id) { tickerMove = m.id; tickerStart = now; }
        if (textW <= l2.width())
        {
            tickerRunning = false;
            ShadowText(p, l2, Qt::AlignLeft | Qt::AlignVCenter, desc, QColor(236, 236, 240));
        }
        else
        {
            tickerRunning = true;
            const qreal gapW = 48 * s, loop = textW + gapW, speed = 34 * s;   // window pixels per second
            const qreal t = (now - tickerStart) / 1000.0 - 1.0;   // 1 s pause first
            const qreal off = t <= 0 ? 0 : std::fmod(t * speed, loop);
            p.save();
            p.setClipRect(l2.adjusted(0, -4 * s, 0, 4 * s));
            for (qreal start = l2.x() - off; start < l2.right(); start += loop)
                ShadowText(p, QRectF(start, l2.y(), textW + 4 * s, l2.height()), Qt::AlignLeft | Qt::AlignVCenter, desc, QColor(236, 236, 240));
            p.restore();
        }
    }
    else
    {
        p.setFont(font);
        QString title = state.mode == Targets ? QString("Choose a target.") : state.mode == GiveUp ? giveUpQuestion : QString("What will %1 do?").arg(who);
        ShadowText(p, QRectF(descIn), Qt::AlignLeft | Qt::AlignVCenter | (state.mode == GiveUp ? int(Qt::TextWordWrap) : 0), title);
    }

    if (state.mode == Actions)
    {
        // the game's colours: red Fight, yellow Bag, green Pokemon, blue Run
        static const QColor gameColors[4] = {QColor(214, 58, 52), QColor(214, 150, 28), QColor(58, 160, 66), QColor(52, 110, 210)};
        static const char* labels[4] = {"Fight", "Bag", "Pokémon", "Run"};
        for (int i = 0; i < 4; i++)
        {
            QRect r = cell(i);
            const bool off = actionOff(i);   // a VS battle: no Bag; direct controls: the game's verdict
            DockCell(p, r, off ? QColor(70, 70, 78) : gameColors[i], s, !off);
            if (!off) buttonRects[i] = r;
            p.setFont(font);
            ShadowText(p, r, Qt::AlignCenter, QString::fromUtf8(labels[i]), off ? QColor(150, 150, 156) : QColor(248, 248, 248));
        }
    }
    else if (state.mode == GiveUp)   // Yes and No, each as tall as the grid (No where Run was)
    {
        for (int i = 0; i < 2; i++)
        {
            const QRect r = cell(i).united(cell(i + 2));
            DockCell(p, r, GiveUpColour[i], s);
            buttonRects[i] = r;
            p.setFont(font);
            ShadowText(p, r, Qt::AlignCenter, GiveUpLabel[i]);
        }
    }
    else if (state.mode == Moves)
    {
        for (int i = 0; i < 4; i++)
        {
            QRect r = cell(i);
            const Move& m = state.moves[i];
            const std::optional<MoveInfo> info = moveOf(m.id);
            int type = info ? info->type : 0;
            bool usable = m.id && m.pp > 0 && !m.locked;
            DockCell(p, r, m.id ? TypeColors[type % TypeCount] : QColor(70, 70, 78), s, m.id && usable);
            if (!m.id)
            {
                p.setFont(font);
                ShadowText(p, r, Qt::AlignCenter, QString::fromUtf8("—"), QColor(170, 170, 176));
                continue;
            }
            buttonRects[i] = r;
            QRectF in = QRectF(r).adjusted(12 * s, 0, -10 * s, 0);
            QString pp = QString("%1/%2").arg(m.pp).arg(m.maxPP);
            p.setFont(small);
            qreal ppW = QFontMetricsF(small).horizontalAdvance(pp) + 8 * s;
            QColor ppColor = m.pp == 0 ? QColor(255, 120, 100) : (m.maxPP && m.pp * 4 <= m.maxPP ? QColor(255, 214, 80) : QColor(236, 236, 240));
            ShadowText(p, in, Qt::AlignRight | Qt::AlignVCenter, pp, ppColor);
            p.setFont(font);
            QString name = info ? QString::fromStdString(info->name) : QString("Move %1").arg(m.id);
            name = QFontMetricsF(font).elidedText(name, Qt::ElideRight, in.width() - ppW);
            ShadowText(p, in, Qt::AlignLeft | Qt::AlignVCenter, name, usable ? QColor(248, 248, 248) : QColor(190, 190, 196));
        }
        if (shown >= 0 && buttonRects[shown].isValid() && state.cursor < 0)
        {
            // the move described above: a thin white outline
            QPainterPath path;
            path.addRoundedRect(QRectF(buttonRects[shown]).adjusted(-2 * s, -2 * s, 2 * s, 2 * s), 6 * s, 6 * s);
            p.setPen(QPen(QColor(255, 255, 255, 200), std::max(1.5, 1.5 * s)));
            p.drawPath(path);
        }
    }
    else   // Targets: like the field, foes on top, our side below (2x2; a triple 3x2)
    {
        const int n = state.triple ? Targets6 : 4;
        const int tw = (d.grid.width() - 2 * gap) / 3;
        auto tcell = [&](int i) {
            if (!state.triple) return cell(i);
            const int col = panelColumn(i), row = (i == 0 || i == 1 || i == FoeCentre) ? 0 : 1;
            return QRect(d.grid.x() + col * (tw + gap), d.grid.y() + row * (ch + gap), tw, ch);
        };
        for (int i = 0; i < n; i++)
        {
            const Mon& t = state.targets[i];
            QRect r = tcell(i);
            bool foe = i < 2 || i == FoeCentre;
            bool off = !state.allowed[i] || !t.valid;   // the chosen move can't go here
            QColor col = foe ? QColor(196, 70, 58) : QColor(60, 116, 210);
            DockCell(p, r, col, s, !off);
            if (!t.valid) continue;
            if (!off) buttonRects[i] = r;
            QRectF in = QRectF(r).adjusted(12 * s, 3 * s, -12 * s, -4 * s);
            p.setFont(font);
            // a triple's narrower cells: the name above its HP bar
            const QRectF nameR = state.triple ? QRectF(in.x(), in.y(), in.width(), in.height() * 0.62)
                                              : QRectF(in.x(), in.y(), in.width() * 0.62, in.height());
            ShadowText(p, nameR, Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetricsF(font).elidedText(displayName(t.species, t.nick), Qt::ElideRight, nameR.width()),
                       off ? QColor(160, 160, 166) : QColor(248, 248, 248));
            QRect bar = state.triple ? QRect(int(in.x()), int(in.y() + in.height() * 0.70), int(in.width()), int(5 * s))
                                     : QRect(int(in.x() + in.width() * 0.64), int(in.center().y() - 3 * s), int(in.width() * 0.36), int(6 * s));
            HPBar(p, bar, t.maxHP ? float(t.hp) / t.maxHP : 0);
            // how well the chosen move hits it (damaging moves picked through the panel; species
            // types, so abilities like Levitate and type changes aren't counted): a tag on the corner
            const std::optional<MoveInfo> mi = moveOf(chosenMove);
            // Engine 7: on the engine, the engine's own numbers (abilities, type changes, Scrappy
            // counted) and the damage range; else the species-type guess as before
            int chosenSlot = -1;
            for (int k = 0; k < 4; k++) if (chosenMove && state.moves[k].id == chosenMove) chosenSlot = k;
            const EngineCell* ec = state.engine && chosenSlot >= 0 ? &state.cells[chosenSlot][i] : nullptr;
            if (!off && ec && (ec->flags & (CellBlocked | CellDisguise | CellSub)))
            {
                // a substitute or Disguise in the way: "breaks sub" (red), "40–48% of sub",
                // "blocked", "Disguise" (grey); the pink rim = the highest roll breaks it
                const QString txt = engineTag(*ec);
                const QColor tagCol = (ec->flags & CellBreaks) ? QColor(200, 30, 72) : (ec->flags & CellSub) ? QColor(120, 92, 40) : QColor(64, 64, 70);
                p.setFont(small);
                const qreal tw = QFontMetricsF(small).horizontalAdvance(txt) + 12 * s, th = 16 * s;
                QRectF tag(r.right() - tw - 6 * s, r.top() - th * 0.55, tw, th);
                QPainterPath tp;
                tp.addRoundedRect(tag, th / 2, th / 2);
                p.fillPath(tp, tagCol);
                p.setPen(QPen((ec->flags & CellCanBreak) && !(ec->flags & CellBreaks) ? PanelStyle::Duo::Pink : QColor(255, 255, 255, 230), std::max(1.0, 1.2 * s)));
                p.drawPath(tp);
                ShadowText(p, tag, Qt::AlignCenter, txt, QColor(255, 255, 255));
            }
            else if (!off && ec && (ec->flags & (1 | 32)))
            {
                const int e = (ec->flags & 32) ? ec->eff4 : 4;
                QString txt;
                QColor tagCol(58, 66, 92);
                switch (e)
                {
                case 16: txt = QString::fromUtf8("\u00d74"); tagCol = QColor(214, 40, 48); break;
                case 8:  txt = QString::fromUtf8("\u00d72"); tagCol = QColor(236, 118, 32); break;
                case 2:  txt = QString::fromUtf8("\u00d7\u00bd"); tagCol = QColor(70, 112, 190); break;
                case 1:  txt = QString::fromUtf8("\u00d7\u00bc"); tagCol = QColor(48, 72, 140); break;
                case 0:  txt = QString::fromUtf8("\u00d70"); tagCol = QColor(64, 64, 70); break;
                default: break;   // x1: the range alone
                }
                if (e != 0 && (ec->flags & 1))
                {
                    const QString range = (ec->flags & 4) ? QString("KO")
                        : (ec->minPct10 == ec->maxPct10 || (ec->flags & 16)) ? QString("%1%").arg(ec->maxPct10 / 10.0, 0, 'f', ec->maxPct10 < 100 ? 1 : 0)
                        : QString::fromUtf8("%1\u2013%2%").arg(int(ec->minPct10 / 10.0 + 0.5)).arg(int(ec->maxPct10 / 10.0 + 0.5));
                    txt = txt.isEmpty() ? range : txt + " " + range;
                    if (ec->flags & 4) tagCol = QColor(200, 30, 72);
                }
                if (!txt.isEmpty())
                {
                    p.setFont(small);
                    const qreal tw = QFontMetricsF(small).horizontalAdvance(txt) + 12 * s, th = 16 * s;
                    QRectF tag(r.right() - tw - 6 * s, r.top() - th * 0.55, tw, th);
                    QPainterPath tp;
                    tp.addRoundedRect(tag, th / 2, th / 2);
                    p.fillPath(tp, tagCol);
                    p.setPen(QPen((ec->flags & 8) ? PanelStyle::Duo::Pink : QColor(255, 255, 255, 230), std::max(1.0, 1.2 * s)));
                    p.drawPath(tp);
                    ShadowText(p, tag, Qt::AlignCenter, txt, QColor(255, 255, 255));
                }
            }
            else if (!off && !ec && chosenMove && mi && mi->category != "status" && mi->power != 0
                     && !(host.game().gameSettings & NewGameSetup::NoNumbers))   // (the new-game settings: no numbers)
            {
                int e = effectiveness(mi->type, t);
                const char* label = nullptr;
                QColor tagCol;
                switch (e)
                {
                case 16: label = "\u00d74"; tagCol = QColor(214, 40, 48); break;
                case 8:  label = "\u00d72"; tagCol = QColor(236, 118, 32); break;
                case 2:  label = "\u00d7\u00bd"; tagCol = QColor(70, 112, 190); break;
                case 1:  label = "\u00d7\u00bc"; tagCol = QColor(48, 72, 140); break;
                case 0:  label = "\u00d70"; tagCol = QColor(64, 64, 70); break;
                default: break;   // x1 or unknown: no tag
                }
                if (label)
                {
                    QFont tf = small;
                    p.setFont(tf);
                    const QString txt = QString::fromUtf8(label);
                    const qreal tw = QFontMetricsF(tf).horizontalAdvance(txt) + 12 * s, th = 16 * s;
                    QRectF tag(r.right() - tw - 6 * s, r.top() - th * 0.55, tw, th);
                    QPainterPath tp;
                    tp.addRoundedRect(tag, th / 2, th / 2);
                    p.fillPath(tp, tagCol);
                    p.setPen(QPen(QColor(255, 255, 255, 230), std::max(1.0, 1.2 * s)));
                    p.drawPath(tp);
                    ShadowText(p, tag, Qt::AlignCenter, txt, QColor(255, 255, 255));
                }
            }
        }
    }

    // controller highlight
    QRect hl = state.cursor == CursorBack ? backRect : state.cursor == CursorShift ? shiftRect
             : state.cursor == CursorMega ? megaRect
             : (state.cursor >= 0 && state.cursor < Targets6) ? buttonRects[state.cursor] : QRect();
    if (!hl.isNull())
    {
        QPainterPath path;
        path.addRoundedRect(QRectF(hl).adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 7 * s, 7 * s);
        p.setPen(QPen(PanelStyle::Duo::Pink, std::max(2.5, 2.2 * s)));
        p.drawPath(path);
    }
    p.restore();
}

// --- the battle screen held sideways (the user's design, 2026-12-01) ---------------------------
//
// Every PC window and a phone held sideways (the phone's on-screen controls are hidden in
// battle: hidesControls). Laid out as the user's mock-ups on a 1024 x 576 canvas (Dock::k):
//   choosing (V3Menu): the foes' HP boxes top right with their six party balls under them, ours
//     bottom left with ours; bottom right a big red Fight circle, the Pokemon (green) and Bag
//     (orange) bars tucked under it, a small blue Run circle above it on the same right edge; no
//     message box.
//   a message (V3Message): a big text box across the lower middle fades in, the buttons dim.
//   Fight (V3Moves): four rounded pills curving round the big circle (a round type badge with the
//     game's type icon, the name, PP); the big circle is Mega (a toggle; else it shows who is
//     choosing), the small one Back (a triple's side Pokemon: Shift beside it).
//   a move described (V3Held; describedMove: held, the mouse over it, the highlight): its details in
//     the text box: type, category, power, accuracy, PP, what it does to each Pokemon it reaches,
//     the description.
//   targets (V3TargetsBoxes, the default): the HP boxes that can be picked glow and are tapped;
//     each shows the move's effectiveness and damage range, the range flashing red on its HP bar;
//     the user can't be picked. Settings, Game "Targets next to the circle" (V3TargetsArc): the
//     targets as pills in the moves' four rows instead (not in a triple: six don't fit four rows).
// Text is the pixel font placed in device pixels (PanelStyle::DeviceScale, as the summary).

namespace
{
using namespace PanelStyle;
using namespace BattleDraw;   // (Mix, WText, WShape, Pill ...: BattleDraw.h)
constexpr double Pi = 3.14159265358979323846;
// the player's theme while the battle screen paints (paintBattleWide sets it: STYLE.md "Player
// theme": the accents and the highlight follow the player, the buttons' own colours don't)
const PlayerTheme* WTheme = nullptr;
// the controller's highlight: the shared selection (MenuStyle::DrawSelection: the player's colours
// running round the edge, or Classic steel blue; was the mock-ups' blue + pink pair)
void WSelected(QPainter& p, const QPainterPath& path, qreal k)
{
    const PlayerTheme& t = WTheme ? *WTheme : ThemeFor(0);
    MenuStyle::DrawSelection(p, path, 6 * k, t.menu, true);
}
// x4 units (16 = x4 .. 0 = immune) as the user wants them written (the pixel font draws ½ badly)
QString EffWord(int e)
{
    switch (e)
    {
    case 16: return QString::fromUtf8("×4");
    case 8:  return QString::fromUtf8("×2");
    case 4:  return QString::fromUtf8("×1");
    case 2:  return QString::fromUtf8("×0.5");
    case 1:  return QString::fromUtf8("×0.25");
    case 0:  return QString::fromUtf8("×0");
    default: return QString();
    }
}
QColor EffColour(int e)
{
    return e >= 16 ? QColor(255, 90, 106) : e >= 8 ? Duo::Amber : e == 4 ? Duo::Text : e == 2 ? Duo::Blue : e == 1 ? QColor(120, 140, 230) : Duo::Dim;
}
QColor HpColour(float f) { return f > 0.5f ? Duo::Green : f > 0.2f ? Duo::Amber : Duo::Pink; }
// a party ball (the mock-ups': red top, light bottom, dark ring); fainted = flat grey; no Pokemon
// there = a faint ring; a status condition = a small dot in its colour on the lower right
void WBall(QPainter& p, const QRectF& r, int st, qreal k)
{
    p.save();
    const qreal bw = std::max<qreal>(1, 2 * k);
    if (st == 0)
    {
        p.setPen(QPen(QColor(255, 255, 255, 70), bw * 0.75));
        p.setBrush(QColor(0, 0, 0, 40));
        p.drawEllipse(r.adjusted(bw, bw, -bw, -bw));
        p.restore();
        return;
    }
    QPainterPath c;
    c.addEllipse(r);
    if (st == 2) p.fillPath(c, Duo::Dim);
    else
    {
        p.save();
        p.setClipPath(c);
        p.fillRect(QRectF(r.x(), r.y(), r.width(), r.height() / 2), QColor(255, 107, 107));
        p.fillRect(QRectF(r.x(), r.center().y(), r.width(), r.height() / 2), QColor(244, 240, 248));
        p.restore();
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(WRing, bw));
    p.drawEllipse(r.adjusted(bw / 2, bw / 2, -bw / 2, -bw / 2));
    if (st >= 0x10)
    {
        static const QColor fill[6] = {QColor(), QColor(232, 192, 32), QColor(140, 140, 150), QColor(96, 196, 232), QColor(232, 104, 40), QColor(160, 80, 192)};
        const qreal pr = r.width() * 0.27;
        p.setPen(QPen(WRing, bw * 0.6));
        p.setBrush(fill[std::clamp(st & 0xF, 1, 5)]);
        p.drawEllipse(QPointF(r.right() - pr * 0.55, r.bottom() - pr * 0.55), pr, pr);
    }
    p.restore();
}
}

const PanelStyle::PlayerTheme& PanelStyle::ThemeFor(int sex)
{
    auto make = [](bool rosa) {
        const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
        return PlayerTheme{t.you, t.youLight, t.primary, t.youDark, t.onAccent, t.selection, t.selectionDeep, t.selectionRim, t.selectionPale, t};
    };
    static const PlayerTheme nate = make(false), rosa = make(true);
    return sex == 1 ? rosa : nate;
}

bool BattlePanel::hitFF(int x, int y) const
{
    if (ffRect.isEmpty()) return false;
    const QPointF c = ffRect.center();
    const qreal r = ffRect.width() / 2 + (battleUpright ? 4 : touchSlop());
    return std::hypot(x - c.x(), y - c.y()) <= r;
}

// The >> toggle: a small disc like Run's in the screen's neutral grey, lit in the player's colour
// (deep fill, light rim, a soft glow) when the game runs fast, with the speed under the arrows.
// Greyed with a dashed rim for a co-op guest (the room's host decides).
void BattlePanel::paintFF(QPainter& p, QPointF c, qreal r, qreal k, qreal alpha)
{
    const PanelStyle::PlayerTheme& t = theme();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(p.opacity() * alpha);
    QPainterPath disc;
    disc.addEllipse(c, r, r);
    const bool on = ffOn && !ffLocked;
    if (on)
    {
        QColor g = t.you;
        g.setAlpha(150);
        for (int i = 4; i >= 1; i--) { QColor h = g; h.setAlphaF(g.alphaF() * 0.22); p.setPen(QPen(h, 10 * k * i / 2.0)); p.drawPath(disc); }
    }
    // the dark ring, the fill, the rim (as the round buttons: WShape)
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(18, 20, 28), 3 * k + 6 * k));
    p.drawPath(disc);
    QRadialGradient fill(c, r, QPointF(c.x() - 0.2 * r, c.y() - 0.3 * r));
    fill.setColorAt(0, on ? t.you : PanelStyle::Duo::Card2);
    fill.setColorAt(0.7, on ? t.deep : PanelStyle::Duo::Panel);
    fill.setColorAt(1, on ? t.deep.darker(110) : PanelStyle::Duo::Panel.darker(110));
    p.fillPath(disc, fill);
    p.setPen(QPen(on ? t.light : PanelStyle::Duo::Line, 3 * k, ffLocked ? Qt::DashLine : Qt::SolidLine));
    p.drawPath(disc);
    // the two arrows (drawn: the pixel font has no good >>), the speed under them
    const QColor ink = on ? t.onYou : ffLocked ? PanelStyle::Duo::Line : PanelStyle::Duo::Dim;
    const qreal a = r * 0.36, cy = c.y() - r * (ffLocked ? 0 : 0.14);
    for (int i = 0; i < 2; i++)
    {
        const qreal x0 = c.x() - a + i * a * 0.95;
        QPainterPath tri;
        tri.moveTo(x0, cy - a * 0.62);
        tri.lineTo(x0 + a, cy);
        tri.lineTo(x0, cy + a * 0.62);
        tri.closeSubpath();
        p.fillPath(tri, ink);
    }
    if (!ffLocked)
    {
        const QString sp = ffSpeed > 0 ? QString::fromUtf8("×%1").arg(ffSpeed) : QString("Max");
        const qreal d = PanelStyle::DeviceScale(p);
        const QFont f = PanelStyle::DeviceGameFont(p, std::max<qreal>(9, r * 0.5), d);
        p.save();
        p.scale(1 / d, 1 / d);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF((c.x() - r) * d, (c.y() + r * 0.12) * d, 2 * r * d, r * 0.7 * d), Qt::AlignCenter, sp);
        p.restore();
    }
    p.restore();
    if (ffLocked && host.clock().nowMs() < ffHintUntil)   // a tap on it: why it doesn't
    {
        const QString hint = "The room's host decides";
        const qreal d = PanelStyle::DeviceScale(p);
        const QFont f = PanelStyle::DeviceGameFont(p, 12 * std::max<qreal>(k, 0.8), d);
        const qreal w = QFontMetricsF(f).horizontalAdvance(hint) / d + 16 * k, h = 22 * std::max<qreal>(k, 0.8);
        QRectF b(c.x() + r - w, c.y() - r - 8 * k - h, w, h);
        if (b.left() < 4) b.moveLeft(4);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath pp;
        pp.addRoundedRect(b, 8 * k, 8 * k);
        QColor bgc = PanelStyle::Duo::Card;
        bgc.setAlpha(245);
        p.fillPath(pp, bgc);
        p.setPen(QPen(PanelStyle::Duo::Line, 2 * k));
        p.drawPath(pp);
        p.scale(1 / d, 1 / d);
        p.setFont(f);
        p.setPen(PanelStyle::Duo::Text);
        p.drawText(QRectF(b.x() * d, b.y() * d, b.width() * d, b.height() * d), Qt::AlignCenter, hint);
        p.restore();
        drawnPart("ff_hint", b);
    }
}

// The level-up card (LevelUpCard.h) above `above` (its bottom left and width) at the battle
// screen's scale k; the shell keeps redrawing while it slides and lists where it was drawn
void BattlePanel::paintLevelUp(QPainter& p, const QRectF& above, qreal k)
{
    levelUp.setPlace({above, k, &theme(), picture == AppPicture::Window, picture == AppPicture::Shot, host.clock().nowMs()});
    levelUp.paint(p, MenuStyle::MakeCanvas(int(paintWin.width()), int(paintWin.height()), PhoneLayout()), menus, picture != AppPicture::Recording);
    if (levelUp.sliding()) msgFading = true;   // (keeps the window redrawing)
    if (!levelUp.drawn().isNull()) drawnPart("levelup", levelUp.drawn());
}

QJsonArray BattlePanel::shotParts()
{
    QJsonArray a;
    for (const auto& [n, r] : shotPartsKept)
        a.append(QJsonArray{n, std::round(r.x() * 10) / 10, std::round(r.y() * 10) / 10, std::round(r.width() * 10) / 10, std::round(r.height() * 10) / 10});
    return a;
}

// The HP boxes' size from Settings, Game "HP box size" (Duotone.HpBoxSize): Small 0.85, Normal 1,
// Large 1.3, Extra large 1.6 x the mock-ups' 200 x 58; Auto (the default) = Large on a phone-sized
// screen (its shorter side under 9 cm: QScreen's physical size), Normal on a tablet or a PC.
// dockWide then shrinks it, moment by moment, to what fits.
qreal BattlePanel::hpScaleWanted() const
{
    static const qreal scales[5] = {1.0, 0.85, 1.0, 1.3, 1.6};
    if (hpBoxSize >= 1 && hpBoxSize <= 4) return scales[hpBoxSize];
    if (qEnvironmentVariable("IRON_PHONE_LAYOUT") == "1") return 1.3;   // (tests: a phone on a PC)
    // the screen's real size: a phone (shorter side under 9 cm) Large; a tablet or a PC Normal
    if (const QScreen* sc = QGuiApplication::primaryScreen())
    {
        const QSizeF mm = sc->physicalSize();
        if (mm.width() > 0 && mm.height() > 0) return std::min(mm.width(), mm.height()) < 90 ? 1.3 : 1.0;
    }
    return PhoneLayout() ? 1.3 : 1.0;
}

// How far off a battle button a tap may land and still count (window pixels): a fingertip is
// ~9 mm (~44 units on a phone), and the phone's buttons are drawn smaller than that (Run's disc
// 38 units, the Bag / Pokemon bars 36); a mouse gets a few pixels.
qreal BattlePanel::touchSlop() const
{
    return PhoneLayout() ? 22 : 6;
}

// The battle button a tap at (x, y) means (sideways screen): the one under it, else the nearest
// within touchSlop() (by its outline's bounding box; ties to the nearer centre). 0-5 = the grid /
// moves / targets, 10 Back, 11 Shift, 12 Mega; -1 none.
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
    if (m == GiveUp)
        for (int i = 0; i < 2; i++) consider(i, buttonShapes[i], buttonRects[i]);
    if (m == Actions || m == Moves || m == Targets)
        for (int i = 0; i < (m == Targets ? Targets6 : 4); i++)
        {
            if (m == Moves && !state.moves[i].id) continue;
            if (m == Targets && !state.allowed[i]) continue;
            consider(i, buttonShapes[i], buttonRects[i]);
        }
    if (m == Moves || m == Targets || (m == Actions && state.canBack)) consider(10, backShape, backRect);
    if (m == Moves && state.canShift) consider(11, shiftShape, shiftRect);
    if (m == Moves && state.canMega) consider(12, megaShape, megaRect);
    return bestD <= (battleUpright ? 0 : touchSlop()) ? best : -1;
}

// an HP box's height (wide, the mock-ups' 58 + 2 for the thicker bar), and its row's: box, a gap
// of 10, the party balls (16) under it
const int HpBoxTall = 60, HpRowTall = HpBoxTall + 10 + 16;

BattlePanel::Dock BattlePanel::dockWide(int winW, int winH) const
{
    Dock d;
    d.wide = true;
    d.W = winW;
    d.H = winH;
    d.k = std::max<qreal>(0.3, std::min(winW / 1024.0, winH / 576.0));
    // the old units (the affix pop-up, the field strip): about the same sizes as before
    d.s = std::max<qreal>(1, 1.5 * d.k);
    d.unit = std::max(1, int(d.s + 0.5));
    d.gap = int(6 * d.s);
    const bool tri = state.triple;
    const qreal bw = tri ? 170 : 200, bg = tri ? 10 : 20;
    const int n = tri ? 3 : 2;
    // The HP boxes' size (the user, 2026-12-01: today's layout, only scaled): the setting's, then
    // shrunk just enough for this moment that nothing overlaps. Our row (bottom left, its bottom
    // with the balls at 552) ends 30 canvas pixels before the move pills, the Bag / Pokemon bars
    // and panels (440 from the right edge), and stays under the text box (bottom 454: a message, "give up?",
    // the held move's details 456) and the target hint (446) by 6. Foes' row (top right) has room.
    const qreal rowW = n * bw + (n - 1) * bg, canvasW = winW / d.k;
    qreal hs = std::min(hpScaleWanted(), (canvasW - 440 - 30 - 20) / rowW);
    const bool held = describedMove() >= 0;
    if (state.mode == Hidden || state.mode == GiveUp || msgAlpha > 0.01 || held) hs = std::min(hs, (552 - 456 - 6) / qreal(HpRowTall));
    if (state.mode == Targets && !(targetsByCircle && !tri)) hs = std::min(hs, (552 - 446 - 6) / qreal(HpRowTall));
    d.hs = std::clamp<qreal>(hs, 0.7, 1.6);
    d.foeHp = d.rt(1004 - rowW * d.hs, 20, rowW * d.hs, HpBoxTall * d.hs);
    d.ourHp = d.lb(20, 552 - HpRowTall * d.hs, rowW * d.hs, HpBoxTall * d.hs);
    d.hp = d.ourHp.toRect();
    d.msg = d.lb(20, 364, 800, 90).toRect();
    return d;
}

// The battle message as plain text (names filled in by the game; MessageTextOf, GameData::Plain).
// A message said while a thrown Poke Ball is on the field (msgTop): "Nate used the Poke Ball."
// (the throw: the ball flies, swallows the Pokemon, lands and shakes under it) and "Gotcha! X was
// caught!" (it lies there with its stars). The game's line breaks are spaces here.
bool BattlePanel::ballMessage(const QString& text) const
{
    const QString t = QString(text).replace('\n', ' ').simplified();
    if (t.startsWith("Gotcha!")) return true;
    if (!t.contains(" used ") || !t.endsWith('.')) return false;
    for (int32_t item : GameData::List(DUO_LIST_ITEMS))   // the Poke Balls (battle pocket bit 0)
    {
        DuoItemFacts f;
        if (duo_data_item(u16(item), &f) && (f.pockets & 1) && t.endsWith(" " + GameData::ItemName(item) + ".")) return true;
    }
    return false;
}

QString BattlePanel::MessageTextOf(const State& state, bool whole)
{
    return GameData::Plain(state.message, state.messageLen, '\n', whole ? -1 : state.messagePrinted);
}

// What the panel may show for move `slot` against panel target `t`: the effectiveness word, the
// damage range (fractions of the target's max HP, lo..hi) and its words. On the engine its own
// numbers (Engine 7: abilities, type changes counted); else the species-type guess for damaging
// moves (no range). Nothing with the new-game setting "no numbers".
BattlePanel::HitInfo BattlePanel::hitInfo(int slot, int t) const
{
    HitInfo h;
    if (slot < 0 || slot > 3 || t < 0 || t >= Targets6 || !state.targets[t].valid) return h;
    if (host.game().gameSettings & NewGameSetup::NoNumbers) return h;
    const Move& mv = state.moves[slot];
    const std::optional<MoveInfo> mi = moveOf(mv.id);
    if (state.engine)
    {
        const EngineCell& c = state.cells[slot][t];
        if (c.flags & (CellBlocked | CellDisguise | CellSub))
        {
            h.shown = true;
            h.pct = engineTag(c);
            h.effCol = Duo::Dim;
            return h;
        }
        if (c.flags & 32) { h.eff = EffWord(c.eff4); h.effCol = EffColour(c.eff4); h.shown = true; }
        if ((c.flags & 1) && !((c.flags & 32) && c.eff4 == 0))
        {
            h.shown = true;
            if (c.flags & 4) h.pct = "KO";
            else if (c.minPct10 == c.maxPct10 || (c.flags & 16)) h.pct = QString("%1%").arg(c.maxPct10 / 10.0, 0, 'f', c.maxPct10 < 100 ? 1 : 0);
            else h.pct = QString::fromUtf8("%1–%2%").arg(int(c.minPct10 / 10.0 + 0.5)).arg(int(c.maxPct10 / 10.0 + 0.5));
            h.lo = c.minPct10 / 1000.0;
            h.hi = c.maxPct10 / 1000.0;
            h.range = h.hi > 0;
        }
        return h;
    }
    if (!mi || mi->category == "status" || mi->power == 0) return h;
    const int e = effectiveness(mi->type, state.targets[t]);
    if (e < 0 || e > 16) return h;
    h.shown = true;
    h.eff = EffWord(e);
    h.effCol = EffColour(e);
    return h;
}

// One side's party balls (side 0 ours, 1 the foes'), in party order along `row`.
void BattlePanel::paintBalls(QPainter& p, const Dock& d, const QRectF& row, int side)
{
    bool any = false;
    for (int k = 0; k < 6; k++) any |= state.balls[side][k] != 0;
    if (!any) return;
    drawnPart(side ? "balls_foe" : "balls_ours", QRectF(row.x(), row.y(), 6 * 22 * d.k - 6 * d.k, 16 * d.k));
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (int k = 0; k < 6; k++)
        WBall(p, QRectF(row.x() + k * 22 * d.k, row.y(), 16 * d.k, 16 * d.k), state.balls[side][k], d.k);
    p.restore();
}

// One HP box (wide). mode: 0 plain, 1 a target screen's box that can be picked (glows, taller:
// effectiveness + range), 2 a target screen's box that can't ("out of reach", dimmed), 3 the
// Pokemon choosing now (a soft glow), 4 the user on a target screen ("the user", dimmed).
void BattlePanel::paintWideBox(QPainter& p, const Dock& d, const QRectF& r, int t, bool ours, int mode)
{
    const Mon& m = state.targets[t];
    if (!m.valid) return;
    const qreal k = d.k;
    if (picture != AppPicture::Recording) hpBoxRects.push_back({r, m.id, ours});   // (moved into window pixels after paint)
    drawnPart(ours ? "hp_ours" : "hp_foe", r);
    const QColor side = ours ? Duo::Green : Duo::Pink;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (mode == 2 || mode == 4) p.setOpacity(p.opacity() * 0.5);
    QPainterPath box = RoundBox(r, 12 * k);
    if (mode == 1) WGlow(p, box, QColor(side.red(), side.green(), side.blue(), 200), 9 * k);
    if (mode == 3) { QColor g = MenuStyle::Selection().classic ? theme().selRim : theme().you; g.setAlpha(170); WGlow(p, box, g, 6 * k); }   // (the one choosing: the selection's colour)
    QColor fill = Duo::Panel;
    fill.setAlpha(240);
    WShape(p, box, fill, mode == 2 || mode == 4 ? Duo::Line : side, (mode == 1 ? 3 : 2) * k, 0);
    const QRectF in = r.adjusted(12 * k, 7 * k, -12 * k, -6 * k);
    const bool fainted = m.hp == 0;
    // row 1: name (tier word after it), status icon, level
    const QRectF top(in.x(), in.y(), in.width(), 18 * k);
    const QString lv = m.level ? QString("Lv%1").arg(m.level) : QString();
    const qreal lvW = WTextWidth(p, lv, 16 * k);
    WText(p, top, Qt::AlignRight | Qt::AlignVCenter, lv, 16 * k, Duo::Dim);
    qreal right = top.right() - lvW - 6 * k;
    if (m.synced)   // level sync: battling at its player's level cap
    {
        const qreal w = BattleDraw::ChipWidth(p, SyncedWord, 10 * k);
        const QRectF sr(right - w, top.center().y() - 7 * k, w, 14 * k);
        BattleDraw::Chip(p, sr, SyncedWord, 10 * k);
        drawnPart(ours ? "synced_ours" : "synced_foe", sr);
        right = sr.left() - 4 * k;
    }
    if (fainted)
    {
        const qreal w = WTextWidth(p, "FNT", 12 * k) + 8 * k;
        QRectF tr(right - w, top.center().y() - 7 * k, w, 14 * k);
        p.fillPath(RoundBox(tr, 3 * k), QColor(110, 110, 118));
        WText(p, tr, Qt::AlignCenter, "FNT", 12 * k, Qt::white, false);
        right = tr.left() - 4 * k;
    }
    else if (m.status >= 1 && m.status <= 5)
    {
        const qreal dd = 15 * k;
        StatusIcon(p, QRectF(right - dd, top.center().y() - dd / 2, dd, dd), m.status);
        right -= dd + 4 * k;
    }
    const QString tier = TierName(m.rarity);
    const qreal tierW = tier.isEmpty() ? 0 : WTextWidth(p, tier, 12 * k) + 5 * k;
    const QString name = displayName(m.species, m.nick);
    const qreal nameW = std::min(WTextWidth(p, name, 16 * k), right - top.x() - tierW);
    WText(p, QRectF(top.x(), top.y(), nameW + 1, top.height()), Qt::AlignLeft | Qt::AlignVCenter, name, 16 * k, fainted ? Duo::Dim : Duo::Text);
    if (!tier.isEmpty())
        WText(p, QRectF(top.x() + nameW + 5 * k, top.y(), tierW, top.height()), Qt::AlignLeft | Qt::AlignVCenter, tier, 12 * k,
              fainted ? Duo::Dim : TierColor(m.rarity));
    // the HP bar; the chosen (target screen) or described (move list) move's damage range flashes on it (red, from the
    // HP after the strongest roll to the HP now)
    const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 0.f;
    // (10 units thick: the user, 2026-12-01, was 7)
    const QRectF bar(in.x(), top.bottom() + 5 * k, in.width(), 10 * k);
    p.fillPath(RoundBox(bar, 5 * k), QColor(39, 45, 59));
    if (frac > 0) p.fillPath(RoundBox(QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 5 * k), HpColour(frac));
    int slot = -1;
    for (int s = 0; s < 4; s++) if (chosenMove && state.moves[s].id == chosenMove) slot = s;
    const bool targetBox = mode == 1 || mode == 2 || mode == 4;
    // (on the move list: the described move's, on the foes it reaches)
    const int described = targetBox || ours ? -1 : describedMove();
    const bool reached = described >= 0 && (state.cells[described][t].flags & 2);
    const HitInfo h = mode == 1 ? hitInfo(slot, t) : reached ? hitInfo(described, t) : HitInfo();
    if (h.range && frac > 0)
    {
        const qreal a = 0.575 + 0.425 * std::cos(std::fmod(host.clock().nowMs() / 900.0, 1.0) * 2 * Pi);
        const qreal lo = std::max<qreal>(0, frac - h.hi);
        p.save();
        p.setClipPath(RoundBox(bar, 5 * k));
        p.setOpacity(p.opacity() * a);
        p.fillRect(QRectF(bar.x() + bar.width() * lo, bar.y(), bar.width() * (frac - lo), bar.height()), QColor(255, 79, 106));
        p.restore();
        flashOn = true;
    }
    // row 3: stat stage chips on the left; our HP in numbers on the right (a target box: the
    // effectiveness and range instead)
    const QRectF row3(in.x(), bar.bottom() + 2 * k, in.width(), 14 * k);
    if (targetBox)
    {
        const QRectF er(in.x(), bar.bottom() + 4 * k, in.width(), 16 * k);
        if (mode != 1) WText(p, er, Qt::AlignLeft | Qt::AlignVCenter, mode == 4 ? "the user" : "out of reach", 13 * k, Duo::Dim);
        else
        {
            QString left = h.eff;
            if (ours) left = left.isEmpty() ? QString("ally") : "ally " + left;
            WText(p, er, Qt::AlignLeft | Qt::AlignVCenter, left, 13 * k, h.eff.isEmpty() ? Duo::Dim : h.effCol);
            WText(p, er, Qt::AlignRight | Qt::AlignVCenter, h.pct, 13 * k, Duo::Text);
        }
    }
    else
    {
        qreal hpW = 0;
        if (ours)
        {
            const QString hp = QString("%1/%2").arg(m.hp).arg(m.maxHP);
            hpW = WTextWidth(p, hp, 12 * k) + 6 * k;
            WText(p, row3, Qt::AlignRight | Qt::AlignVCenter, hp, 12 * k, Duo::Dim);
        }
        static const char* stageNames[7] = {"Atk", "Def", "SpA", "SpD", "Spe", "Acc", "Eva"};
        qreal cx = row3.x();
        for (int s = 0; s < 7 && !fainted; s++)
        {
            const int st = int(m.stages[s]) - 6;
            if (!st) continue;
            const QString txt = QString("%1%2%3").arg(stageNames[s]).arg(st > 0 ? "+" : QString::fromUtf8("−")).arg(std::abs(st));
            const qreal cw = WTextWidth(p, txt, 11 * k) + 7 * k;
            if (cx + cw > row3.right() - hpW) break;   // no room: the rest are left out
            const QRectF chip(cx, row3.y(), cw, row3.height());
            p.fillPath(Pill(chip), st > 0 ? QColor(46, 150, 72) : QColor(196, 52, 52));
            WText(p, chip, Qt::AlignCenter, txt, 11 * k, Qt::white, false);
            cx = chip.right() + 3 * k;
        }
    }
    p.restore();
}

// --- the ability tabs ----------------------------------------------------------------------------

// Each frame (emulator thread): the game's ability pop-ups on screen (BattlePanel.h AbilityTab), a
// new one -> a tab of ours for the next queued 0x57 Pokemon of that side, one gone -> ours slides out.
namespace
{
// The tile number at a column and row of a text layer's map (engine A)
u32 TileOf(const GPU2D::Unit& unit, int bg, int column, int row)
{
    u8* vram;
    u32 mask;
    unit.GetBGVRAM(vram, mask);
    const u32 cnt = unit.BGCnt[bg];
    const u32 base = ((unit.DispCnt >> 27) & 7) * 0x10000 + ((cnt >> 8) & 0x1F) * 0x800;
    const bool wide = (cnt >> 14) & 1;
    const u32 block = (column >= 32 ? 1 : 0) + (row >= 32 ? (wide ? 2 : 1) : 0);
    return *(const u16*)&vram[(base + block * 0x800 + ((row & 31) * 32 + (column & 31)) * 2) & mask] & 0x3FF;
}
}  // namespace

bool BattlePanel::RowsUsed(const GPU2D::Unit& top, int from, int to)
{
    if (!(top.DispCnt & LayerBG3)) return false;
    for (int row = from; row < to; row++)
        for (int column = 0; column < 32; column++)
            if (TileOf(top, 3, column, row)) return true;
    return false;
}

void BattlePanel::watchAbilityTabs(NDS* nds, const State& s)
{
    const bool battle = s.inBattle || s.battleLoaded;
    std::vector<unsigned char> fresh = IronEngine::TakeAbilityPopups(nds);
    if (!battle) { popupQueue.clear(); gameTabUp[0] = gameTabUp[1] = false; abilityTabs.clear(); return; }
    popupQueue.insert(popupQueue.end(), fresh.begin(), fresh.end());
    while (popupQueue.size() > 16) popupQueue.pop_front();
    const bool aOnTop = nds->PowerControl9 & (1 << 15);
    const GPU2D::Unit& top = aOnTop ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
    const qint64 now = host.clock().nowMs();
    for (int side = 0; side < 2; side++)
    {
        // the layer's tiles in use (columns) and whether the scroll puts >= 16 pixels of them on screen
        const int bg = side == 0 ? 2 : 3;
        bool up = false;
        if ((top.DispCnt & (0x100u << bg)) && !(bg == 3 && (MoveBackgroundUp(top) || LevelStatsUp(top))))
        {
            const u32 cnt = top.BGCnt[bg];
            const int wq = (cnt >> 14) & 1 ? 64 : 32, hq = (cnt >> 15) & 1 ? 64 : 32;
            const int wpx = wq * 8;
            int x0 = 1 << 20, x1 = -1;
            for (int ty = 0; ty < std::min(hq, 24); ty++)   // (the screen's 24 rows; VOFS is 0)
                for (int tx = 0; tx < wq; tx++)
                {
                    if (!TileOf(top, bg, tx, ty)) continue;
                    x0 = std::min(x0, tx * 8);
                    x1 = std::max(x1, tx * 8 + 8);
                }
            if (x1 > x0)
            {
                const int h = top.BGXPos[bg] % wpx;
                int seen = 0;
                for (int x = x0; x < x1; x += 4)   // (on screen: (x - HOFS) mod width < 256)
                    if (((x - h) % wpx + wpx) % wpx < 256) seen += 4;
                up = seen >= 16;
            }
        }
        if (up && !gameTabUp[side])
        {
            // which Pokemon: the first queued pop-up of a Pokemon on this side. The BattleMon by its
            // ID (+0x19) in the clients' parties (the engine's PokeCon, +4: 4 x BattleParty of 6
            // pointers + count at +0x18): the panel's field list isn't read yet at the send-out
            u32 mon = 0;
            if (ram.mbPokeCon)
                for (size_t q = 0; q < popupQueue.size() && !mon; q++)
                    for (int c = 0; c < 4 && !mon; c++)
                    {
                        if (((c & 1) == (ram.mbMyClient & 1)) != (side == 0)) continue;   // (clients 0 / 2 one side, 1 / 3 the other)
                        const u32 party = ram.mbPokeCon + 4 + PartySize * c;
                        const u8 count = Rd8(nds, party + 24);
                        for (int k = 0; k < count && k < 6; k++)
                        {
                            const u32 p = Rd32(nds, party + 4 * k);
                            if (p < 0x02000000 || p >= 0x02400000 || Rd8(nds, p + 0x19) != popupQueue[q]) continue;
                            mon = p;
                            popupQueue.erase(popupQueue.begin() + q);
                            break;
                        }
                    }
            if (!mon)   // (none queued: the side's first one on the field)
            {
                const int lo = side == 0 ? 2 : 0;
                for (int t : {lo, lo + 1, side == 0 ? int(AllyCentre) : int(FoeCentre)})
                    if (s.targets[t].valid && s.targets[t].ptr) { mon = s.targets[t].ptr; break; }
            }
            AbilityTab tab;
            tab.side = side;
            tab.inMs = now;
            if (mon)
            {
                u16 nick[11] = {};
                readNickname(nds, mon, nick);
                tab.who = displayName(Rd16(nds, mon + RecStartFromSpecies), nick);
                const u16 ab = Rd16(nds, mon + RecStartFromSpecies + 0x0A);   // (BattleMon +0x16: the ability)
                tab.ability = GameData::AbilityName(ab);
            }
            // (one per side at a time, as the game's: a tab still up on this side slides out)
            for (AbilityTab& t : abilityTabs) if (t.side == side && !t.outMs) t.outMs = now;
            if (!tab.ability.isEmpty()) abilityTabs.push_back(tab);
            host.redraw();
        }
        else if (!up && gameTabUp[side])
        {
            if (!abHold) for (AbilityTab& t : abilityTabs) if (t.side == side && !t.outMs) t.outMs = now;
            host.redraw();
        }
        gameTabUp[side] = up;
    }
    // gone for good once slid out
    abilityTabs.erase(std::remove_if(abilityTabs.begin(), abilityTabs.end(), [&](const AbilityTab& t) { return t.outMs && now - t.outMs > 400; }),
                      abilityTabs.end());
}

// The tabs, placed where each side stands (2026-12-03, the lead): ours low, from the left edge,
// sitting just above the text box (its place when hidden: two lines), so clear of our HP boxes,
// balls and the buttons; the foe's high, from the right edge under their HP boxes, balls and field
// strip. A dark tab in the side's colour (ours green, theirs pink, as the HP boxes) with the
// Pokemon's name small and the ability big, an arrow end pointing in. Slides in 220 ms (ease-out,
// as the Bag / Pokemon panels), holds while the game's pop-up is up, out 200 ms; a second tab on a
// side while one slides out goes above ours / below theirs. `ourBottom`: the text box's top.
// Clipped to the battle area (a phone's cutout band and corners stay clear).
void BattlePanel::paintAbilityTabs(QPainter& p, const Dock& d, qreal hs, qreal ourBottom)
{
    if (abilityTabs.empty()) return;
    const qreal k = d.k;
    const qint64 now = host.clock().nowMs();
    const qreal W = 312 * k, H = 64 * k, arrow = 20 * k, gap = 10 * k;
    // the foe's: under their boxes (20 + 60), balls (+8 + 16) and the field strip (+10 + 22)
    const bool strip = state.engine && (state.fieldAll[0] || state.fieldOurs[0] || state.fieldTheirs[0]);
    const qreal foeTop = 20 + (HpBoxTall + 24) * hs + (strip ? 36 : 4) + 12;
    int stacked[2] = {};
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipRect(QRectF(0, 0, d.W, d.H));   // (the battle area: never into a phone's cutout)
    for (AbilityTab& t : abilityTabs)
    {
        const bool ours = t.side == 0;
        qreal show;
        if (t.outMs) { const qreal u = std::clamp<qreal>((now - t.outMs) / 200.0, 0, 1); show = 1 - u * u * u; }
        else { const qreal u = std::clamp<qreal>((now - t.inMs) / 220.0, 0, 1); show = 1 - (1 - u) * (1 - u) * (1 - u); }
        if (picture == AppPicture::Window && (t.outMs ? now - t.outMs < 220 : now - t.inMs < 240)) wideAnim = true;
        if (abShow >= 0 && !t.outMs) show = std::clamp<qreal>(abShow, 0, 1);   // (tests: stills of a fixed point of the slide, control ability_tab)
        if (show <= 0.001) { stacked[t.side]++; continue; }
        // ours: its bottom 12 above the text box; kept where it came in unless a taller box needs it
        // higher (a three-line message), so it never jumps down while up
        const int row = stacked[t.side]++;
        qreal y;
        if (ours)
        {
            // (kept as canvas units above the bottom edge: a recording's paint has another scale)
            const qreal want = (d.H - (ourBottom - 12 * k - H - row * (H + gap))) / k;
            if (picture == AppPicture::Window) t.lift = std::max(t.lift, want);
            y = d.H - std::max(t.lift, want) * k;
        }
        else y = d.rt(0, foeTop, 0, 0).y() + row * (H + gap);
        const qreal edge = ours ? d.lt(0, 0, 0, 0).x() : d.rt(1024, 0, 0, 0).x();
        // (flush with the battle area's edge, plus a little past it: a tab pulled out of the side)
        const qreal over = 14 * k, off = (1 - show) * (W + over + 30 * k);
        const qreal x0 = ours ? edge - over - off : edge + over + off;   // the flat end
        const qreal x1 = ours ? x0 + W : x0 - W;                           // the arrow's tip
        const qreal xa = ours ? x1 - arrow : x1 + arrow;
        QPainterPath tab;
        tab.moveTo(x0, y);
        tab.lineTo(xa, y);
        tab.lineTo(x1, y + H / 2);
        tab.lineTo(xa, y + H);
        tab.lineTo(x0, y + H);
        tab.closeSubpath();
        const QColor col = ours ? Duo::Green : Duo::Pink;
        p.save();
        p.setOpacity(p.opacity() * std::min<qreal>(1, show * 1.4));
        p.fillPath(tab.translated(0, 5 * k), QColor(0, 0, 0, 80));   // (its shadow)
        WGlow(p, tab, QColor(col.red(), col.green(), col.blue(), 70), 10 * k);
        QLinearGradient g(QPointF(x0, y), QPointF(x1, y));
        g.setColorAt(0, QColor(18, 20, 28, 242));
        g.setColorAt(0.65, QColor(24, 27, 37, 242));
        g.setColorAt(1, Mix(QColor(24, 27, 37), col, 0.30));
        WShape(p, tab, g, col, 2 * k, 0);
        // the text, from the flat end in
        const qreal pad = over + 18 * k, tw = W - pad - arrow - 8 * k;
        const QRectF whoR(ours ? x0 + pad : x0 - pad - tw, y + 7 * k, tw, 18 * k);
        const QRectF abR(ours ? x0 + pad : x0 - pad - tw, y + 24 * k, tw, 30 * k);
        const int al = (ours ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter;
        WText(p, whoR, al, t.who + "'s", 14 * k, Duo::Dim);
        qreal fs = 24 * k;
        while (fs > 15 * k && WTextWidth(p, t.ability, fs) > tw) fs -= k;
        WText(p, abR, al, t.ability, fs, Duo::Pastel);
        // a thin underline in the side's colour under the ability, fading off toward the arrow
        const qreal aw = std::min(tw, WTextWidth(p, t.ability, fs));
        const QRectF ul(ours ? abR.left() : abR.right() - aw, abR.bottom() - 1 * k, aw, 2 * k);
        QLinearGradient ug(ul.topLeft(), ul.topRight());
        ug.setColorAt(ours ? 0 : 1, col);
        ug.setColorAt(ours ? 1 : 0, QColor(col.red(), col.green(), col.blue(), 0));
        p.fillRect(ul, ug);
        drawnPart(ours ? "ability_ours" : "ability_foe", tab.boundingRect() & QRectF(0, 0, d.W, d.H));   // (as seen: clipped)
        p.restore();
    }
    p.restore();
}

void BattlePanel::paintBattleWide(QPainter& p, int winW, int winH)
{
    const Dock d = dockWide(winW, winH);
    const qreal k = d.k;
    WTheme = &theme();
    flashOn = false;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const bool tri = state.triple;
    const Mode mode = state.mode;
    // targets: next to the circle (the setting; never a triple) or on the HP boxes
    const bool arcTargets = mode == Targets && targetsByCircle && !tri;
    const bool boxTargets = mode == Targets && !arcTargets;
    int chosenSlot = -1;
    for (int s = 0; s < 4; s++) if (chosenMove && state.moves[s].id == chosenMove) chosenSlot = s;
    // the Pokemon choosing now (its HP box glows a little)
    const int chooserSlot = ram.tagLayout ? ram.tagSelf : (tri && state.chooser == 2) ? AllyCentre : 2 + (state.chooser & 1);

    // --- the fades: the message box in while a message is up, out while choosing; the buttons dim to 0.25 meanwhile. In 120 ms, out 200 ms, a gap of up to
    // 150 ms between two messages keeps the box up (no blink); smoothstep.
    QString text;
    if (mode == Hidden && state.showMessage) text = messageText();
    // (Ramps on the overlay clock: every paint, the recorder's too, shows where they are now, and
    // a window that paints seldom (hidden, Windows' services session) still finishes on time)
    {
        const qint64 now = host.clock().nowMs();
        bool want = !text.trimmed().isEmpty();
        if (want) { msgText = text; msgSeen = now; }
        else if (msgFade.value(now) > 0 && mode == Hidden && now - msgSeen < 150) want = true;
        const bool boxWasDown = msgFade.value(now) <= 0;
        msgFade.aim(want ? 1 : 0, want ? 1 / 0.12 : 1 / 0.20, now);
        msgAlpha = msgFade.value(now);
        const qreal btnWant = mode == Hidden ? 0.25 : 1.0;
        btnFade.aim(btnWant, btnFade.value(now) < btnWant ? 0.75 / 0.2 : 0.75 / 0.12, now);
        btnAlpha = btnFade.value(now);
        // (a Poke Ball out: the box slides to the top left in 0.15 s and back, msgTop)
        // (judged on the whole message (State::ballOut), so a box printing the throw's line goes up at once)
        // (want, not only msgAlpha: a box's first paint has alpha 0 and must still start at the top: review N1)
        const qreal topWant = (want || msgAlpha > 0) && (!text.trimmed().isEmpty() ? state.ballOut : ballMessage(msgText)) ? 1 : 0;
        if (boxWasDown) topSlide.jump(topWant, now);   // (a box coming up starts where it belongs)
        else topSlide.aim(topWant, 1 / 0.15, now);
        msgTop = topSlide.value(now);
        msgFading = msgAlpha != msgFade.target() || btnAlpha != btnWant || (want && text.trimmed().isEmpty()) || msgTop != topWant;
    }
    auto ease = [](qreal t) { return t * t * (3 - 2 * t); };
    if (picture == AppPicture::Window) wideAnim = false;   // (an ability tab moving sets it again: paintAbilityTabs)
    // The move pills (and the targets by the circle) in their rows: 50 tall, 62 apart (12 clear
    // between two: they touched before, 2026-12-03, the lead), the middle two nearer the circle
    auto pillRow = [&](int i) {
        static const qreal rowX[4] = {580, 594, 594, 580};
        return d.rb(rowX[i & 3], 308 + 62 * (i & 3), 230, 50);
    };
    // The message box's place (2026-12-02, the lead: the text box never overlaps another part):
    // bottom left, its bottom where it always was (454: over our HP boxes, which shrink to stay
    // under it: dockWide), as wide as the room left of the move pills / the Pokemon and Bag bars
    // (14 canvas pixels clear of them; up to 800), two lines tall and growing upward for more.
    auto msgBoxRect = [&](const QString& t) {
        const qreal left = d.lb(20, 0, 0, 0).x(), right = std::min(d.rb(584, 0, 0, 0).x() - 14 * k, left + 800 * k);
        const qreal w = right - left;
        const QRectF in(0, 0, w - 68 * k, 1000 * k);
        const qreal dv = DeviceScale(p);
        const QFontMetricsF fm(DeviceGameFont(p, 23 * k, dv));
        const qreal textH = fm.boundingRect(QRectF(0, 0, in.width() * dv, in.height() * dv), Qt::TextWordWrap, t).height() / dv;
        const qreal h = std::clamp(textH + 22 * k, 90 * k, 160 * k);
        const qreal bottom = d.lb(0, 454, 0, 0).y();
        // a Poke Ball out (msgTop): at the top left instead, under the round menu button
        const qreal top = d.lt(0, 74, 0, 0).y(), y = (bottom - h) + (top - (bottom - h)) * ease(msgTop);
        return QRectF(left, y, w, h);
    };

    // --- HP boxes and party balls
    const int n = tri ? 3 : 2;
    // the HP boxes' size (Settings, Game "HP box size"; dockWide fits it to this moment): a message
    // or the held move's details coming up shrinks them at once, then they ease back (~0.15 s)
    // (aimed by the window's paint only: a recording's or a shot's size has its own d.hs; every
    // paint shows where it is now, from the overlay clock)
    {
        const qint64 now = host.clock().nowMs();
        auto hsAtNow = [&] {   // (eases out, time constant 80 ms; within 0.004 = there)
            const qreal v = hsTo + (hsFrom - hsTo) * std::exp(-qreal(std::max<qint64>(0, now - hsAt)) / 80.0);
            return std::abs(v - hsTo) < 0.004 ? hsTo : v;
        };
        if (picture == AppPicture::Window)
        {
            // (shrinking is at once, so a text box coming up never covers them; growing back eases)
            const qreal cur = hsAtNow();
            if (hsTo <= 0 || d.hs < cur) { hsFrom = hsTo = d.hs; hsAt = now; }
            else if (d.hs != hsTo) { hsFrom = cur; hsTo = d.hs; hsAt = now; }
        }
        hsShown = hsAtNow();
        if (picture == AppPicture::Window && hsShown != hsTo) msgFading = true;   // (keep redrawing)
    }
    const qreal hs = hsShown > 0 ? hsShown : d.hs;
    Dock dh = d;
    dh.hs = hs;
    dh = dh.scaled();
    const qreal bw = (tri ? 170 : 200) * hs, bg = (tri ? 10 : 20) * hs, bh = (boxTargets ? 74 : HpBoxTall) * hs;
    const std::vector<int> foeOrder = tri ? std::vector<int>{0, FoeCentre, 1} : std::vector<int>{0, 1};
    const std::vector<int> ourOrder = tri ? std::vector<int>{2, AllyCentre, 3} : std::vector<int>{2, 3};
    const qreal foeX = 1004 - n * bw - (n - 1) * bg, ourY = 552 - HpRowTall * hs;
    for (int i = 0; i < n; i++)
    {
        const QRectF fr = d.rt(foeX + i * (bw + bg), 20, bw, bh);
        const QRectF orr = d.lb(20 + i * (bw + bg), ourY, bw, bh);
        const int f = foeOrder[i], o = ourOrder[i];
        auto boxMode = [&](int t) {
            if (!boxTargets) return (mode == Actions || mode == Moves) && t == chooserSlot ? 3 : 0;
            return state.allowed[t] && state.targets[t].valid ? 1 : t == chooserSlot ? 4 : 2;
        };
        paintWideBox(p, dh, fr, f, false, boxMode(f));
        paintWideBox(p, dh, orr, o, true, boxMode(o));
        if (boxTargets)
        {
            for (int t : {f, o})
                if (state.allowed[t] && state.targets[t].valid)
                {
                    const QRectF r = t == f ? fr : orr;
                    buttonRects[t] = r.toRect();
                    buttonShapes[t] = RoundBox(r, 12 * dh.k);
                }
        }
    }
    if (!boxTargets)
    {
        paintBalls(p, dh, d.rt(1004 - 126 * hs, 20 + (HpBoxTall + 8) * hs, 6 * 22 * hs, 16 * hs), 1);
        paintBalls(p, dh, d.lb(20, 552 - 16 * hs, 6 * 22 * hs, 16 * hs), 0);
    }
    if (sideUp() || driveHidden)   // the Bag / Pokemon panel: the battle dims, our HP boxes stay on top
    {
        // (the whole window, a phone's cutout band and rounded corners included: the battle screen
        // is laid out in the window less those (battleOff), the dim isn't; 2026-12-03, the lead's
        // phone showed a bright strip left, top and bottom)
        p.fillRect(paintNow.isEmpty() ? QRectF(0, 0, d.W, d.H) : QRectF(-QPointF(battleOff), QSizeF(paintNow)), QColor(10, 12, 18, 115));
        for (int i = 0; i < n; i++) paintWideBox(p, dh, d.lb(20 + i * (bw + bg), ourY, bw, bh), ourOrder[i], true, 0);
        paintBalls(p, dh, d.lb(20, 552 - 16 * hs, 6 * 22 * hs, 16 * hs), 0);
        paintSidePanel(p, d);
        p.restore();
        return;
    }
    if (state.engine)   // Engine 7: weather, Trick Room, each side's effects: under the foes' balls
    {
        const QString all = QString::fromUtf8(state.fieldAll), ours = QString::fromUtf8(state.fieldOurs), theirs = QString::fromUtf8(state.fieldTheirs);
        qreal x = d.rt(1004, 0, 0, 0).x();
        const qreal y = d.rt(0, 20 + (boxTargets ? 84 : HpBoxTall + 34) * hs, 0, 0).y(), h = 22 * k;
        for (const auto& [t, col] : {std::pair<QString, QColor>{theirs, Duo::Pink}, {all, Duo::Text}, {ours, Duo::Green}})
        {
            if (t.isEmpty()) continue;
            const qreal w = std::min(WTextWidth(p, t, 13 * k) + 16 * k, 260 * k);
            const QRectF r(x - w, y, w, h);
            QColor f = Duo::Panel;
            f.setAlpha(225);
            WShape(p, Pill(r), f, col, 1.5 * k, 0);
            WText(p, r.adjusted(8 * k, 0, -8 * k, 0), Qt::AlignCenter, t, 13 * k, Duo::Text);
            drawnPart("field", r);
            x = r.left() - 6 * k;
        }
    }

    // --- the buttons
    const QPointF bigC = d.rb(922, 470, 0, 0).topLeft(), smallC = d.rb(976, 344, 0, 0).topLeft();
    const qreal bigR = 82 * k, smallR = 28 * k;
    // (q: the painter it draws with: the window's, or the dimmed buttons' layer below)
    auto smallDisc = [&](QPainter& q, QPointF c, const QString& label, const QColor& hi, const QColor& lo, const QColor& border, QPainterPath& shape, QRect& rect) {
        QPainterPath dp = Disc(c, smallR);
        WShape(q, dp, DiscFill(c, smallR, hi, lo), border, 3 * k, 3 * k);
        WText(q, QRectF(c.x() - smallR, c.y() - smallR, 2 * smallR, 2 * smallR), Qt::AlignCenter, label, 14 * k, Qt::white);
        drawnPart(label == "Shift" ? "shift" : "run_back", dp.boundingRect());
        shape = dp;
        rect = dp.boundingRect().toRect();
    };
    auto typeBadge = [&](QPointF c, qreal r, int type) {
        if (TypeSymbols())   // our own type symbol (PanelStyle::TypeBadge: a white symbol in a circle of the type's colour)
        {
            TypeBadge(p, c, r, type);
            return;
        }
        // the game's type icon (32 x 16) in a round badge of its own colours, at whole device pixels
        const QImage ic = GameData::TypeIcon(type);
        const QColor col = ic.isNull() ? TypeColors[type % TypeCount] : QColor::fromRgba(ic.pixel(3, 8));
        p.save();
        p.setPen(QPen(QColor(255, 255, 255, 180), 2 * k));
        p.setBrush(col);
        p.drawEllipse(c, r, r);
        if (!ic.isNull())
        {
            const qreal dv = DeviceScale(p);
            const int sc = std::max(1, int(2 * r * dv * 0.92 / 32));
            const QRectF dst(std::round(c.x() * dv - 16 * sc) / dv, std::round(c.y() * dv - 8 * sc) / dv, 32.0 * sc / dv, 16.0 * sc / dv);
            p.setClipPath(Disc(c, r - 1.5 * k));
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.drawImage(dst, ic);
        }
        p.restore();
    };
    // the move details / a hint in the text box's place
    auto textBox = [&](const QRectF& r, const QColor& border) {
        if (picture == AppPicture::Window) wideTextRect = r;
        QPainterPath tb = RoundBox(r, 16 * k);
        p.fillPath(tb.translated(0, 6 * k), QColor(0, 0, 0, 70));
        WShape(p, tb, QColor(18, 20, 28, 242), border, 2 * k, 0);
    };

    if (mode == Actions || mode == Hidden)
    {
        // The buttons overlap (the bars tuck under Fight, Run sits by it). Dimmed (a message is up),
        // each drawn at its own opacity would show through the others (the Pokemon bar's outline
        // through Fight, Bag inside it): so they're drawn at full strength into one layer of their
        // own (device pixels, only the buttons' corner of the window) and that layer is put on
        // at the dim opacity, with the message box's shape cut out (no buttons seen through it).
        const qreal e0 = ease(msgAlpha);
        const bool boxUp = e0 > 0.001 && !msgText.trimmed().isEmpty();
        const QRectF msgRect = msgBoxRect(msgText);
        auto paintButtons = [&](QPainter& q) {
            // Pokemon and Bag: rounded bars tucked under Fight; Run above it on the same right edge
            static const char* labels[4] = {"Fight", "Bag", "Pokémon", "Run"};
            const QRectF bars[2] = {d.rb(600, 484, 300, 54), d.rb(600, 418, 300, 54)};   // Bag, Pokemon
            const QColor barHi[2] = {QColor(74, 58, 24), QColor(38, 64, 47)}, barLo[2] = {QColor(110, 86, 38), QColor(53, 107, 70)};
            const QColor barLine[2] = {Duo::Amber, Duo::Green};
            for (int b = 0; b < 2; b++)
            {
                const int i = b == 0 ? 1 : 2;
                const bool off = actionOff(i);   // a VS battle: no Bag; direct controls: the game's verdict
                QLinearGradient g(bars[b].topLeft(), bars[b].topRight());
                g.setColorAt(0, off ? Duo::Card : barHi[b]);
                g.setColorAt(1, off ? Duo::Card2 : barLo[b]);
                QPainterPath bp = Pill(bars[b]);
                WShape(q, bp, g, off ? Duo::Line : barLine[b], 3 * k, 3 * k);
                drawnPart(b == 0 ? "bar_bag" : "bar_pokemon", bars[b]);
                WText(q, bars[b].adjusted(30 * k, 0, -bigR, 0), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(labels[i]), 21 * k, off ? Duo::Dim : Duo::Text);
                if (!off && mode == Actions)
                {
                    // (the part under Fight's circle is Fight's)
                    QPainterPath hit = bp.subtracted(Disc(bigC, bigR + 4 * k));
                    buttonShapes[i] = hit;
                    buttonRects[i] = hit.boundingRect().toRect();
                }
            }
            QPainterPath fight = Disc(bigC, bigR);
            drawnPart("circle", fight.boundingRect());
            WGlow(q, fight, QColor(255, 107, 107, 110), 14 * k);
            WShape(q, fight, DiscFill(bigC, bigR, QColor(255, 138, 154), QColor(224, 69, 92)), QColor(255, 179, 200), 4 * k, 4 * k);
            WText(q, QRectF(bigC.x() - bigR, bigC.y() - bigR, 2 * bigR, 2 * bigR), Qt::AlignCenter, "Fight", 30 * k, Qt::white);
            QPainterPath runShape;
            QRect runRect;
            if (state.canBack)   // a later Pokemon: Back in Run's place (as the game's own menu), like the move list's Back
            {
                QPainterPath bs;
                QRect br;
                smallDisc(q, smallC, "Back", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), bs, br);
                if (mode == Actions)
                {
                    backShape = bs; backRect = br;
                    if (state.cursor == CursorBack) WSelected(q, bs, k);
                }
            }
            else if (actionOff(3))   // (direct controls: no running here: greyed, not a button)
                smallDisc(q, smallC, "Run", QColor(96, 102, 118), QColor(60, 64, 76), QColor(110, 116, 130), runShape, runRect);
            else smallDisc(q, smallC, "Run", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), runShape, runRect);
            if (mode == Actions)
            {
                buttonShapes[0] = fight;
                buttonRects[0] = fight.boundingRect().toRect();
                if (!actionOff(3)) { buttonShapes[3] = runShape; buttonRects[3] = runRect; }
                const QPainterPath* sel = state.cursor >= 0 && state.cursor < 4 && !buttonShapes[state.cursor].isEmpty()
                                          ? (state.cursor == 1 || state.cursor == 2 ? nullptr : &buttonShapes[state.cursor]) : nullptr;
                if (state.cursor == 1 || state.cursor == 2) { QPainterPath bp = Pill(bars[state.cursor == 1 ? 0 : 1]); WSelected(q, bp, k); }
                else if (sel) WSelected(q, *sel, k);
            }
        };
        if (btnAlpha >= 0.999) paintButtons(p);
        else
        {
            // the buttons' corner (bars, Fight, Run) with room for glows and shadows
            const QRectF area = d.rb(560, 300, 464, 276).adjusted(-24 * k, -24 * k, 24 * k, 24 * k);
            const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
            const QRect dev = p.worldTransform().mapRect(area).toAlignedRect();   // (in the device's logical pixels)
            const QSize px(std::max(1, int(std::ceil(dev.width() * dpr))), std::max(1, int(std::ceil(dev.height() * dpr))));
            QImage layer(px, QImage::Format_ARGB32_Premultiplied);
            layer.setDevicePixelRatio(dpr);
            layer.fill(Qt::transparent);
            {
                QPainter q(&layer);
                q.setRenderHints(p.renderHints());
                q.setFont(p.font());
                q.setWorldTransform(p.worldTransform() * QTransform::fromTranslate(-dev.x(), -dev.y()));
                paintButtons(q);
                if (boxUp)   // the message box's place: nothing of the buttons under it
                {
                    q.setCompositionMode(QPainter::CompositionMode_Clear);
                    q.fillPath(RoundBox(msgRect, 16 * k), Qt::transparent);
                }
            }
            p.save();
            p.setWorldTransform(QTransform::fromTranslate(dev.x(), dev.y()));
            p.setOpacity(p.opacity() * btnAlpha);
            p.drawImage(QPointF(0, 0), layer);
            p.restore();
        }
        // the message box (V3Message), faded in and out
        const qreal e = ease(msgAlpha);
        if (e > 0.001 && !msgText.trimmed().isEmpty())
        {
            p.save();
            p.setOpacity(p.opacity() * e);
            const QRectF r = msgRect;
            textBox(r, Duo::Line);
            drawnPart("text_box", r);
            WText(p, r.adjusted(28 * k, 10 * k, -40 * k, -10 * k), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, msgText, 23 * k, Duo::Text);
            WText(p, QRectF(r.right() - 34 * k, r.bottom() - 28 * k, 20 * k, 20 * k), Qt::AlignCenter, QString::fromUtf8("▼"), 16 * k, theme().you, false);
            p.restore();
        }
    }
    else if (mode == Moves)
    {
        const int held = describedMove();
        for (int i = 0; i < 4; i++)
        {
            const QRectF r = pillRow(i);
            const Move& m = state.moves[i];
            QPainterPath pp = Pill(r);
            drawnPart("move", r);
            p.save();
            if (held >= 0 && held != i) p.setOpacity(p.opacity() * 0.45);
            if (!m.id)
            {
                QColor f = Duo::Panel;
                f.setAlpha(130);
                p.fillPath(pp, f);
                p.setPen(QPen(Duo::Line, 2 * k, Qt::DashLine));
                p.drawPath(pp);
                WText(p, r, Qt::AlignCenter, QString::fromUtf8("—"), 18 * k, Duo::Dim);
                p.restore();
                continue;
            }
            const std::optional<MoveInfo> info = moveOf(m.id);
            const int type = info ? info->type : 0;
            const bool usable = m.pp > 0 && !m.locked;
            const QColor tc = usable ? TypeColors[type % TypeCount] : QColor(90, 90, 98);
            QLinearGradient g(r.topLeft(), r.topRight());
            g.setColorAt(0, Mix(Duo::Edge, tc, held == i ? 0.45 : 0.28));
            g.setColorAt(1, Mix(Duo::Edge, tc, held == i ? 0.85 : 0.6));
            if (held == i) WGlow(p, pp, QColor(tc.red(), tc.green(), tc.blue(), 180), 12 * k);
            WShape(p, pp, g, tc.lighter(140), 3 * k, 3 * k);
            typeBadge(QPointF(r.x() + 27 * k, r.center().y()), 14 * k, type);
            const QString pp2 = QString("%1/%2").arg(m.pp).arg(m.maxPP);
            const qreal ppW = WTextWidth(p, pp2, 14 * k);
            const QColor ppCol = m.pp == 0 ? QColor(255, 120, 100) : (m.maxPP && m.pp * 4 <= m.maxPP ? Duo::Amber : QColor(233, 236, 243, 205));
            WText(p, QRectF(r.right() - 14 * k - ppW, r.y(), ppW + 1, r.height()), Qt::AlignRight | Qt::AlignVCenter, pp2, 14 * k, ppCol);
            const QString name = info ? QString::fromStdString(info->name) : QString("Move %1").arg(m.id);
            WText(p, QRectF(r.x() + 51 * k, r.y(), r.width() - 51 * k - 24 * k - ppW, r.height()), Qt::AlignLeft | Qt::AlignVCenter, name, 18 * k,
                  usable ? Duo::Text : Duo::Dim);
            buttonShapes[i] = pp;
            buttonRects[i] = r.toRect();
            if (state.cursor == i) WSelected(p, pp, k);
            p.restore();
        }
        // the big circle: Mega (a toggle) when this Pokemon can; else who is choosing
        p.save();
        if (held >= 0) p.setOpacity(p.opacity() * 0.45);
        QPainterPath big = Disc(bigC, bigR);
        drawnPart("circle", big.boundingRect());
        if (state.canMega)
        {
            if (state.megaOn) WGlow(p, big, QColor(255, 122, 220, 200), 16 * k);
            WShape(p, big, DiscFill(bigC, bigR, QColor(224, 112, 216), QColor(154, 58, 154)), QColor(255, 179, 230), 4 * k, 4 * k);
            WText(p, QRectF(bigC.x() - bigR, bigC.y() - bigR, 2 * bigR, state.megaOn ? 1.6 * bigR : 2 * bigR), Qt::AlignCenter, "Mega", 26 * k, Qt::white);
            if (state.megaOn) WText(p, QRectF(bigC.x() - bigR, bigC.y() + 0.15 * bigR, 2 * bigR, 0.6 * bigR), Qt::AlignCenter, QString::fromUtf8("ON ✓"), 14 * k, QColor(255, 214, 245));
            megaShape = big;
            megaRect = big.boundingRect().toRect();
            if (state.cursor == CursorMega) WSelected(p, big, k);
        }
        else
        {
            WShape(p, big, DiscFill(bigC, bigR, Duo::Card2, Duo::Panel), Duo::Line, 4 * k, 4 * k);
            const QString who = state.species ? displayName(state.species, state.nick) : QString();
            WText(p, QRectF(bigC.x() - bigR + 10 * k, bigC.y() - bigR, 2 * bigR - 20 * k, 2 * bigR), Qt::AlignCenter, who, 16 * k, Duo::Dim);
        }
        smallDisc(p, smallC, "Back", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), backShape, backRect);
        if (state.cursor == CursorBack) WSelected(p, backShape, k);
        if (state.canShift)   // a triple's side Pokemon: Shift (to the centre) beside Back
        {
            smallDisc(p, smallC - QPointF(66 * k, 0), "Shift", QColor(255, 214, 120), QColor(200, 140, 40), QColor(255, 226, 170), shiftShape, shiftRect);
            if (state.cursor == CursorShift) WSelected(p, shiftShape, k);
        }
        p.restore();
        // the held move's details (V3Held): in the text box's place
        if (held >= 0)
        {
            const Move& m = state.moves[held];
            const std::optional<MoveInfo> info = moveOf(m.id);
            const MoveInfo* mi = info ? &*info : nullptr;
            const int type = mi ? mi->type : 0;
            const QColor tc = TypeColors[type % TypeCount];
            const QRectF r = d.lb(20, 330, 556, 126);
            textBox(r, tc.lighter(140));
            drawnPart("held_box", r);
            const QRectF in = r.adjusted(20 * k, 12 * k, -20 * k, -10 * k);
            typeBadge(QPointF(in.x() + 14 * k, in.y() + 14 * k), 14 * k, type);
            const QString name = mi ? QString::fromStdString(mi->name) : QString();
            const qreal nameW = WTextWidth(p, name, 21 * k);
            WText(p, QRectF(in.x() + 38 * k, in.y(), nameW + 2, 28 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 21 * k, Duo::Text);
            qreal x = in.x() + 38 * k + nameW + 10 * k;
            const QImage cat = GameData::CategoryIcon(mi ? QString::fromStdString(mi->category) : QString("status"));
            if (!cat.isNull())   // the game's category icon (32 x 16), whole device pixels
            {
                const qreal dv = DeviceScale(p);
                const int sc = std::max(1, int(16 * k * dv / 16));
                const QRectF dst(std::round(x * dv) / dv, std::round((in.y() + 14 * k) * dv - 8 * sc) / dv, 32.0 * sc / dv, 16.0 * sc / dv);
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform, false);
                p.drawImage(dst, cat);
                p.restore();
                x = dst.right() + 8 * k;
            }
            QStringList bits;
            if (mi && mi->power > 1) bits << QString("Pow %1").arg(mi->power);
            if (mi) bits << (mi->accuracy > 100 || mi->accuracy == 0 ? QString::fromUtf8("Acc —") : QString("Acc %1").arg(mi->accuracy));
            bits << QString("PP %1/%2").arg(m.pp).arg(m.maxPP ? m.maxPP : mi ? mi->pp : 0);
            if (mi && mi->priority) bits << QString("Priority %1%2").arg(mi->priority > 0 ? "+" : "").arg(mi->priority);
            WText(p, QRectF(x, in.y(), in.right() - x, 28 * k), Qt::AlignRight | Qt::AlignVCenter, bits.join(QString::fromUtf8(" · ")), 14 * k, Duo::Dim);
            // what it does to each Pokemon it reaches (the engine's numbers, else the type guess)
            State t = state;
            const u16 keep = chosenMove;
            chosenMove = m.id;
            allowTargets(t);
            chosenMove = keep;
            qreal lx = in.x();
            const qreal ly = in.y() + 34 * k, lh = 20 * k;
            bool first = true;
            for (int i : {0, FoeCentre, 1, 2, AllyCentre, 3})
            {
                if (!state.targets[i].valid || !t.allowed[i]) continue;
                const HitInfo h = hitInfo(held, i);
                if (!h.shown) continue;
                QString who = displayName(state.targets[i].species, state.targets[i].nick);
                auto piece = [&](const QString& s, const QColor& c) {
                    const qreal w = WTextWidth(p, s, 15 * k);
                    if (lx + w > in.right()) return false;
                    WText(p, QRectF(lx, ly, w + 1, lh), Qt::AlignLeft | Qt::AlignVCenter, s, 15 * k, c);
                    lx += w;
                    return true;
                };
                if (!first && !piece(QString::fromUtf8(" · "), Duo::Dim)) break;
                first = false;
                if (!piece(who + " ", Duo::Text)) break;
                if (!h.eff.isEmpty() && !piece(h.eff + (h.pct.isEmpty() ? "" : " "), h.effCol)) break;
                if (!h.pct.isEmpty() && !piece(h.pct, Duo::Text)) break;
            }
            const QString desc = mi ? QString::fromStdString(mi->desc) : QString();
            WText(p, QRectF(in.x(), ly + lh + 4 * k, in.width(), in.bottom() - ly - lh - 4 * k), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, desc, 14 * k, Duo::Dim);
        }
    }
    else if (mode == GiveUp)
    {
        // the question in the message box's place, Yes and No in the move pills', Run in the circle
        const QRectF r = msgBoxRect(giveUpQuestion);
        textBox(r, Duo::Line);
        drawnPart("text_box", r);
        WText(p, r.adjusted(28 * k, 10 * k, -28 * k, -10 * k), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, giveUpQuestion, 23 * k, Duo::Text);
        const QPainterPath big = Disc(bigC, bigR);
        drawnPart("circle", big.boundingRect());
        WShape(p, big, DiscFill(bigC, bigR, Duo::Card2, Duo::Panel), Duo::Line, 4 * k, 4 * k);
        WText(p, big.boundingRect(), Qt::AlignCenter, "Run", 26 * k, Duo::Dim);
        for (int i = 0; i < 2; i++)
        {
            const QRectF b = pillRow(i + 1);
            const QPainterPath pill = Pill(b);
            drawnPart("answer", b);
            QLinearGradient g(b.topLeft(), b.topRight());
            g.setColorAt(0, Mix(Duo::Edge, GiveUpColour[i], 0.28));
            g.setColorAt(1, Mix(Duo::Edge, GiveUpColour[i], 0.6));
            WShape(p, pill, g, GiveUpColour[i], 3 * k, 3 * k);
            WText(p, b, Qt::AlignCenter, GiveUpLabel[i], 20 * k, Duo::Text);
            buttonShapes[i] = pill;
            buttonRects[i] = b.toRect();
            if (state.cursor == i) WSelected(p, pill, k);
        }
    }
    else   // Targets
    {
        // (a Poke Ball's foe: the ball's name where the move's would be, no type)
        const bool ballPick = directBallItem >= 0 && directBallItem < state.dbagCount;
        const std::optional<MoveInfo> info = ballPick ? std::nullopt : moveOf(chosenMove);
        const int type = info ? info->type : 0;
        const QColor tc = TypeColors[type % TypeCount];
        const QString mname = ballPick ? GameData::ItemName(state.dbag[directBallItem].item)
                              : info        ? QString::fromStdString(info->name)
                                            : QString();
        // the big circle shows the chosen move (or ball)
        QPainterPath big = Disc(bigC, bigR);
        drawnPart("circle", big.boundingRect());
        WShape(p, big, DiscFill(bigC, bigR, tc, tc.darker(190)), tc.lighter(140), 4 * k, 4 * k);
        if (!ballPick) typeBadge(QPointF(bigC.x(), bigC.y() - 22 * k), 16 * k, type);
        WText(p, QRectF(bigC.x() - bigR + 8 * k, bigC.y() + 2 * k, 2 * bigR - 16 * k, 24 * k), Qt::AlignCenter, mname, 18 * k, Qt::white);
        if (arcTargets)
            WText(p, QRectF(bigC.x() - bigR, bigC.y() + 26 * k, 2 * bigR, 18 * k), Qt::AlignCenter, "choose a target", 12 * k, QColor(200, 192, 240));
        smallDisc(p, smallC, "Back", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), backShape, backRect);
        if (state.cursor == CursorBack) WSelected(p, backShape, k);
        if (boxTargets)
        {
            const QRectF r = d.lb(20, 386, 556, 60);
            textBox(r, Duo::Line);
            drawnPart("hint_box", r);
            WText(p, r.adjusted(22 * k, 0, -22 * k, 0), Qt::AlignLeft | Qt::AlignVCenter,
                  mname.isEmpty() ? QString("Tap a glowing Pokémon") : mname + QString(": tap a glowing Pokémon"), 20 * k, Duo::Text);
            const int c = state.cursor;
            if (c >= 0 && c < Targets6 && !buttonShapes[c].isEmpty()) WSelected(p, buttonShapes[c], k);
        }
        else
        {
            // the targets as pills in the moves' rows: the foes, the ally, then the user (not pickable)
            std::vector<int> rows;
            for (int i : {0, 1, 2, 3}) if (state.targets[i].valid && i != chooserSlot) rows.push_back(i);
            if (state.targets[chooserSlot].valid) rows.push_back(chooserSlot);
            static const char* where[4] = {"foe left", "foe right", "ally", "ally"};
            for (size_t row = 0; row < rows.size() && row < 4; row++)
            {
                const int t = rows[row];
                const Mon& m = state.targets[t];
                const QRectF r = pillRow(int(row));
                QPainterPath pp = Pill(r);
                drawnPart("target_pill", r);
                const QString name = displayName(m.species, m.nick);
                if (t == chooserSlot || !state.allowed[t])
                {
                    QColor f = Duo::Panel;
                    f.setAlpha(128);
                    p.fillPath(pp, f);
                    p.setPen(QPen(QColor(74, 82, 104), 2 * k, Qt::DashLine));
                    p.drawPath(pp);
                    WText(p, r.adjusted(18 * k, 0, -14 * k, 0), Qt::AlignLeft | Qt::AlignVCenter,
                          t == chooserSlot ? name + " (the user)" : name, 15 * k, Duo::Dim);
                    continue;
                }
                const bool foe = t < 2;
                QColor f = Duo::Panel;
                f.setAlpha(245);
                WShape(p, pp, f, foe ? Duo::Pink : Duo::Green, 3 * k, 3 * k);
                const QRectF in = r.adjusted(18 * k, 6 * k, -18 * k, -6 * k);
                const HitInfo h = hitInfo(chosenSlot, t);
                const QString pct = (h.eff.isEmpty() ? QString() : h.eff + " ") + h.pct;
                const qreal pw = WTextWidth(p, pct, 13 * k);
                const qreal nameW = std::min(WTextWidth(p, name, 15 * k), in.width() - pw - 8 * k);
                WText(p, QRectF(in.x(), in.y(), nameW + 1, 20 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 15 * k, Duo::Text);
                WText(p, QRectF(in.x() + nameW + 5 * k, in.y(), std::max<qreal>(0, in.width() - nameW - pw - 10 * k), 20 * k),
                      Qt::AlignLeft | Qt::AlignVCenter, where[t], 11 * k, Duo::Dim);
                if (!h.eff.isEmpty())
                {
                    const qreal ew = WTextWidth(p, h.eff, 13 * k);
                    WText(p, QRectF(in.right() - pw, in.y(), ew + 1, 20 * k), Qt::AlignLeft | Qt::AlignVCenter, h.eff, 13 * k, h.effCol);
                }
                WText(p, QRectF(in.right() - pw, in.y(), pw + 1, 20 * k), Qt::AlignRight | Qt::AlignVCenter, h.pct, 13 * k, Duo::Text);
                const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 0.f;
                const QRectF bar(in.x(), in.y() + 24 * k, in.width(), 7 * k);
                p.fillPath(RoundBox(bar, 3.5 * k), QColor(39, 45, 59));
                if (frac > 0) p.fillPath(RoundBox(QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 3.5 * k), HpColour(frac));
                if (h.range && frac > 0)
                {
                    const qreal a = 0.575 + 0.425 * std::cos(std::fmod(host.clock().nowMs() / 900.0, 1.0) * 2 * Pi);
                    const qreal lo = std::max<qreal>(0, frac - h.hi);
                    p.save();
                    p.setClipPath(RoundBox(bar, 3.5 * k));
                    p.setOpacity(p.opacity() * a);
                    p.fillRect(QRectF(bar.x() + bar.width() * lo, bar.y(), bar.width() * (frac - lo), bar.height()), QColor(255, 79, 106));
                    p.restore();
                    flashOn = true;
                }
                buttonShapes[t] = pp;
                buttonRects[t] = r.toRect();
                if (state.cursor == t) WSelected(p, pp, k);
            }
        }
    }
    // the level-up card: on the text box's top edge (left), out of the way of everything else
    {
        const QRectF tb = msgBoxRect(msgText);
        paintLevelUp(p, QRectF(tb.left(), 0, tb.width(), tb.top() - 10 * k), k);
    }
    // >> : above Run / Back on the right edge, clear of the foes' row (top) and Run (316); dimmed
    // with the buttons while a message is up, still tappable. Not on the battle's opening (no
    // buttons yet) or a test's picture of another window.
    if (state.inBattle)
    {
        const QPointF c = d.rb(976, 262, 0, 0).topLeft();
        const qreal r = 22 * k;
        paintFF(p, c, r, k, mode == Hidden ? std::max<qreal>(btnAlpha, 0.45) : 1.0);
        const QRectF fr(c.x() - r, c.y() - r, 2 * r, 2 * r);
        if (picture == AppPicture::Window) ffRect = fr;
        drawnPart("ff", fr);
    }
    // the ability pop-ups (over the buttons, under the affix pop-up): ours above the text box (as
    // it is now, else its two-line place)
    // (a Poke Ball's box at the top left doesn't count: its place at the bottom does)
    paintAbilityTabs(p, d, hs, d.lb(0, 454, 0, 0).y() - msgBoxRect(msgAlpha > 0 ? msgText : QString()).height());
    p.restore();
    WTheme = nullptr;
    // the affix pop-up last (over the boxes and the text box)
    paintAffixPopup(p, d);
}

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
const char* const SideCatNames[4] = {"Poké Balls", "HP / PP", "Status", "Battle Items"};
const int SideCatIcon[4] = {4, 17, 27, 57};   // Poke Ball, Potion, Full Heal, X Attack (their real icons)
const int SideBagCell[6][2] = {{65, 35}, {190, 35}, {65, 85}, {190, 85}, {65, 135}, {190, 135}};
// what the panels' taps do (sideHits ids)
enum { SideCat = 100, SideItem = 200, SideUse = 300, SideClose = 301, SidePrev = 302, SideNext = 303,
       SideMon = 400, SideSwitch = 500, SideSummary = 501, SideBack = 502, SideOutside = 900 };
bool PpItem(int item) { return item == 38 || item == 39 || item == 154; }   // Ether, Max Ether, Leppa Berry: a move to pick
constexpr int SideItemIds = 60;      // SideItem + a category's place (the ids up to SideUse)
constexpr int SidePageItems = 12;    // items on a page of the Bag panel (4 x 3)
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
        else sideMon = sideMon == k ? -1 : k;
    }
    else if (game == Side::Mon && id == SideBack)
    {
        if (sideUseItem) { sideUseItem = 0; sidePanel = Side::Bag; sideCursorOn(SideItem + sideItem); }   // back to the Bag, on the item
        else if (sideMon >= 0) sideMon = -1;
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
    // highlight where the step leads (else the first part), and on the Bag's items it picks
    int id = -1;
    if (pressed & BtnA) id = hits[c].second;
    else if (pressed & BtnB && sidePanel == Side::Bag && hits[c].second == SideUse) { sideCursorOn(SideItem + sideItem); host.redraw(); return; }
    else if (pressed & BtnB) id = sidePanel == Side::Bag ? (sideCat >= 0 ? SideBack : SideClose) : SideBack;
    if (id < 0) return;
    sideCursor = 0;
    sideAction(id);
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
        for (int i = 0; i < 6; i++) if (state.party[i].valid) hits.push_back({g.mons[i], SideMon + i});
        if (sideMon >= 0 && !sideUseItem)
        {
            const State::Card& cd = state.party[sideMon];
            if (state.direct ? directMonOk(sideMon) : cd.valid && !cd.out && cd.m.hp > 0) hits.push_back({g.switchIn, SideSwitch});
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

// The tap areas in window pixels: the window's battle area as paint() lays it out sideways
// (FullArea less 0.4 of the corner margin, battleOff = its top left), at the panel's resting place.
std::vector<std::pair<QRectF, int>> BattlePanel::sideHits() const
{
    if (!sideUp() || paintWin.isEmpty() || paintWin.height() > paintWin.width()) return {};
    const qreal cm = TouchControls::CornerMargin() * 0.4;
    const QRectF area = TouchControls::FullArea(paintWin.width(), paintWin.height()).adjusted(cm, cm, -cm, -cm);
    const QPoint off = area.topLeft().toPoint();
    auto hits = sideParts(sideGeom(dockWide(int(area.width()), int(area.height())), 0));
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
            if (fainted && !sideUseItem) p.setOpacity(p.opacity() * 0.5);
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
            iconAt(GameData::MonIconSheet(m.species), ic, 34 * k, QRect(0, 0, 32, 32));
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
            const bool can = state.direct ? directMonOk(sideMon) : cd.valid && !cd.out && cd.m.hp > 0;
            // who it replaces: the Pokemon choosing now (the game's party screen swaps that one)
            const QRectF box = g.box;
            WShape(p, RoundBox(box, 14 * k), tileBg, line, 2 * k, 0);
            const Mon& ch = state.targets[ram.tagLayout ? ram.tagSelf : (state.triple && state.chooser == 2) ? AllyCentre : 2 + (state.chooser & 1)];
            const QString line1 = !cd.valid ? QString() : cd.out ? QString("%1 is in battle already.").arg(displayName(cd.m.species, cd.m.nick))
                                : cd.m.hp == 0 ? QString("%1 can't battle.").arg(displayName(cd.m.species, cd.m.nick))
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

// --- Direct battle controls (docs/BATTLE_PANEL_DIRECT.md) -----------------------------------
//
// direct.cpp's IRONDIRC mailbox (DirectMailbox.h: finding it, its counters, the answers) holds
// the player's current choice while the game's Fight / Bag / Pokemon / Run menu waits; these are
// the Battle panel's screens for it.

// The game's question as the panel's battle state: while it waits for us, the panel shows its
// own screens (directMode) whatever the game's touch screen shows (its root menu, untouched).
void BattlePanel::directState(NDS* nds, State& s)
{
    s.etherMember = -1;
    const u32 mb = dirc.addr();
    if (!mb) return;
    // a replacement (direct.cpp's replacement step: the game's party screen isn't shown): the
    // Pokemon panel, one pick per position that needs someone
    if (Rd8(nds, mb + Dirc::OffReplWaiting))
    {
        const u32 ask = Rd32(nds, mb + Dirc::OffReplAsk);
        if (ask != dirc.replAsk) { dirc.replAsk = ask; dirc.replPicks.clear(); replOpened = false; }
        s.direct = true;
        s.mode = Hidden;
        if (dirc.replSent == ask) return;
        s.replace = true;
        s.replCount = std::clamp<int>(Rd8(nds, mb + Dirc::OffReplCount), 1, 3);
        s.replPicked = int(dirc.replPicks.size());
        for (int i = 0; i < 6; i++)
        {
            s.partyFlags[i] = Rd8(nds, mb + Dirc::OffReplOk + i) ? 1 : 0;
            if (std::find(dirc.replPicks.begin(), dirc.replPicks.end(), i) != dirc.replPicks.end()) s.partyFlags[i] = 4;
        }
        if (!replOpened && !battleUpright) { replOpened = true; sideCameUp(Side::Mon); }
        return;
    }
    if (s.screen != HandlerMain) return;
    const u32 ask = Rd32(nds, mb + Dirc::OffAsk);
    const bool waiting = Rd8(nds, mb + Dirc::OffWaiting) != 0;
    if (ask != dirc.ask)
    {
        dirc.ask = ask; directMode = Actions; directSlot = -1; chosenMove = 0; directEtherItem = directEtherMember = -1; directBallItem = -1; directMegaArmed = false;
        if (sideUp() && sidePanel != Side::Outside && !driveHidden) { sidePanel = Side::None; sideUseItem = 0; }   // (last question's panel; an outside one stays: BattleSide.h)
    }
    // refused (the game wouldn't take it): ask again
    if (dirc.sent == ask && Rd32(nds, mb + Dirc::OffDone) == ~ask) dirc.sent = 0;
    s.direct = true;
    if (!waiting || dirc.sent == ask || s.sub != SubMainReady) { s.mode = Hidden; return; }
    s.mode = directMode;
    // who's choosing: the field entry at the question's position, matched to our Pokemon
    const u8 pos = Rd8(nds, mb + Dirc::OffPos);
    const u32 meMon = dirc.readField(nds, pos);
    for (int k = 0; k < 3; k++)
        if (meMon && ram.ourActive[k] == meMon) { s.chooser = k; break; }
    if (meMon && ValidRecord(nds, meMon + RecStartFromSpecies, ram.engineMons))
    {
        u32 rec = meMon + RecStartFromSpecies;
        s.species = Rd16(nds, rec); s.maxHP = Rd16(nds, rec + 2); s.hp = Rd16(nds, rec + 4);
        readNickname(nds, meMon, s.nick);
        for (int i = 0; i < 4; i++)
        {
            u32 m = rec + RecMoves + MoveSlotSize * i;
            s.moves[i] = {Rd16(nds, m), Rd8(nds, m + 2), Rd8(nds, m + 3)};
        }
    }
    // the game's own verdicts (direct.cpp: IsUnselectableMove, CanMonSwitch, IsForbidEscape)
    for (int i = 0; i < 4; i++) s.moves[i].locked = s.moves[i].id && !Rd8(nds, mb + Dirc::OffMoveOk + i);
    s.canSwitch = Rd8(nds, mb + Dirc::OffCanSwitch) != 0;
    s.canRun = Rd8(nds, mb + Dirc::OffCanRun) != 0;
    s.runAsks = Rd8(nds, mb + Dirc::OffCanRun) == 2;
    s.struggle = Rd8(nds, mb + Dirc::OffStruggle) != 0;
    s.canBag = s.vs ? 0 : Rd8(nds, mb + Dirc::OffCanBag);
    s.runRefusesItems = IronEngine::RunRefusesItems(nds);
    for (int i = 0; i < 6; i++) s.partyFlags[i] = i < Rd8(nds, mb + Dirc::OffPartyCount) ? Rd8(nds, mb + Dirc::OffMember + i) : 0;
    // the bag with the game's verdicts: listed when the Bag panel opens (ItemGetParam reads each
    // item's data file, ~22 reads an item: once a question)
    // (and under a run's No Medicine at every question: whether a ball can be thrown greys the Bag)
    if (sidePanel == Side::Bag || sideUseItem || directEtherItem >= 0 || directBallItem >= 0 || s.runRefusesItems)
    {
        if (Rd32(nds, mb + Dirc::OffBagDone) != ask) Wr32(nds, mb + Dirc::OffBagWant, ask);
        else
        {
            s.bagReady = true;
            s.canBall = Rd8(nds, mb + Dirc::OffCanBall) != 0;
            s.ballFoes = Rd8(nds, mb + Dirc::OffBallFoes);
            s.dbagCount = std::min<int>(Rd8(nds, mb + Dirc::OffBagCount), 64);
            for (int i = 0; i < s.dbagCount; i++)
            {
                namespace Item = Dirc::DirectBagItem;
                const u32 e = mb + Dirc::OffBag + Item::Size * i;
                s.dbag[i] = {Rd16(nds, e + Item::OffItem), Rd16(nds, e + Item::OffCount), Rd8(nds, e + Item::OffPocket),
                             Rd8(nds, e + Item::OffUse), Rd8(nds, e + Item::OffTargets)};
            }
        }
    }
    // an Ether picked for a Pokemon: the move list shows that Pokemon's moves, the full ones greyed
    if (directMode == Moves && directEtherMember >= 0 && ram.ourParty)
    {
        s.etherMember = directEtherMember;
        const u32 bm = Rd32(nds, ram.ourParty + 4 * directEtherMember);
        if (bm >= 0x02000000 && bm < 0x02400000)
        {
            const u32 rec = bm + RecStartFromSpecies;
            s.species = Rd16(nds, rec); s.maxHP = Rd16(nds, rec + 2); s.hp = Rd16(nds, rec + 4);
            readNickname(nds, bm, s.nick);
            for (int i = 0; i < 4; i++)
            {
                u32 m = rec + RecMoves + MoveSlotSize * i;
                s.moves[i] = {Rd16(nds, m), Rd8(nds, m + 2), Rd8(nds, m + 3)};
                s.moves[i].locked = s.moves[i].id && s.moves[i].pp >= s.moves[i].maxPP;
            }
        }
    }
}

int BattlePanel::directBagIndex(int item) const
{
    for (int i = 0; i < state.dbagCount; i++) if (state.dbag[i].item == item) return i;
    return -1;
}

// A bag item the game would let us use now: a Poke Ball when one may be thrown (wild, a foe in
// sight: two = the target screen picks one), else an item that would help someone (the game listed whom)
bool BattlePanel::directItemUsable(int item) const
{
    if (!state.bagReady || state.canBag != 1) return false;
    const int i = directBagIndex(item);
    if (i < 0) return false;
    const auto& b = state.dbag[i];
    if (state.runRefusesItems && !(b.use & 64)) return false;   // (a run's No Medicine: balls only, Q8)
    return (b.use & 64) ? state.canBall : b.targets != 0;
}

bool BattlePanel::directMonOk(int m) const
{
    if (m < 0 || m >= 6 || !state.party[m].valid) return false;
    if (state.replace) return state.partyFlags[m] == 1;
    if (sideUseItem)
    {
        const int i = directBagIndex(sideUseItem);
        return i >= 0 && (state.dbag[i].targets >> m & 1);
    }
    return state.canSwitch && (state.partyFlags[m] & 7) == 1;
}

int BattlePanel::directPos(int panelSlot) const
{
    if (panelSlot < 0 || panelSlot >= Targets6 || !state.targets[panelSlot].valid) return 0xFF;
    const Mon& t = state.targets[panelSlot];
    return dirc.position(t.id, t.ptr);   // (matched to the game's field list: DirectMailbox::position)
}

void BattlePanel::directSend(int kind, int slot, int target, int move)
{
    // this Pokemon Mega Evolves before its move (the engine's host). The Mega button is on the move
    // list: a move sent from the target screen carries what it said when the move was picked
    // (canMega is only worked out on the move list; 2026-12-01: in a double every Mega was lost)
    const bool mega = kind == Dirc::KindFight && ((megaOn && state.canMega) || directMegaArmed);
    directMegaArmed = false;
    if (mega)
    {
        IronEngine::SetMega(inst ? inst->getNDS() : nullptr, unsigned(state.chooser & 1), true);
        megaUsed = true;
    }
    if (kind == Dirc::KindFight) megaOn = false;
    if (kind != Dirc::KindBack) noteSent(mega);
    dirc.send(kind, slot, target, move);
    host.redraw();
}

// A choice handed to the game this turn (Back takes the last one back: its Mega too)
void BattlePanel::noteSent(bool mega)
{
    if (state.pokeIdx >= 0) sentThisTurn.push_back({state.pokeIdx, state.chooser, mega});
}

// Back on a later Pokemon's Fight / Bag / Pokemon / Run: the previous Pokemon's choice is taken
// back and it chooses again (its last move / target highlighted: A, A repeats it). Direct
// controls: kind 6 (direct.cpp takeBack, as the game's own Back); off: a tap on the game's Run
// button, which is Back on every Pokemon but the turn's first. Its Mega goes back to off.
void BattlePanel::backAction()
{
    if (state.mode != Actions || !state.canBack) return;
    int last = -1;
    for (int i = 0; i < int(sentThisTurn.size()); i++)
        if (sentThisTurn[i].pokeIdx < state.pokeIdx && (last < 0 || sentThisTurn[i].pokeIdx > sentThisTurn[last].pokeIdx)) last = i;
    if (last >= 0)
    {
        if (sentThisTurn[last].mega)
        {
            IronEngine::SetMega(inst ? inst->getNDS() : nullptr, unsigned(sentThisTurn[last].chooser & 1), false);
            megaUsed = false;
        }
        sentThisTurn.erase(sentThisTurn.begin() + last);
    }
    IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "back: pokeIdx %d to an earlier one", state.pokeIdx);
    if (state.direct) directSend(Dirc::KindBack, 0, 0);
    else if (ram.slot && script.empty()) { queueWait(HandlerMain, SubMainReady); queueTap(TapAction[3]); }
}

void BattlePanel::openGameScreen(int action)
{
    queueWait(HandlerMain, SubMainReady);
    queueTap(TapAction[action]);
    showGameScreen();
}

void BattlePanel::showGameScreen()
{
    overlayShownByPanel = true;
    overlayVisible = false;
    overlayScreen = 0;
    overlayWait = 0;
    pressWatch.reset();
}

// The game asks on its touch screen, with the words on the top screen, which our panel covers: so
// the panel asks itself, in the game's words (its battle text's line 77, as its Run screen 0x21B4281
// asks), and answers with KindGiveUp.
void BattlePanel::askGiveUp()
{
    const int battleText = 19, giveUpLine = 77;
    giveUpQuestion = "Do you want to give up?";
    if (auto* cart = inst ? inst->getNDS()->NDSCartSlot.GetCart() : nullptr)
    {
        PokeSprite rom;
        rom.setRom(cart->GetROM(), cart->GetROMLength());
        u32 n = 0;
        if (const u8* narc = rom.romFile("a/0/0/2", n))
            if (const auto lines = GameData::TextLines(narc, n, battleText, ' '); giveUpLine < int(lines.size()))
                giveUpQuestion = lines[giveUpLine];
    }
    directMode = GiveUp;
    host.redraw();
}

// The battle screen's buttons in direct mode: its own screens (moves, targets) change here; a
// finished choice goes to the game (directSend); Bag / Pokemon open our panels (directSide).
void BattlePanel::directHandle(int r)
{
    const int who = state.chooser & 3;
    if (state.replace || state.mode == Hidden) return;
    if (r >= ReqAnswer)
    {
        if (state.mode != GiveUp) return;
        if (r == ReqAnswer) directSend(Dirc::KindGiveUp, 0, 0);
        else { directMode = Actions; host.redraw(); }
        return;
    }
    if (r >= ReqMega)
    {
        if (state.mode == Moves && state.canMega && directEtherMember < 0) { megaOn = !megaOn; state.megaOn = megaOn; host.redraw(); }
        return;
    }
    if (r >= ReqShift)
    {
        if (state.mode == Moves && state.canShift && directEtherMember < 0) directSend(Dirc::KindShift, 0, 0);
        return;
    }
    if (r >= ReqBack)
    {
        if (state.mode == Actions) { backAction(); return; }   // the previous Pokemon chooses again
        if (directMode == Targets && directBallItem >= 0)   // a ball's foe: back to the bag
        {
            directBallItem = -1;
            directMode = Actions;
            sideOpen(Side::Bag);
        }
        else if (directMode == Targets) { directMode = Moves; directMegaArmed = false; }
        else if (directMode == Moves && directEtherMember >= 0)   // an Ether's move list: back to the bag
        {
            directEtherItem = directEtherMember = -1;
            directMode = Actions;
            sideOpen(Side::Bag);
        }
        else directMode = Actions;
        host.redraw();
        return;
    }
    if (r >= ReqAction)
    {
        const int a = r - ReqAction;
        if (state.mode != Actions || actionOff(a)) return;
        if (a == 0) { if (state.struggle) directSend(Dirc::KindFight, 0xFF, 0xFF); else { directMode = Moves; host.redraw(); } }
        else if (a == 3) { if (state.runAsks) askGiveUp(); else directSend(Dirc::KindRun, 0, 0); }
        else if (!battleUpright && !gameScreensOnce.exchange(false) && state.canBag != 2 && (a == 1 ? state.bagKnown : state.partyKnown) && !driveHidden) sideOpen(a == 1 ? Side::Bag : Side::Mon);
        else if (ram.slot && script.empty()) openGameScreen(a);   // (upright, the setup's other bag screen)
        return;
    }
    if (r >= ReqTarget)
    {
        const int t = r - ReqTarget;
        if (state.mode != Targets || t < 0 || t >= Targets6 || !state.allowed[t]) return;
        if (directBallItem >= 0)   // the foe the ball goes to
        {
            const int item = directBallItem;
            directBallItem = -1;
            directSend(Dirc::KindItem, item, directPos(t));
            return;
        }
        if (directSlot < 0) return;
        lastTarget[who] = t;
        directSend(Dirc::KindFight, directSlot, directPos(t));
        return;
    }
    if (state.mode != Moves || r < 0 || r > 3 || !state.moves[r].id || state.moves[r].locked) return;
    if (directEtherMember >= 0)   // the Ether's move
    {
        directSend(Dirc::KindItem, directEtherItem, directEtherMember, r);
        return;
    }
    lastMove[who] = r;
    chosenMove = state.moves[r].id;
    directMegaArmed = megaOn && state.canMega;   // (kept for the target screen: directSend)
    // the targets this move can go to; a choice only when there's a real one
    State t = state;
    t.mode = Targets;
    allowTargets(t);
    const std::optional<MoveInfo> info = moveOf(chosenMove);
    std::string kind = info ? info->target : "adjacent";
    bool choose = !state.noTargets && (kind == "adjacent" || kind == "adjacent_foe" || kind == "ally" || kind == "self_or_ally");
    int n = 0, only = -1;
    for (int k = 0; k < Targets6; k++) if (t.allowed[k]) { n++; only = k; }
    if (choose && n > 1) { directSlot = r; directMode = Targets; host.redraw(); return; }
    directSend(Dirc::KindFight, r, choose && only >= 0 ? directPos(only) : 0xFF);
}

// The Bag / Pokemon panels in direct mode: Use, the item's Pokemon, Switch in and a
// replacement's picks go to the game; the rest (moving round the panels, Summary) is theirs.
bool BattlePanel::directSide(int id)
{
    if (state.replace)   // a replacement can't be called off: Back takes the last pick back
    {
        if (id == SideOutside || id == SideClose || id == SideBack)
        {
            if (sideMon >= 0) sideMon = -1;
            else if (!dirc.replPicks.empty()) dirc.replPicks.pop_back();
            return true;
        }
        if (id == SideSummary) return true;
        if (id == SideSwitch && sideMon >= 0)
        {
            if (!directMonOk(sideMon)) return true;
            dirc.replPicks.push_back(sideMon);
            sideMon = -1;
            if (int(dirc.replPicks.size()) >= state.replCount) { dirc.replPending = true; sidePanel = Side::None; }
            return true;
        }
        return false;
    }
    if (id == SideUse && sideUseReady())
    {
        const int item = state.bag[sideCat][sideItem].item;
        const int i = directBagIndex(item);
        if (!directItemUsable(item)) return true;   // (greyed: it wouldn't do anything now)
        if ((state.dbag[i].use & 64) && __builtin_popcount(state.ballFoes) > 1)   // a Poke Ball, two foes: which one
        {
            directBallItem = i; directMode = Targets;
            sidePanel = Side::None;
            return true;
        }
        if (state.dbag[i].use & (64 | 32)) { directSend(Dirc::KindItem, i, 0); sidePanel = Side::None; return true; }   // a Poke Ball (the only foe), a battle item (the user)
        sideUseItem = item; sidePanel = Side::Mon; sideMon = -1; sideCursor = 0;   // who gets it
        return true;
    }
    if (sidePanel == Side::Mon && sideUseItem && id >= SideMon && id < SideMon + 6)
    {
        const int m = id - SideMon, i = directBagIndex(sideUseItem);
        if (i < 0 || !directMonOk(m)) return true;
        if (state.dbag[i].use & 8)   // an Ether: which move (our move list, that Pokemon's moves)
        {
            directEtherItem = i; directEtherMember = m; directMode = Moves;
            sidePanel = Side::None; sideUseItem = 0;
            return true;
        }
        directSend(Dirc::KindItem, i, m);
        sidePanel = Side::None; sideUseItem = 0;
        return true;
    }
    if (sidePanel == Side::Mon && !sideUseItem && id == SideSwitch && sideMon >= 0)
    {
        if (directMonOk(sideMon)) { directSend(Dirc::KindSwitch, sideMon, 0); sidePanel = Side::None; }
        return true;
    }
    return false;
}

// (moved from the shell's file, Refactor 6b: the battle panel's own)
void BattlePanel::champDemoFrame(NDS* nds, State& s)
{
    static const bool envOff = qEnvironmentVariableIntValue("IRON_NO_BIANCA") == 1;
    const bool on = !envOff && !(host.game().gameSettings & NewGameSetup::NoAffixes);
    std::vector<QRectF> boxes;
    if (s.battleLoaded && (champDemo.champion() || champDemo.showing()))
    {
        SpriteBox box[SpriteSlots];
        spriteBoxes(nds, box);
        for (const SpriteBox& b : box)
            if (b.n > 0) boxes.push_back(QRectF(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0));
    }
    const QString msg = s.showMessage && s.messageLen > 0
                        ? FlatText(QString::fromUtf16(reinterpret_cast<const char16_t*>(s.message), s.messageLen)) : QString();
    const bool was = champDemo.showing();
    champDemo.frame(nds, s.battleLoaded, on, s.showMessage, msg, boxes);
    if (!was && champDemo.showing())
        IronDebug::Event(inst ? inst->getInstanceID() : 0, "fx", "bianca: the demo's Champion %d", champDemo.species());
    float x, y;
    if (champDemo.takeBurst(x, y) && IronFx::BattleEffects())
    {
        IronFx::StartRarityAt(3, x, y, false);
        rarityFxPlaySound(nds, 3);
    }
    if (was || champDemo.showing()) host.redraw();
}

u32 BattlePanel::MessageHash(const State& s)
{
    u32 h = 2166136261u ^ u32(s.messageLen);
    for (int i = 0; i < s.messageLen && i < 256; i++) h = (h ^ s.message[i]) * 16777619u;
    return h;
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
    if (movePress >= 0 && !moveInfoShown && host.game().inBattle && state.mode == Moves
        && std::chrono::steady_clock::now() - movePressAt >= std::chrono::milliseconds(HoldMs))
    {
        moveInfoShown = true;   // held long enough: show its details
        host.redraw();
    }
    if (movePress >= 0 && !(host.game().inBattle && state.mode == Moves)) { movePress = -1; moveInfoShown = false; }
}

// The battle's part of the control port's "state" (tests, tools/debug): what the panel shows,
// the direct controls, the battle's message as plain text, the buttons as last painted, the
// engine's numbers. Moved out of AppShell::controlState (Refactor 6b step 4); the shell calls it
// with its lock held. JSON objects keep their keys sorted, so where the shell calls it changes nothing.
void BattlePanel::controlState(QJsonObject& o, NDS* nds)
{
    o["ball_out"] = state.ballOut;   // a thrown Poke Ball on the field (its OBJs shown, the text box at the top)
    o["text_box_top"] = msgTop;
    o["panel"] = ModeName(state.mode);
    if (state.mode == GiveUp) o["give_up_question"] = giveUpQuestion;
    o["bag_or_party_screen"] = state.subMenu;
    o["engine_ending"] = state.engineEnding;   // the engine's closing: the game waits for A (tap anywhere = A)
    o["replacement"] = faintShown;   // one of our Pokemon fainted: the game's party screen asks for the next
    // direct battle controls (docs/BATTLE_PANEL_DIRECT.md): this choice is answered straight into
    // the battle; the game's verdicts; a replacement asked through our Pokemon panel
    o["direct"] = state.direct;
    o["replace"] = state.replace;
    o["can_back"] = state.canBack;   // Back on this action menu: the previous Pokemon chooses again
    o["poke_idx"] = state.pokeIdx;
    o["actions_off"] = QJsonArray{actionOff(0), actionOff(1), actionOff(2), actionOff(3)};   // Fight, Bag, Pokemon, Run greyed
    if (state.direct)
    {
        QJsonArray flags, usable;
        for (int i = 0; i < 6; i++) flags.append(int(state.partyFlags[i]));
        for (const Move& m : state.moves) usable.append(m.id && !m.locked);
        QJsonArray bag;
        for (int i = 0; i < state.dbagCount; i++)
            bag.append(QJsonObject{{"item", state.dbag[i].item}, {"count", state.dbag[i].count}, {"use", state.dbag[i].use},
                                   {"targets", state.dbag[i].targets}, {"usable", directItemUsable(state.dbag[i].item)}});
        o["direct_info"] = QJsonObject{{"party_flags", flags}, {"moves_usable", usable}, {"can_switch", state.canSwitch},
                                       {"can_run", state.canRun}, {"run_asks", state.runAsks}, {"can_bag", state.canBag}, {"can_ball", state.canBall}, {"ball_foes", int(state.ballFoes)}, {"ball_foe_pick", directBallItem >= 0}, {"run_refuses_items", state.runRefusesItems},
                                       {"can_back", state.canBack}, {"poke_idx", state.pokeIdx},
                                       {"struggle", state.struggle}, {"bag_ready", state.bagReady}, {"bag", bag},
                                       {"repl_count", state.replCount}, {"repl_picked", state.replPicked},
                                       {"ether_member", directEtherMember}, {"ask", int(dirc.ask)}, {"sent", int(dirc.sent)},
                                       {"field", dirc.fieldState()},
                                       {"target_ids", [&] { QJsonArray f; for (int i = 0; i < Targets6; i++)
                                           f.append(QJsonArray{state.targets[i].valid, QString::number(state.targets[i].ptr, 16), int(state.targets[i].id)}); return f; }()}};
    }
    if (const u32 mb = dirc.addr())   // what direct.cpp saw (debugging)
        o["direct_mb"] = QJsonObject{{"addr", QString::number(mb, 16)}, {"enabled", int(Rd32(nds, mb + Dirc::OffEnabled))},
                                     {"ask", int(Rd32(nds, mb + Dirc::OffAsk))}, {"done", int(Rd32(nds, mb + Dirc::OffDone))},
                                     {"waiting", int(Rd8(nds, mb + Dirc::OffWaiting))}, {"repl_ask", int(Rd32(nds, mb + Dirc::OffReplAsk))},
                                     {"repl_waiting", int(Rd8(nds, mb + Dirc::OffReplWaiting))}, {"repl_calls", int(Rd32(nds, mb + Dirc::OffReplCalls))},
                                     {"repl_cmd", int(Rd8(nds, mb + Dirc::OffReplCmd))}, {"ball_why", int(Rd8(nds, mb + Dirc::OffBallWhy))}};
    const QString msg = GameData::Plain(state.message, std::min(state.messageLen, 256), '\n');   // (GameData::Plain)
    o["message"] = state.showMessage ? msg : QString();
    o["message_raw"] = msg;   // the battle's message buffer, shown or not (debugging)
    o["message_printed"] = state.messagePrinted;   // how far the game's printer is (-1: the whole message; the text speed)
    o["message_len"] = state.messageLen;
    // the sideways battle screen's message box fade (0 .. 1) and the buttons' dimming: also during
    // the battle's intro (Go! ...), before the menu is found
    if (host.game().inBattle || host.game().battleLoaded) { o["panel_text_alpha"] = msgAlpha; o["panel_button_alpha"] = btnAlpha; }
    if (host.game().inBattle || host.game().battleLoaded)
    {
        auto rf = [](const QRectF& r) { return QJsonArray{std::round(r.x() * 10) / 10, std::round(r.y() * 10) / 10, std::round(r.width() * 10) / 10, std::round(r.height() * 10) / 10}; };
        o["ff"] = QJsonObject{{"rect", rf(ffRect)}, {"on", ffOn}, {"locked", ffLocked}, {"speed", ffSpeed},
                              {"fps", inst ? inst->curFPS : 0.0}, {"hint", host.clock().nowMs() < ffHintUntil}};
        QJsonArray parts;
        for (const auto& [n, r] : drawnParts) parts.append(QJsonArray{n, rf(r)[0], rf(r)[1], rf(r)[2], rf(r)[3]});
        o["drawn_parts"] = parts;
        QJsonArray tabs;   // the ability tabs shown (also during the intro, before the menu)
        for (const AbilityTab& t : abilityTabs)
            tabs.append(QJsonObject{{"side", t.side ? "foe" : "ours"}, {"who", t.who}, {"ability", t.ability}, {"out", t.outMs != 0}});
        o["ability_tabs"] = tabs;
        o["levelup"] = levelUp.state();   // (LevelUpCard.h)
    }
    if (host.game().inBattle)
    {
        o["choosing"] = displayName(state.species, state.nick);
        o["chooser"] = state.chooser;   // our field position choosing: 0 left, 1 right, 2 centre (a triple)
        o["triple"] = state.triple;
        o["cursor"] = state.cursor;   // the controller's highlight: 0-5, 6 Back, 7 Shift, 8 Mega, -1 none
        // the Mega button (battles on the engine): shown, on, where it was painted (window px)
        {
            o["mega"] = QJsonObject{{"can", state.canMega}, {"on", state.megaOn}, {"used", megaUsed},
                                    {"rect", QJsonArray{megaRect.x(), megaRect.y(), megaRect.width(), megaRect.height()}}};
        }
        // the battle panel's buttons as last painted in the window (tests tap them with panel_click):
        // the 2 x 2 grid (Fight / Bag / Pokemon / Run, the moves, or the targets; 6 in a triple), Back, Shift
        {
            auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
            QJsonArray b;
            for (const QRect& r : buttonRects) b.append(rect(r));
            o["panel_buttons"] = QJsonObject{{"grid", b}, {"back", rect(backRect)}, {"shift", rect(shiftRect)}};
            o["panel_cursor"] = state.cursor;   // the controller's highlight (grid index; -1 hidden, else Back / Shift / Mega)
            // the sideways battle screen: the message box's fade (0 .. 1), the buttons' dimming,
            // each side's party balls (0 none, 1 able, 2 fainted, 0x10 | status), the setting
            o["panel_wide"] = !battleUpright;
            o["hp_scale"] = hsShown;
            o["text_box"] = QJsonArray{wideTextRect.x(), wideTextRect.y(), wideTextRect.width(), wideTextRect.height()};   // (empty: none)   // the HP boxes' size as painted (Settings, Game "HP box size", fitted per moment)
            o["move_held"] = movePress >= 0 && moveInfoShown ? QJsonValue(movePress) : QJsonValue();   // a move held for its details
            o["move_described"] = describedMove();   // the move whose details show (-1: none)
            o["targets_by_circle"] = targetsByCircle;
            o["panel_mega_rect"] = rect(megaRect);
            QJsonArray balls;
            for (int side = 0; side < 2; side++)
            {
                QJsonArray b6;
                for (int k = 0; k < 6; k++) b6.append(int(state.balls[side][k]));
                balls.append(b6);
            }
            o["balls"] = balls;
            // the Bag / Pokemon panels (tests): what's open, the parts' tap areas (window px, id), the data
            QJsonArray hits, party, bag;
            QJsonArray drawn;   // (the same parts as the window last drew them: tests check they match)
            for (const auto& [r, id] : sideHits()) hits.append(QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height()), id});
            for (const auto& [r, id] : sideDrawn) drawn.append(QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height()), id});
            for (const auto& c : state.party) party.append(c.valid ? QJsonObject{{"species", c.m.species}, {"hp", c.m.hp}, {"out", c.out}} : QJsonObject());
            for (int c = 0; c < 4; c++)
            {
                QJsonArray items;
                for (int i = 0; i < state.bagCount[c]; i++) items.append(QJsonArray{state.bag[c][i].item, state.bag[c][i].count});
                bag.append(items);
            }
            o["side_panel"] = QJsonObject{{"open", int(sidePanel)}, {"cat", sideCat}, {"page", sidePage}, {"item", sideItem}, {"mon", sideMon},
                                          {"use_item", sideUseItem}, {"driving", int(drive.size())}, {"hidden", driveHidden}, {"sex", playerSex},
                                          {"cursor", sideCursor}, {"cursor_id", sideCursorId()}, {"hits", hits}, {"drawn", drawn}, {"party", party}, {"bag", bag},
                                          // (debugging the drive: the step it's on, its frames, the touch screen's change % / still frames)
                                          {"drive", drive.empty() ? QJsonArray() : QJsonArray{drive.front().kind, drive.front().timer, drive.front().tries}},
                                          {"watch", QJsonArray{driveWatch.changed, driveWatch.stillFrames, driveWatch.quietFrames, driveWatch.lastPct}}};
        }
        if (ram.slot) o["chooser_byte"] = int(Rd8(nds, ram.slot - ChooserFromSlot));   // (debugging)
        o["screen"] = QString::number(state.screen, 16); o["sub"] = int(state.sub); o["script"] = int(script.size());
        if (ram.messageHolder) o["choosing_record"] = QString::number(Rd32(nds, ram.messageHolder + MessageFromRecordPtr), 16);
        o["our_active"] = QJsonArray{QString::number(ram.ourActive[0], 16), QString::number(ram.ourActive[1], 16), QString::number(ram.ourActive[2], 16)};
        QJsonArray moves;
        for (const Move& m : state.moves)
        {
            const std::optional<MoveInfo> it = moveOf(m.id);
            moves.append(m.id ? QString::fromStdString(it ? it->name : std::to_string(m.id)) : QString());
        }
        o["moves"] = moves;
        // Engine 7: the engine's numbers (tests): per move slot, per panel target slot
        o["engine_numbers"] = state.engine;   // ("engine" is the shared battle's state)
        if (state.engine)
        {
            QJsonArray cells;
            for (int k = 0; k < 4; k++)
            {
                QJsonArray row;
                for (int i = 0; i < Targets6; i++)
                {
                    const EngineCell& c = state.cells[k][i];
                    QJsonObject o2{{"reach", bool(c.flags & 2)}};
                    if (c.flags & 32) o2["eff"] = c.eff4 / 4.0;
                    if (c.flags & 1) { o2["min_pct"] = c.minPct10 / 10.0; o2["max_pct"] = c.maxPct10 / 10.0; o2["ko"] = bool(c.flags & 4); o2["can_ko"] = bool(c.flags & 8); }
                    if (c.flags & (CellSub | CellBlocked | CellDisguise)) o2["tag"] = engineTag(c);
                    row.append(o2);
                }
                cells.append(row);
            }
            o["engine_cells"] = cells;
            o["engine_field"] = QJsonArray{QString::fromUtf8(state.fieldAll), QString::fromUtf8(state.fieldOurs), QString::fromUtf8(state.fieldTheirs)};
            QJsonArray st;
            for (int i = 0; i < Targets6; i++)
            {
                QJsonArray g;
                for (int k = 0; k < 7; k++) g.append(int(state.targets[i].stages[k]) - 6);
                st.append(QJsonObject{{"valid", state.targets[i].valid}, {"types", QJsonArray{state.targets[i].types[0], state.targets[i].types[1]}},
                                      {"status", state.targets[i].status}, {"stages", g}});
            }
            o["engine_mons"] = st;
        }
        QJsonArray field;
        for (const Mon& t : state.targets)
            if (t.valid) field.append(QString("%1 %2/%3").arg(displayName(t.species, t.nick)).arg(t.hp).arg(t.maxHP));
        o["on_field"] = field;
        // Engine 9: each Pokemon on the field's tier word as the HP box shows it ("" = plain)
        QJsonArray tiers;
        for (const Mon& t : state.targets)
            if (t.valid) tiers.append(QString("%1 %2").arg(displayName(t.species, t.nick)).arg(TierName(t.rarity)).trimmed());
        o["tiers"] = tiers;
        if (state.mode == Targets)
        {
            QJsonArray allowed;
            for (int i = 0; i < (state.triple ? Targets6 : 4); i++) allowed.append(bool(state.allowed[i]));
            // panel order: foe left, foe right, ours, the partner's (a triple: foe left, foe right,
            // ally left, ally right, foe centre, ally centre)
            o["targets_allowed"] = allowed;
        }
    }
    o["vs"] = state.vs;
    o["waiting_partner"] = state.waitingPartner;
    {
        // Engine 9: the HP boxes' tap areas and the open affix pop-up
        QJsonArray boxes;
        for (const auto& [r, id, ours] : hpBoxRects)
            boxes.append(QJsonObject{{"id", id}, {"ours", ours}, {"rect", QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}}});
        o["hp_boxes"] = boxes;
        o["affix_view"] = QJsonDocument::fromJson(QByteArray::fromStdString(affixJson)).array();   // (the host's view, as read)
        o["synced"] = QJsonDocument::fromJson(QByteArray::fromStdString(syncedJson)).array();   // level sync: the "Synced" marks
        QJsonArray field;   // the Pokemon on the field as their HP boxes show them (panel order)
        for (const Mon& m : state.targets)
            if (m.valid)
                field.append(QJsonObject{{"id", m.id}, {"species", m.species}, {"level", m.level}, {"hp", m.hp},
                                         {"max_hp", m.maxHP}, {"synced", m.synced}});
        o["field_mons"] = field;
        auto it = affixPopup >= 0 ? affixInfo.find(affixPopup) : affixInfo.end();
        if (it != affixInfo.end())
        {
            QJsonArray names;
            QJsonArray lines;   // (as each says itself now)
            for (const AffixLines::Line& l : it->second.affixes)
            {
                names.append(l.plain.name);
                lines.append(AffixLines::Json(l.shown(affixNumbers(int(lines.size())))));
            }
            QJsonObject rows;   // where those with numbers to see are (window pixels), by their place
            for (size_t i = 0; i < affixAsked.places().size(); i++)
                if (const QRectF& at = affixAsked.places()[i]; !at.isEmpty())
                    rows[QString::number(i)] = QJsonArray{int(at.x()), int(at.y()), int(at.width()), int(at.height())};
            const QRectF r = affixPopupRect;
            o["affix_popup"] = QJsonObject{{"id", affixPopup}, {"tier", TierName(it->second.rarity)}, {"affixes", names}, {"big", affixPopupBig},
                                           {"lines", lines}, {"rows", rows}, {"help", rows.isEmpty() ? QString() : AffixLines::HelpFor(host.affixKey(), "an affix").full()},
                                           {"who", affixWho(it->second)},
                                           {"rect", QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}}};
        }
        else o["affix_popup"] = QJsonValue();
    }
}

// A debug report's line (AppShell::saveReport, in battle): which Pokemon the panel thinks is
// choosing and where it found that, for reports like "the moves were another Pokemon's". (Reads
// the emulator thread's `ram` from the GUI thread, as the shell's report always did: numbers for
// a person to read, never acted on.)
void BattlePanel::reportLine(int id) const
{
    IronDebug::Event(id, "panel", "report: choosing species %u (chooser %u, mode %d) rec0 %08x ourActive %08x %08x "
                     "frontTable %08x pokeCon %08x (client %d, style %d) battleMailbox %08x ourParty %08x moves %u %u %u %u",
                     unsigned(state.species), unsigned(state.chooser), int(state.mode), ram.rec0, ram.ourActive[0], ram.ourActive[1], ram.frontTable, ram.mbPokeCon,
                     ram.mbMyClient, ram.mbStyle, ram.btlMb, ram.ourParty, unsigned(state.moves[0].id),
                     unsigned(state.moves[1].id), unsigned(state.moves[2].id), unsigned(state.moves[3].id));
}

void BattlePanel::creditsState(QJsonObject& sc) const
{
    QJsonArray spr;
    for (const CreditSprite& c : creditSprites)
    {
        const QRectF w = topScreen.mapRect(c.ds);
        spr.append(QJsonObject{{"species", c.species}, {"form", c.form}, {"shiny", c.shiny}, {"ours", c.ours},
                               {"rect", QJsonArray{w.x(), w.y(), w.width(), w.height()}}});
    }
    sc["battle_sprites"] = spr;
    sc["holding"] = spriteHold.on;
    if (spriteHold.shown)
    {
        const SpriteCredits::Card card = SpriteCredits::CardFor(spriteHold.who.species, spriteHold.who.form, spriteHold.who.ours, spriteHold.who.shiny, false);
        sc["card"] = QJsonObject{{"species", spriteHold.who.species}, {"subtitle", card.subtitle},
                                 {"lines", QJsonArray::fromStringList(card.lines)}, {"ours", card.ours}};
    }
}

// The start of the shell's paint(): last paint's tap areas and painted parts are forgotten (each is
// set again as the battle paints, or stays empty when it doesn't). upright = the window is taller
// than wide. Moved out of AppShell::paint (Refactor 6b step 4).
void BattlePanel::beginPaint(const AppView& v)
{
    const QSize size(v.winW, v.winH);
    picture = v.picture;
    paintNow = size;
    if (picture != AppPicture::Recording) paintWin = size;
    battleUpright = size.height() > size.width();   // (dock(): the battle UI across the lower part, big)
    for (auto& r : buttonRects) r = QRect();
    if (picture != AppPicture::Recording) { drawnParts.clear(); if (picture != AppPicture::Shot) ffRect = QRectF(); }   // (set again as the battle screen paints)
    if (picture != AppPicture::Recording) hpBoxRects.clear();   // (Engine 9: the HP boxes' tap areas, set again as they're painted)
    if (picture == AppPicture::Window) sideDrawn.clear();   // (tests: the Bag / Pokemon panel as drawn, set again as it paints)
    backRect = shiftRect = megaRect = QRect();
    if (picture == AppPicture::Window) wideTextRect = QRectF();   // (tests: the text box over our HP boxes, as painted)
    for (auto& sh : buttonShapes) sh = QPainterPath();
    backShape = shiftShape = megaShape = QPainterPath();
}

// After the battle painted at battleOff (paint() translated the painter there): its tap areas and
// parts, kept in the battle's own units, move to window pixels. Moved out of AppShell::paint.
void BattlePanel::partsToWindow()
{
    for (auto& r : buttonRects) if (!r.isNull()) r.translate(battleOff);
    if (!backRect.isNull()) backRect.translate(battleOff);
    if (!shiftRect.isNull()) shiftRect.translate(battleOff);
    if (!megaRect.isNull()) megaRect.translate(battleOff);
    for (auto& sh : buttonShapes) if (!sh.isEmpty()) sh.translate(battleOff);
    if (picture == AppPicture::Window && !wideTextRect.isEmpty()) wideTextRect.translate(battleOff);
    if (picture == AppPicture::Window && !ffRect.isEmpty()) ffRect.translate(battleOff);
    if (picture != AppPicture::Recording) for (auto& pr : drawnParts) pr.second.translate(battleOff);
    for (QPainterPath* sh : {&backShape, &shiftShape, &megaShape}) if (!sh->isEmpty()) sh->translate(battleOff);
    if (picture != AppPicture::Recording) for (auto& b : hpBoxRects) std::get<0>(b).translate(battleOff);
    if (picture == AppPicture::Window) for (auto& h : sideDrawn) h.first.translate(battleOff);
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
// press elsewhere closes an open pop-up and goes on. The shell asks only in battle and not while a
// target is picked on the glowing HP boxes. Moved out of AppShell::click.
bool BattlePanel::pressHpBox(int x, int y)
{
    for (const auto& [r, id, ours] : hpBoxRects)
    {
        auto it = affixInfo.find(id);
        if (!r.contains(x, y) || it == affixInfo.end() || it->second.rarity <= 0) continue;
        openAffixPopup(affixPopup == id ? -1 : id);
        affixPopupOurs = ours;
        host.redraw();
        return true;
    }
    if (affixPopup >= 0) { openAffixPopup(-1); host.redraw(); }   // (a tap elsewhere closes it and goes on as usual)
    return false;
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
    // while targets are picked on it: else a tap on it does nothing and our own back sprite,
    // under our HP boxes, could never be held)
    // (the message box only once it's half faded in: a box still fading out over our sprite took
    // the hold on Windows, where a hidden window paints, and so fades, slowly)
    const bool textBoxUp = wideTextRect.contains(x, y) && (state.mode != Actions || msgAlpha >= 0.5);
    bool onPart = nearBattleButton(x, y) >= 0 || textBoxUp || hitFF(x, y);
    if (state.mode == Targets)
        for (const auto& [r, id, ours] : hpBoxRects) onPart = onPart || r.contains(x, y);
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
    if (!sideUp() && !driveHidden && hitFF(x, y))   // >> : the same toggle as Tab / Space / the on-screen >>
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
    if (!battleUpright)   // the sideways screen: the button under the finger, else the nearest within a fingertip
    {
        const int b = nearBattleButton(x, y);
        if (b < 0) return false;
        if (b == 10) { requests.push_back(ReqBack); return true; }
        if (b == 11) { requests.push_back(ReqShift); return true; }
        if (b == 12) { requests.push_back(ReqMega); return true; }
        if (state.mode == Moves)
        {
            // acts when lifted (release()); held, it shows the move's details
            movePress = b;
            moveInfoShown = false;
            movePressAt = std::chrono::steady_clock::now();
            return true;
        }
        requests.push_back(requestFor(b));
        return true;
    }
    if (state.mode == Moves)
        for (int i = 0; i < 4; i++)
            if (hitButton(i, x, y))
            {
                // acts when lifted (release()); held, it shows the move's details
                movePress = i;
                moveInfoShown = false;
                movePressAt = std::chrono::steady_clock::now();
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
            std::vector<int> ids;
            for (const Mon& m : state.targets)
                if (m.valid && affixInfo.count(m.id) && affixInfo.at(m.id).rarity > 0) ids.push_back(m.id);
            auto at = std::find(ids.begin(), ids.end(), affixPopup);
            openAffixPopup(ids.empty() ? -1 : at == ids.end() ? ids.front() : (at + 1 == ids.end() ? -1 : *(at + 1)));
            affixPopupOurs = false;
            for (const auto& [r, id, ours] : hpBoxRects) if (id == affixPopup) affixPopupOurs = ours;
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
