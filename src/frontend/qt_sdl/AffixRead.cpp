/*
    Duotone: a Pokemon's affixes as lines to draw (GPL-3.0, same as melonDS): AffixRead.h.
*/
#include "AffixRead.h"

#include <cstring>

#include "AffixScreens.h"

namespace AffixRead
{
namespace
{
std::optional<AffixLines::Words> Tables(int id)
{
    const auto a = AffixScreens::affixOf(id);
    if (!a) return std::nullopt;
    return AffixLines::Words{a->prefix, a->weight, a->name, a->text, a->subtitle};
}
}

std::vector<AffixLines::Line> Of(const DuoMon& mon)
{
    if (!mon.prefix_count && !mon.suffix_count) return {};
    char* json = duo_mon_affix_strengths(&mon, 1);
    const QByteArray strengths(json);
    duo_string_free(json);
    return AffixLines::Read(strengths, Tables, AffixScreens::WithType("%type%", mon.veteran_type));
}

const std::vector<AffixLines::Line>& Kept::of(const DuoMon& mon)
{
    if (!any || std::memcmp(&last, &mon, sizeof(mon)))
    {
        std::memcpy(&last, &mon, sizeof(mon));
        any = true;
        lines = Of(mon);
    }
    return lines;
}
}
