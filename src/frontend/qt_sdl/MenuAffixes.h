/*
    Duotone: a Pokemon's affixes drawn in the menus' look (GPL-3.0, same as melonDS): the party's
    affix card, the PC's Details, the line that says how to see the numbers. What each affix says is
    AffixLines.h's. Duotone's docs/MENUS.md "The affixes' grades and numbers".
*/
#ifndef MENUAFFIXES_H
#define MENUAFFIXES_H

#include <functional>
#include <vector>

#include "AffixLines.h"
#include "MenuScreens.h"

namespace MenuAffixes
{
// Every affix in `r`, its name over its words: one column or two, as big as they all fit. Room is kept
// for the longer of plain and in numbers, so nothing moves as they change. numbers(i): does the player
// ask for affix i's. Prefixes' names are blue, suffixes' pink. Returns where each one is
std::vector<QRectF> Paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& r, const std::vector<AffixLines::Line>& lines,
                          const std::function<bool(int)>& numbers);

// Whether they all fit in `r` at some size (a screen with room to grow asks first)
bool FitsIn(QPainter& p, const MenuStyle::Canvas& c, const QRectF& r, const std::vector<AffixLines::Line>& lines);

// "Hold Shift: numbers", in r's middle height, from its left or against its right edge
void Help(QPainter& p, const MenuStyle::Canvas& c, const QRectF& r, const MenuStyle::Theme& t, bool right, const AffixLines::Key& key, const QString& what,
          const QString& shows = "numbers");
}

#endif
