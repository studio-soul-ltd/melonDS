/*
    Duotone: the report page in the new look (GPL-3.0, same as melonDS): "Send a bug report" and "Something went
    wrong". Duotone docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/bug-*.

    The paint alone. ReportPage.cpp keeps the state, the input and the sending and says here what to show; what can be
    tapped goes to the page: "report.<a button's word>" ("report.send"), "report.cross", "report.arrow" (both do what the
    last button does).

    What the player types is drawn here too, in the game's letters: FieldText breaks it into lines and says where each
    letter stands, for the paint and for the box that takes the keys (ReportBox.h).
*/
#ifndef REPORTPAGELOOK_H
#define REPORTPAGELOOK_H

#include <vector>

#include <QString>
#include <QStringList>

#include "UiCentred.h"
#include "UiPrompts.h"

namespace ReportLook
{
// The words in the field, as lines no wider than it; a place is a number of UTF-16 units from the start, as Qt counts
class FieldText
{
public:
    FieldText() = default;
    FieldText(const RomArt& art, const QString& words);
    struct Line { int from = 0; QString words; };
    const std::vector<Line>& lines() const { return all; }
    int lineOf(int place) const;                  // (where one line ends and the next begins: the next)
    int left(int line, int place) const;          // of a place on `line`, from its left edge, grid pixels
    int placeAt(int line, int left) const;        // the nearest to it that is on the line
    int endOf(int line) const;                    // where its words end

private:
    struct Stop { int place, left; };             // between two letters
    std::vector<Line> all{Line()};
    std::vector<std::vector<Stop>> stops{{{0, 0}}};
};

struct View
{
    enum class Kind { Asking, Sending, Told } kind = Kind::Asking;
    QString title, what;                          // the bar's; under it what happened, in a line
    // Asking
    QString question, example;
    bool needsNote = false;                       // the question is why it wasn't sent
    const FieldText* field = nullptr;
    int first = 0;                                // the field's first line in sight
    int caret = -1, chosenFrom = 0, chosenTo = 0; // places; caret -1: the keys don't go there
    // Told: how it went, and what then
    bool good = false;
    QString outcome;
    QStringList more;
    int lights = 0;                               // Sending: how many of the ten are lit
    struct Button { QString target, words; };
    std::vector<Button> buttons;
    int lit = 0;                                  // the one A presses (or the finger is on)
};

constexpr int PhoneRows = 868;                    // the fewest rows it stands on: its window with 12 over and under it
constexpr int FieldLines = 3;                     // in sight
constexpr int Lights = 10;
QRect FieldAt();                                  // the whole field
// The line and how far along it under a point of the field, grid pixels
struct Spot { int line, left; };
Spot SpotAt(QPoint at);
QRect CaretAt(const FieldText& text, int place, int first);

// The game's dark ground with its crosses lies behind it, over the whole window
void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips);
}

#endif
