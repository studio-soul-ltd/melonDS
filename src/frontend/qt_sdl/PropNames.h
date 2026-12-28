/*
    Duotone: what the outfit props are called, by the game's own text (GPL-3.0, same as melonDS; Duotone's
    docs/DRESS_UP.md). For the dressing room's list, and for what says a prop was found. Emulator thread.
*/
#ifndef PROPNAMES_H
#define PROPNAMES_H

#include <QString>
#include <vector>

namespace melonDS { class NDS; }
class OutfitDraw;

namespace PropNames
{
// Each prop's, by its id.
std::vector<QString> All(melonDS::NDS* nds, const OutfitDraw& outfits);
// A find's: `item` is a Bag item, or an outfit prop (IRONSAVE PropItem + its id). Empty = unknown (a prop without `nds` too).
QString OfFind(melonDS::NDS* nds, int item);
}

#endif
