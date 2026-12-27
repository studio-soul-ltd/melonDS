#include "MenuOptionsLook.h"

#include <algorithm>
#include <cmath>
#include <numeric>

using namespace OptionsLook;

namespace OptionsColours
{
struct Block { QRgb edge, empty; };   // one of a level's ten; full: in the row's ink
constexpr Block BlockOf(bool picked) { return picked ? Block{0xFF204151, 0xFF41596A} : Block{0xFF101818, 0xFF384040}; }
constexpr UiInk Tag = {0xFF8A9494, 0xFF1C2020}, Read = {0xFFFBFBFB, 0xFF717171};   // why a row is locked; the help
}

namespace
{
constexpr int Dot = 4;                                      // the whole page is approved at the game's pixels ×4
constexpr QRect Head(34, 34, 1852, 102), Foot(34, 808, 1852, 238);   // (the foot: on the approved page, FootOf moves it)
constexpr QRect Title(40, 40, 1840, 96), Prompts(40, 944, 1840, 96), Help(48, 812, 1824, 124);
constexpr QRect Tips(80, 966, 1560, UiPrompts::High), Close(1668, 948, 96, 88), Back(1766, 948, 96, 88);
constexpr int ListTop = 136, RowLeft = 48, RowWide = 1824, RowShort = 1768;   // short: more rows than fit
constexpr int MostRows = 7, RowStep = 96, RowHigh = 88, Between = RowStep - RowHigh;
constexpr int Values = 1012, WordsIn = 28, End = 40;        // where a row's values begin; a value's word after its bullet; before the row's right edge
constexpr int BlocksLeft = 1060, BlockStep = 64;

struct Tab { const char *key, *words; int x, wide; };
constexpr Tab TabAt[] = {{"game", "GAME", 464, 196},   {"battle", "BATTLE", 664, 252},      {"sound", "SOUND", 920, 224},
                         {"video", "VIDEO", 1148, 212}, {"controls", "CONTROLS", 1364, 308}, {"more", "MORE", 1676, 196}};
static_assert(std::size(TabAt) == Tabs);
QRect TabRect(int i) { return QRect(TabAt[i].x, 48, TabAt[i].wide, 80); }

int WideOf(const List& list, int all) { return all > list.rows ? RowShort : RowWide; }
QRect RowAt(const List& list, int i, int all) { return QRect(RowLeft, ListTop + Between / 2 + i * list.step, WideOf(list, all), list.step - Between); }
QRect StripAt(const List& list, int i, int all) { return RowAt(list, i, all).adjusted(0, -Between / 2, 0, Between / 2); }   // with the ground over and under it: the rows' pieces touch
// What stands `down` in an approved row stands so far down in this one
int In(const QRect& row, int down) { return row.y() + down - (RowHigh - row.height()) / 2 / Dot * Dot; }

UiState StateOf(const OptionRow& r, bool picked) { return !r.on ? (picked ? UiState::LockedPicked : UiState::Locked) : picked ? UiState::Picked : UiState::Plain; }

// Where the values of a Choice stand, each from its bullet to the next one's: in the approved columns, or where a
// word needs more than its column, evenly between words
std::vector<QRect> ValuesAt(const RomArt& art, const OptionRow& row, const QRect& r)
{
    const int n = int(row.values.size()), end = r.x() + r.width() - End;
    const bool longOne = std::any_of(row.values.begin(), row.values.end(), [](const QString& v) { return v.size() > 8; });
    const int column = n <= 2 ? 408 : n == 3 && !longOne ? 264 : 200;
    std::vector<int> wide, from;
    bool fits = true;
    for (int i = 0; i < n; i++)
    {
        wide.push_back(WordsIn + UiText::Width(art, row.values[i], UiType::Large));
        from.push_back(Values + i * column);
        fits = fits && from[i] + wide[i] <= (i + 1 < n ? from[i] + column : end);
    }
    if (!fits && n > 1)
    {
        const int gap = std::max(0, (end - Values - std::accumulate(wide.begin(), wide.end(), 0)) / (n - 1)) / Dot * Dot;
        for (int i = 1; i < n; i++) from[i] = from[i - 1] + (wide[i - 1] + Dot - 1) / Dot * Dot + gap;
    }
    std::vector<QRect> at;
    for (int i = 0; i < n; i++) at.emplace_back(from[i], r.y(), (i + 1 < n ? from[i + 1] : end) - from[i], r.height());
    return at;
}

// What of the row a finger takes for its value
struct Arrows { QRect less, more, between; };
Arrows ArrowsAt(const OptionRow& row, const QRect& r)
{
    const int right = r.x() + r.width(), more = row.kind == OptionRow::Kind::Level ? 1700 : right - 98;
    return {QRect(968, r.y(), 84, r.height()), QRect(more, r.y(), 84, r.height()), QRect(1056, r.y(), more - 4 - 1056, r.height())};
}

void DrawValues(UiPainter& ui, const RomArt& art, const OptionRow& row, const QRect& r, bool picked)
{
    const UiState state = StateOf(row, picked);
    const UiInk ink = UiInks::Row(state);
    const int right = r.x() + r.width(), end = right - End, arrows = In(r, 24);
    switch (row.kind)
    {
    case OptionRow::Kind::Choice:
    {
        const std::vector<QRect> at = ValuesAt(art, row, r);
        for (int i = 0; i < int(at.size()); i++)
        {
            const bool set = i == row.value;
            ui.bullet(QPoint(at[i].x(), In(r, 28)), state, set);
            ui.text(at[i].adjusted(WordsIn, 0, 0, 0), row.values[i], set ? ink : UiInks::RowOther(state), UiType::Large);
        }
        return;
    }
    case OptionRow::Kind::Step:
        ui.text(QRect(Values + 40, r.y(), end - Values - 80, r.height()), row.values.value(row.value), ink, UiType::Large, UiPainter::Centre);
        if (!row.on) return;
        ui.valueArrow(QPoint(1008, arrows), false);
        ui.valueArrow(QPoint(end - 32, arrows), true);
        return;
    case OptionRow::Kind::Level:
    {
        const OptionsColours::Block tone = OptionsColours::BlockOf(picked);
        const int full = qRound(row.value / 10.0);
        ui.valueArrow(QPoint(1008, arrows), false);
        ui.valueArrow(QPoint(1704, arrows), true);
        for (int i = 0; i < 10; i++)
        {
            const QRect block(BlocksLeft + i * BlockStep, In(r, 24), 56, 40), inside = block.adjusted(4, 4, -4, -4);
            ui.fill(block, tone.edge);
            ui.fill(inside, i < full ? ink.letter : tone.empty);
            if (i < full) ui.fill(inside.adjusted(0, 20, 0, 0), ink.shadow);
        }
        ui.text(QRect(1744, r.y(), end - 1744, r.height()), QString::number(full), ink, UiType::Large, UiPainter::Right);
        return;
    }
    case OptionRow::Kind::Action:
        if (row.on) ui.valueArrow(QPoint(1008, arrows), true);
        ui.text(QRect(1052, r.y(), end - 1052, r.height()), row.values.value(0), ink, UiType::Large);
    }
}

// (onPhone: why it is locked in letters to be read there too)
void DrawRow(UiPainter& ui, const RomArt& art, const OptionRow& row, const QRect& r, bool picked, bool onPhone)
{
    const UiType Tag = onPhone ? UiType::Small : UiType{UiType::Small.face, 2};
    constexpr int TagEnd = 928;
    const UiState state = StateOf(row, picked);
    ui.fill(r.adjusted(0, -4, 0, 4), UiColours::Well);
    ui.row(r, state, 932);
    const int name = row.tag.isEmpty() ? TagEnd : TagEnd - ui.width(row.tag, Tag) - 16;
    ui.text(QRect(72, r.y(), name - 72, r.height()), row.name, UiInks::Row(state), UiType::Large);
    if (!row.tag.isEmpty()) ui.text(QRect(name, r.y() - 4, TagEnd - name, r.height()), row.tag, OptionsColours::Tag, Tag, UiPainter::Right);
    DrawValues(ui, art, row, r, picked);
}

// Where the foot's pieces stand: on fewer rows by the page's end, else in the page's middle with the rest (in a window
// higher than the design UiPage::Foot is the window's own end, apart from the page)
UiPlace FootOf(const UiPage& page) { return page.high() < PixelCanvas::High ? UiPage::Foot : UiPage::Middle; }

// The window; `top`: where it begins, in the coordinates of the piece that cuts its own out of it
QRect WindowOf(int high, int top = 34) { return QRect(34, top, 1852, (high - 68) / 2 * 2); }
void DrawGround(UiPainter& page, const QRect& window) { page.window(window, UiGround::Flat(UiColours::Well), UiColours::RowOf(UiState::Plain).line); }

// ... with what is behind the rows and, under a list of `all` that ends before the foot, the game's crosses
void DrawBehind(UiPainter& page, const List& list, int all, const QRect& window)
{
    DrawGround(page, window);
    if (const int y = ListTop + all * list.step; all < list.rows) page.at(Dot).crosses(QRect(40, y, 1840, (list.end - y + Dot - 1) / Dot * Dot));
}

void DrawFoot(UiPainter& page, const RomArt& art, const OptionsView& v, const QRect& window)
{
    UiPainter ui = page.at(Dot);
    DrawGround(page, window);
    ui.well(Help);
    // (two lines closer than the letters are high, as the game's own boxes have them; words of ours that need three are cut, and said to be)
    constexpr int Wide = 1764, Middle = 874, Half = 26;
    QStringList lines = ui.lines(v.help, Wide, UiType::Large);
    if (lines.size() > 2) lines = {lines[0], lines.mid(1).join(' ')};
    for (int i = 0; i < int(lines.size()); i++)
        ui.text(QRect(76, Middle - 32 + (lines.size() == 1 ? 0 : i ? Half : -Half), Wide, 64), lines[i], OptionsColours::Read, UiType::Large);
    ui.promptBar(Prompts);
    for (const auto& [name, r] : {std::pair("sign.close", Close), std::pair("sign.back", Back)})
    {
        const QImage sign = art.part(name);
        ui.picture(r.topLeft() + QPoint(r.width() - sign.width() * Dot, r.height() - sign.height() * Dot) / 2, Dot, sign);
    }
}

void TouchRow(UiPage& page, const RomArt& art, const OptionRow& row, const QRect& r, QPointF shift)
{
    auto touch = [&](const char* what, const QRect& at, const QString& more = QString()) { page.touch(QString("options.%1.%2%3").arg(what, row.key, more), at, UiPage::Middle, shift); };
    touch("row", r);
    const Arrows at = ArrowsAt(row, r);
    if (row.kind == OptionRow::Kind::Choice)
    {
        const std::vector<QRect> values = ValuesAt(art, row, r);
        for (int i = 0; i < int(values.size()); i++) touch("set", values[i], QString(".%1").arg(i));
        return;
    }
    if (row.kind == OptionRow::Kind::Action) return touch("do", QRect(1000, r.y(), r.x() + r.width() - Dot - 1000, r.height()));   // (inside its row, clear of its end)
    touch("less", at.less);
    touch("more", at.more);
    if (row.kind == OptionRow::Kind::Step) touch("next", at.between);
    else touch("bar", QRect(BlocksLeft, r.y(), 10 * BlockStep - 8, r.height()));
}
}

