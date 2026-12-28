/*
    Duotone: what the outfit props are called (PropNames.h).
*/
#include "PropNames.h"

#include "GameData.h"
#include "IRONSAVE_reader.h"
#include "NDS.h"
#include "NDSCart.h"
#include "OutfitDraw.h"

using namespace melonDS;

namespace
{
// A file of the game's system texts, and the line of its prop 0 (Duotone's tools/data/musical.py)
const char* const SystemTexts = "a/0/0/2";
const int NamesFile = 93, FirstName = 3;
}

std::vector<QString> PropNames::All(NDS* nds, const OutfitDraw& outfits)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    u32 len = 0;
    const u8* texts = cart ? PokeSprite::RomFile(cart->GetROM(), cart->GetROMLength(), SystemTexts, len) : nullptr;
    const std::vector<QString> lines = texts ? GameData::TextLines(texts, len, NamesFile, ' ') : std::vector<QString>();
    std::vector<QString> out(size_t(outfits.props()));
    for (size_t id = 0; id < out.size(); id++)
        if (const size_t line = size_t(FirstName + outfits.gameNumber(int(id))); line < lines.size()) out[id] = lines[line];
    return out;
}

QString PropNames::OfFind(NDS* nds, int item)
{
    if (item < int(IronMailbox::Save::PropItem)) return GameData::ItemName(item);
    if (!nds) return QString();
    auto* cart = nds->NDSCartSlot.GetCart();
    OutfitDraw outfits;
    outfits.setRom(cart ? cart->GetROM() : nullptr, cart ? cart->GetROMLength() : 0);
    const std::vector<QString> all = All(nds, outfits);
    const size_t prop = size_t(item) - IronMailbox::Save::PropItem;
    return prop < all.size() ? all[prop] : QString();
}
