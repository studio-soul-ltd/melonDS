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
#include "UiScroll.h"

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
constexpr int Columns = 2;

// The window, its head and its foot: on 1080 rows as approved. On a phone's low page (UiPage::high) the head stands higher
// up and the foot at its end
struct Frame
{
    explicit Frame(const UiPage& page);
    QRect window = Window, message = Message, close = Close, back = Back;
    bool low = false;
    int lifted = 0;                // the head is so much higher than on 1080
    int raised = 0;                // ... and the foot (on a page nearly as high as that: lower): what is asked too (Ask)
    int top = 154;                 // where the part between them begins
};

// ... and between them the Bag's parts and the Shop's, at the size they have on 1080, with as many rows of the list as fit.
// all: the list's rows; most: how many it shows at once on 1080; under: what stands over the list takes so much
struct Places : Frame
{
    Places(const UiPage& page, int all, int most = 5, int under = 0);
    QRect rowAt(int i) const { return QRect(704 + i % Columns * (rowWide + 18), list.y() + i / Columns * step, rowWide, RowHigh); }
    QRect plateLeft() const { return QRect(plate.x(), plate.y(), 200, plate.height()); }   // the arrows at the pocket's name
    QRect plateRight() const { return plateLeft().translated(plate.width() - 200, 0); }

    static constexpr int RowHigh = 80;
    QRect tips = Tips, plate = Plate, box = Box;
    int pockets = 0;               // the pockets are so much higher (Pockets)
    QRect list;                    // the rows; where a finger pulls them
    int rows, step = 92, rowWide = 552;
    bool sign = false;             // on a phone, and there are more: the rows make room for UiScroll's column, `scroll`
    QRect scroll;                  // the list and its bar or sign
    QRect bar, barFelt;            // a computer's bar (on a phone only behind a question: the sign is in its place), and where it is taken hold of
};

// The window with its title, the player's name (it may have signs of its own) and money (none: no words)
void Page(UiPainter& ui, bool rosa, const QString& title, const QString& name, const QString& money, const QRect& window = Window);
QRect TipsAt(const RomArt& art, const QString& title, const QRect& tips = Tips);   // the prompts beside that title: further right after a long one. tips: Places::tips
// The pockets as the game has them on its Bag's left side, `open` standing open. materials: ours among them; empty: that
// one, with nothing in it. raised: Places::pockets
void Pockets(UiPainter& ui, const RomArt& art, bool rosa, BagPocket open, int raised, bool materials = false, bool empty = false);
QRect PocketAt(BagPocket pocket, int raised);   // where a finger opens it; none lies over another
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
// between Dim and Ask. raised: Frame::raised
void Dim(UiPainter& ui, const QRect& window = Window);
QRect SayAt(const RomArt& art, const BagAsk& ask, int raised = 0);
std::vector<QRect> AnswersAt(const BagAsk& ask, int raised = 0);
void Ask(UiPage& page, const RomArt& art, const BagAsk& ask, int raised = 0);   // its pieces and what can be tapped
}

#endif
