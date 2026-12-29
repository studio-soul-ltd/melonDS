/*
    Duotone: how an affix's words give way where they have too little room (GPL-3.0, same as melonDS).

    A subtitle and line breaks take lines that the text would have had. Where those are missing, the words come
    closer together, then the subtitle goes up beside the name (one too long for that goes), then the breaks go:
    no word of what an affix does is lost for them. The party's paper, the PC's Details, the affix cards
    (MenuAffixes.h) and what a currency item changed (CurrencyPick.h) all give way in this order; how close "closer"
    is, is each one's own. An affix with neither is never touched.
*/
#ifndef AFFIXROOM_H
#define AFFIXROOM_H

#include <utility>

#include <QString>

struct AffixRoom
{
    bool closer = false, beside = false, unbroken = false;

    static bool CanGive(const QString& subtitle, const QString& text) { return !subtitle.isEmpty() || text.contains('\n'); }
    // `laid` as written, or what `lay` makes of the first step that `fits`; the last one when none does
    template <class Laid, class Lay>
    static Laid GiveWay(Laid laid, const Lay& lay)
    {
        constexpr AffixRoom Steps[] = {{true}, {true, true}, {true, true, true}};
        for (const AffixRoom& step : Steps)
        {
            if (laid.fits) break;
            laid = lay(step);
        }
        return laid;
    }
};

#endif
