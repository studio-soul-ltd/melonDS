/*
    Duotone: what is read in a battle, in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved pictures: 07b (the battle's words), 01 (a move's details), 05 (the details panel).

    The dark box with the battle's words; the same box with a move's details, or with those of the player's own Pokemon
    whose HP box was tapped: its rarity and name, its level sync, its affixes. A foe's are on a panel beside the
    foes' boxes. Pictures only: BattlePanelLook.cpp fills them and places them.
*/
#ifndef BATTLEPANELTEXTLOOK_H
#define BATTLEPANELTEXTLOOK_H

#include <vector>

#include "AffixLines.h"
#include "BattleLook.h"
#include "UiPage.h"

namespace BattleTextLook
{
// Where a box stands: its bottom left corner, its width in the game's pixels, k grid pixels to one of them
struct Where { QPoint foot; int wide, k; UiPlace place; };

// The battle's words; `shown`: so many letters are printed yet. The box is made for all of them, `least` lines at least
// (a question has one). Seen as far as the painter's opacity says. All three give back where they stand
QRect PaintWords(UiPage& page, const RomArt& art, const Where& where, const QString& words, int shown, bool more, int least = 2);
int WordsHigh(const RomArt& art, const Where& where, const QString& words, int least = 2);   // how high that box is

struct Move
{
    struct Reach { QString name; int times4 = -1; QString words; };   // times4 -1: not known; words: "38–46%", "KO", "breaks sub"
    QString name;
    int type = 0;
    QString category, power, accuracy;                                // "physical"; "90"; "–" for none
    int pp = 0, most = 0;
    std::vector<Reach> reach;
    QString words;
};
QRect PaintMove(UiPage& page, const RomArt& art, const Where& where, const Move& move);

struct Details
{
    struct Affix { AffixLines::Shown words; bool prefix = true, asks = false; };   // asks: held, it tells its numbers
    bool ours = false;
    QString name;
    int rarity = 0, level = 0, real = 0;       // real: its level before the sync; 0: it battles at its own
    std::vector<Affix> affixes;                // those that are known
    int least = 0, most = 0;                   // a foe's: so many it can have
    QString help, foot;                        // how the numbers are asked for; who made its pictures
};
struct DetailsPlaces { QRect frame; std::vector<QRect> affixes; };   // an affix that doesn't ask: empty

// Both lay the details out in one column, two or three, in the first way that fits; if none does, in the smaller letters.
// The player's own: the dark box at `box`, growing upwards as far as `top`; its columns may be `widest` wide (the page's pixels)
struct OwnWhere { Where box; int top, widest; };
DetailsPlaces PaintOwnDetails(UiPage& page, const RomArt& art, const OwnWhere& where, const Details& details);
// A foe's: the first of `beside` that it fits in one column, at its right edge; else in more columns at the right of `under`
struct FoeWhere { std::vector<QRect> beside; QRect under; int k; UiPlace place; };
DetailsPlaces PaintFoeDetails(UiPage& page, const RomArt& art, const FoeWhere& where, const Details& details);
QRect FoeDetailsFrame(const RomArt& art, const FoeWhere& where, const Details& details);   // where that will stand
}

#endif
