/*
    Duotone: the Bag and the party over a battle, in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: 03.

    One card at the screen's right: the Bag's four pockets, a pocket's items, the party. Pictures only:
    BattlePanelLookPanels.cpp fills them, BattlePanelSide.cpp says what a tap means; both take the parts' places from Places.
*/
#ifndef BATTLEPANELSIDELOOK_H
#define BATTLEPANELSIDELOOK_H

#include <optional>
#include <vector>

#include <QImage>
#include <QString>

#include "BattleLook.h"
#include "UiPage.h"

namespace SideColours
{
constexpr UiInk Words{0xFF383838, 0xFFC0C0C0};   // on the paper
}

namespace BattleSideLook
{
using SideColours::Words;

// Where the card's parts are, in the design's pixels, from its top left corner on
struct Places
{
    static constexpr int Wide = 789, High = 999, Page = 12;   // Page: items on one
    explicit Places(QPoint corner);

    QRect card;
    QRect cats[4], catClose;
    QRect items[Page], desc, use, prev, close, next;
    QRect mons[6], box, switchIn, summary, back, monClose;
};

struct Card
{
    UiPage& page;
    const RomArt& art;
    bool rosa;
    Places at;
    UiPlace place;
    double shift = 0;              // it slides in: still so many grid pixels to the right
    std::optional<QRect> cursor;   // the part the controller is on; none (touch): the brackets are round what is picked
};

struct Pocket { QString name; QImage icon; int kinds; };
void PaintPockets(const Card& card, const std::vector<Pocket>& pockets);

struct Item { QImage icon; int count; };
struct Items
{
    QString pocket;
    int page = 0, pages = 1;
    std::vector<Item> shown;       // this page's
    int picked = -1;               // of them
    QString name, about;           // the picked one's, on whichever page it is; no name: `about` alone
    int count = 0;
    bool usable = false;
};
void PaintItems(const Card& card, const Items& items);

struct Member
{
    bool there = false, egg = false, out = false;
    QString name;
    QImage icon;                   // 32 x 32
    int gender = 2, rarity = -1;   // 0 male, 1 female; rarity -1: not known
    int level = 0, hp = 0, most = 0, status = 0;
};
struct Party
{
    Member members[6];
    int picked = -1;               // it asks whether to send this one in; none: which one
    bool can = false;              // the picked one can go
    bool forItem = false;          // it asks which one an item is for: a fainted one may be it
    UiLine line, shorter;          // what the box says (black on white), and when that is too long for it
};
void PaintParty(const Card& card, const Party& party);
}

#endif
