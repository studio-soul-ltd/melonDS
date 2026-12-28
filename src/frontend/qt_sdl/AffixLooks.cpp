/*
    Duotone: what each legendary's affix looks like in battle (GPL-3.0, same as melonDS). AffixLooks.h.
*/
#include "AffixLooks.h"

namespace
{
const AffixLook::Counts SlowerFoes = {"The foe slows down!", "A foe slows down!", "Both foes slow down!", "Two foes slow down!", "All foes slow down!"};
const char PartnerHealed[] = "Its partner is healed!", PartnersHealed[] = "Its partners are healed!";
const AffixLook::Counts HealedPartners = {PartnerHealed, PartnerHealed, PartnersHealed, PartnersHealed, PartnersHealed};
const char PartnerBetter[] = "Its partner feels better!", PartnersBetter[] = "Its partners feel better!";
const AffixLook::Counts BetterPartners = {PartnerBetter, PartnerBetter, PartnersBetter, PartnersBetter, PartnersBetter};

const AffixLook Looks[] = {
    {1, 483, 0x1d3f8f, 0x4f8dff, 0xc9f0ff, 13, 18, nullptr, &SlowerFoes},
    {2, 484, 0xa02a7d, 0xff6fc0, 0xffe0f4, 13, 7, "Full power on every target!"},
    {3, 487, 0x17101f, 0x4a2a66, 0xff4a55, 48, 13, "It strikes through defenses!"},
    {4, 643, 0xff5a1f, 0xffb14a, 0xfff6df, 21, 13, "The target is burned!"},
    {5, 644, 0x1668d8, 0x3fd0ff, 0xeaffff, 28, 20, "The target is paralyzed!"},
    {6, 646, 0x3c86b8, 0x9fe0f5, 0xf3feff, 11, 53, "The target's Speed fell!"},
    {7, 488, 0xa86ad8, 0xf3b6f0, 0xfff3a8, 15, 23, "It heals in the moonlight!"},
    {8, 638, 0x255f9c, 0x5cb0ec, 0xf2f8ff, 10, 21, "The hit was softened!"},
    {9, 639, 0x6b4a2c, 0xc98f4e, 0xffe2a6, 22, 19, "Its Attack rose for its partner!"},
    {10, 640, 0x1f8a4a, 0x6fe07a, 0xf4ffd0, 22, 14, "It feels better!"},
    {11, 641, 0x5fae86, 0xc9f4dd, 0xffffff, 30, 21, "Its Speed rose!"},
    {12, 642, 0x6a3fd0, 0xffe14a, 0xfffbe0, 45, 17, "It strikes first!"},
    {13, 645, 0x5a3018, 0xa5653a, 0xe0a868, 39, 18, "It stands firm!"},
    {14, 385, 0xd99a12, 0xffe46a, 0xffffff, 28, 23, "It held on with 1 HP!"},
    {15, 250, 0xff5b4a, 0xffd24a, 0xfff6d8, 27, 56, nullptr, &HealedPartners},
    {16, 648, 0x1fa38a, 0x7df0c8, 0xffb25c, 19, 20, "Its song rings louder!"},
    {17, 494, 0xe8341c, 0xff8a2a, 0xffe97a, 29, 26, "A critical hit!"},
    {18, 491, 0x0c0b1c, 0x2b3a72, 0x7fe6ff, 42, 34, "The target grows drowsy!"},
    {37, 486, 0x8a7a3a, 0xffe27a, 0xffffff, 49, 18, "Slow, and stronger for it!"},
    {38, 380, 0xd8425a, 0xffb9c4, 0xffffff, 14, 19, "The attack slid off its veil!"},
    {39, 490, 0x1f78c8, 0x62d2f5, 0xeafcff, 16, 28, "Its lowered stats washed away!"},
    {40, 244, 0x2a1a1c, 0xc2281a, 0xffb03a, 47, 15, "Its pain fuels its fire!"},
    {41, 243, 0xc98a00, 0xffe03a, 0xffffff, 20, 16, "A knockout! Its Speed rose!"},
    {42, 245, 0x6a4fd0, 0x5fe0e8, 0xf1fbff, 15, 30, nullptr, &BetterPartners},
};
}

const char* AffixLook::says(int changed, int there) const
{
    if (!counts) return does;
    if (changed <= 0) return "";        // (it tried: an ability kept every one of them as it was)
    if (changed == 1) return there <= 1 ? counts->one : counts->oneOf;
    if (changed == 2) return there <= 2 ? counts->both : counts->two;
    return counts->all;
}

const AffixLook* AffixLook::Of(int affix)
{
    for (const AffixLook& look : Looks) if (look.affix == affix) return &look;
    return nullptr;
}
