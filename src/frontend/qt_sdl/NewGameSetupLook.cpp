#include "NewGameSetupLook.h"

#include <algorithm>
#include <cmath>

#include "UiScroll.h"

// What only this page has: a rule's row, plain and with the controller on it; its ON where it can't be
// switched; the tag of what isn't finished
namespace NewGameColours
{
constexpr QRgb Row = 0xFF2F2A5C, RowRim = 0xFF4A4580, Picked = 0xFF215A9C, PickedLow = 0xFF103A6B, PickedRim = 0xFFA8D8FF, Unfinished = 0xFF9A5C08;
constexpr UiInk On = {0xFF9AD0FF, 0xFF101020};
}

namespace
{
// ---- where things are: the approved picture's numbers --------------------------------------------
constexpr QRect Column(78, BeforeGame::Content, 652, NewGameLook::Places::ColumnHigh), Rules(774, 246, 1056, 622);
constexpr QRect Bar(1800, 282, 20, 550);
constexpr QPoint ArrowUp(1794, 246), ArrowDown(1794, 836);
constexpr int Body = 45, Note = 30;                                           // a line's height

using Places = NewGameLook::Places;

// The column's width without the sign; three beside each other in it
int WideOf(const Places& at) { return at.column.view.width() - (at.column.scrolls ? UiScroll::Wide : 0); }
QRect Third(const Places& at, int i, int y, int high)
{
    constexpr int Gap = 14;
    const int wide = (WideOf(at) - 2 * Gap) / 3;
    return QRect(at.column.view.x() + (wide + Gap) * i, y, wide, high);
}

UiInk Second(bool picked) { return picked ? UiInks::White : UiInks::Violet; }

void DrawPreset(UiPainter& ui, const Places& at, const NewGameView& v, int i)
{
    const QRect r = at.preset(i), number(r.x() + 24, r.y() + 24, 64, 64);
    const bool picked = i == v.preset;
    ui.card(r, 42, picked ? UiState::Picked : UiState::Plain);
    ui.octagon(number, 8, picked ? UiState::Picked : UiState::Plain);
    ui.text(number, QString::number(i + 1), UiInks::White, UiType::Body, UiPainter::Centre);
    ui.text(QRect(r.x() + 108, r.y() + 16, r.width() - 132, Body), v.presets[i].words, UiInks::White);
    ui.text(QRect(r.x() + 108, r.y() + 74, r.width() - 128, Note), v.presets[i].line, Second(picked), UiType::Note);
}

void DrawStart(UiPainter& ui, const Places& at, const NewGameView& v, int i)
{
    const QRect r = at.start(i);
    const bool picked = i == v.start;
    ui.pill(r, QString(), picked ? UiState::Picked : UiState::Plain);
    ui.text(QRect(r.x(), r.y() + 18, r.width(), Note), v.starts[i].words, Second(picked), UiType::Note, UiPainter::Centre);
}

void DrawMon(UiPainter& ui, const Places& at, const NewGameView& v, int row, int i)
{
    const QRect r = at.mon(row, i);
    const NewGameView::Mon& mon = v.picks[row].mons[i];
    const bool picked = i == v.picks[row].picked;
    ui.card(r, 36, picked ? UiState::Picked : UiState::Plain);
    if (!mon.icon.isNull()) ui.picture(r.topLeft() + QPoint(10, 2), 2, mon.icon, QRect(0, 0, 32, 32));
    ui.text(QRect(r.x() + 78, r.y() + 24, r.width() - 84, Note), mon.words, Second(picked), UiType::Note);
}

void DrawRule(UiPainter& ui, const NewGameView::Rule& rule, const QRect& r, bool picked)
{
    UiGround ground = UiGround::Flat(picked ? NewGameColours::Picked : NewGameColours::Row);
    const int rows = r.height() / 2;
    for (int row = rows / 2; picked && row < rows; row++) ground.lines.push_back({rows, row, NewGameColours::PickedLow, true});   // (its lower half)
    ui.panel(r, ground, picked ? NewGameColours::PickedRim : NewGameColours::RowRim);
    const QRect name(r.x() + 28, r.y() + 16, 600, Body);
    const int wide = ui.text(name, rule.words, rule.on || picked ? UiInks::White : UiInks::Violet);
    if (rule.unfinished)
    {
        const QString wip = "WIP";
        const QRect tag(name.x() + wide + 16, r.y() + 20, ui.width(wip, UiType::Note) + 20, 34);
        ui.fill(tag, NewGameColours::Unfinished);
        ui.text(tag, wip, UiInks::White, UiType::Note, UiPainter::Centre);
    }
    ui.text(QRect(r.x() + 28, r.y() + 72, r.width() - 48, Note), rule.line, Second(picked), UiType::Note);
    const QString says = rule.on ? "ON" : "OFF";
    if (rule.canSwitch)
    {
        const QRect button(r.x() + r.width() - 144, r.y() + 12, 120, 52);
        ui.pill(button, QString(), rule.on ? UiState::Picked : UiState::Plain);
        ui.text(button.adjusted(0, 12, 0, -10), says, Second(rule.on), UiType::Note, UiPainter::Centre);
    }
    else ui.text(QRect(r.x() + r.width() - 224, r.y() + 24, 192, Note), says, rule.on ? NewGameColours::On : UiInks::VioletDim, UiType::Note, UiPainter::Right);
}

void DrawColumn(UiPainter& ui, const Places& at, const NewGameView& v)
{
    const int left = at.column.view.x(), wide = WideOf(at);
    for (int i = 0; i < int(v.presets.size()); i++) DrawPreset(ui, at, v, i);
    ui.heading(QRect(left, 540, wide, 24), "HOW THE STORY STARTS");
    for (int i = 0; i < int(v.starts.size()); i++) DrawStart(ui, at, v, i);
    if (v.picks.empty())
    {
        ui.card(QRect(left, 656, wide, 244), 164, UiState::Plain);
        ui.text(QRect(left + 30, 676, wide - 44, Body), v.startTitle, UiInks::White);
        for (int i = 0; i < int(v.startLines.size()); i++) ui.text(QRect(left + 30, 750 + 40 * i, wide - 44, Note), v.startLines[i], UiInks::White, UiType::Note);
        return;
    }
    ui.text(QRect(left + 4, 644, wide - 4, Note), v.picksLine, UiInks::Violet, UiType::Note);
    for (int row = 0; row < int(v.picks.size()); row++)
    {
        ui.heading(QRect(left, at.mon(row, 0).y() - 28, wide, 24), v.picks[row].heading);
        for (int i = 0; i < int(v.picks[row].mons.size()); i++) DrawMon(ui, at, v, row, i);
    }
}

// The card round the rules, and on a computer the arrows and the bar once there are more than it has room for
void DrawCard(UiPainter& ui, const Places& at, const NewGameView& v)
{
    ui.tabCard(at.card, 296, at.card.height() - 90, UiState::Plain);
    ui.text(QRect(782, 192, 400, Body), "IN THIS GAME", UiInks::Violet);
    ui.text(QRect(1000, 202, 822, Note), v.summary, UiInks::White, UiType::Note, UiPainter::Right);
    if (at.rules.scrolls || at.rules.all <= at.rules.shown) return;
    const int first = int(v.rulesAt);
    ui.at(4).moreArrow(ArrowUp, false, first > 0);
    ui.at(4).moreArrow(ArrowDown, true, first + at.rules.shown < at.rules.all);
    ui.scrollBar(Bar, first, at.rules.shown, at.rules.all, UiColours::ScrollBlue);
}

void AddRule(PictureKey& key, const NewGameView::Rule& r) { key << r.words << r.line << r.on << r.canSwitch << r.unfinished; }

void AddColumn(PictureKey& key, const NewGameView& v)
{
    for (const NewGameView::Choice& c : v.presets) key << c.words << c.line;
    for (const NewGameView::Choice& c : v.starts) key << c.words;
    key << v.preset << v.start << v.startTitle << v.startLines.join('\n') << v.picksLine;
    for (const NewGameView::Picks& row : v.picks)
    {
        key << row.heading << row.picked;
        for (const NewGameView::Mon& m : row.mons) key << m.words << m.icon.cacheKey();
    }
}
}

