#include "BugCornerLook.h"

namespace BugCornerColours
{
constexpr QRgb Plate = 0xFF181818;
constexpr QRgb AlarmRim = 0xFFFF4D5E, AlarmDark = 0xFF8A1820, AlarmPale = 0xFFFBC3C3, SaveBlue = 0xFF41C3FB, LogGold = 0xFFFBD338;
}

namespace
{
constexpr QRect Key(34, 138, 104, UiPrompts::High);
constexpr int CardTop = 150, CardWide = 552, RowsTop = 64, RowHigh = 100, CheckHigh = 84, Gap = 14, Under = 20;

// ---- the pictures, ours --------------------------------------------------------------------------
const std::vector<const char*> BangArt = {".#####.", ".#ooo#.", ".#ooo#.", ".#ooo#.", ".#ooo#.", "..#o#..", "..###..", ".......", "..###..", "..#o#..", "..###.."};
const std::vector<const char*> BoxArt = {"###########", "#.........#", "#.........#", "#.........#", "#.........#", "#.........#", "#.........#", "#.........#", "#.........#", "#.........#", "###########"};
const std::vector<const char*> TickArt = {"......#", ".....##", "#...##.", "##.##..", ".###...", "..#...."};
struct RowIcon { const char* key; QRgb colour; std::vector<const char*> rows; };
const std::vector<RowIcon> RowIcons = {
    {"send", BugCornerColours::AlarmRim, {"..............", ".############.", ".##........##.", ".#.##....##.#.", ".#...####...#.", ".#..........#.", ".#..........#.", ".#..........#.", ".############.", ".............."}},
    {"save", BugCornerColours::SaveBlue, {".###########..", ".#..#####..##.", ".#..#...#...#.", ".#..#####...#.", ".#..........#.", ".#.########.#.", ".#.#......#.#.", ".#.#......#.#.", ".#.#......#.#.", ".############."}},
    {"log", BugCornerColours::LogGold, {"..##########..", "..#........#..", "..#.######.#..", "..#........#..", "..#.######.#..", "..#........#..", "..#.####...#..", "..#........#..", "..#........#..", "..##########.."}}};

int HighOf(const BugCornerView::Row& row) { return row.check ? CheckHigh : RowHigh; }

void DrawRow(UiPainter& ui, const BugCornerView::Row& row, const QRect& r, bool picked)
{
    ui.tile(r, picked ? UiState::Picked : UiState::Plain);
    if (row.check)
    {
        const QPoint box = r.topLeft() + QPoint(22, 20);
        ui.pixels(box, 4, BoxArt, {{'#', UiColours::Box}});
        if (row.on) ui.pixels(box + QPoint(8, 10), 4, TickArt, {{'#', UiColours::Box}});
        ui.text(QRect(r.x() + 114, r.y() + 4, r.width() - 114, r.height() - 4), row.label, UiInks::White);
        return;
    }
    for (const RowIcon& icon : RowIcons)
        if (row.key == icon.key) ui.pixels(r.topLeft() + QPoint(16, 24), 4, icon.rows, {{'#', picked ? UiColours::Box : icon.colour}});
    ui.text(QRect(r.x() + 114, r.y() + 20, r.width() - 114, 45), row.label, UiInks::White);
    ui.text(QRect(r.x() + 114, r.y() + 62, r.width() - 114, 30), row.sub, picked ? UiInks::OnPick : UiInks::Dim, UiType::Note);
}

void Draw(UiPainter& ui, const BugCornerView& v, const UiPrompts& key)
{
    using namespace BugCornerLook;
    if (v.words)
    {
        const QRect words = Words.translated(26, 0);
        ui.window(Words, UiGround::Flat(BugCornerColours::Plate), BugCornerColours::AlarmRim);
        ui.text(words.adjusted(0, 8, 0, -27), "FOUND AN ISSUE?", UiInks::White);
        ui.text(words.adjusted(0, 46, 0, -4), "Tell us about it here", UiInks::Pale, UiType::Note);
    }
    ui.window(Button, v.open ? UiGround::Flat(BugCornerColours::AlarmDark) : UiGround::Charcoal(), v.open ? BugCornerColours::AlarmPale : BugCornerColours::AlarmRim);
    ui.pixels(Button.topLeft() + QPoint(30, 18), 6, BangArt, {{'#', v.open ? UiColours::Box : BugCornerColours::AlarmRim}, {'o', v.open ? UiColours::Box : BugCornerColours::AlarmDark}});
    if (!v.open)
    {
        key.draw(ui, Key, UiPainter::Centre, true);
        return;
    }
    const QRect card = Card(v), head(card.x() + 8, card.y() + 8, card.width() - 16, 44);
    ui.window(card, UiGround::Charcoal());
    ui.fill(head, BugCornerColours::Plate);
    ui.text(head.adjusted(18, 4, 0, 4), "DEBUG", UiInks::Alarm);
    for (int i = 0; i < int(v.rows.size()); i++) DrawRow(ui, v.rows[i], RowAt(v, i), v.picked == i);
}
}

QRect BugCornerLook::RowAt(const BugCornerView& v, int i)
{
    int y = CardTop + RowsTop;
    for (int k = 0; k < i; k++) y += HighOf(v.rows[k]) + Gap;
    return QRect(Button.x() + 24, y, CardWide - 48, HighOf(v.rows[i]));
}

QRect BugCornerLook::Card(const BugCornerView& v)
{
    const int last = int(v.rows.size()) - 1, foot = last < 0 ? CardTop + RowsTop : RowAt(v, last).y() + RowAt(v, last).height();
    return QRect(Button.x(), CardTop, CardWide, foot + Under - CardTop);
}

void BugCornerLook::Paint(UiPage& page, const BugCornerView& v, const UiPrompts& key, UiPlace place, QPointF shift, QPointF drawn)
{
    PictureKey picture("bug.corner");
    picture << v.open << v.words << v.picked << key.key();
    for (const BugCornerView::Row& row : v.rows) picture << row.label << row.sub << row.check << row.on;
    const QRect button = v.words ? Button | Words : Button;
    page.piece(button | (v.open ? Card(v) : Key), picture, [&](UiPainter& ui) { Draw(ui, v, key); }, place, drawn);
    page.touch("corner.button", button, place, shift);
    if (!v.open) return;
    page.touch("corner.card", Card(v), place, shift);
    for (int i = 0; i < int(v.rows.size()); i++) page.touch("corner." + QString::fromStdString(v.rows[i].key), RowAt(v, i), place, shift);
}
