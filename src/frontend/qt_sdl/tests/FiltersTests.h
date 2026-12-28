/*
    Duotone: what the tests of the pages with filters share (the Bag's, the Shop's; GPL-3.0, same as melonDS):
    stand-ins for the game's names and items' pictures, and the filters as a player would have set them.
    After BagShapesTests.h.
*/
#ifndef FILTERSTESTS_H
#define FILTERSTESTS_H

#include <algorithm>

#include "MenuFilters.h"

QImage GameData::ItemIcon(int id) { return item(id); }
QString GameData::Text(int kind, int id)
{
    static const char* const types[] = {"Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel", "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy"};
    return kind == DUO_TEXT_TYPE && id >= 0 && id < 18 ? QString(types[id]) : QString();
}

namespace
{
MenuPad button(const char* what)
{
    MenuPad p;
    const QString b = what;
    p.a = b == "a"; p.b = b == "b"; p.x = b == "x"; p.y = b == "y"; p.l = b == "l"; p.r = b == "r"; p.start = b == "start"; p.select = b == "select";
    p.dx = b == "right" ? 1 : b == "left" ? -1 : 0;
    p.dy = b == "down" ? 1 : b == "up" ? -1 : 0;
    return p;
}

// A list's filters with these buttons pressed on them, one after the other
MenuFilters pressed(const std::vector<ItemFilter>& offered, const std::vector<const char*>& buttons)
{
    MenuFilters f;
    f.offer(offered);
    for (const char* b : buttons) f.pad(button(b));
    return f;
}

// What has to be there to tap: the toggles, and the types while they are asked for
QStringList targetsOf(const FilterView& v)
{
    QStringList names;
    for (const FilterToggle& t : v.row) names << t.target;
    for (const FilterToggle& t : v.types) names << t.target;
    return names;
}
}

#endif
