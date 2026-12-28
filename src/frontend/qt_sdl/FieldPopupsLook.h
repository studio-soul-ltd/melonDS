/*
    Duotone: what pops up over the map in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupA/popups-*.

    The game's answers (YES over NO, a list), Bianca's question about her lesson, the window that says what
    was found, and a note of ours along the top. The paint alone: FieldPopups.cpp keeps what is up and for
    how long, TextUI.cpp the game's menu and its taps. SpeechLook.h draws the talk they stand beside.
*/
#ifndef FIELDPOPUPSLOOK_H
#define FIELDPOPUPSLOOK_H

#include <vector>

#include <QImage>
#include <QStringList>

#include "SpeechLook.h"
#include "UiPage.h"
#include "UiPrompts.h"

namespace FieldPopupsLook
{
// What the talk leaves free
struct Clear
{
    int over = 0, under = 0;            // rows it takes from the window's top, from its foot
    QRect tail;                         // the design's rows of the edge it belongs to; empty: none
    void add(const SpeechLook::Placed& box);
    bool top() const { return over > 0; }
    bool foot() const { return under > 0; }
};

// The game's menu: `rows` of `words` are its window, from `first` on
struct Answers
{
    QStringList words;
    int first = 0, rows = 0, cursor = 0;
    bool yesNo = false;
};
// They stand at the right, one over the other: over a talk at the foot, else under one at the top; on a phone too.
// Where each of the game's rows is, window units, from `first` on; empty: it has no room (the bands count it)
std::vector<QRectF> Paint(UiPage& page, const RomArt& art, const Answers& v, const Clear& clear, const UiPrompts& prompts);

// Bianca's: watch her catch one, or not; over the map dimmed behind the talk (Dim first, the talk, then the cards)
struct Lesson { QImage bianca, ball; int cursor = 0; bool rosa = false; };
void Dim(UiPage& page);
std::vector<QRectF> Paint(UiPage& page, const RomArt& art, const Lesson& v, const Clear& clear, const UiPrompts& prompts);

// What was found or given
struct Item
{
    std::vector<UiLine> words;          // the game's own words
    QString pocket;                     // where it goes ("ITEMS"); empty: not known
    int held = 0;                       // how many are in the Bag now; 0: isn't said (a key item)
    QImage icon;
    bool waiting = false;               // for A
};
QRectF Paint(UiPage& page, const RomArt& art, const Item& v, const Clear& clear);

struct Note { QString title, line; };   // title empty: the line alone
// Returns where it is, window units; high: its height, the design's rows
QRectF Paint(UiPage& page, const RomArt& art, const Note& v, const Clear& clear, int& high);
}

#endif
