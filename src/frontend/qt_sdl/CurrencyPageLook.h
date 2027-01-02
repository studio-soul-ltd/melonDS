/*
    Duotone: the currency screen's paint (GPL-3.0, same as melonDS), in the Summary's look. CurrencyPage
    keeps the data, the input and the rules and says here what to show. What can be tapped goes to the
    page: "party.cur." and CurrencyPage's keys ("job:3", "prev", "next", "yes", "no"), "party.close",
    "party.back".
*/
#ifndef CURRENCYPAGELOOK_H
#define CURRENCYPAGELOOK_H

#include <array>

#include <QImage>
#include <QString>

#include "MonShapes.h"
#include "UiPrompts.h"

struct CurrencyPageView
{
    static constexpr int Jobs = 12, Side = 4;   // Side: prefixes, and suffixes
    bool read = false;                          // opened just now: nothing yet
    MonFigure figure;
    QString name;
    int gender = 2, level = 0, rarity = -1;     // rarity: -1: a game without affixes
    struct Slot { QImage icon; int count = 0; bool able = false; };
    std::array<Slot, Jobs> held;                // by job - 1 (not "slots": Qt's word)
    int job = 1;
    QString item;                               // the picked slot's name
    struct Affix { bool filled = false, changed = false; QString name, grade, subtitle, text; };
    std::array<Affix, Side> prefixes, suffixes;
    int count = 0;
    bool asking = false, yes = false;
    QString said;
};

namespace CurrencyPageLook
{
constexpr const char* Target = "party.cur.";
// A job's slot (DUO_CURRENCY_*: 1 to 12)
constexpr QRect SlotAt(int job)
{
    constexpr int X[CurrencyPageView::Jobs] = {82, 176, 270, 364, 518, 82, 176, 270, 364, 82, 324, 418};
    constexpr int Y[CurrencyPageView::Jobs] = {662, 662, 662, 662, 512, 512, 512, 512, 512, 812, 812, 812};
    return job >= 1 && job <= CurrencyPageView::Jobs ? QRect(X[job - 1], Y[job - 1], 84, 84) : QRect();
}
void Paint(UiPage& page, const RomArt& art, bool rosa, const CurrencyPageView& v, const UiPrompts& tips);
}

#endif
