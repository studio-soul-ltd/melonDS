/*
    Duotone: Bianca's rare Pokemon cards in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_CARDS.md; the approved pictures: the mock-ups' groupB/ask12-rare (the first page, Trained,
    Champion; Gifted, Legendary and the last page follow them).

    The paint alone: MenuTierDeck.cpp has the words and the input.
*/
#ifndef TIERDECKLOOK_H
#define TIERDECKLOOK_H

#include <array>

#include <QImage>
#include <QString>

#include "UiPage.h"

namespace TierDeckLook
{
constexpr int Tiers = 4;

struct Card                     // a tier's; there are always four, the commonest first
{
    QString name, share, count;
    QImage sprite;              // null: "?"
    QRect from;                 // of the sprite: what every frame of it needs
    int frame = 0;
};
struct Affix { QString name, text, subtitle; };   // subtitle: the line under its name, often empty
struct View
{
    enum class Page { All, Tier, WhereToRead } page = Page::All;
    int step = 0, steps = 1;    // of all the pages
    QString title, subtitle;
    std::array<Card, Tiers> cards;
    int tier = 0;               // Page::Tier: the one in front, and what is said of it
    QString mon, note;
    Affix before, after;        // before its name, after it
    QString inBattle, inSummary;   // Page::WhereToRead
    int tick = 0;               // the finger's tap there, TapTicks long
};
constexpr int TapTicks = 6;

constexpr const char *Next = "deck.next", *Back = "deck.back", *Skip = "deck.skip";
QString CardTarget(int tier);

void Paint(UiPage& page, const RomArt& art, const QRectF& window, const View& v, bool rosa);
// Whether the front tier's sheet has room for every word of its affixes and its note
bool Fits(const RomArt& art, const View& v);
}

#endif
