#include "RoundMenuLook.h"

// What only the menu button has
namespace RoundColours
{
constexpr QRgb Ring = 0xFFCBCBD3, Groove = 0xFF101010, Upper = 0xFF303841, Lower = 0xFF202830, Lines = 0xFFF8F8F8;
constexpr QRgb PhoneShade = 0x80000000;   // darker than beside a computer's list: the menu stands in the middle
}

namespace
{
constexpr int Side = 72;
constexpr QRect OverBox(30, 30, Side, Side), OnMap(1816, PixelCanvas::High - RoundMenuLook::FootRows, Side, Side);
constexpr QPoint UnderButton(34, RoundMenuLook::UnderInBattle + 2);

// The round button in the game's pixels: # its edge, o the ring, i a groove, u and l the face, w the three lines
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

void DrawRound(UiPainter& ui, QPoint at)
{
    ui.pixels(at, 2, ButtonArt, {{'#', UiColours::Black}, {'o', RoundColours::Ring}, {'i', RoundColours::Groove}, {'u', RoundColours::Upper},
                                 {'l', RoundColours::Lower}, {'w', RoundColours::Lines}});
}

// A battle's, the "!"'s pair (BugCornerLook). Open: its face in the player's colour, a cross for the lines
void DrawSquare(UiPainter& ui, const QRect& r, bool open, bool rosa)
{
    ui.window(r, open ? UiGround::Flat(UiColours::CardOf(UiState::Picked, rosa).top) : UiGround::Charcoal(), RoundColours::Ring);
    if (open)
    {
        ui.pixels(r.topLeft() + QPoint(31, 31), 6, CrossArt, {{'w', UiColours::Box}});
        return;
    }
    for (int y : {32, 48, 64}) ui.fill(QRect(r.x() + 28, r.y() + y, 48, 8), RoundColours::Lines);
}
}

void RoundMenuLook::Paint(UiPage& page, const RoundMenuView& v, const UiPrompts& tips)
{
    using Stand = RoundMenuView::Stand;
    const bool battle = v.stand == Stand::Battle;
    const QRect button = battle ? InBattle : v.stand == Stand::OverBox ? OverBox : OnMap;
    const UiPlace corner = v.stand == Stand::Map ? UiPlace{UiPlace::Right, UiPlace::Foot} : UiPlace{UiPlace::Left, UiPlace::Top};
    const auto drawButton = [&](bool open) {
        page.piece(button, PictureKey("round.button") << battle << open, [&](UiPainter& ui) {
            if (battle) DrawSquare(ui, button, open, v.rosa);
            else DrawRound(ui, button.topLeft());
        }, corner);
    };
    if (v.open && v.phone) drawButton(false);   // (it lies in the dark, under the menu)
    if (v.open) page.back(v.phone ? RoundColours::PhoneShade : UiColours::MapShade);
    if (!v.open || !v.phone) drawButton(v.open);
    page.touch("round.button", button, corner);
    if (!v.open) return;

    const int dot = v.phone ? 3 : 2, rows = int(v.card.rows.size());
    const QSize size = DebugCardLook::Size(rows, dot);
    const QPoint at = v.phone ? QPoint((PixelCanvas::Wide - size.width()) / 2, (page.high() - size.height()) / 2) : UnderButton;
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
