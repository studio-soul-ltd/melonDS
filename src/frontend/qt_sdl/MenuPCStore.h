/*
    Duotone: the PC page's Store mode (GPL-3.0, same as melonDS): the rules of what the page shows
    and does when the Pocket Dimension's store stands in for the game's boxes (docs/POCKET_DIMENSION.md
    "Built: the Store's page"; the decisions: "Plan: piece 4", 4a's 1–4 and 8). Plain functions of
    plain data; StoreGrid (MenuPCGrid.h) shows the pages and turns moves into steps, PcSteps
    (MenuPCSteps.h) carries the steps out (MenuPCStore.cpp, MenuPCSteps.cpp).

    The page shows the store while the Pocket link serves the live game (duo_pocket_pc_head's
    `serving` and `writable`); otherwise it shows the game's boxes as before.

    Keys. Everything the page can pick is one int (MenuPC's `selected`, `held`, `focus`'s place;
    a PcGrid's cells):
      < 0x400            a game box space (box * 32 + slot): only on a "waiting" page (below)
      0x400 + i          the party's row i (mode 4: the Battle Box's team on the left)
      0x500 + s          the Battle Box's slot s (its page; not in mode 4)
      KeyMember | id     a stored Pokemon (its member id)
      KeySeat | P<<12|n  the n-th empty seat of Place P (no fixed slots, ADR 0003: any seat of
                         a Place is the same; n only tells the seats apart on screen)
    The game places are pc_screen.h's own numbers; the page sends them unchanged.

    Pages. Each Place takes pages of 16 (4 x 4): ceil(capacity / 16) of them, more when more
    live there than it has room for (an old PC moved across: decision 3); the seats past the
    capacity show greyed. Then the Battle Box (6, shown as a Place but the game's: decision 8;
    not in mode 4, where it is the left column). Then one page per game box still holding
    Pokemon ("waiting to move in": boxes the store hasn't taken yet, e.g. a full store); they can
    be moved into a Place like any game Pokemon.

    Store steps. A change that touches the game is the game's first (its rules: the last Pokemon,
    Mail, Eggs in the Battle Box, the lock), then the store's (PcSteps::finishConfirmed, after
    MenuPC::read saw the game's `changes` move on). The page lends the game a stored record through the hand
    (PcData.hand, pc_screen.h "The hand"; place 0x600). Kinds:
      Out     a stored Pokemon into a game place T: hand = its record, CmdPcMove(0x600, T).
              After: the hand empty = it went (store: take); else the game's Pokemon that was at
              T is in the hand (store: swap, the newcomer keeps the Place)
      In      a game Pokemon from F into Place P (the page checked first: P has room, the store
              is under its limit and can be written): CmdPcMove(F, 0x600). After: store
              receive(P, hand), which takes it over P's capacity if need be. Refused all the
              same (the store's absolute limit, the file no longer writable): GiveBack
      GiveBack  the hand's Pokemon back to an empty game place (`back`: the party's end, or the
              Battle Box / box space it left, empty now; an Out swap the store refused: T itself,
              which undoes the swap, the stored record back in the hand as a copy), confirmed
              like any step. Refused too: the hand is held (PcSteps::handHeld): no step uses it
              and the page won't close (Close also waits for every step to end)
      Edit    an item or markings on a stored Pokemon: hand = its record, the command on 0x600.
              After: store set(id, hand)
      Release hand = its record, CmdPcRelease(0x600) (the item to the Bag). After: store take
      Store   no game part: a stored Pokemon to another Place (move) or the order (order)
    The Crate Terminal's item moves between the island's Crates and the Bag (Pocket 4c-3b branch 2)
    aren't steps: they hold no Pokemon and have a protocol of their own (MenuPCBagMoves.h). They
    share the steps' queue (one thing in flight at a time) and nothing else.
    One step is in flight at a time (the hand is one record); the next waits for its end. The
    order never loses a Pokemon: the game's half first, so at worst one is briefly in both.
    The hand's rule: the game writes a Pokemon into it only as a step's half (In, an Out swap),
    and the step's end always gives that Pokemon a home (the store takes it, or GiveBack). What
    stays in the hand afterwards is a copy of a stored record, never the only one: so the game
    side may take the hand as empty (pc_screen.h), and the page never sends a plain move into
    it.
*/
#ifndef MENUPCSTORE_H
#define MENUPCSTORE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <algorithm>
#include <vector>