OptionsLook::List::List(int high) : end(high - (PixelCanvas::High - Foot.y()))
{
    const int room = end - ListTop;
    rows = std::min(MostRows, (room + RowStep / 2) / RowStep);
    step = std::min(RowStep, room / rows / Dot * Dot);
}
QRect OptionsLook::List::at(int all) const { return QRect(RowLeft, ListTop, WideOf(*this, all), rows * step); }
QRect OptionsLook::List::bar() const { return QRect(RowLeft + RowShort + 4, ListTop, 60, rows * step); }

void OptionsLook::Paint(QPainter& p, UiPage& page, const RomArt& art, const OptionsView& v, const UiPrompts& tips)
{
    page.back(UiColours::Shade);
    const List list(page.high());
    const QRect window = WindowOf(page.high());
    page.touch("options.window", window);

    const int rows = std::min(v.all, list.rows), right = RowLeft + WideOf(list, v.all), room = list.end - ListTop;
    page.piece(QRect(window.x(), ListTop, RowLeft - window.x(), room), PictureKey("options.left") << rows, [&](UiPainter& ui) { DrawBehind(ui, list, rows, window); });
    // (beside a list that scrolls: that there is more, over it and under it. A phone has UiScroll's sign there)
    const bool over = !page.onPhone() && (v.top > 0 || v.pushed > 0), under = !page.onPhone() && v.top + v.pushed + list.rows < v.all;
    page.piece(QRect(right, ListTop, window.x() + window.width() - right, room), PictureKey("options.right") << rows << over << under, [&](UiPainter& ui) {
        DrawBehind(ui, list, rows, window);
        if (over) ui.at(Dot).moreArrow(QPoint(1828, 152), false);
        if (under) ui.at(Dot).moreArrow(QPoint(1828, ListTop + list.rows * list.step - 40), true);
    });
    if (const int y = ListTop + rows * list.step; y < list.end)
        page.piece(QRect(RowLeft, y, right - RowLeft, list.end - y), PictureKey("options.crosses") << rows, [&](UiPainter& ui) { DrawBehind(ui, list, rows, window); });

    // the rows, each a piece of its own that the list moves: cut off at its ends while it is on its way
    const QPointF up(0, -v.pushed * list.step);
    p.save();
    if (v.pushed > 0) p.setClipRect(page.toWindow(list.at(v.all)), Qt::IntersectClip);
    for (int i = 0; i < int(v.rows.size()); i++)
    {
        const bool picked = i == v.picked;
        PictureKey key("options.row");
        v.rows[i].add(key);
        page.piece(StripAt(list, i, v.all), key << picked << page.onPhone(), [&](UiPainter& ui) { UiPainter large = ui.at(Dot); DrawRow(large, art, v.rows[i], RowAt(list, i, v.all), picked, page.onPhone()); }, UiPage::Middle, up);
        TouchRow(page, art, v.rows[i], RowAt(list, i, v.all), up);
    }
    p.restore();

    page.piece(Head, PictureKey("options.head") << v.tab, [&](UiPainter& fine) {
        UiPainter ui = fine.at(Dot);
        DrawGround(fine, window);
        ui.titleBar(Title);
        ui.text(QRect(96, Title.y(), 360, 92), "OPTIONS", UiInks::Tab(false), UiType::Large);
        for (int i = 0; i < Tabs; i++) ui.tab(TabRect(i), TabAt[i].words, i == v.tab);
    });
    for (int i = 0; i < Tabs; i++) page.touch(QString("options.tab.") + TabAt[i].key, TabRect(i));
    page.piece(Foot, PictureKey("options.foot") << v.help, [&](UiPainter& ui) { DrawFoot(ui, art, v, WindowOf(page.high(), 1046 - window.height())); }, FootOf(page));
    page.touch("options.close", Close, FootOf(page));
    page.touch("options.back", Back, FootOf(page));
    if (!tips.empty()) page.piece(Tips, PictureKey("options.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips); }, FootOf(page));
}
