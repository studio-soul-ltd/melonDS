/*
    Duotone (melonDS fork)
    Copyright 2016-2026 melonDS team, Studio Soul

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

// The sideways battle screen in Black 2's own look (UiLook, "battle"; Duotone docs/EMULATOR_BATTLE_UI.md): what
// paintBattleWide draws in today's look, from the same state. The parts are BattlePanel*Look.h's; this file says which
// are up, where they stand and what a tap on them means.
#include <algorithm>
#include <QMargins>
#include <QPainter>
#include <QPainterPath>
#include "BattlePanel.h"
#include "AffixLines.h"
#include "BattlePanelBoxesLook.h"
#include "BattlePanelCommandLook.h"
#include "BattlePanelDraw.h"
#include "BattlePanelTextLook.h"
#include "GameData.h"
#include "SpriteCredits.h"
#include "TouchControls.h"
#include "UiPage.h"
#include "UiRoom.h"

using namespace melonDS;
namespace Boxes = BattleBoxesLook;
namespace Words = BattleTextLook;
namespace Command = BattleCommandLook;

namespace
{
constexpr UiPlace TopLeft{UiPlace::Left, UiPlace::Top}, TopRight{UiPlace::Right, UiPlace::Top}, FootLeft{UiPlace::Left, UiPlace::Foot}, FootRight{UiPlace::Right, UiPlace::Foot};
constexpr int Air = 14;   // between two parts of a phone's page

// The menu button in the top left corner (RoundMenu::layout: as large as a finger on a phone), from the window's top left
QRect MenuButton(const UiPage& page, const QRectF& window)
{
    constexpr int Finger = 40, Least = 24;
    const TouchControls::ScreenInsets ins = TouchControls::Insets();
    const qreal corner = TouchControls::CornerMargin() * 0.5;
    const int side = std::max(page.onPhone() ? Finger : Least, int(window.height() * 0.085 * 0.75)), edge = int(window.height() * 0.03);
    const QRectF r(edge + std::max(corner, ins.left), edge + std::max(corner, ins.top), side, side);
    return QRectF(r.topLeft() / page.unit(), r.size() / page.unit()).toAlignedRect();
}

// Where everything stands, in the design's pixels. A computer's window is all clear; a phone's parts are larger and
// keep out of its cutout and its round corners (`in`: so far from each edge)
struct Places
{
    Places(const UiPage& page, const QRectF& window, const QMargins& in, bool triple);

    const QMargins in;
    const int foot, across, low, balls = 2, field = 2;   // low: a place from the foot is so much further from the top
    int boxGap = 32, ourGap = 18, foeRight, foeTop, foeBalls, ourLeft, ourTop;
    Boxes::Size foes{Boxes::FoeWide, 3}, ours{Boxes::OurWide, 3};
    QPoint ourBalls, fieldAt, desk, moves;
    int movesWide, movesDot, movesStep;
    const QRect menu;
    int menuBelow = 139;   // clear of the menu button in the top left corner from here on
    Words::Where words, held;
    QPoint noteEnd;
    int noteDot;

    QPoint foe(int i, int n) const { return {foeRight - foes.gridWide() - (n - 1 - i) * (foes.gridWide() + boxGap), foeTop}; }
    QPoint our(int i) const { return {ourLeft + i * (ours.gridWide() + ourGap), ourTop}; }
    int movesLeft() const { return across - 1920 + moves.x(); }   // (from the window's left edge)
    // The details of a tapped HP box. The player's own: where a held move's are; a foe's: left of the foes' boxes, the first
    // of which starts at `foesLeft`, beside the menu button or below it
    Words::OwnWhere ownDetails() const { return {held, std::max(foeTop + foes.gridHigh(), menu.bottom()) + Air - low, movesLeft() - Air - held.foot.x()}; }
    Words::FoeWhere foeDetails(int foesLeft) const;
};

Places::Places(const UiPage& page, const QRectF& window, const QMargins& in, bool triple) : in(in), foot(1080 - in.bottom()), across(page.all().width()), low(page.high() - 1080), menu(MenuButton(page, window))
{
    if (page.onPhone())
    {
        constexpr int Roomy = 2000;   // as wide as this between the cutout and the corners, the large boxes fit twice
        const int k = across - in.left() - in.right() < Roomy ? 2 : 3;
        foes = {triple ? 132 : Boxes::FoeWide, k, !triple, triple};
        ours = {triple ? 132 : Boxes::OurWide, k, !triple, triple};
        if (triple) boxGap = ourGap = 20;
        foeRight = 1920 - in.right() - 7;
        foeTop = in.top() + 5;
        foeBalls = foeTop + foes.gridHigh() + 9;
        ourLeft = in.left() + 6;
        ourTop = foot - 33 - ours.gridHigh();
        ourBalls = {in.left() + 44, foot - 32};
        fieldAt = {ourLeft, ourTop - 41};
        desk = {std::min(0, 12 - in.right()), std::min(0, 6 - in.bottom())};
        movesWide = 150, movesDot = 3, movesStep = 112;
        moves = {1051 + desk.x(), foot - 444};
        menuBelow = menu.bottom() + Air;
        words = {{ourLeft, ourTop - 16}, 364, 3, FootLeft};
        held = words;
        held.wide = std::min(held.wide, (movesLeft() - Air - ourLeft) / held.k);
        noteEnd = {1766 + desk.x(), 992 + desk.y()};
        noteDot = 3;
    }
    else
    {
        if (triple) foes = ours = {Boxes::OurWide, 2}, boxGap = ourGap = 10;
        foeRight = 1884;
        foeTop = 36;
        foeBalls = foeTop + foes.gridHigh() + (triple ? 10 : 9);
        ourLeft = triple ? 32 : 28;
        ourTop = triple ? 920 : 874;
        ourBalls = {66, 1022};
        fieldAt = {triple ? 34 : 28, ourTop - (triple ? 40 : 38)};
        movesWide = 188, movesDot = 2, movesStep = 80;
        moves = {1134, 709};
        words = {{36, ourTop - 48}, 344, 3, FootLeft};
        held = {words.foot, 400, 2, FootLeft};
        noteEnd = {1776, 998};
        noteDot = 2;
    }
}

Words::FoeWhere Places::foeDetails(int foesLeft) const
{
    constexpr int Edge = 6;   // the panel's black line is outside of its frame
    const int k = held.k, foot = fieldAt.y() + low - Air - Edge, left = ourLeft + Edge, below = menu.bottom() + Air + Edge;
    const auto room = [&](int x, int y, int right) { return QRect(x, y, right - x, foot - y); };
    return {{room(menu.right() + Air + Edge, foeTop + Edge, foesLeft - Air), room(left, below, foesLeft - Air)},
            room(left, std::max(below, foeTop + foes.gridHigh() + Air + Edge), movesLeft() - Air - Edge), k, TopLeft};
}

Boxes::Ball BallOf(u8 state)   // State::balls
{
    constexpr u8 Able = 1, Fainted = 2, Status = 0x10;
    return state >= Status ? Boxes::Ball::Status : state == Fainted ? Boxes::Ball::Fainted : state == Able ? Boxes::Ball::Able : Boxes::Ball::Empty;
}

QPainterPath Outline(const QPolygonF& shape)
{
    QPainterPath path;
    path.addPolygon(shape);
    path.closeSubpath();
    return path;
}

QPainterPath Outline(const QRectF& r)
{
    QPainterPath path;
    path.addRect(r);
    return path;
}

void Feel(QPainterPath& shape, QRect& rect, const QPainterPath& path)
{
    shape = path;
    rect = path.boundingRect().toRect();
}
}

struct BattlePanel::LookPen
{
    QPainter& p;
    const Dock& dock;
    const QRectF window;       // all of it, in the painter's units
    UiPage& page;
    const RomArt& art;
    const bool rosa, cursor;   // cursor: the place the keys or the controller are on is shown
    const qint64 now;
    const Places at;
    const Command::Desk desk;
    QRectF words;              // the text box that is up, in the painter's units; none: empty

    // The button under the cursor
    Command::Use use(bool can, bool here) const { return Command::UseOf(can, here && cursor); }
    // A sign is smaller than a finger: it is felt this far round its middle
    QRectF signPlace(const QRect& r) const
    {
        constexpr int Finger = 105;
        const int more = std::max(0, Finger - std::min(r.width(), r.height())) / 2;
        return page.toWindow(r.adjusted(-more, -more, more, more), desk.place);
    }
    // The big button's edge: its corners are cut off, and Run / Back and fast forward stand on two of them
    QPainterPath bigShape() const { return Outline(Command::BigShape(page.toWindow(Command::BigPlace(desk), desk.place))); }
};

bool BattlePanel::looksNew() const { return !battleUpright && UiLook::For(UiLook::Screen::Battle, onPhone); }

void BattlePanel::paintLook(QPainter& p, const RomArt& art, const Dock& d)
{
    const QRectF window = paintNow.isEmpty() ? QRectF(0, 0, d.W, d.H) : QRectF(-QPointF(battleOff), QSizeF(paintNow));
    const bool rosa = this->rosa();
    UiPage page(p, lookRoom(window, onPhone), art, rosa);
    const QMargins in = lookMargins(page, window, QSizeF(d.W, d.H));
    const Places at(page, window, in, state.triple);
    // (a finger needs no cursor: a phone shows it to a controller)
    const bool cursor = !onPhone || host.affixKey().hint.device == KeyBindings::Controller;
    LookPen pen{p, d, window, page, art, rosa, cursor, host.clock().nowMs(), at, {p, page, art, rosa, at.desk, FootRight}, {}};
    if (picture == AppPicture::Window)
    {
        lookShown = true;
        lookDensity = PanelStyle::DeviceScale(p);
        followWords();
        if (wordsNewer && affixPopupOurs) openAffixPopup(-1);
    }

    lookSide(pen, false);
    if (sideUp() || driveHidden)   // the Bag or the party over it: all but our own boxes steps back
    {
        page.back(qRgba(10, 12, 18, 115));
        lookSide(pen, true);
        if (sidePanel == Side::Outside) paintSidePanel(p, d);
        else lookSidePanel(p, page, art, in);
        return;
    }
    lookSide(pen, true);
    if (state.mode == Moves) lookMoves(pen);
    else if (state.mode == GiveUp) lookGiveUp(pen);
    else if (state.mode == Targets) lookTargets(pen);
    else lookCommand(pen);
    if (!affixPopupOurs || !lookDetails(pen)) lookWords(pen);   // (they stand in the words' place)
    lookField(pen);

    // the two that keep today's drawing: the level-up card on the text box's top edge, the abilities' tabs
    const Words::Where& words = at.words;
    const int high = Words::WordsHigh(art, words, msgAlpha > 0 ? msgText : QString());
    const QRectF box = page.toWindow(QRect(words.foot.x(), words.foot.y() - high, words.wide * words.k, high), words.place);
    paintLevelUp(p, QRectF(box.left(), 0, box.width(), box.top() - 10 * d.k), d.k);
    lookFast(pen);
    const QRectF balls = page.toWindow(QRect(at.foeRight, at.foeBalls, 1, 16 * at.balls), TopRight);
    paintAbilityTabs(p, d, balls.bottom() / d.k + 12, box.top());
    if (!affixPopupOurs) lookDetails(pen);
}

// ---- the Pokemon ------------------------------------------------------------------------------------

// hitInfo, a substitute's times apart from its words (engineTag has them in one, with a ½ the game's letters lack)
BattlePanel::HitInfo BattlePanel::lookHit(int slot, int target) const
{
    HitInfo h = hitInfo(slot, target);
    if (!h.shown || !state.engine) return h;
    const EngineCell& c = state.cells[slot][target];
    if (!(c.flags & CellSub) || (c.flags & (CellBlocked | CellDisguise))) return h;
    if (c.flags & 32) h.times4 = c.eff4;
    h.pct = h.times4 == 0 ? QString() : subWords(c);
    return h;
}

BattleBoxesLook::Box BattlePanel::lookBox(int target, bool ours)
{
    using Box = Boxes::Box;
    using BattleLook::Tag;
    const Mon& m = state.targets[target];
    Box box;
    box.ours = ours;
    box.name = displayName(m.species, m.nick);
    box.gender = m.gender;
    box.rarity = m.rarity;
    box.level = m.level;
    box.synced = m.synced;
    box.hp = m.hp;
    box.most = std::max<int>(1, m.maxHP);
    box.exp = m.exp;
    box.open = affixPopup == m.id;
    box.caught = m.caught;

    const bool aimed = state.allowed[target];
    if (onBoxes()) box.role = aimed ? (state.cursor == target ? Box::Role::Aimed : Box::Role::Target) : target == chooserSlot() ? Box::Role::User : Box::Role::Far;
    else if ((state.mode == Actions || state.mode == Moves) && target == chooserSlot()) box.role = Box::Role::Commanded;

    const int described = ours ? -1 : describedMove();   // (on the move list: what it does to the foes it reaches)
    const int move = onBoxes() ? (aimed ? slotOf(chosenMove) : -1) : described >= 0 && (state.cells[described][target].flags & 2) ? described : -1;
    if (move >= 0)
    {
        const HitInfo h = lookHit(move, target);
        box.hit = {h.pct, h.times4, h.range ? h.hi : 0};
    }

    if (onPhone && state.triple && onBoxes()) return box;   // (three boxes in a row: no room for them beside what the move does)
    if (m.hp == 0) box.tags.push_back({Tag::Fainted, "FNT"});
    else if (m.status >= 1 && m.status <= 5) box.tags.push_back(BattleLook::StatusTag(m.status));
    static const char* const Stats[] = {"ATK", "DEF", "SPA", "SPD", "SPE", "ACC", "EVA"};
    for (int s = 0; s < 7 && m.hp; s++)
    {
        const int stage = int(m.stages[s]) - 6;
        if (stage) box.tags.push_back({stage > 0 ? Tag::Raised : Tag::Lowered, Stats[s] + QString::fromUtf8(stage > 0 ? "▲" : "▼") + QString::number(std::abs(stage))});
    }
    return box;
}

void BattlePanel::lookSide(LookPen& pen, bool ours)
{
    const std::vector<int> order = fieldOrder(ours);
    const UiPlace place = ours ? FootLeft : TopRight;
    const Boxes::Size& size = ours ? pen.at.ours : pen.at.foes;
    if (!ours)   // (also of places nobody stands in yet)
    {
        foesFrom = std::numeric_limits<qreal>::max();
        for (int i = 0; i < int(order.size()); i++)
            foesFrom = std::min(foesFrom, pen.page.toWindow(Boxes::Place(pen.at.foe(i, int(order.size())), size), place).left() + battleOff.x());
    }
    for (size_t i = 0; i < order.size(); i++)
    {
        const int t = order[i];
        const Mon& m = state.targets[t];
        if (!m.valid) continue;
        const QPoint at = ours ? pen.at.our(int(i)) : pen.at.foe(int(i), int(order.size()));
        Boxes::Box box = lookBox(t, ours);
        if (box.role == Boxes::Box::Role::Commanded && affixPopup < 0)   // its edge flashes, unless details are read
        {
            constexpr int Half = 400;   // ms
            box.lit = (pen.now / Half) % 2;
            flashOn = true;
        }
        if (box.role == Boxes::Box::Role::Aimed && !pen.cursor) box.role = Boxes::Box::Role::Target;
        Boxes::PaintBox(pen.p, pen.page, at, size, box, pen.rosa, place);
        const QRectF r = pen.page.toWindow(Boxes::Place(at, size), place);
        drawnPart(ours ? "hp_ours" : "hp_foe", r);
        if (m.synced) drawnPart(ours ? "synced_ours" : "synced_foe", pen.page.toWindow(Boxes::LevelPlace(pen.art, at, size, box), place));
        if (box.caught) drawnPart("caught_foe", pen.page.toWindow(Boxes::CaughtPlace(at, size), place));
        if (picture != AppPicture::Recording) hpBoxRects.push_back({r, m.id, ours});
        if (box.role == Boxes::Box::Role::Aimed || box.role == Boxes::Box::Role::Target) Feel(buttonShapes[t], buttonRects[t], Outline(r));
    }

    const auto& party = state.balls[ours ? 0 : 1];
    if (std::all_of(std::begin(party), std::end(party), [](u8 b) { return b == 0; })) return;
    std::vector<Boxes::Ball> balls;
    for (const u8 b : party) balls.push_back(BallOf(b));
    const int k = pen.at.balls;
    const QPoint at = ours ? pen.at.ourBalls : QPoint(pen.at.foeRight - 2 - Boxes::BallsWide(k), pen.at.foeBalls);
    Boxes::PaintBalls(pen.page, at, k, balls, place);
    drawnPart(ours ? "balls_ours" : "balls_foe", pen.page.toWindow(QRect(at, QSize(Boxes::BallsWide(k), 16 * k)), place));
}

void BattlePanel::lookField(LookPen& pen)
{
    if (!state.engine || (onPhone && !pen.words.isEmpty())) return;   // (a phone's text box stands there)
    const Boxes::Field field{QString::fromUtf8(state.fieldOurs), QString::fromUtf8(state.fieldAll), QString::fromUtf8(state.fieldTheirs)};
    if (field.any()) drawnPart("field", pen.page.toWindow(Boxes::PaintField(pen.page, pen.art, pen.at.fieldAt, pen.at.field, field, FootLeft), FootLeft));
}

// ---- the text box -----------------------------------------------------------------------------------

void BattlePanel::lookWords(LookPen& pen)
{
    const auto show = [&](const char* name, const QRect& r) {
        pen.words = pen.page.toWindow(r, FootLeft);
        drawnPart(name, pen.words);
        if (picture == AppPicture::Window) wideTextRect = pen.words;
    };
    const auto ask = [&](const char* name, const QString& question) {
        show(name, Words::PaintWords(pen.page, pen.art, pen.at.words, question, int(question.size()), false, 1));
    };

    if (state.mode == GiveUp) ask("text_box", giveUpQuestion);
    else if (state.mode == Moves)
    {
        if (const int held = describedMove(); held >= 0) lookHeldMove(pen, held);
    }
    else if (state.mode == Targets)
    {
        const std::optional<MoveInfo> move = moveOf(chosenMove);
        const QString name = ballPicked() ? GameData::ItemName(state.dbag[directBallItem].item) : move ? QString::fromStdString(move->name) : QString();
        ask("hint_box", name.isEmpty() ? QString::fromUtf8("Use it on which Pokémon?") : QString::fromUtf8("Use %1 on which Pokémon?").arg(name));
    }
    else if (msgAlpha > 0.001 && !msgText.trimmed().isEmpty())
    {
        const auto ease = [](qreal t) { return t * t * (3 - 2 * t); };
        // (as large as the whole message needs from its first letter on)
        const QString& words = msgWhole.startsWith(msgText) ? msgWhole : msgText;
        Words::Where where = pen.at.words;
        // (a thrown ball is watched: the box stands at the top meanwhile)
        const int top = pen.at.menuBelow + Words::WordsHigh(pen.art, where, words) - (pen.page.high() - 1080);
        where.foot.ry() += qRound((top - where.foot.y()) * ease(msgTop));
        pen.p.save();
        pen.p.setOpacity(pen.p.opacity() * ease(msgAlpha));
        show("text_box", Words::PaintWords(pen.page, pen.art, where, words, int(msgText.size()), true));
        pen.p.restore();
    }
}

void BattlePanel::lookHeldMove(LookPen& pen, int held)
{
    const Move& m = state.moves[held];
    const std::optional<MoveInfo> info = moveOf(m.id);
    Words::Move move;
    move.pp = m.pp;
    move.most = m.maxPP;
    move.category = "status";
    if (info)
    {
        const QString none = QString::fromUtf8("—");
        move.name = QString::fromStdString(info->name);
        move.type = info->type;
        move.category = QString::fromStdString(info->category);
        move.power = info->power > 1 ? QString::number(info->power) : none;
        move.accuracy = info->accuracy > 100 || info->accuracy == 0 ? none : QString::number(info->accuracy);
        move.words = QString::fromStdString(info->desc);
        if (info->priority) move.words = QString("Priority %1%2. ").arg(info->priority > 0 ? "+" : "").arg(info->priority) + move.words;
        if (!m.maxPP) move.most = info->pp;
    }
    const Reached reached = reachedBy(state, m.id);
    for (const int t : foesThenOurs())
    {
        if (!state.targets[t].valid || !reached[t]) continue;
        if (const HitInfo h = lookHit(held, t); h.shown) move.reach.push_back({displayName(state.targets[t].species, state.targets[t].nick), h.times4, h.pct});
    }
    const QRectF r = pen.page.toWindow(Words::PaintMove(pen.page, pen.art, pen.at.held, move), FootLeft);
    pen.words = r;
    drawnPart("held_box", r);
    if (picture == AppPicture::Window) wideTextRect = r;
}

// ---- the buttons ------------------------------------------------------------------------------------

void BattlePanel::lookBack(LookPen& pen)
{
    const QRect r = Command::PaintSign(pen.desk, Command::Sign::Back, pen.use(true, state.cursor == CursorBack));
    drawnPart("run_back", pen.page.toWindow(r, FootRight));
    Feel(backShape, backRect, Outline(pen.signPlace(r)));
}

void BattlePanel::lookCommand(LookPen& pen)
{
    using Command::Strip;
    const bool open = state.mode == Actions;   // (else a message is up: they are seen, dimmed)
    pen.p.save();
    pen.p.setOpacity(pen.p.opacity() * btnAlpha);
    // Pokemon and Bag end under FIGHT!; cut off at its edge, they don't show through it while it is dimmed
    const QPainterPath fight = pen.bigShape();
    pen.p.save();
    if (!open || btnAlpha < 1) pen.p.setClipPath(Outline(pen.window).subtracted(fight), Qt::IntersectClip);
    for (const auto& [strip, i, name] : {std::tuple{Strip::Pokemon, 2, "bar_pokemon"}, {Strip::Bag, 1, "bar_bag"}})
    {
        const bool can = !actionOff(i);
        const QRectF r = pen.page.toWindow(Command::PaintStrip(pen.desk, strip, pen.use(can, open && state.cursor == i)), FootRight);
        drawnPart(name, r);
        if (open && can) Feel(buttonShapes[i], buttonRects[i], Outline(r).subtracted(fight));
    }
    pen.p.restore();
    Command::PaintBig(pen.desk, {}, pen.use(true, open && state.cursor == 0));
    drawnPart("circle", fight.boundingRect());
    if (open) Feel(buttonShapes[0], buttonRects[0], fight);
    if (state.canBack)   // a later Pokemon: back to the one before it
    {
        lookBack(pen);
        if (!open) Feel(backShape, backRect, {});
    }
    else
    {
        const bool can = !actionOff(3);
        const QRect r = Command::PaintSign(pen.desk, Command::Sign::Run, pen.use(can, open && state.cursor == 3));
        drawnPart("run_back", pen.page.toWindow(r, FootRight));
        if (open && can) Feel(buttonShapes[3], buttonRects[3], Outline(pen.signPlace(r)));
    }
    pen.p.restore();
}

void BattlePanel::lookMoves(LookPen& pen)
{
    using namespace Command;
    const int held = describedMove();
    for (int i = 0; i < 4; i++)
    {
        const Move& m = state.moves[i];
        const std::optional<MoveInfo> info = moveOf(m.id);
        const Choice choice{info ? QString::fromStdString(info->name) : QString("Move %1").arg(m.id), info ? int(info->type) : 0, m.pp, m.maxPP, {}};
        const Row row{pen.at.moves + QPoint(0, i * pen.at.movesStep), pen.at.movesWide, pen.at.movesDot, FootRight};
        const bool usable = m.pp > 0 && !m.locked;
        const Use use = held != i ? pen.use(usable, state.cursor == i) : pen.cursor ? UseOf(usable, true) : usable ? Use::Held : Use::Greyed;
        const QRectF r = pen.page.toWindow(m.id ? PaintChoice(pen.desk, row, choice, use) : PaintNoMove(pen.desk, row), FootRight);
        drawnPart("move", r);
        if (m.id) Feel(buttonShapes[i], buttonRects[i], Outline(r));
    }

    Big big;
    big.name = state.species ? displayName(state.species, state.nick) : QString();
    big.kind = state.canMega ? Big::Mega : Big::Who;
    big.picture = state.canMega ? GameData::ItemIcon(state.megaStone) : GameData::MonIcon(state.species);
    big.on = state.megaOn;
    PaintBig(pen.desk, big, pen.use(true, state.canMega && state.cursor == CursorMega));
    const QPainterPath edge = pen.bigShape();
    drawnPart("circle", edge.boundingRect());
    if (state.canMega) Feel(megaShape, megaRect, edge);
    lookBack(pen);
    if (state.canShift)   // a triple's side Pokemon: to the centre
    {
        const QRect s = PaintSign(pen.desk, Sign::Shift, pen.use(true, state.cursor == CursorShift));
        drawnPart("shift", pen.page.toWindow(s, FootRight));
        Feel(shiftShape, shiftRect, Outline(pen.signPlace(s)));
    }
}

void BattlePanel::lookGiveUp(LookPen& pen)
{
    using namespace Command;
    Big big;
    big.kind = Big::GiveUp;
    PaintBig(pen.desk, big, Use::Ready);
    drawnPart("circle", pen.bigShape().boundingRect());
    constexpr int Psychic = 13, Water = 10;
    static constexpr int Types[2] = {Psychic, Water};   // Yes, No: pink, blue
    for (int i = 0; i < 2; i++)
    {
        const Row row{pen.at.moves + QPoint(0, (i + 1) * pen.at.movesStep), pen.at.movesWide, pen.at.movesDot, FootRight};
        const QRectF r = pen.page.toWindow(PaintChoice(pen.desk, row, {GiveUpLabel[i], Types[i], 0, 0, {}}, pen.use(true, state.cursor == i)), FootRight);
        drawnPart("answer", r);
        Feel(buttonShapes[i], buttonRects[i], Outline(r));
    }
}

void BattlePanel::lookTargets(LookPen& pen)
{
    using namespace Command;
    const std::optional<MoveInfo> move = moveOf(chosenMove);
    Big big;
    big.kind = Big::What;
    if (ballPicked())
    {
        const u16 ball = state.dbag[directBallItem].item;
        big.name = GameData::ItemName(ball);
        big.picture = GameData::ItemIcon(ball);
    }
    else if (move)
    {
        big.name = QString::fromStdString(move->name);
        big.picture = GameData::TypeIcon(move->type);
    }
    PaintBig(pen.desk, big, Use::Ready);
    drawnPart("circle", pen.bigShape().boundingRect());
    lookBack(pen);
    if (onBoxes()) return;

    // Settings, "Targets next to the circle": in the moves' places, the user last
    const int user = chooserSlot(), slot = slotOf(chosenMove);
    std::vector<int> rows;
    for (int t = 0; t < 4; t++) if (state.targets[t].valid && t != user) rows.push_back(t);
    if (state.targets[user].valid) rows.push_back(user);
    for (size_t i = 0; i < rows.size() && i < 4; i++)
    {
        const int t = rows[i];
        const Mon& m = state.targets[t];
        const bool can = t != user && state.allowed[t];
        Choice choice;
        choice.words = displayName(m.species, m.nick);
        choice.type = std::max(0, typesOf(m).first);
        if (can)
        {
            const HitInfo h = lookHit(slot, t);
            choice.reach = {h.pct, h.times4, t >= 2};
        }
        else choice.note = t == user ? "the user" : "out of reach";
        const Row row{pen.at.moves + QPoint(0, int(i) * pen.at.movesStep), pen.at.movesWide, pen.at.movesDot, FootRight};
        const QRectF r = pen.page.toWindow(PaintChoice(pen.desk, row, choice, pen.use(can, state.cursor == t)), FootRight);
        drawnPart("target_pill", r);
        if (can) Feel(buttonShapes[t], buttonRects[t], Outline(r));
    }
}

void BattlePanel::lookFast(LookPen& pen)
{
    if (!state.inBattle) return;   // (the battle's opening has no buttons yet)
    const bool on = ffOn && !ffLocked;
    pen.p.save();
    constexpr qreal StillSeen = 0.45;   // (it can be pressed while a message is up)
    if (state.mode == Hidden) pen.p.setOpacity(pen.p.opacity() * std::max(StillSeen, btnAlpha));
    const QRect r = Command::PaintSign(pen.desk, Command::Sign::Fast, pen.use(!ffLocked, false), !on ? QString() : ffSpeed > 0 ? QString("x%1").arg(ffSpeed) : QString("MAX"));
    pen.p.restore();
    drawnPart("ff", pen.page.toWindow(r, FootRight));
    if (picture == AppPicture::Window)   // (felt as a circle: nearBattleButton)
    {
        const QRectF felt = pen.signPlace(r);
        const qreal side = std::max(felt.width(), felt.height());
        ffRect = QRectF(felt.center() - QPointF(side, side) / 2, QSizeF(side, side));
    }
    if (ffLocked && pen.now < ffHintUntil)
        drawnPart("ff_hint", pen.page.toWindow(Command::PaintNote(pen.desk, pen.at.noteEnd, pen.at.noteDot, "The room's host decides", FootRight), FootRight));
}

// ---- the details of the Pokemon whose box was tapped ---------------------------------------------------

// A move's details, a question and the turn's messages are asked for too: do they come after the open details?
void BattlePanel::followWords()
{
    const int described = describedMove();
    const bool move = described >= 0 && described != wordsMove, page = state.mode != wordsMode && (state.mode == Targets || state.mode == GiveUp || state.mode == Hidden);
    wordsMove = described;
    wordsMode = state.mode;
    if (move || page) wordsNewer = true;
}

// Our own stand in the text box's place, a foe's beside the foes' boxes. Of two in one place only the last one asked for shows.
// False: none are drawn
bool BattlePanel::lookDetails(LookPen& pen)
{
    if (affixPopup < 0) return false;
    const Mon* const m = std::find_if(std::begin(state.targets), std::end(state.targets), [&](const Mon& t) { return t.valid && t.id == affixPopup; });
    const bool there = m != std::end(state.targets), kept = picture != AppPicture::Recording;
    if (kept) affixPopupBig = there;   // (any tap closes them)
    if (!there)   // (it left the field)
    {
        if (picture == AppPicture::Window) openAffixPopup(-1);
        return false;
    }

    const bool ours = affixPopupOurs;
    Words::Details d;
    d.ours = ours;
    d.name = displayName(m->species, m->nick);
    d.rarity = m->rarity;
    d.level = m->level;
    d.real = m->real;
    if (const auto known = affixInfo.find(m->id); known != affixInfo.end())
    {
        for (const AffixLines::Line& l : known->second.affixes)
            d.affixes.push_back({l.shown(affixNumbers(int(d.affixes.size()))), l.prefix, l.shown(true).numbers});
        if (!ours)
        {
            static constexpr int Least[5] = {0, 1, 2, 4, 6}, Most[5] = {0, 2, 4, 6, 8};
            const int rarity = std::clamp(known->second.rarity, 0, 4);
            d.least = Least[rarity];
            d.most = Most[rarity];
        }
    }
    if (std::any_of(d.affixes.begin(), d.affixes.end(), [](const Words::Details::Affix& a) { return a.asks; }))
        d.help = AffixLines::HelpFor(host.affixKey(), "an affix").full();
    d.foot = SpriteCredits::CardFor(m->species, m->form, ours, m->shiny, false).lines.join(QString::fromUtf8(" · "));

    Words::DetailsPlaces drawn;
    const UiPlace place = ours ? FootLeft : TopLeft;
    if (ours) drawn = Words::PaintOwnDetails(pen.page, pen.art, pen.at.ownDetails(), d);
    else
    {
        const std::vector<int> order = fieldOrder(false);
        const int first = int(std::find_if(order.begin(), order.end(), [&](int t) { return state.targets[t].valid; }) - order.begin());
        const Words::FoeWhere where = pen.at.foeDetails(pen.at.across - 1920 + pen.at.foe(first, int(order.size())).x());
        if (wordsNewer && pen.words.intersects(pen.page.toWindow(Words::FoeDetailsFrame(pen.art, where, d), place)))
        {
            if (picture == AppPicture::Window) openAffixPopup(-1);
            return false;
        }
        drawn = Words::PaintFoeDetails(pen.page, pen.art, where, d);
    }
    const QRectF frame = pen.page.toWindow(drawn.frame, place);
    drawnPart("details", frame);
    if (ours)
    {
        pen.words = frame;
        if (picture == AppPicture::Window) wideTextRect = frame;
    }
    if (!kept) return true;
    affixPopupRect = frame.translated(battleOff);
    std::vector<QRectF> places;
    for (const QRect& r : drawn.affixes) places.push_back(r.isEmpty() ? QRectF() : pen.page.toWindow(r, place).translated(battleOff));
    affixAsked.setPlaces(std::move(places));
    return true;
}
