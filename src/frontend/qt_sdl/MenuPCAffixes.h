/*
    Duotone: where a Pokemon's affixes stand on the PC's Details page (GPL-3.0, same as melonDS): MenuPCLook.h.
    Only the places and the lines; MenuPCLook.cpp draws them.
*/
#ifndef MENUPCAFFIXES_H
#define MENUPCAFFIXES_H

#include <vector>

#include <QRect>
#include <QString>

#include "MenuPCLook.h"
#include "UiText.h"

namespace PcLook
{
// One of them, in the page's grid pixels
struct AffixLaid
{
    struct Line { QRect at; QString words; UiType type; bool quiet = false; };   // quiet: the subtitle
    QRect at;                 // what a finger can hold
    Line name;
    std::vector<Line> lines;
    bool fits = true;         // false: the last line is cut short with "..."
};

// One or two affixes stand as in the approved picture. More: smaller, in two columns, and what is over them closer
// together, with BACK beside their heading. low (a phone): always so
bool AffixesClose(const View& v, bool low);
std::vector<AffixLaid> LayAffixes(const RomArt& art, const View& v, bool low);
}

#endif