// ---- where things are ----

NewGameLook::Places::Places(const UiPage& page, int count) : high(page.high())
{
    const int foot = BeforeGame::Foot(high), room = foot - Column.y();
    card = QRect(754, Column.y(), 1096, std::min(room, Column.height()));

    column = {Column, Column.height(), Column.height(), false};
    if (room < column.all)
    {
        column.scrolls = true;
        column.shown = room;   // (it isn't rows of one height: with all its room the starts show whole, and what goes with them is cut)
        column.view = QRect(Column.x() - 16, Column.y(), Column.width() + 32, column.shown);   // (the sign, half of it out of the margins)
    }

    constexpr int Gap = 8, Under = 20;                                        // between two rules; under the last
    const int rows = std::min(Seen, (card.y() + card.height() - Under - Rules.y() + Gap) / RuleStep);
    rules = {Rules, count, rows, page.onPhone() && count > rows};
    rules.view.setHeight(rows * RuleStep - Gap);
    if (rules.scrolls) rules.view.setWidth(Rules.width() - 44 + UiScroll::Wide);   // (a rule is as wide as beside a computer's arrows)
}

QRect NewGameLook::Places::preset(int i) const { return QRect(column.view.x(), Column.y() + 126 * i, WideOf(*this), 116); }
QRect NewGameLook::Places::start(int i) const { return Third(*this, i, 572, 64); }
QRect NewGameLook::Places::mon(int row, int i) const { return Third(*this, i, 712 + 112 * row, 76); }
QRect NewGameLook::Places::rule(int i) const { return QRect(Rules.x(), Rules.y() + RuleStep * i, Rules.width() - (rules.all > rules.shown ? 44 : 0), 118); }

