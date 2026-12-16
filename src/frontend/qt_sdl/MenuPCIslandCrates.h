/*
    Duotone: the Crate Terminal's pages, taking things out of the island's Crates and putting them
    in (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md "Plan: 4c-3b branch 2",
    Answers 1c, 10, 11, 12, 13).

    The Crate Terminal (MenuPCIslandFactory.h: a tap on the house, or a crate's card) shows the
    Crates, linked, as one list. Its moves:
      the list      the Crates' things as rows (items by the game's names, materials by ours; More
                    things past a card's rows); a tap on one opens its count page to take some out;
      Collect all   every item in the Crates into the Bag, one move each, what doesn't fit staying
                    (materials stay: building takes from the Crates first, Answer 12);
      Put in        what can go in: the Bag's items of the Items, Medicine and Berries pockets
                    (Answer 10: all of them; not Key Items, TMs, HMs or Mail), then the Materials
                    in the Bag; a tap opens its count page;
      the count     −10 / −1 / +1 / +10 from the most there is (taking out: what the Crates hold,
                    and for a material what the Bag's Materials still hold room for, 999 each;
                    putting in: what the Bag holds and the Crates have room for), then the move.
    An item moves through the page's steps (PcView::bagMoves: the game's Bag code, one move at a
    time, MenuPCSteps.h); a material is the store's alone (PcView::factory: take_from_crates /
    put_in). Moves are offered only where PcView::cratesHere() (the player's own island, opened
    by the Pocket Key: Answer 11's "only on the island", 13's "a visitor looks only"); elsewhere
    the list shows and nothing is live.
*/
#ifndef MENUPCISLANDCRATES_H
#define MENUPCISLANDCRATES_H

#include <functional>
#include <vector>

#include "MenuPCBagMoves.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace PcPage
{
class PcView;

class CratePages
{
public:
    // the rows a page shows at most (the card's hit range for rows holds this many)
    static constexpr int RowsMost = 8;
    // its buttons (the card gives each a hit id: FactoryCards)
    enum class Button { CollectAll, PutIn, Less10, Less, More, More10, Confirm, Back };
    struct ButtonShown
    {
        Button which;
        QString label;
        bool enabled;
    };
    // a row: its words, whether it can be chosen, what choosing does
    struct Row
    {
        QString label;
        bool enabled = true;
        std::function<void(PcView&)> choose;
    };

    // Collect all's one rule (the terminal's button and the "While you were away" card's,
    // MenuPCIslandAway.h): every item of `amounts` (the store's, as duo_pocket_factory's
    // crates.all or duo_pocket_away's in_crates), one move each, at most a move's most;
    // materials stay (Answer 12)
    static std::vector<BagMove> CollectAll(const QJsonArray& amounts);
    // whether `amounts` hold an item (Collect all has something to take)
    static bool AnyItem(const QJsonArray& amounts);

    // a page over the terminal's list (Put in's, the count)
    bool shown() const { return page != Page::List; }
    // back to the list, from its top
    void close()
    {
        page = Page::List;
        first = 0;
        chosen = {};
    }
    // B: a page back (the count: to the list it came from); false: on the list already
    bool back();

    // `info` is duo_pocket_factory's answer, as the card last read it (its `crates`, `materials`)
    // the rows of the page shown (none on the count page)
    std::vector<Row> rows(const PcView& view, const QJsonObject& info);
    // the page's words: the list's (empty, or why nothing is live here), Put in's question, the
    // count's question and count
    QString words(const PcView& view, const QJsonObject& info) const;
    // the buttons of the page shown: the list's Collect all and Put in, Put in's Back, the
    // count's −10 −1 +1 +10, the move and Back
    std::vector<ButtonShown> buttons(const PcView& view, const QJsonObject& info) const;
    void press(Button b, PcView& view, const QJsonObject& info);
    // the control port: {page ("list" / "put" / "count"), thing (the count page's amount), put,
    // count, most, here}
    QJsonObject state(const PcView& view, const QJsonObject& info) const;

private:
    enum class Page { List, Put, Count };
    // the count page's thing (an amount: thing, id, want, name, count), the way it moves, how
    // many (-1: all there is), the page it came from
    struct Chosen
    {
        QJsonObject amount;
        bool put = false;
        int count = -1;
        Page from = Page::List;
    };
    // the most the count page's move may take
    int most(const PcView& view, const QJsonObject& info) const;
    // `amount` to its count page (all of it first); the count page's count, at most `of`
    void choose(const QJsonObject& amount, bool put);
    int count(int of) const;
    // the rows of `all` from `first`, a More row when they don't all fit
    std::vector<Row> paged(const std::vector<Row>& all);

    Page page = Page::List;
    int first = 0;   // the list's (or Put in's) first row shown
    Chosen chosen;
};
}  // namespace PcPage

#endif