#include "PocketKeeper.h"   // (SetChange: the store's "set", one shape)
#include "PocketSpot.h"
#include "types.h"

namespace PcStore
{
const int KeyMember = 0x01000000, KeySeat = 0x02000000, KeyIdMask = 0x00FFFFFF;
const melonDS::u32 PlaceParty = 0x400, PlaceBattleBox = 0x500, PlaceHand = 0x600;
const int BattleBoxSlots = 6, PageSeats = 16, RecordBytes = 136;

inline bool isMember(int key) { return key >= 0 && (key & ~KeyIdMask) == KeyMember; }
inline bool isSeat(int key) { return key >= 0 && (key & ~KeyIdMask) == KeySeat; }
inline bool isGame(int key) { return key >= 0 && key < int(PlaceBattleBox + BattleBoxSlots); }
inline bool isParty(int key) { return key >= int(PlaceParty) && key < int(PlaceParty) + 6; }
inline bool isBattleBox(int key) { return key >= int(PlaceBattleBox) && key < int(PlaceBattleBox) + BattleBoxSlots; }
inline int memberKey(melonDS::u32 id) { return KeyMember | int(id & KeyIdMask); }
inline melonDS::u32 memberId(int key) { return melonDS::u32(key & KeyIdMask); }
inline int seatKey(int place, int n) { return KeySeat | place << 12 | n; }
inline int seatPlace(int key) { return (key & KeyIdMask) >> 12; }

// The orders the page can show a Place in (duo_pocket::PcOrder's keys; the store remembers it)
enum class Order { Arrival, Dex, Level, Type, Name, Count };
const char* const OrderKeys[int(Order::Count)] = {"arrival", "dex", "level", "type", "name"};
const char* const OrderNames[int(Order::Count)] = {"Arrival", "Pokedex", "Level", "Type", "Name"};
inline Order orderNamed(const QString& key)
{
    for (int i = 0; i < int(Order::Count); i++) if (key == OrderKeys[i]) return Order(i);
    return Order::Arrival;
}

struct Place
{
    QString kind;   // duo_pocket's key ("meadow")
    int capacity = 0, count = 0;
};
// The player's words for a Place's kind
inline QString placeName(const QString& kind)
{
    if (kind == "meadow") return "Meadow";
    return kind.isEmpty() ? QString("Place") : kind.left(1).toUpper() + kind.mid(1);
}

enum class PageKind { Place, BattleBox, GameBox };
struct Page
{
    PageKind kind = PageKind::Place;
    int which = 0;          // the Place's number / the game box's number
    int index = 0, of = 1;  // this page of the Place's pages
    int cols() const { return kind == PageKind::Place ? 4 : kind == PageKind::BattleBox ? 3 : 6; }
    int rows() const { return kind == PageKind::Place ? 4 : kind == PageKind::BattleBox ? 2 : 5; }
    int cells() const { return cols() * rows(); }
    bool same(const Page& o) const { return kind == o.kind && which == o.which && index == o.index; }
};

// The pages, in order (above). `waitingBoxes` = the game boxes that hold someone.
inline std::vector<Page> buildPages(const std::vector<Place>& places, bool battleBoxPage, const std::vector<int>& waitingBoxes)
{
    std::vector<Page> out;
    for (int p = 0; p < int(places.size()); p++)
    {
        const int seats = std::max(places[p].capacity, places[p].count);
        const int of = std::max(1, (seats + PageSeats - 1) / PageSeats);
        for (int i = 0; i < of; i++) out.push_back({PageKind::Place, p, i, of});
    }
    if (battleBoxPage) out.push_back({PageKind::BattleBox, 0, 0, 1});
    for (int b : waitingBoxes) out.push_back({PageKind::GameBox, b, 0, 1});
    return out;
}

// What one cell of a Place's page is: a member (its key), an empty seat (its key) or past the
// Place's capacity (-1, greyed). `sorted` = the Place's members' keys in the order shown.
inline int placeCell(const Page& page, const Place& place, const std::vector<int>& sorted, int cell)
{
    const int n = page.index * PageSeats + cell;
    if (n < int(sorted.size())) return sorted[n];
    if (n < place.capacity) return seatKey(page.which, n);
    return -1;
}

enum class StepKind { Out, In, GiveBack, Edit, Release, Store };

// A game item as the store packs a thing it wants (duo_pocket's Thing::pack: the item bit, then
// the item's number; a material is its number alone): a store change's `want`
inline int ItemWant(int item) { return 0x8000 | item; }

struct Step
{
    StepKind kind = StepKind::Store;
    melonDS::u32 id = 0;           // the stored Pokemon (Out, Edit, Release, Store move)
    int place = 0;                 // the Place (In, Store move)
    int back = -1;                 // In, GiveBack: an empty game place to give it back to
    melonDS::u16 cmd = 0;          // the game's command (not Store)
    melonDS::u32 a0 = 0, a1 = 0, a2 = 0;
    std::vector<melonDS::u8> lend; // the record the hand gets first (Out, Edit, Release)
    QJsonObject change;            // Store: the store's change
    QString done;                  // the line shown when it went through
    bool toPartyEnd = false;       // Out to an empty party row: the party's end, as it is when sent
    PlaceSpot spot;                // In: where it stands on the island (a drop's); none: the island gives one
    melonDS::u32 with = 0;         // Store trade: the other stored Pokemon (they trade spots)
    bool quiet = false;            // Store: the island's own bookkeeping (its automatic spots): nothing
                                   // said, whether it went through or not

