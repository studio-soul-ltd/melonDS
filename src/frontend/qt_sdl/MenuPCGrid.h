/*
    Duotone: what the middle of the PC page shows (GPL-3.0, same as melonDS). MenuPC.cpp draws a
    grid of cells and the pill above it, and moves Pokemon between keys (MenuPCStore.h); what is
    in the grid, how many pages it has, and what a move or a command on a Pokemon becomes are a
    PcGrid's:

      GameBoxGrid  the game's boxes (6 x 5, one page a box; L / R tell the game the box shown);
      StoreGrid    the Pocket Dimension's store, while its link serves the live game (MenuPCStore.h:
                   its Places in pages of 16, then the Battle Box, then the game boxes still
                   holding Pokemon; a move or a change through the store steps, MenuPCSteps.h).

    MenuPC shows the StoreGrid while it serves (StoreGrid::serving), else the GameBoxGrid. The
    party on the left, the details, the actions and the windows are MenuPC's, the same for both.
*/
#ifndef MENUPCGRID_H
#define MENUPCGRID_H

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <functional>
#include <map>
#include <vector>

#include "MenuPCGame.h"
#include "MenuPCSteps.h"
#include "MenuPCStore.h"
#include "MenuScreens.h"

namespace PcPage
{
class PcGrid
{
public:
    virtual ~PcGrid() = default;
    // the grid's shape (the page shown)
    virtual int cols() const = 0;
    virtual int rows() const = 0;
    int cells() const { return cols() * rows(); }
    // the key in a cell: -1 = none (past the cells, or a seat past a Place's room: shown greyed)
    virtual int keyAt(int cell) const = 0;
    // a Pokemon only this grid knows (a stored one); nullptr: the game's (PcGame::monAt)
    virtual const Mon* own(int key) const { (void)key; return nullptr; }

    // pages: L / R, the wheel, the arrows go to page() ± 1 (wrapping)
    virtual int page() const = 0;
    virtual int pageCount() const = 0;
    virtual void goTo(PcSteps& steps, int n) = 0;

    // the header: the subtitle's words for where the page is (`who`: "Name's Pokemon"), the pill
    // (its name; a count on the right, or none: the name centred) and the wallpaper's row
    struct Pill { QString name, count; bool over = false; int wall = WallSimple; };
    virtual QString where(const QString& who) const = 0;
    virtual Pill pill() const = 0;
    // the window the pill and Options open: the box options (jump / rename / wallpaper) or Sort
    enum class Options { Box, Sort };
    virtual Options options() const = 0;
    // what Search does: dims what doesn't match on the grid (the game's boxes: Y / the button open
    // the filters), or lists the matches on a page of their own (the store: decisions 5, 6,
    // MenuPCResults.h)
    enum class Search { Dim, List };
    virtual Search search() const = 0;
    // the Search window's title, and the keys of every Pokemon in the grid `match` takes (its count
    // is the window's "found"; the store's are the results page's rows, Place by Place as shown)
    virtual QString searchTitle() const = 0;
    virtual std::vector<int> find(const std::function<bool(const Mon&)>& match) const = 0;

    // A move (a tap's, a drag's, the controller's): false = refused (`message` says why). `done`
    // is the line for when it went through (a step that ends here keeps it)
    virtual bool move(PcSteps& steps, int from, int to, QString& done, QString& message) = 0;
    // A command on the Pokemon at `key` (release, an item, markings): false = refused (`message`
    // says why)
    virtual bool sendOn(PcSteps& steps, melonDS::u16 cmd, int key, u32 a1, u32 a2, QString& message) = 0;
    // A move's destination as the player says it ("the Meadow"); empty: the plain "Moved X."
    virtual QString destination(int from, int to) const { (void)from; (void)to; return {}; }
};

// The game's boxes: one page each; the game is told which is shown (CmdPcBox)
class GameBoxGrid : public PcGrid
{
public:
    explicit GameBoxGrid(const PcGame& game) : game(game) {}
    int box() const { return curBox; }
    void setBox(int b) { curBox = std::clamp(b, 0, game.boxCount - 1); }   // (the game's own choice: nothing to tell it)

