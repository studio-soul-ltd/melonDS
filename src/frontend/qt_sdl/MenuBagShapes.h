/*
    Duotone: what the Bag and the Shop are both built of in the new look (GPL-3.0, same as melonDS).
    The party has its white box and its way to ask from here. Duotone docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupA/bag.html and shop.html.

    The page with its title, the two columns of items, the item's box, and the game's way to ask: never a window.
    The page is dimmed, a white box asks at its foot, the answers stand at the bottom right: a stack of
    buttons, YES over NO, or the panel with a number.

    Only drawing and places, in the design's pixels; what is shown is the screen's (BagRow, BagAsk).
*/
#ifndef MENUBAGSHAPES_H
#define MENUBAGSHAPES_H

#include <vector>

#include <QImage>
#include <QRect>
#include <QString>
#include <QStringList>

#include "UiPage.h"
#include "UiPrompts.h"

// An item in the list
struct BagRow
{
    QString target;            // what a tap on it is called: "bag.item.17"
    QString number, name;      // number: a TM's ("TM08"), before its name; else empty
    QString value;             // at its right end: "×3"
    QImage icon;
    enum class Mark { None, Can, On } mark = Mark::None;   // a key item that can be put on Y, or is
    // The Shop's: a price at the right end, and before it `value` or a tag (none in the Bag yet; the dealer's, today only)
    QString price;
    enum class Tag { None, New, Today } tag = Tag::None;
    enum class Pay { Can, TooDear, NotSold } pay = Pay::Can;   // how the price is written
    void add(PictureKey& key) const { key << target << number << name << value << icon.cacheKey() << mark << price << tag << pay; }
};

// What the page asks
struct BagAsk
{
    enum class Kind { None, Choices, YesNo, Count, Said } kind = Kind::None;   // Said: nothing is asked, it only has to be read; as wide as the page's right side
    QString words;             // the white box's, its own line breaks kept
    struct Answer { QString target, words; bool back = false; };   // back: with the arrow
    std::vector<Answer> answers;   // Count: none, its targets are "<name>.plus", ".minus", ".ok". Said: none
    int picked = 0;
    QString count, under;      // Count: "×2", and what stands under it (a price)
    QString name;              // what its own targets begin with ("bag.ask"): the white box's is "<name>.say"

    explicit operator bool() const { return kind != Kind::None; }
    void add(PictureKey& key) const
    {
        key << kind << words << picked << count << under << answers.size();
        for (const Answer& a : answers) key << a.words << a.back;
    }
};

// The pockets of the Bag, in its order; Materials: ours
enum class BagPocket { Items, Medicine, Tms, Berries, Key, Free, Materials };

namespace BagShapes
{
constexpr QRect Window(34, 34, 1852, 1012);
constexpr QRect Tips(196, 72, 1254, UiPrompts::High);       // between the title and the money: TipsAt
constexpr QRect Plate(78, 910, 608, 96);                    // the pocket's name, or the money
constexpr QRect Box(702, 650, 1148, 250), Message(702, 918, 950, 86);
constexpr QRect Close(1668, 918, 86, 86), Back(1762, 918, 86, 86);
constexpr QRect List(702, 154, 1126, 448), Bar(1836, 154, 12, 448), BarFelt(1826, 144, 54, 468);
constexpr int Columns = 2, Rows = 5, RowStep = 92;
constexpr QRect RowAt(int i) { return QRect(704 + i % Columns * 570, 154 + i / Columns * RowStep, 552, 80); }

// The window with its title, the player's name (it may have signs of its own) and money (none: no words)
void Page(UiPainter& ui, bool rosa, const QString& title, const QString& name, const QString& money);
QRect TipsAt(const RomArt& art, const QString& title);   // the prompts beside that title: further right after a long one
// The pockets as the game has them on its Bag's left side, `open` standing open. materials: ours among them; empty: that
// one, with nothing in it
void Pockets(UiPainter& ui, const RomArt& art, bool rosa, BagPocket open, bool materials = false, bool empty = false);
QRect PocketAt(BagPocket pocket);   // where a finger opens it; none lies over another
constexpr QRect PlateLeft(Plate.x(), Plate.y(), 200, Plate.height()), PlateRight(Plate.x() + Plate.width() - 200, Plate.y(), 200, Plate.height());   // its arrows
void MoneyPlate(UiPainter& ui, const QRect& r, const QString& money);   // the plate as the shop has it: "Money", and how much
void Row(UiPainter& ui, const QRect& r, const BagRow& row, bool picked);
// A type's sign with its word in the middle, 36 x 12: in the game's own, 32 wide, the long words touch the right end
QImage TypeSign(int type);
// A move's facts on the strip of UiPainter::itemBox: its type's sign, its category's, its numbers
struct Move
{
    int type = 0;
    QString category, power, accuracy, pp;
    void add(PictureKey& key) const;
};
void MoveFacts(UiPainter& ui, bool rosa, const QRect& box, const Move& m);
// `words` in the white box, up to two lines; `theirs`: a last part that isn't ours to write (names)
void Said(UiPainter& ui, const QString& words, const QString& theirs = QString(), const QRect& at = Message);
// The arrow between how much there is and how much there will be, for a line of UiType::Note that starts at `line`
constexpr int ArrowWide = 10;
void Arrow(UiPainter& ui, QPoint line, QRgb colour);

// The dimming, the white box and the answers over it. The page asks with its picked row bright: draw that
// between Dim and Ask
void Dim(UiPainter& ui);
QRect SayAt(const RomArt& art, const BagAsk& ask);
std::vector<QRect> AnswersAt(const BagAsk& ask);
void Ask(UiPage& page, const RomArt& art, const BagAsk& ask);   // its pieces and what can be tapped
}

#endif