    // a Store step that moves stored Pokemon on the island: a move, a trade of spots, or one
    // given a job (it goes there): clearing a tile of the land (Pocket piece 4c-1), working a
    // machine or carrying along a route (4c-2); its Pokemon are on their way till it is done
    bool moves() const
    {
        const QString what = change["do"].toString();
        return kind == StepKind::Store
               && (what == "move" || what == "trade" || what == "clear" || what == "work_machine" || what == "add_route");
    }
    // the stored Pokemon this step reads or changes (a second step on it waits for none: refused)
    bool touches(melonDS::u32 member) const
    {
        if (kind == StepKind::Out || kind == StepKind::Edit || kind == StepKind::Release) return id == member;
        return moves() && (id == member || (with != 0 && with == member));
    }
};

// A change to the island's factory (Pocket piece 4c-2, duo_pocket_pc's place_machine ...
// remove_route: MenuPCIslandFactory.cpp makes them), the line said when it went through, and the
// stored Pokemon it sends to a job (work_machine's member, add_route's carrier; -1: none)
struct FactoryOrder
{
    QJsonObject change;
    QString done;
    qint64 member = -1;
};

inline QString hex(const std::vector<melonDS::u8>& bytes)
{
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(bytes.data()), int(bytes.size())).toHex());
}
inline std::vector<melonDS::u8> unhex(const QString& text)
{
    const QByteArray b = QByteArray::fromHex(text.toLatin1());
    return std::vector<melonDS::u8>(b.begin(), b.end());
}

// The store's half of a step the game carried out: `hand` = the hand's record after it,
// `handHolds` = a Pokemon is in it. Empty = nothing for the store (an Edit whose hand doesn't
// hold the Pokemon lent: never written over another).
inline QJsonObject storeHalf(const Step& s, const std::vector<melonDS::u8>& hand, bool handHolds)
{
    switch (s.kind)
    {
    case StepKind::Out:
        if (handHolds) return {{"do", "swap"}, {"id", double(s.id)}, {"mon", hex(hand)}};
        return {{"do", "take"}, {"id", double(s.id)}};
    case StepKind::In:
    {
        if (!handHolds) return {};
        QJsonObject o{{"do", "receive"}, {"place", s.place}, {"mon", hex(hand)}};
        if (s.spot.on()) o["spot"] = s.spot.json();
        return o;
    }
    case StepKind::GiveBack:
        return {};
    case StepKind::Edit:
        // (only the same Pokemon back: a record's first 4 bytes are its PID, never encrypted)
        if (!handHolds || hand.size() < 4 || s.lend.size() < 4 || !std::equal(hand.begin(), hand.begin() + 4, s.lend.begin())) return {};
        return PocketKeeper::SetChange(melonDS::u32(s.id), hand);
    case StepKind::Release:
        return {{"do", "take"}, {"id", double(s.id)}};
    case StepKind::Store:
        return s.change;
    }
    return {};
}
}  // namespace PcStore

#endif
