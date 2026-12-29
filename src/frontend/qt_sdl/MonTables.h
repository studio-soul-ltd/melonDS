/*
    Duotone: the parts of a Pokemon's summary that stand on its right-hand side, and the two strips under its plate
    (GPL-3.0, same as melonDS). The summary (SummaryLook) and the /team card (AccountCardLook) draw them; what shows
    the Pokemon itself is in MonShapes. Duotone docs/UI_LOOK_BUILD.md "The Summary".
*/
#ifndef MONTABLES_H
#define MONTABLES_H

#include <array>
#include <utility>
#include <vector>

#include <QImage>
#include <QString>

#include "MonShapes.h"

// Its ability and what it holds, each with its words
struct MonStrips
{
    QString ability, abilityWords, item, itemWords;   // item empty: it holds none
    QImage itemPicture;
    void add(PictureKey& key) const;
};

// A row of a light table: what it is, on the dark side, and its value
struct MonFact { QString label, value = {}; UiInk ink = UiInks::Soft; QString more = {}; std::array<QImage, 2> signs = {}; };

struct MonAffix
{
    bool prefix = true;
    QString name, often, text, split;
    QString plain, numbers, numbersSplit;   // the words it has either way: their room is kept
    QString subtitle;                       // the line under its name; often empty
};

// small words on paper
namespace MonTableColours
{
constexpr UiInk Aside = {0xFFA0A8B8, 0xFFF0F4F8}, Often = {0xFF9098A8, 0xFFE0E8F0};
}

namespace MonTables
{
constexpr int Labels = 200, FactHigh = 60;     // a table's dark side; a row of it

// A row's values: from its table's dark side to a little before its end; and the line under them
QRect ValueAt(const QRect& table, int column, int y, int high);
void ValueLine(UiPainter& ui, const QRect& table, int column, int y);

void Fact(UiPainter& ui, const QRect& table, int y, const MonFact& f, bool phone);
MonFact NatureFact(int nature);                // "Adamant", and what it raises and lowers
int NatureMoves(int nature, int stat);         // how it moves a stat (the game's order, HP first): 1, -1 or 0
int Strips(UiPainter& ui, const MonStrips& s);   // gives back where they end

enum class MoveState { Plain, Picked, Lifted };
// A move's plate, with its type's sign and its name (empty: no move there)
void Move(UiPainter& ui, const QRect& r, MoveState state, bool rosa, const QString& name, const QImage& sign);

// How an affix's row is laid out: its name and its words from its top, the words' lines, what is left under them
struct AffixRows { int name, words, step, under; UiType type; };
struct AffixTable { QRect at; int column = 0; bool rarity = false; std::vector<QRect> rows; };
struct AffixPage { AffixRows how; std::vector<AffixTable> tables; std::vector<std::pair<int, int>> where; };   // where: an affix's table and row
// Where they stand: how wide, what is between two tables, how high at least and at most. grows: it may be higher
struct AffixPlace { QPoint at; int wide, gap, least, most; bool grows; };

AffixPage LayAffixes(const RomArt& art, const std::vector<MonAffix>& affixes, const AffixPlace& place);
void Affixes(UiPainter& ui, const RomArt& art, const std::vector<MonAffix>& affixes, int rarity, const AffixPlace& place, bool phone);
}

#endif
