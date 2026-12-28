/*
    Duotone: ACCOUNT SYNC's sign (see AccountSign.h). GPL-3.0, like melonDS.
*/
#include "AccountSign.h"

namespace AccountSignColours
{
constexpr QRgb Blue = 0xFF4A90FF, BlueDark = 0xFF284F8C, Pink = 0xFFFF5C8A, PinkDark = 0xFF8C324B, White = 0xFFFFFFFF, WhiteDark = 0xFF96B4E6;
}

namespace
{
// The front bubble, the one behind it; a light and a dark tone each
const std::vector<const char*> SignArt = {
    "                            ",
    "           ooooooooii       ",
    "          oo    iiooooooo   ",
    "         io            ioo  ",
    "         oo              oo ",
    "         oi              io ",
    "         o               ioi",
    "           xx####        ioi",
    "    x#########xx##       ooi",
    "  #####x         ##      oo ",
    " ##               #      oo ",
    " #                ##     oo ",
    "x#           x#   ##   iooo ",
    "x#    x  ##  ##   ## ooooo  ",
    "x#   ##  ##  ##   ## oooo   ",
    " #   ##  x        x# oo     ",
    " #                ##xoo     ",
    " #x               ##xoo     ",
    " ##            x####  i     ",
    "  ##      #########x        ",
    "   ####  #########          ",
    "    ### ####x               ",
    "      #x###                 ",
    "     x####                  ",
    "     ####                   ",
    "     ###                    "};
}

void AccountSign::Draw(UiPainter& ui, QPoint at, int scale, bool white)
{
    using namespace AccountSignColours;
    ui.pixels(at, scale, SignArt, {{'#', white ? White : Blue}, {'x', white ? WhiteDark : BlueDark}, {'o', white ? White : Pink}, {'i', white ? WhiteDark : PinkDark}});
}
