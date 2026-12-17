/*
    Duotone: the island's "While you were away" card (GPL-3.0, same as melonDS; Duotone
    docs/POCKET_DIMENSION.md "Plan: 4c-3b branch 3", Answer 12, D5, G8).

    The store counts what happened on the island since the player last looked at it (Duotone
    engine/pocket/src/since.rs): tiles cleared, fruit picked into the Crates, batches by machine,
    and whether a load waited at full Crates. This card shows those counts when the island opens:
      when         once per showing of the island (the Pocket Key's, or a PC's Island button), at
                   the first tick its picture is ready, the store is asked (MenuHost::storeAway:
                   duo_pocket_away); it opens when the store says it is due (10 minutes or more
                   away, something to say);
      what it says the time away, the lines, the Crates' items now ("In your Crates: …"), "Your
                   Crates are full" when a load waited for room;
      Collect all  every item in the Crates into the Bag (CratePages::CollectAll, the terminal's
                   one rule; PcView::bagMoves: its line says what moved and what stayed), live only
                   where PcView::cratesHere() (Answer 11: the Pocket Key's island; a PC's Island
                   button: "Use the Pocket Key to collect them."); the card then closes;
      OK           closes it (so do B, a tap elsewhere and another card opening);
      looking      while the card is closed and the island shows, the store is told each tick the
                   player is looking (MenuHost::storeAwaySeen): what the player watches isn't news,
                   so the counts start again (not a PC page change: no step, the store is only
                   written with the next save).
    Over the island, in the middle of the picture above the strip, in the island cards' look
    (MenuStyle's Panel, MenuGadgets' buttons, the theme's tokens: as the Crate Terminal).
*/
#ifndef MENUPCISLANDAWAY_H
#define MENUPCISLANDAWAY_H

#include <functional>
#include <vector>

#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>

#include "MenuPCIslandCard.h"
#include "MenuScreens.h"

namespace PcPage
{
class PcView;

class AwayCard final : public IslandCard
{
public:
    // its hit ids, among the island's (MenuPCIsland.h): the panel (its gaps: nothing behind is
    // tapped), Collect all, OK
    enum : int { Panel = 80, CollectAll = 81, Done = 82 };
    bool owns(int id) const override { return id >= Panel && id <= Done; }
    int panel() const override { return Panel; }

    bool open() const override { return shows; }
    // it gives way to any card the player opens
    bool givesWay() const override { return true; }
    // the island shows again: asked again once its picture is ready
    void showing() override { *this = AwayCard{}; }
    void close() override { shows = false; }
    // never opened by a tap (only by its tick)
    bool openOn(const PocketIsland::Under&, QPointF, PcView&) override { return false; }
    // once a tick while the island shows (`pictureReady`: its picture is drawn). The first ready
    // tick asks the store; due, the card opens (asked again every RefreshTicks while open: the
    // Crates' items move); then, while closed, the store is told the player is looking
    void tick(const Tick& k) override;
    // a tap (or A) on one of its ids
    Then act(int id, bool byPad, PcView& view) override;
    // B: closed
    Went back() override;

    // over the island, in the middle of `clear` (the picture above the strip), inside `safe`
    void paint(const Paint& k) override;

    // how a line of the card looks, chosen where the line is made (never from its words): the
    // time away dim, what happened plain, the full Crates and the Pocket Key's word marked
    enum class Tone { Dim, Plain, Marked };
    struct Row
    {
        QString text;
        Tone tone;
    };
    // the card's words (one pure function: the painter and the control port read it): the time
    // away, the lines, the Crates' items, why Collect all is greyed
    std::vector<Row> words(const PcView& view) const;
    // the time away as the card says it: "2 h 10 min", "45 min"
    static QString AwayTime(qint64 seconds);
    // the control port: {shown, asked, info (duo_pocket_away's answer as last read), lines (the
    // words), buttons [{hit, label, enabled, rect}], rect}
    QJsonObject state(const PcView& view) const;
    // the island's state's `away`: state()
    void stateInto(QJsonObject& into, const PcView& view) const override { into["away"] = state(view); }

private:
    struct ButtonShown
    {
        int hit;
        QString label;
        bool enabled;
    };
    std::vector<ButtonShown> buttons(const PcView& view) const;

    QJsonObject info;       // duo_pocket_away's answer (empty: not asked yet)
    bool asked = false;     // asked this showing
    bool shows = false;
    int ticks = 0;          // since it was last asked (while open)
    // as painted last
    QRectF shownRect;
    std::vector<QRectF> buttonRects;
};
}  // namespace PcPage

#endif
