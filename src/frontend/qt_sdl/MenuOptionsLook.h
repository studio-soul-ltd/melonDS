/*
    Duotone: Options in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md "Options"; the
    approved pictures: the mock-ups' groupA/options.html.

    The paint alone. MenuOptions.cpp keeps the data, the input and the state and says here what to show. What can
    be tapped goes to the page, by the names MenuOptionsPage.h lists: "options.window" and in it "options.tab.<key>",
    "options.close", "options.back" and each row in view: "options.row.<key>" with its values on it,
    "options.set.<key>.<n>", or ".less", ".more" and ".next" (the value between them) or ".bar", or ".do".
*/
#ifndef MENUOPTIONSLOOK_H
#define MENUOPTIONSLOOK_H

#include <vector>

#include <QString>
#include <QStringList>

#include "UiPage.h"
#include "UiPrompts.h"

struct OptionRow
{
    // Choice: every value beside the others; Step: one, between arrows; Level: ten blocks; Action: what it does
    enum class Kind { Choice, Step, Level, Action } kind = Kind::Choice;
    QString key, name;         // key: in its targets
    QString tag;               // at the name's end, small: why it can't be changed
    QStringList values;
    int value = 0;             // which of them is set; Level: 0 to 100
    bool on = true;            // can be changed
    void add(PictureKey& p) const { p << kind << key << name << tag << values.join('\n') << value << on; }
};

struct OptionsView
{
    int tab = 0;                     // OptionsLook::Tabs
    std::vector<OptionRow> rows;     // the rows in view, from the list's row `top` on; one more while it is on its way
    int all = 0, top = 0;
    qreal pushed = 0;                // how far the list is on to the next row, 0 to 1
    int picked = -1;                 // in `rows`; -1: none in view
    QString help;                    // what the picked row does, or what was just done; up to two lines
};

namespace OptionsLook
{
constexpr int Tabs = 6;
// The list on a page of `high` rows: how many of its rows are in view, and from one to the next. The approved page's
// seven; a phone's low page has fewer, and they stand a little closer where one more fits so
struct List
{
    explicit List(int high);
    QRect at(int all) const;         // where a finger pulls it; with more rows than fit it leaves room beside it
    QRect bar() const;               // that room: the list goes where a finger points in it
    int rows, step, end;             // end: where the page's foot begins
};

void Paint(QPainter& p, UiPage& page, const RomArt& art, const OptionsView& v, const UiPrompts& tips);
}

#endif
