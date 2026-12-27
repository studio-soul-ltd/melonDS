/*
    Duotone: the pictures of the Pocket Dimension's Materials in the Bag (GPL-3.0, same as melonDS): the 15
    Materials and the crate they are in. The game has none; these are ours, as rows of pixels in the .cpp.
    Placeholders (Duotone docs/legal/generated_art.md).
*/
#ifndef MENUBAGART_H
#define MENUBAGART_H

#include <QImage>

namespace BagArt
{
constexpr int Materials = 15;
// `id`: the store's number of the material (Duotone src/pocket/catalog.json); empty: one we have no picture of
QImage Material(int id);

enum class Crate { Shut, Open, Empty };   // Empty: open, with nothing in it
QImage MaterialCrate(Crate crate, bool rosa);
}

#endif
