#include "DebugCardLook.h"

// What only this card has
namespace DebugCardColours
{
constexpr QRgb Bar = 0xFF181818, Plate = 0xFF303038;
constexpr QRgb Red = 0xFFFF4D5E, Blue = 0xFF41C3FB, Gold = 0xFFFBD338, Green = 0xFF18E379;
}

namespace DebugCardLook
{
namespace
{
// ---- where things are: the approved picture's numbers, half of a computer's grid pixels -----------
constexpr int Wide = 276, Head = 35, Step = 57;
QRect At(QPoint corner, int dot, int x, int y, int w, int h) { return QRect(corner + QPoint(x, y) * dot, QSize(w, h) * dot); }

struct Icon { const char* key; QRgb colour; std::vector<const char*> rows; };
const std::vector<Icon> Icons = {
    {"end", DebugCardColours::Red, {"..............", "..##......##..", "..###....###..", "...###..###...", "....######....", ".....####.....", "....######....", "...###..###...", "..###....###..", "..##......##.."}},
    {"send", DebugCardColours::Red, {"..............", ".############.", ".##........##.", ".#.##....##.#.", ".#...####...#.", ".#..........#.", ".#..........#.", ".#..........#.", ".############.", ".............."}},
    {"save", DebugCardColours::Blue, {".###########..", ".#..#####..##.", ".#..#...#...#.", ".#..#####...#.", ".#..........#.", ".#.########.#.", ".#.#......#.#.", ".#.#......#.#.", ".#.#......#.#.", ".############."}},
    {"log", DebugCardColours::Gold, {"..##########..", "..#........#..", "..#.######.#..", "..#........#..", "..#.######.#..", "..#........#..", "..#.####...#..", "..#........#..", "..#........#..", "..##########.."}},
    {"capture", DebugCardColours::Green, {"..............", "....#####.....", ".############.", ".#....##....#.", ".#...#..#...#.", ".#..#....#..#.", ".#..#....#..#.", ".#...#..#...#.", ".#....##....#.", ".############."}}};
}

QSize Size(int rows, int dot) { return QSize(Wide, Head + Step * rows) * dot; }
QRect RowAt(QPoint corner, int row, int dot) { return At(corner, dot, 12, 32 + Step * row, 252, 50); }
QRect CloseAt(QPoint corner, int dot) { return At(corner, dot, 206, 5, 64, 20); }
QRect CloseTouchAt(QPoint corner, int dot) { return At(corner, dot, 206, 1, 69, 29); }

void Draw(UiPainter& ui, QPoint corner, const DebugCard& card, int dot, bool rosa)
{
    // (letters come in whole sizes: a phone's are the next ones up)
    const UiType large = dot > 2 ? UiType::Large : UiType::Body, small = dot > 2 ? UiType::Body : UiType::Note;
    ui.at(dot).window(QRect(corner, Size(int(card.rows.size()), dot)), UiGround::Charcoal());
    ui.fill(At(corner, dot, 4, 4, Wide - 8, 22), DebugCardColours::Bar);
    ui.text(At(corner, dot, 13, 4, 190, 24), card.title, card.ink, large);
    if (card.close)
    {
        const QRect r = CloseAt(corner, dot);
        ui.fill(r, UiColours::Rim);
        ui.fill(r.adjusted(dot, dot, -dot, -dot), card.closePicked ? UiColours::CardOf(UiState::Picked, rosa).top : DebugCardColours::Plate);
        ui.text(r.adjusted(0, dot, 0, dot), "CLOSE", UiInks::White, large, UiPainter::Centre);
    }
    for (int i = 0; i < int(card.rows.size()); i++)
    {
        const DebugCard::Row& row = card.rows[i];
        const QPoint at = RowAt(corner, i, dot).topLeft();
        const bool picked = card.picked == i;
        ui.at(dot).tile(RowAt(corner, i, dot), picked ? UiState::Picked : UiState::Plain);
        for (const Icon& icon : Icons)
            if (row.key == icon.key) ui.pixels(at + QPoint(8, 12) * dot, 2 * dot, icon.rows, {{'#', picked ? UiColours::Box : icon.colour}});
        ui.text(At(at, dot, 57, 10, 190, 23), row.label, UiInks::White, large);
        const QRect under = At(at, dot, 57, 31, 188, 15);
        const int press = row.press.isEmpty() ? 0 : ui.text(under, row.press, picked ? UiInks::White : UiInks::Pale, small, UiPainter::Right) + 6 * dot;
        ui.text(under.adjusted(0, 0, -press, 0), row.sub, picked ? UiInks::OnPick : UiInks::Dim, small);
    }
}
}

PictureKey& operator<<(PictureKey& key, const DebugCard& card)
{
    key << card.title << card.ink.letter << card.picked << card.close << card.closePicked;
    for (const DebugCard::Row& r : card.rows) key << r.key << r.label << r.sub << r.press;
    return key;
}