    int cols() const override { return Cols; }
    int rows() const override { return Rows; }
    int keyAt(int cell) const override { return cell >= 0 && cell < Slots ? PcGame::cellPlace(curBox, cell) : -1; }
    int page() const override { return curBox; }
    int pageCount() const override { return game.boxCount; }
    void goTo(PcSteps& steps, int n) override
    {
        curBox = ((n % game.boxCount) + game.boxCount) % game.boxCount;
        steps.send(IronMailbox::Menu::CmdPcBox, u32(curBox));
    }
    QString where(const QString& who) const override { return QString("%1 · %2 of %3 boxes").arg(who).arg(curBox + 1).arg(game.boxCount); }
    Pill pill() const override { return {QString("%1  ·  %2/30").arg(game.names[curBox]).arg(game.monsIn(curBox)), QString(), false, game.walls[curBox]}; }
    Options options() const override { return Options::Box; }
    Search search() const override { return Search::Dim; }
    QString searchTitle() const override { return "Search every box"; }
    std::vector<int> find(const std::function<bool(const Mon&)>& match) const override
    {
        std::vector<int> out;
        for (int b = 0; b < game.boxCount; b++)
            for (int s = 0; s < Slots; s++)
                if (match(game.boxes[b][s])) out.push_back(PcGame::cellPlace(b, s));
        return out;
    }
    bool move(PcSteps& steps, int from, int to, QString& done, QString& message) override
    {
        (void)done; (void)message;
        steps.send(IronMailbox::Menu::CmdPcMove, u32(from), u32(to));
        return true;
    }
    bool sendOn(PcSteps& steps, melonDS::u16 cmd, int key, u32 a1, u32 a2, QString& message) override
    {
        (void)message;
        steps.send(cmd, u32(key), a1, a2);
        return true;
    }

private:
    const PcGame& game;
    int curBox = 0;
};

// The Pocket Dimension's store (MenuPCStore.h), while its link serves the live game
class StoreGrid : public PcGrid
{
public:
    explicit StoreGrid(const PcGame& game) : game(game) {}

    // ---- what the store holds
    // Whether to show the store (its head: twice a second, and after each step), and what it
    // holds again when its revision moved. It shows only while the link serves the live game,
    // its file can be written (else nothing on the page could change it: review B2) and the game
    // publishes the hand (a ROM without it can't carry out a step).
    enum class Polled { Same, Read, Switched };
    Polled poll(MenuHost& host);
    void touch() { dirty = true; }               // ask the head now (a step ended)
    void gameChanged() { pagesWanted = true; }   // the game's side was read again (the waiting boxes)
    void restart() { dirty = true; curPage = 0; }   // a new opening
    bool serving() const { return shown; }
    // the island is open (the Pocket Key; the head's `island`): the PC shows it first (MenuPCIsland.h)
    bool islandOpen() const { return shown && island; }
    // +1 each time the store's view is read again (what was worked out from it is out of date)
    int generation() const { return generation_; }

    // ---- PcGrid
    int cols() const override { const PcStore::Page* pg = page_(); return pg ? pg->cols() : 4; }
    int rows() const override { const PcStore::Page* pg = page_(); return pg ? pg->rows() : 4; }
    int keyAt(int cell) const override;
    const Mon* own(int key) const override;
    int page() const override { return curPage; }
    int pageCount() const override { return int(pages.size()); }
    void goTo(PcSteps& steps, int n) override;
    QString where(const QString& who) const override;
    Pill pill() const override;
    Options options() const override { return Options::Sort; }
    Search search() const override { return Search::List; }
    QString searchTitle() const override { return "Find in the Pocket Dimension"; }
    std::vector<int> find(const std::function<bool(const Mon&)>& match) const override;
    bool move(PcSteps& steps, int from, int to, QString& done, QString& message) override;
    bool sendOn(PcSteps& steps, melonDS::u16 cmd, int key, u32 a1, u32 a2, QString& message) override;
    QString destination(int from, int to) const override;