std::pair<int, int> NewGameLook::Places::inColumn(const NewGameView& v, const QString& name)
{
    for (int i = 0; i < int(v.presets.size()); i++) if (v.presets[i].name == name) return {126 * i, 126 * i + 116};
    // (a start's heading and all that is said of it come with it, a Pokemon's heading with that)
    for (const NewGameView::Choice& c : v.starts) if (c.name == name) return {540 - Column.y(), ColumnHigh};
    for (int row = 0; row < int(v.picks.size()); row++)
        for (const NewGameView::Mon& m : v.picks[row].mons) if (m.name == name) return {684 + 112 * row - Column.y(), 788 + 112 * row - Column.y()};
    return {0, 0};
}

void NewGameLook::Paint(QPainter& p, UiPage& page, const NewGameView& v, const UiPrompts& tips)
{
    const Places at(page, int(v.rules.size()));
    PictureKey key("newgame.page");
    BeforeGame::AddPage(key, v.behind, v.logo);
    key << v.summary << v.starting;
    // (what scrolls is no part of the page's one piece: it is drawn once and moved)
    if (!at.column.scrolls) AddColumn(key, v);
    if (!at.rules.scrolls)
    {
        key << int(v.rulesAt);
        for (const NewGameView::Rule& r : v.rules) AddRule(key, r);
    }
    page.piece(page.all(), key, [&](UiPainter& ui) {
        BeforeGame::Page(ui, page, v.behind, v.logo, "How do you want to play?");
        if (!at.column.scrolls) DrawColumn(ui, at, v);
        DrawCard(ui, at, v);
        for (int i = 0; !at.rules.scrolls && i < std::min(at.rules.shown, at.rules.all); i++) DrawRule(ui, v.rules[int(v.rulesAt) + i], at.rule(i), false);
        BeforeGame::Say(ui, page.high(), {"You can’t change these after you start."});
        BeforeGame::Begin(ui, page.high(), v.starting);
    });
    BeforeGame::Prompts(page, tips);

    // each thing's place to tap, as far as it shows; what the controller is on is drawn once more, over the page
    auto place = [&](const QString& name, const QRect& r, const Places::Part* part, qreal down, const auto& drawOn) {
        QRect seen = r.translated(0, -int(std::lround(down)));
        if (part) seen &= part->view;
        // (of what the column's end cuts, less than a finger's height isn't felt: its neighbour would be too near)
        if (!seen.isEmpty() && (seen.height() == r.height() || seen.height() >= page.finger())) page.touch(name, seen);
        if (name != v.cursor || v.starting || seen.isEmpty()) return;
        PictureKey one("newgame.cursor");
        one << name << v.preset << v.start;
        for (const NewGameView::Picks& row : v.picks) one << row.picked;
        for (const NewGameView::Rule& rule : v.rules) AddRule(one, rule);
        constexpr int Line = BeforeGame::Line;
        page.piece(r.adjusted(-Line, -Line, Line, Line), one, drawOn, UiPage::Middle, QPointF(0, -down));
    };
    // what lies in a part that scrolls is cut at its ends, the white line round it isn't
    auto within = [&](const Places::Part& part, const auto& draw) {
        p.save();
        if (part.scrolls) p.setClipRect(page.toWindow(part.view.adjusted(-BeforeGame::Line, -BeforeGame::Line, BeforeGame::Line - UiScroll::Wide, 0)), Qt::IntersectClip);
        draw();
        p.restore();
    };
    within(at.column, [&] {
        const Places::Part* part = at.column.scrolls ? &at.column : nullptr;
        const qreal down = part ? v.columnAt : 0;
        PictureKey column("newgame.column");
        AddColumn(column, v);
        if (part) page.piece(QRect(part->view.topLeft(), QSize(WideOf(at), part->all)), column, [&](UiPainter& ui) { DrawColumn(ui, at, v); }, UiPage::Middle, QPointF(0, -down));
        for (int i = 0; i < int(v.presets.size()); i++)
            place(v.presets[i].name, at.preset(i), part, down, [&](UiPainter& ui) { BeforeGame::CardLine(ui, at.preset(i)); DrawPreset(ui, at, v, i); });
        for (int i = 0; i < int(v.starts.size()); i++)
            place(v.starts[i].name, at.start(i), part, down, [&](UiPainter& ui) { BeforeGame::PillLine(ui, at.start(i)); DrawStart(ui, at, v, i); });
        for (int row = 0; row < int(v.picks.size()); row++)
            for (int i = 0; i < int(v.picks[row].mons.size()); i++)
                place(v.picks[row].mons[i].name, at.mon(row, i), part, down, [&](UiPainter& ui) { BeforeGame::CardLine(ui, at.mon(row, i)); DrawMon(ui, at, v, row, i); });
    });
    within(at.rules, [&] {
        for (int i = int(v.rulesAt); i < at.rules.all && i < v.rulesAt + at.rules.shown; i++)
        {
            const NewGameView::Rule& rule = v.rules[i];
            const QRect r = at.rule(at.rules.scrolls ? i : i - int(v.rulesAt));
            const qreal down = at.rules.scrolls ? v.rulesAt * Places::RuleStep : 0;
            if (at.rules.scrolls)
            {
                PictureKey row("newgame.rule");
                AddRule(row, rule);
                page.piece(r, row << i, [&](UiPainter& ui) { DrawRule(ui, rule, r, false); }, UiPage::Middle, QPointF(0, -down));
            }
            if (rule.canSwitch) place(rule.name, r, &at.rules, down, [&](UiPainter& ui) { DrawRule(ui, rule, r, true); });
        }
    });
    const QRect start = BeforeGame::Start(page.high());
    place(Start, start, nullptr, 0, [&](UiPainter& ui) { BeforeGame::PillLine(ui, start); BeforeGame::Begin(ui, page.high(), false); });
}
