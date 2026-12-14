/*
    Duotone: who fits an island task, the pages the machine, node and land cards share
    (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md "Plan: the fit piece", D1, D1c, F1).

    Any Pokemon may work a machine or a node, or clear the land; one that doesn't fit (0 stars)
    earns its EXP but adds no speed (a machine), works slowly (a node), or takes twice as long (a
    clearing). The cards offer the best eight (the store ranks them: duo_pocket_factory /
    duo_pocket_obstacle), and two pages of their own come from here:
      the heads-up  a Pokemon that doesn't fit was chosen: D1's words ("Snivy isn't a good fit for
                    the Sawmill. It will earn EXP, but it won't make the Sawmill any faster.
                    Fighting, Normal or Steel types work it best.") with Use it anyway,
                    Recommend and Don't tell me again. Shown while the store says so
                    (duo_pocket_fit_tip: three times at most, never after Don't tell me again);
                    each showing is counted in the store (duo_pocket_fit_tip_seen);
      Recommend     what is good for the task (its types, the moves that help, fully evolved,
                    Gifted or rarer: each a star), then the best Pokemon that fit, each with the
                    reasons for its stars (duo_pocket_recommend); a tap sets one working. With
                    nobody that fits, it says which types to bring.
    The store is asked only in tick() (the emulator thread's): a choice made between ticks is
    sent at the next one.
*/
#ifndef MENUPCISLANDFIT_H
#define MENUPCISLANDFIT_H

#include <functional>
#include <optional>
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
    // The task a card offers Pokemon for: what Recommend asks the store about ({"machine": N} or
    // {"tile": [X, Z]}), its kind ("machine" / "node" / "clearing"), its name as the card says it
    // ("Sawmill", "Tree") and the types that fit it (the game's numbers)
    struct Task
    {
        QJsonObject asked;
        QString kind, name;
        QJsonArray types;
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

    bool shown() const { return page != Page::Nothing; }
    // off the fit pages (what is still to be sent to the store is kept)
    void close();
    // B: off the fit page (back to the card)
    bool back();
    // once a tick (the card's): what was chosen sent to the store, the heads-up's count and
    // Recommend's answer asked again when the store changed (`storeRevision`) or a page opened
    void tick(MenuHost& host, int storeRevision);

    // `member` (with `stars` for `task`) chosen: when it doesn't fit and the heads-up is due, the
    // heads-up shows (true: the caller waits for the player's answer); else false (set it working)
    // (`task` and `set` taken by value: the heads-up's Recommend passes its own)
    bool holdBack(Task task, qint64 member, int stars, SetWorking set);
    // Recommend for `task`
    void openRecommend(Task task, SetWorking set);

    // the shown page's words (wrapped by the card) and rows
    QString words(const PcView& view) const;
    std::vector<Row> rows(const PcView& view);
    // the control port: {page ("heads_up" / "recommend"), task, member, recommend (the store's
    // answer)} (null when not shown)
    QJsonObject state() const;

private:
    enum class Page { Nothing, HeadsUp, Recommend };

    Page page = Page::Nothing;
    Task task;
    SetWorking set;
    qint64 member = -1;             // the heads-up's Pokemon
    bool tip = true;                // the store's duo_pocket_fit_tip, as last asked
    std::optional<bool> sendSeen;   // a heads-up shown (false) or Don't tell me again (true): sent next tick
    QJsonObject recommend;          // duo_pocket_recommend's answer (empty: not read yet)
    int askedRevision = -2;         // the store's revision when last asked (-2: ask again)
};

// "Grass, Bug, Fire or Fighting" (the game's type numbers)
QString TypesOr(const QJsonArray& types);
// The lines `s` takes wrapped at `width` (the canvas's pixels) in the pixel font at `px` units
// (the cards' Font): a card measures its words before it paints them
int WrappedLines(const MenuStyle::Canvas& c, qreal px, qreal width, const QString& s);
}  // namespace PcPage

#endif
