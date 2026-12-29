/*
    Duotone: the party in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md "The Party";
    the approved pictures: the mock-ups' groupA/party.html.

    The paint alone. MenuParty.cpp keeps the data, the input and the state and says here what to show. What can
    be tapped goes to the page, by the names MenuPartyPage.h lists: "party.window" and in it "party.mon.<slot>",
    each button's own name, "party.close" and "party.back"; on the paper beside the cards "party.paper" and
    "party.affix.<n>"; while the page asks only that: "party.give.<n>", ".back", ".window", or "party.ask.say",
    ".yes", ".no".
*/
#ifndef MENUPARTYLOOK_H
#define MENUPARTYLOOK_H

#include <array>
#include <vector>

#include <QImage>
#include <QString>

#include "MenuBagShapes.h"
#include "MonPaper.h"

struct PartyCard
{
    bool there = false, egg = false;       // not there: an empty place
    QString name, status;                  // status: "PSN" ... "FNT"; empty: none
    int gender = 2, level = 0, hp = 0, maxHp = 0;   // gender: 0, 1, or none
    QImage picture, itemPicture;
    std::array<QImage, 2> types;           // their signs; the second may be none
    QString item;                          // empty: "no item"
    int rarity = -1;                       // -1: not said (a game without affixes)
    enum class Tag { None, Able, NotAble, Learned, Moving } tag = Tag::None;   // in the rarity's place
    bool faded = false;                    // it can't be used now
    QString gain;                          // in its lower part: what an item gives it
    bool rarityBelow = false;              // ... or its rarity, while the tag has that one's place
    void add(PictureKey& key) const;
};

struct PartyView
{
    struct Tier
    {
        bool known = false, partners = false;   // partners: it comes from the partner
        int tier = 0, next = -1;                // next: -1 when there is none
        QString words, count, nextWord;         // "GIFTED PARTY"; "2 / 3 ", "Champion"
    } tier;
    std::array<PartyCard, 6> cards;
    int picked = 0;                        // its card is lit

    // The right side: the picked one's head, or what was taken from the Bag for one of them
    bool head = true;
    QString ability;
    struct Held { QImage picture, type; QString name, second, facts, words; bool move = false; } held;   // move: `second` is what a TM teaches
    struct Button { QString target, words, section; QImage icon; UiState state = UiState::Plain; int col = -1, cols = 1; };   // col: -1 a whole row
    std::vector<Button> buttons;
    bool off = false;                      // a place for one of them is being picked: no button does anything
    MonPaper paper;                        // under the item, or (whole) in all of the right side's place, and wider when it must
    bool whole = false;
    qreal paperAt = 0;                     // how far down a phone's long one is scrolled (LongPaper)
    bool finger = false;                   // affixes that a finger holds stand far enough apart for it

    QString said, help;                    // help: how to see the numbers, where no key does it
    struct Give
    {
        bool open = false;
        QString title, name, words;        // of the picked item
        struct Item { QString target, count; QImage picture; };
        std::vector<Item> items;           // those in view, from the list's row `top` on
        int top = 0, all = 0, picked = -1; // all: the list's rows; picked: in `items`
        qreal pushed = 0;                  // 0..1: how far the first row is scrolled out
    } give;
    BagAsk ask;
};

namespace PartyLook
{
constexpr int GiveColumns = 6, GiveRows = 3, GiveStep = 180;
QRect TierAt(const UiPage& page);
// The list of what to give, of so many rows: its name and words are under it, on a phone beside it
struct GivePlaces
{
    GivePlaces(const UiPage& page, int all);
    QRect panel, list, name, back;         // list: where a finger pulls it
    QRect bar, barFelt;                    // a computer's, when there is more, and where it is taken hold of
    QRect scroll;                          // a phone's: the list and its sign (UiScroll), which is the screen's
};
bool Fits(const UiPage& page, const RomArt& art, const MonPaper& paper, bool finger);   // whether all of it has room on the page, or scrolls
bool PaperFits(const UiPage& page, const RomArt& art, const PartyView& v);   // ... of the view's own, where it is painted
// A phone's paper with more on it than the page has room for, such as eight new affixes: one column that scrolls. view:
// what shows, with the column of its sign (UiScroll, the screen's); all: how long it is; grid pixels. 0: it has room
struct LongPaper { QRect view; int all = 0; };
LongPaper LongPaperOf(const UiPage& page, const RomArt& art, const PartyView& v);

// asking: the header's prompt, how to see the affixes or their numbers
void Paint(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const PartyView& v, const UiPrompts& tips, const UiPrompts& asking);
}

#endif
