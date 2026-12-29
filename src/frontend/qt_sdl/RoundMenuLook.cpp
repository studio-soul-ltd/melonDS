#include "RoundMenuLook.h"

// What only the round button has
namespace RoundColours
{
constexpr QRgb Ring = 0xFFCBCBD3, Groove = 0xFF101010, Upper = 0xFF303841, Lower = 0xFF202830, Lines = 0xFFF8F8F8;
constexpr QRgb PhoneShade = 0x80000000;   // darker than beside a computer's list: the menu stands in the middle
}

namespace
{
constexpr int Side = 72;
constexpr QRect TopLeft(30, 30, Side, Side), OnMap(1816, PixelCanvas::High - RoundMenuLook::FootRows, Side, Side);
constexpr QPoint BesideButton(34, 118);

// The button in the game's pixels: # its edge, o the ring, i a groove, u and l the face, w the three lines
const std::vector<const char*> ButtonArt = {
    "...............######...............", "............###oooooo###............", "..........##oooooooooooo##..........",
    "........##oooooiiiiiiooooo##........", ".......#ooooiiiuuuuuuiiioooo#.......", "......#oooiiuuuuuuuuuuuuiiooo#......",
    ".....#oooiuuuuuuuuuuuuuuuuiooo#.....", "....#oooiuuuuuuuuuuuuuuuuuuiooo#....", "...#oooiuuuuuuuuuuuuuuuuuuuuiooo#...",
    "...#ooiuuuuuuuuuuuuuuuuuuuuuuioo#...", "..#ooiuuuuuuuuuuuuuuuuuuuuuuuuioo#..", "..#ooiuuuuuuuuuuuuuuuuuuuuuuuuioo#..",
    ".#ooiuuuuuwwwwwwwwwwwwwwwwuuuuuioo#.", ".#ooiuuuuuwwwwwwwwwwwwwwwwuuuuuioo#.", ".#ooiuuuuuuuuuuuuuuuuuuuuuuuuuuioo#.",
    "#ooiuuuuuuuuuuuuuuuuuuuuuuuuuuuuioo#", "#ooiuuuuuuuuuuuuuuuuuuuuuuuuuuuuioo#", "#ooiuuuuuuwwwwwwwwwwwwwwwwuuuuuuioo#",
    "#ooillllllwwwwwwwwwwwwwwwwllllllioo#", "#ooillllllllllllllllllllllllllllioo#", "#ooillllllllllllllllllllllllllllioo#",
    ".#ooillllllllllllllllllllllllllioo#.", ".#ooilllllwwwwwwwwwwwwwwwwlllllioo#.", ".#ooilllllwwwwwwwwwwwwwwwwlllllioo#.",
    "..#ooillllllllllllllllllllllllioo#..", "..#ooillllllllllllllllllllllllioo#..", "...#ooillllllllllllllllllllllioo#...",
    "...#oooilllllllllllllllllllliooo#...", "....#oooilllllllllllllllllliooo#....", ".....#oooilllllllllllllllliooo#.....",
    "......#oooiilllllllllllliiooo#......", ".......#ooooiiilllllliiioooo#.......", "........##oooooiiiiiiooooo##........",
    "..........##oooooooooooo##..........", "............###oooooo###............", "...............######..............."};
const std::vector<const char*> CrossArt = {"w.....w", ".w...w.", "..w.w..", "...w...", "..w.w..", ".w...w.", "w.....w"};

void DrawButton(UiPainter& ui, QPoint at, bool open, bool rosa)
{
    // open: its face in the player's colour, a cross for the lines
    const QRgb hers = UiColours::CardOf(UiState::Picked, rosa).top;
    ui.pixels(at, 2, ButtonArt, {{'#', UiColours::Black}, {'o', RoundColours::Ring}, {'i', RoundColours::Groove}, {'u', open ? hers : RoundColours::Upper},
                                 {'l', open ? hers : RoundColours::Lower}, {'w', open ? hers : RoundColours::Lines}});
    if (open) ui.pixels(at + QPoint(22, 22), 4, CrossArt, {{'w', UiColours::Box}});
}
}

void RoundMenuLook::Paint(UiPage& page, const RoundMenuView& v, const UiPrompts& tips)
{
    const QRect button = v.topLeft ? TopLeft : OnMap;
    const UiPlace corner = v.topLeft ? UiPlace{UiPlace::Left, UiPlace::Top} : UiPlace{UiPlace::Right, UiPlace::Foot};
    const auto drawButton = [&](bool open) {
        page.piece(button, PictureKey("round.button") << open, [&](UiPainter& ui) { DrawButton(ui, button.topLeft(), open, v.rosa); }, corner);
    };
    if (v.open && v.phone) drawButton(false);   // (it lies in the dark, under the menu)
    if (v.open) page.back(v.phone ? RoundColours::PhoneShade : UiColours::MapShade);
    if (!v.open || !v.phone) drawButton(v.open);
    page.touch("round.button", button, corner);
    if (!v.open) return;

    const int dot = v.phone ? 3 : 2, rows = int(v.card.rows.size());
    const QSize size = DebugCardLook::Size(rows, dot);
    const QPoint at = v.phone ? QPoint((PixelCanvas::Wide - size.width()) / 2, (page.high() - size.height()) / 2) : BesideButton;
    const UiPlace place = v.phone ? UiPage::Middle : corner;
    PictureKey key("round.card");
    key << v.card;
    page.piece(QRect(at, size), key, [&](UiPainter& ui) { DebugCardLook::Draw(ui, at, v.card, dot, v.rosa); }, place);
    page.touch("round.card", QRect(at, size), place);
    for (int i = 0; i < rows; i++) page.touch("round." + v.card.rows[i].key, DebugCardLook::RowAt(at, i, dot), place);
    if (v.card.close) page.touch("round.close", DebugCardLook::CloseTouchAt(at, dot), place);

    const QRect under(at.x() + 6, at.y() + size.height() + 36 - UiPrompts::High / 2, 1000, UiPrompts::High);
    if (!v.phone && !tips.empty()) page.piece(under, PictureKey("round.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, under, UiPainter::Left, true); }, place);
}
