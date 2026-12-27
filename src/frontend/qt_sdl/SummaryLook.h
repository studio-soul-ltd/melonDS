/*
    Duotone: a Pokemon's summary in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md "The
    Summary"; the approved pictures: the mock-ups' groupA/summary.html.

    The paint alone. AffixScreens keeps the data, the input and the state, and SummaryView.cpp says here what to
    show. What can be tapped goes to the page: "summary.tab.info", ".moves", ".affixes"; "summary.card" (the left
    column: a swipe) and in it "summary.figure" and "summary.party.<n>"; where the summary has buttons of its own
    "summary.up", ".down", ".back"; on their tabs "summary.mark.<n>", "summary.evs" (CHANGE), "summary.move.<n>", "summary.words",
    "summary.change" and "summary.affix.<n>".
*/
#ifndef SUMMARYLOOK_H
#define SUMMARYLOOK_H

#include <array>
#include <vector>

#include <QImage>
#include <QString>

#include "MonShapes.h"
#include "PageScroll.h"
#include "UiPrompts.h"
#include "UiScroll.h"

struct SummaryView
{
    enum class Tab { Info, Moves, Affixes } tab = Tab::Info;

    // The left column
    MonFigure figure;
    MonPlate plate;
    QString ability, abilityWords, item, itemWords;   // item empty: it holds none
    QImage itemPicture;
    struct Place { bool there = false, egg = false; QImage picture; };
    std::array<Place, 6> party;
    int shown = 0, count = 0;              // the party's place on show, of so many
    QString place;                         // instead of the party: where a Pokemon in the PC is
    QString credit;                        // who made its picture

    QString foot;                          // at the page's foot: what was just done, or how to see the numbers
    bool done = false;                     // ... the first of the two
    bool buttons = false;                  // the summary has buttons for up, down and back
    int held = -1;                         // the one just pressed
    bool phone = false;                    // a phone's page, all of it far enough apart for a finger: Paint and PaintPhone say it themselves

    // Info
    struct Fact { QString label, value = {}; UiInk ink = UiInks::Soft; QString more = {}; std::array<QImage, 2> signs = {}; };
    std::vector<Fact> facts, exp;          // ten, and two over the bar
    QString cap, until;                    // empty: no level cap
    int expNow = 0, expMost = 1;
    bool full = false;                     // the level cap holds it
    struct Stat { QString name, value, why; int nature = 0, evs = 0; };   // why: the affix that raises it ("▲ +9 from the Swift")
    std::array<Stat, 6> stats;             // HP first
    int hp = 0, maxHp = 1;
    QString evs, ivs;
    enum class Evs { None, Shut, Open, Pressed } evsChange = Evs::None;   // CHANGE beside them, to the Stats page. Shut: grey, a tap says why. Pressed: lit until the page shows
    int markings = 0, mark = -1;           // the bits that are on; the one picked
    int ribbons = 0;

    // Moves
    struct Move { bool there = false, lifted = false; QString name, pp; QImage sign; };
    std::array<Move, 4> moves;
    int move = -1;                         // the one whose facts are told
    struct { QString name, power, accuracy, priority, target, words; QImage category; } facing;
    struct Learn { QString name, when; QImage sign; };
    std::vector<Learn> learns;             // the first ones
    int learnsMore = 0;                    // how many there are besides
    QString said;                          // the white box; on Info a phone's alone, while there is something to say
    bool change = false;                   // the button to the Moves page beside it

    // Affixes, prefixes first
    struct Affix
    {
        bool prefix = true;
        QString name, often, text, split;
        QString plain, numbers, numbersSplit;   // the words it has either way: their room is kept
    };
    std::vector<Affix> affixes;
};

namespace SummaryLook
{
constexpr int Learns = 7;                  // rows that fit under "can learn"

void Paint(UiPage& page, const RomArt& art, bool rosa, SummaryView v, const UiPrompts& tips);

// On a phone all is larger, and what stands under the head scrolls as one (Playwright, 2026-12-27; the approved picture:
// groupA/phone-summary-choice.png, B). The party is in the head, or for a Pokemon in the PC where it is, with
// "summary.up" and ".down". Gives back what scrolls, in window units. nowMs: the overlay clock's
QRectF PaintPhone(QPainter& p, UiPage& page, const RomArt& art, bool rosa, SummaryView v, PageScroll& scroll, UiScroll& more, qint64 nowMs, bool keep);
// How far down it goes to have a move at its top
int MoveTop(int move);
}

#endif
