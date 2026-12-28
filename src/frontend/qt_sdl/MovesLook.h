/*
    Duotone: Party > Moves in the new look (GPL-3.0, same as melonDS). Duotone docs/MOVES_SCREEN.md "The page in the
    new look"; the approved pictures: the mock-ups' groupB/ask28-movespage.html.

    The paint alone. MovesPage keeps the data, the input and the rules; MovesPageLook.h says what to show. What can be
    tapped goes to the page: SlotTarget and RowTarget (their number behind it), Learn, No (its "Back") and Back.
*/
#ifndef MOVESLOOK_H
#define MOVESLOOK_H

#include <array>
#include <optional>
#include <vector>

#include <QImage>
#include <QString>

#include "MonShapes.h"
#include "UiPrompts.h"
#include "UiScroll.h"

namespace MovesLook
{
constexpr const char *SlotTarget = "moves.slot.", *RowTarget = "moves.row.", *Learn = "moves.learn", *No = "moves.no", *Back = "moves.back";

struct Move
{
    QString name;
    QImage type, kind;                     // their signs
    QString power, accuracy, priority, target, words;
    int pp = 0, maxPp = 0;
};

// Where a row's move comes from: its own level-up moves, an earlier evolution's, Mew, or what was asked for
enum class From { Level, Earlier, Mew, Asked };
struct Row
{
    Move move;
    From from = From::Level;
    QString when;                          // "Lv. 9", "Tepig Lv. 15"
    bool known = false;
};

// Learn and Back, once a move is about to be learned: which of them is lit, the one A means
enum class Answers { None, Learn, Back };

struct View
{
    bool phone = false;
    QString home;                          // "Party"
    MonFigure figure;                      // a computer's
    QImage icon;                           // a phone's
    MonPlate plate;
    QString credit;                        // who made the picture

    std::array<std::optional<Move>, 4> known;   // none: an empty place
    int slot = 0;                          // where the list's move goes

    std::vector<Row> rows;                 // those in view, from `first` on
    int first = 0, all = 0;
    int picked = -1;                       // the row the cursor is on, of all; -1: it is on the places
    std::optional<Move> offered;           // ... and its move, in view or not

    QString said;
    bool refused = false;                  // `said` is about something that went wrong
    Answers answers = Answers::None;
};

// Where the list stands, how many whole rows it shows, and a computer's bar beside a longer one (the Bag's; a phone has
// UiScroll's sign)
struct List { QRect at; int rowHigh = 0, rows = 0; QRect bar; };
List ListOf(const UiPage& page);

// more, nowMs, keep: a phone's sign that the list goes on
void Paint(UiPage& page, bool rosa, const View& v, const UiPrompts& tips, UiScroll& more, qint64 nowMs, bool keep);
}

#endif
