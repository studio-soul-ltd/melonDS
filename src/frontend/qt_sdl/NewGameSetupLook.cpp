#include "NewGameSetupLook.h"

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
constexpr int Left = 78, Wide = 652;                                          // the left column
constexpr QRect StartHeading(Left, 540, Wide, 24), StartBox(Left, 656, Wide, 244), PicksLine(82, 644, 648, 30);
constexpr QRect Card(754, 154, 1096, 746), Bar(1800, 282, 20, 550);
constexpr QPoint ArrowUp(1794, 246), ArrowDown(1794, 836);
constexpr int Body = 45, Note = 30;                                           // a line's height

QRect PresetAt(int i) { return QRect(Left, 154 + 126 * i, Wide, 116); }
QRect StartAt(int i) { return QRect(Left + 222 * i, 572, 208, 64); }
QRect MonAt(int row, int i) { return QRect(Left + 222 * i, 712 + 112 * row, 208, 76); }
// `seen` counts from the first that shows
QRect RuleAt(int seen, bool scrolls) { return QRect(774, 246 + 126 * seen, scrolls ? 1012 : 1056, 118); }

UiInk Second(bool picked) { return picked ? UiInks::White : UiInks::Violet; }

void DrawPreset(UiPainter& ui, const NewGameView& v, int i)
{
    const QRect r = PresetAt(i), number(r.x() + 24, r.y() + 24, 64, 64);
    const bool picked = i == v.preset;
    ui.card(r, 42, picked ? UiState::Picked : UiState::Plain);
    ui.octagon(number, 8, picked ? UiState::Picked : UiState::Plain);
    ui.text(number, QString::number(i + 1), UiInks::White, UiType::Body, UiPainter::Centre);
    ui.text(QRect(r.x() + 108, r.y() + 16, 520, Body), v.presets[i].words, UiInks::White);
    ui.text(QRect(r.x() + 108, r.y() + 74, 524, Note), v.presets[i].line, Second(picked), UiType::Note);
}

void DrawStart(UiPainter& ui, const NewGameView& v, int i)
{
    const bool picked = i == v.start;
    ui.pill(StartAt(i), QString(), picked ? UiState::Picked : UiState::Plain);
    ui.text(QRect(StartAt(i).topLeft() + QPoint(0, 18), QSize(208, Note)), v.starts[i].words, Second(picked), UiType::Note, UiPainter::Centre);
}

void DrawMon(UiPainter& ui, const NewGameView& v, int row, int i)
{
    const QRect r = MonAt(row, i);
    const NewGameView::Mon& mon = v.picks[row].mons[i];
    const bool picked = i == v.picks[row].picked;
    ui.card(r, 36, picked ? UiState::Picked : UiState::Plain);
    if (!mon.icon.isNull()) ui.picture(r.topLeft() + QPoint(10, 2), 2, mon.icon, QRect(0, 0, 32, 32));
    ui.text(QRect(r.x() + 78, r.y() + 24, 124, Note), mon.words, Second(picked), UiType::Note);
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

void DrawStory(UiPainter& ui, const NewGameView& v)
{
    ui.heading(StartHeading, "HOW THE STORY STARTS");
    for (int i = 0; i < int(v.starts.size()); i++) DrawStart(ui, v, i);
    if (v.picks.empty())
    {
        ui.card(StartBox, 164, UiState::Plain);
        ui.text(QRect(108, 676, 608, Body), v.startTitle, UiInks::White);
        for (int i = 0; i < int(v.startLines.size()); i++) ui.text(QRect(108, 750 + 40 * i, 608, Note), v.startLines[i], UiInks::White, UiType::Note);
        return;
    }
    ui.text(PicksLine, v.picksLine, UiInks::Violet, UiType::Note);
    for (int row = 0; row < int(v.picks.size()); row++)
    {
        ui.heading(QRect(Left, MonAt(row, 0).y() - 28, Wide, 24), v.picks[row].heading);
        for (int i = 0; i < int(v.picks[row].mons.size()); i++) DrawMon(ui, v, row, i);
    }
}

void DrawRules(UiPainter& ui, const NewGameView& v, bool scrolls)
{
    ui.tabCard(Card, 296, 656, UiState::Plain);
    ui.text(QRect(782, 192, 400, Body), "IN THIS GAME", UiInks::Violet);
    ui.text(QRect(1000, 202, 822, Note), v.summary, UiInks::White, UiType::Note, UiPainter::Right);
    for (int i = 0; i < NewGameLook::Seen && v.first + i < int(v.rules.size()); i++) DrawRule(ui, v.rules[v.first + i], RuleAt(i, scrolls), false);
    if (!scrolls) return;
    const int all = int(v.rules.size());
    ui.at(4).moreArrow(ArrowUp, false, v.first > 0);
    ui.at(4).moreArrow(ArrowDown, true, v.first + NewGameLook::Seen < all);
    ui.scrollBar(Bar, v.first, NewGameLook::Seen, all, UiColours::ScrollBlue);
}

void AddRule(PictureKey& key, const NewGameView::Rule& r) { key << r.words << r.line << r.on << r.canSwitch << r.unfinished; }
}

