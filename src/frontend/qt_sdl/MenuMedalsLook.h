/*
    Duotone: the Medal Box in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved pictures: the mock-ups' groupC/gad2-medals*.

    The paint alone. MenuMedals.cpp keeps the data, the input and the state and says here what to show; what can
    be tapped goes to the page: "medals.page" and in it "medals.kind.<n>" (0 all, then the kinds),
    "medals.cell.<medal>", "medals.mine", "medals.game", "medals.prev", "medals.next" (three rows on),
    "medals.slider" (dragged), "medals.close", "medals.back".
*/
#ifndef MENUMEDALSLOOK_H
#define MENUMEDALSLOOK_H

#include <vector>

#include "UiPage.h"
#include "UiPrompts.h"

namespace MedalsLook
{
constexpr int Columns = 8, Seen = 4;      // of the honeycomb; Seen: whole rows
constexpr int Kinds = 6;                  // all, then the five
constexpr int Pictures = 28, HintPicture = 27;   // the game's: a medal's comes from its data
constexpr int Step = 38 * 4;              // from one row to the next, grid pixels

struct Cell
{
    int medal = 0;
    bool known = false;       // there is something to say about it
    int picture = -1;         // -1: none
    bool waits = false;       // at Mr. Medal's
    bool fresh = false, favourite = false;
};

struct View
{
    std::vector<Cell> cells;              // from the first row in sight on, one row more while the list moves
    int first = 0;                        // grid pixels the list is moved up by
    int picked = -1;                      // one of cells
    double at = 0;                        // where in the list, 0 to 1
    int kind = 0;
    bool mine = false;
    QString none;                         // no medal to show: why
    QString collected, rank, hints;
    // the glass: the picked one (chosen: there is one)
    bool chosen = false;
    int picture = -1;
    QString name, number, status, dated, date;
    std::vector<QString> about;           // its lines, the game's own
    QString says;                         // at the foot
};

QRect ListAt();
QRect SliderAt();

// tips: the foot's; mine, game: the buttons on the two bars
void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips, const UiPrompts& mine, const UiPrompts& game);
}

#endif
