/*
    Duotone: a move's button in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_CARDS.md.

    The game's battle button, its slanted ends in the move's type's colours, made here pixel by pixel at any
    size: the game's own is one size and one picture a type. The move offer's; the battle's moves can use it too.
*/
#ifndef MOVEBUTTON_H
#define MOVEBUTTON_H

#include <QImage>
#include <QRect>
#include <QSize>

class UiPainter;

namespace MoveButton
{
enum class Ground { Plain, Nate, Rosa };   // the dotted middle: grey, or the player's when it is picked
// size: the game's pixels, 36 high on a computer, 45 on a phone. type: the game's order (GameData)
QImage Picture(int type, Ground ground, QSize size);
// The middle's part that is free from row `first` to row `last` (the game's pixels in the button): the ends lean,
// so words high in the button have their room further left than words low in it
QRect Inside(QSize size, int first, int last);
// The cursor round a button (grid pixels): four corners in the player's colour, at the game's pixel `dot`
void Cursor(UiPainter& ui, const QRect& button, int dot, bool rosa);
constexpr int CursorOut = 4;   // the game's pixels it reaches beyond the button
}

#endif