void NewGameLook::Paint(UiPage& page, const NewGameView& v, const UiPrompts& tips)
{
    const bool scrolls = int(v.rules.size()) > Seen;
    PictureKey key("newgame.page");
    BeforeGame::AddPage(key, v.behind, v.logo);
    for (const NewGameView::Choice& c : v.presets) key << c.words << c.line;
    for (const NewGameView::Choice& c : v.starts) key << c.words;
    key << v.preset << v.start << v.startTitle << v.startLines.join('\n') << v.picksLine << v.summary << v.first << v.starting;
    for (const NewGameView::Picks& row : v.picks)
    {
        key << row.heading << row.picked;
        for (const NewGameView::Mon& m : row.mons) key << m.words << m.icon.cacheKey();
    }
    for (const NewGameView::Rule& r : v.rules) AddRule(key, r);
    page.piece(page.all(), key, [&](UiPainter& ui) {
        BeforeGame::Page(ui, page, v.behind, v.logo, "How do you want to play?");
        for (int i = 0; i < int(v.presets.size()); i++) DrawPreset(ui, v, i);
        DrawStory(ui, v);
        DrawRules(ui, v, scrolls);
        BeforeGame::Say(ui, page.high(), {"You can’t change these after you start."});
        BeforeGame::Begin(ui, page.high(), v.starting);
    });
    BeforeGame::Prompts(page, tips);

    // each thing's place to tap; what the controller is on is drawn once more, over the page
    auto place = [&](const QString& name, const QRect& r, const auto& drawOn) {
        page.touch(name, r);
        if (name != v.cursor || v.starting) return;
        PictureKey one("newgame.cursor");
        one << name << v.preset << v.start;
        for (const NewGameView::Picks& row : v.picks) one << row.picked;
        for (const NewGameView::Rule& rule : v.rules) AddRule(one, rule);
        constexpr int Line = BeforeGame::Line;
        page.piece(r.adjusted(-Line, -Line, Line, Line), one, drawOn);
    };
    for (int i = 0; i < int(v.presets.size()); i++)
        place(v.presets[i].name, PresetAt(i), [&](UiPainter& ui) { BeforeGame::CardLine(ui, PresetAt(i)); DrawPreset(ui, v, i); });
    for (int i = 0; i < int(v.starts.size()); i++)
        place(v.starts[i].name, StartAt(i), [&](UiPainter& ui) { BeforeGame::PillLine(ui, StartAt(i)); DrawStart(ui, v, i); });
    for (int row = 0; row < int(v.picks.size()); row++)
        for (int i = 0; i < int(v.picks[row].mons.size()); i++)
            place(v.picks[row].mons[i].name, MonAt(row, i), [&](UiPainter& ui) { BeforeGame::CardLine(ui, MonAt(row, i)); DrawMon(ui, v, row, i); });
    for (int i = 0; i < Seen && v.first + i < int(v.rules.size()); i++)
    {
        const NewGameView::Rule& rule = v.rules[v.first + i];
        const QRect r = RuleAt(i, scrolls);
        if (rule.canSwitch) place(rule.name, r, [&](UiPainter& ui) { DrawRule(ui, rule, r, true); });
    }
    place(Start, BeforeGame::Start(page.high()), [&](UiPainter& ui) { BeforeGame::PillLine(ui, BeforeGame::Start(page.high())); BeforeGame::Begin(ui, page.high(), false); });
}
