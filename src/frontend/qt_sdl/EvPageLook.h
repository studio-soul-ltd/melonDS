/*
    Duotone: a party Pokemon's Stats page in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md
    "The Stats page"; the approved pictures: the mock-ups' groupA/stats.html.

    The paint alone. EvPage keeps the data, the input and the rules, and says here what to show (EvPage::view). What
    can be tapped goes to the page: "party.ev." and EvPage's own keys ("none:1", "less:1", "more:1", "most:1",
    "row:1"; the number is the stat's), "party.close", "party.back".
*/
#ifndef EVPAGELOOK_H
#define EVPAGELOOK_H

#include <array>
#include <vector>

#include <QString>

#include "MonShapes.h"
#include "PageScroll.h"
#include "UiPrompts.h"
#include "UiScroll.h"

struct EvPageView
{
    MonFigure figure;
    MonPlate plate;
    int hp = 0, maxHp = 1, evs = 0, evsMost = 510, may = 252, most = 252;   // may: the most in one stat for now; most: ever
    bool phone = false;                    // its page (PaintPhone): the buttons stand far enough apart for a finger

    // The six stats, HP first. Nothing yet: the Pokemon hasn't been read
    struct Row
    {
        QString name;
        int stat = 0, nature = 0;          // the game's number for it; 1, -1: what the nature raises, lowers
        int value = 0;
        QString why;                       // the affix that changes it ("▲ +9 from the Swift")
        int evs = 0, once = 0;
        std::array<bool, 4> can = {};      // none, less, more, most
    };
    std::vector<Row> rows;
    int picked = 0;

    // What each affix does for it now, prefixes first
    struct Affix
    {
        bool prefix = true;
        QString name, text;
        QString now, most;                 // the number its EVs move; empty: they move none
        QString split;                     // "15% + 2.5% from Speed EVs"
        bool lit = false;                  // the picked stat feeds it
        QString subtitle;                  // the line under its name; often empty
    };
    std::vector<Affix> affixes;

    QString said;
};

namespace EvPageLook
{
constexpr const char* Target = "party.ev.";
void Paint(UiPage& page, const RomArt& art, bool rosa, const EvPageView& v, const UiPrompts& tips);
// On a phone: larger, its head and its white box stay, the rest scrolls as one (MonPhone.h). Gives back what scrolls, in
// window units
QRectF PaintPhone(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const EvPageView& v, PageScroll& scroll, UiScroll& more, qint64 nowMs, bool keep);
}

#endif
