/*
    Duotone: where a Pokemon's affixes stand on the PC's Details page (GPL-3.0, same as melonDS): MenuPCAffixes.h.
*/
#include "MenuPCAffixes.h"

#include "AffixRoom.h"
#include "MonShapes.h"
#include "UiWindows.h"

#include <algorithm>

namespace PcLook
{
namespace
{
using UiWhole::At, UiWhole::Dot;

constexpr int NameSpace = 4 * Dot;   // after a name, before a subtitle beside it

// The lines of an affix's words, plain or in numbers: as many for both, so nothing moves as they change
int linesOf(const RomArt& art, const View::Affix& a, int wide, UiType type)
{
    const auto lines = [&](const QString& words) { return int(UiText::Wrap(art, words, wide, type).size()); };
    return lines(a.subtitle) + std::max(lines(a.plain), lines(a.numbers));
}

// `a` in `r`: its name, and its words in `room` under it
AffixLaid layOne(const RomArt& art, View::Affix a, const QRect& r, UiType name, const QRect& room, UiType type, const AffixRoom& as)
{
    const int high = UiText::High(type), nameHigh = UiText::High(name);
    AffixLaid laid{r, {QRect(r.x(), r.y(), r.width(), nameHigh), a.name, name}, {}};
    if (as.beside && !a.subtitle.isEmpty())
    {
        const int after = UiText::Width(art, a.name, name) + NameSpace;
        const int longest = std::max(after, UiText::Width(art, a.otherName, name) + NameSpace);
        if (longest + UiText::Width(art, a.subtitle, type) <= r.width())
            laid.lines.push_back({QRect(r.x() + after, r.y() + nameHigh - high, r.width() - after, high), a.subtitle, type, true});
        a.subtitle.clear();
    }
    if (as.unbroken)
        for (QString* words : {&a.text, &a.plain, &a.numbers}) words->replace('\n', ' ');
    laid.fits = linesOf(art, a, room.width(), type) * high <= room.height();

    const QStringList subtitle = UiText::Wrap(art, a.subtitle, room.width(), type);
    QStringList lines = subtitle + UiText::Wrap(art, a.text, room.width(), type);
    if (const int most = std::max(1, room.height() / high); lines.size() > most)
    {
        lines = lines.mid(0, most);
        lines.last() += "...";
    }
    for (int i = 0; i < int(lines.size()); i++)
        laid.lines.push_back({QRect(room.x(), room.y() + i * high, room.width(), high), lines[i], type, i < int(subtitle.size())});
    return laid;
}
}

bool AffixesClose(const View& v, bool low) { return low || v.affixes.size() > 2; }

std::vector<AffixLaid> LayAffixes(const RomArt& art, const View& v, bool low)
{
    std::vector<AffixLaid> all;
    const auto lay = [&](const View::Affix& a, const QRect& r, UiType name, const QRect& room, UiType type) {
        const auto as = [&](const AffixRoom& step) { return layOne(art, a, r, name, room, step.closer ? MonShapes::FineOn(low) : type, step); };
        AffixLaid laid = as({});
        all.push_back(AffixRoom::CanGive(a.subtitle, a.plain + a.numbers) ? AffixRoom::GiveWay(laid, as) : laid);
    };
    const int count = int(v.affixes.size());
    if (!AffixesClose(v, low))
    {
        // (longer than the one line the picture has for it: the same places for both)
        const bool longer = std::any_of(v.affixes.begin(), v.affixes.end(), [&](const View::Affix& a) { return linesOf(art, a, 220 * Dot, UiType::Body) > 1; });
        const int high = longer ? 34 : 28;
        for (int i = 0; i < count; i++)
        {
            const QRect r = At(130, 150 + high * i, i ? 230 : 316, high), room = r.adjusted(10 * Dot, 14 * Dot, 0, 0);
            lay(v.affixes[i], r, UiType::Large, room, linesOf(art, v.affixes[i], room.width(), UiType::Body) == 1 ? UiType::Body : UiType::Note);
        }
        return all;
    }
    const int top = low ? 88 : 120, rows = std::max(1, (count + 1) / 2), high = ((low ? 184 : 218) - top) / rows;
    const UiType name = count > 4 ? UiType::Note : UiType::Body;
    for (int i = 0; i < count; i++)
    {
        const QRect r = At(130 + 162 * (i / rows), top + high * (i % rows), 154, low ? high - 1 : high), room = r.adjusted(3 * Dot, UiText::High(name), 0, 0);
        // (a phone's few have the room for larger letters)
        const bool large = low && count <= 4 && linesOf(art, v.affixes[i], room.width(), UiType::Body) * UiText::High(UiType::Body) <= room.height();
        lay(v.affixes[i], r, name, room, large ? UiType::Body : UiType::Note);
    }
    return all;
}
}