    // ---- the island (piece 4b-4): where a Pokemon stands
    // `key` (a stored one, or one from the party / the Battle Box) to stand at `spot`: within its
    // own Place only where it stands changes; into another it needs room. false = refused
    // (`message` says why); `done` as move()'s
    bool placeAt(PcSteps& steps, int key, PlaceSpot spot, QString& done, QString& message);
    // two stored Pokemon of one Place trade spots, in one step (all or nothing). `atA` / `atB`: where
    // the island showed each, standing in for a spot the store hasn't remembered yet (re-review 1).
    // false = refused (`message` says why: one still on its way, or not both stored in one Place)
    bool trade(PcSteps& steps, int a, PlaceSpot atA, int b, PlaceSpot atB, QString& message);
    // the stored Pokemon at `key` set to clear `tile` of the island's land (Pocket piece 4c-1; it
    // leaves any other job), `what` the obstacle's name ("tree"). false = refused (`message` says
    // why: not a stored Pokemon, or on its way)
    bool clearTile(PcSteps& steps, int key, QPoint tile, const QString& what, QString& message);
    // stop clearing `tile` (its worker idle, the progress kept)
    void stopClearing(PcSteps& steps, QPoint tile) const;
    // a change to the island's factory (piece 4c-2). false = refused (`message` says why: its
    // Pokemon not a stored one, or on its way)
    bool factory(PcSteps& steps, const PcStore::FactoryOrder& order, QString& message);
    // the island's automatic spots remembered, quietly (all or nothing: one that moved meanwhile is
    // given one again with the next layout; one placed meanwhile keeps its own)
    void rememberSpots(PcSteps& steps, const std::vector<SpotOf>& spots) const;
    // the "isn't a good fit" heads-up shown, or (`never`) Don't tell me again, quietly (the
    // store's {"do":"fit_tip_seen"}: refused only while the store can't be written, and then
    // shown again later)
    void fitTipSeen(PcSteps& steps, bool never) const;
    // ---- the "!" (Q19d): what a stored Pokemon's level-ups from work brought, not looked at yet
    // the moves it came to and doesn't know, lowest level first (MenuHost::newMoves, worked out
    // when the store is read); empty: none, or not a stored Pokemon
    const std::vector<int>& newMoves(int key) const;
    // it levelled up from work since the player last looked (the store's unseen_from)
    bool unseen(int key) const;
    // the player looked: the store's {"do":"seen"}, quietly (refused only while the store can't
    // be written: the "!" then stays)
    void seen(PcSteps& steps, int key) const;

    // ---- the Place a key lives in, its room, its name
    int placeOfKey(int key) const;
    bool placeHasRoom(int p) const { return p >= 0 && p < int(places.size()) && places[p].count < places[p].capacity; }
    QString placeLabel(int p) const { return p >= 0 && p < int(places.size()) ? PcStore::placeName(places[p].kind) : QString("That Place"); }
    int placeCount() const { return int(places.size()); }
    const PcStore::Place& place(int p) const { return places[p]; }

    // ---- Sort (the order the Places are shown in; a page to jump to)
    PcStore::Order order() const { return order_; }
    void setOrder(PcSteps& steps, PcStore::Order o) const;
    QString pageLabel(int i) const;

    // the control port's view: the page shown, the Places, the pages, every member
    QJsonObject state(const std::function<QJsonObject(const Mon&)>& monJson) const;

private:
    // (unseenFrom: the store's unseen_from, 0 none; newMoves: what it brought, MenuHost::newMoves)
    struct StoreMon { Mon mon; int place = 0, arrival = 0, unseenFrom = 0; std::vector<u8> rec; std::vector<int> newMoves; };
    void read(const QJsonObject& view);
    void buildPages();
    const PcStore::Page* page_() const { return curPage < int(pages.size()) ? &pages[curPage] : nullptr; }

    const PcGame& game;
    bool shown = false;                      // the store's Places are shown (head: serving, writable; the hand)
    std::map<u32, StoreMon> members;         // by member id
    std::vector<PcStore::Place> places;
    std::vector<std::vector<int>> placeKeys; // each Place's members' keys, in the order shown
    std::vector<PcStore::Page> pages;
    int curPage = 0, refresh = 0, membersMax = 0, generation_ = 0;
    PcStore::Order order_ = PcStore::Order::Arrival;
    u32 revision = 0;
    bool dirty = true, pagesWanted = false;
    bool island = false;   // the head's `island`
};
}  // namespace PcPage

#endif
