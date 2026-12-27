/*
    Duotone: Credits & licences in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md;
    the approved pictures: the mock-ups' groupC/credits2-*.

    The paint alone. MenuCredits.cpp keeps the data, the input and the state and says here what to show; what
    can be tapped goes to the page: "credits.page" and in it "credits.tab.<n>", the key of each row
    in sight ("credits.mon.12", "credits.licence.3", "credits.row.4"), "credits.field", "credits.all" (the cross in
    the field), "credits.close", "credits.back".
*/
#ifndef MENUCREDITSLOOK_H
#define MENUCREDITSLOOK_H

#include <utility>
#include <vector>

#include <QImage>
#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UiScroll.h"

namespace CreditsLook
{
// A list's row, all of its words from the credits' files
struct Row
{
    QString key;             // its target's name
    QString name, note;      // the note is short: a licence, a form
    QString value;           // who made it (the Duotone tab)
    bool heading = false;    // a section's name with its rule; nothing to pick
    QImage icon;             // a Pokemon's, over the row
};

// What stands on the right, laid out once: headings, text broken to the width, a Pokemon's two cards
class Column
{
public:
    // A side of a battle sprite: who made what
    struct Side { QString title, how; std::vector<std::pair<QString, QString>> names; QImage picture; };

    explicit Column(const RomArt& art) : art(&art) {}
    void head(const QString& name, const QString& note = QString(), int below = 19);   // below: to the first line, the game's pixels
    void title(const QString& name, const QString& note);                              // the same without a rule, for the cards
    void sides(const Side& front, const Side& back);
    void text(const QString& words, bool dim = false, int step = 13);
    void gap(int high) { y += high * 4; }

    int high() const { return end; }              // grid pixels
    int lineAt(int at, int shown) const;          // the line's top nearest to `at`: where it comes to rest, `shown` of it in sight

private:
    friend void drawColumn(UiPainter& ui, const Column& c, int from, int shown, bool narrow);
    friend PictureKey columnKey(const Column& c, int from, int shown);
    struct Piece
    {
        enum Kind { Head, Title, Text, Dim, Sides } kind;
        int y, high;
        QString words, note;
        bool isLine() const { return kind == Text || kind == Dim; }
    };
    static bool inSight(const Piece& piece, int from, int shown);
    void add(Piece::Kind kind, int high, const QString& words, const QString& note = QString());
    const RomArt* art;
    std::vector<Piece> pieces;
    std::vector<Side> both;                       // front, back
    int y = 0, end = 0;
};

struct View
{
    int tab = 0;
    std::vector<Row> rows;                        // those in sight, the first at `first`
    int count = 0;                                // all there are
    int at = 0;                                   // where the list is: how far down, grid pixels
    int first = 0;                                // grid pixels under the list's top; less than 0: partly gone over it
    int picked = -1;                              // one of rows
    QString help, link;                           // the Duotone tab: what the picked row is
    struct { QString text; bool on = false, caret = false, typing = false, clears = false; } field;   // the artists' search
    QString none;                                 // the list is empty: why
    const Column* column = nullptr;               // the right side, moved up by `from`
    int from = 0;
    QString says;                                 // on every tab, over the prompts
    QString asks;                                 // before the prompts, in capitals: "TYPE A NAME"
};

// The lists: rows in sight and from one to the next; the right side's height; grid pixels. On a page of fewer rows
// (UiPage::high) a list shows fewer of its own, whole ones, and the right side is lower
struct List { int seen, step, high; };
List ListOf(int tab, int high);
int ColumnHigh(int high);
QRect ListAt(int tab, int high);
QRect ColumnAt(int high);

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips);
// The signs that the list and the right side scroll (UiScroll.h), over what Paint drew
void PaintSigns(UiPage& page, const View& v, UiScroll& list, UiScroll& column, qint64 nowMs, bool keep);
}

#endif
