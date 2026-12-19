/*
    Duotone: who fits an island task, the pages the machine, node and land cards share
    (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md "Plan: the fit piece", D1, D1b,
    D1c, F1).

    Any Pokemon may work a machine or a node, or clear the land; one that doesn't fit (0 stars)
    earns its EXP but adds no speed (a machine), works slowly (a node), or takes twice as long (a
    clearing). The store ranks the best eight (duo_pocket_factory / duo_pocket_obstacle's `who`);
    everything a card offers from them comes from here, so the two cards can't drift:
      the offer     on the card's main page: the best three ("not a good fit" for one without a
                    star, "leaves its job" for a busy one), then More Pokemon (n) and Recommend;
      More Pokemon  a page with all eight;
      the heads-up  a Pokemon that doesn't fit was chosen: D1's words ("Snivy isn't a good fit for
                    the Sawmill. It will earn EXP, but it won't make the Sawmill any faster.
                    Fighting, Normal or Steel types work it best.") with Use it anyway,
                    Recommend and Don't tell me again. Shown while the store says it is due
                    (duo_pocket_fit_tip: three times at most, never after Don't tell me again);
                    each showing, and Don't tell me again, is a quiet store change through the
                    page's steps (PcView::fitTipSeen: {"do":"fit_tip_seen"});
      Recommend     what is good for the task (its types, the moves that help, fully evolved,
                    Gifted or rarer: each a star), then the best Pokemon that fit, each with the
                    reasons for its stars (duo_pocket_recommend); a tap sets one working. With
                    nobody that fits, it says which types to bring. Offered only while a Pokemon
                    can be set to the task (the store's takes_workers).
    The store is asked only in tick() (the emulator thread's).
*/
#ifndef MENUPCISLANDFIT_H
#define MENUPCISLANDFIT_H

#include <functional>
#include <vector>

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include "MenuScreens.h"

namespace PcPage
{
class PcView;

class FitPages
{
public:
    // The Pokemon More Pokemon shows (the best eight; a card with less room shows them a page at
    // a time: MenuPCIslandPager.h)
    static constexpr int RowsMost = 8;

    // The task a card offers Pokemon for: what Recommend asks the store about ({"machine": N} or
    // {"tile": [X, Z]}), its kind ("machine" / "node" / "clearing"), its name as the card says it
    // ("Sawmill", "Tree") and the types that fit it (the game's numbers)
    struct Task
    {
        QJsonObject asked;
        QString kind, name;
        QJsonArray types;
    };
    // What a card offers for its task, as the store last said it: the task, whether a Pokemon can
    // be set to it now (the store's `takes_workers`: the rules' answer, never rebuilt here), the
    // best eight (`who`: [{id, stars, busy, ...}], best first), the most stars, and what a row
    // adds after its stars (the land card's time; null: nothing)
    struct Offer
    {
        Task task;
        bool open = false;
        QJsonArray who;
        int most = 0;
        std::function<QString(const QJsonObject& who)> extra;
    };
    // What setting a Pokemon working does (the card's own store order)
    using SetWorking = std::function<void(PcView&, qint64 member)>;
    // A row of a page: its words, whether it can be chosen, and what choosing it does (true: a
    // Pokemon was set working, the card's choice is made)
    struct Row
    {
        QString label;
        bool enabled = true;
        std::function<bool(PcView&)> choose;
    };

    // one of its pages is over the card (More Pokemon, the heads-up, Recommend)
    bool shown() const { return page != Page::Nothing; }
    // More Pokemon's page is
    bool allShown() const { return page == Page::All; }
    // which list rows() gives (another list starts on its first page: MenuPCIslandPager.h)
    int list() const { return int(page); }
    // off its pages (back to the card's main page)
    void close();
    // B: off its page (back to the card); false: none was shown
    bool back();
    // once a tick (the card's, while open): whether the heads-up is due and Recommend's answer
    // asked again when the store changed (`storeRevision`) or a page opened
    void tick(MenuHost& host, int storeRevision);

    // the rows for `offer` of the page shown: the card's main page (the offer), More Pokemon's,
    // the heads-up's, Recommend's; `set` sets one working (the card's)
    std::vector<Row> rows(const PcView& view, const Offer& offer, const SetWorking& set);
    // the shown page's words (wrapped by the card; empty on the card's main page): what the card
    // paints and what the control port says, from this one function
    QString words(const PcView& view) const;
    // the control port's rows of the card's main page or More Pokemon's ({does: "member" / "more"
    // / "recommend", and a member's store fields: id, stars, busy, ...}, as rows() lists them);
    // empty on the heads-up and Recommend (state() has theirs)
    QJsonArray offerState(const Offer& offer) const;
    // the control port: {page ("all" / "heads_up" / "recommend"), task, kind, member, words (the
    // page's now: words()), recommend (the store's answer), tip (the heads-up is due, as the store
    // last said)} ({tip} alone when none is shown)
    QJsonObject state(const PcView& view) const;

private:
    enum class Page { Nothing, All, HeadsUp, Recommend };
    // a row of the offer: a Pokemon (the store's entry for it), or another page
    struct Entry
    {
        enum class Does { Member, More, Recommend } does = Does::Member;
        QJsonObject who;
    };
    std::vector<Entry> entries(const Offer& offer) const;
    // `member` (with `stars`) chosen from the offer: the heads-up when it doesn't fit and the
    // heads-up is due (counted in the store as shown), else set working
    bool choose(PcView& view, const Task& task, const SetWorking& set, qint64 member, int stars);
    void openRecommend(const Task& task, const SetWorking& set);

    Page page = Page::Nothing;
    Task task;              // the heads-up's and Recommend's
    SetWorking set;         // (theirs)
    qint64 member = -1;     // the heads-up's Pokemon
    bool tip = false;       // the store's duo_pocket_fit_tip, as last asked
    QJsonObject recommend;  // duo_pocket_recommend's answer (empty: not read yet)
    int askedRevision = -2; // the store's revision when last asked (-2: ask again)
};

// "Grass, Bug, Fire or Fighting" (the game's type numbers)
QString TypesOr(const QJsonArray& types);
// The lines `s` takes wrapped at `width` (the canvas's pixels) in the pixel font at `px` units
// (the cards' Font): a card measures its words before it paints them
int WrappedLines(const MenuStyle::Canvas& c, qreal px, qreal width, const QString& s);
}  // namespace PcPage

#endif
