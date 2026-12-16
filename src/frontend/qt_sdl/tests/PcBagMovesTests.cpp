/*
    Duotone: the Crate Terminal's item moves' unit tests (MenuPCBagMoves.h; Duotone
    docs/POCKET_DIMENSION.md "Built: 4c-3b branch 2", "Review fixes"). BagMoves alone, against a
    store written here (a StoreDoor that keeps the changes it was asked for and answers as told):
      - a take out: all fits; part fits (the rest back to the Crates, "it stays" counted by what
        stayed, not by lines); the game refusing (all back; a full Bag said as no room, another
        refusal in its words); the Crates giving none (no game half);
      - a put in: the store takes what the game took; the store refusing (not_writable): an Undo
        back into the Bag, said in the store's words, never as "can't go in your Crates"; the
        Undo failing or never sent: lost, said loudly;
      - the game's count out of range: logged, the game's count kept (nothing doubled by a clamp);
      - a dropped batch (a Pokemon held in the hand): every move ends, the batch says its line.

        cmake --build <build> --target duotone-pcbag-tests && <build>/duotone-pcbag-tests
        (Duotone: make emulator-pcbag-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <QJsonArray>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

#include "IRONMENU_reader.h"
#include "MenuPCBagMoves.h"

using namespace PcPage;
using namespace IronMailbox::Menu;
using Way = BagMove::Way;

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what.c_str());
}
void checkSaid(const std::optional<QString>& said, const QString& want, const std::string& what)
{
    check(said.has_value() && *said == want, what + ": said \"" + (said ? said->toStdString() : std::string("(nothing)")) + "\"");
}

const int Potion = 17, Ball = 4, Berry = 155;

QString Name(int item)
{
    if (item == Potion) return "Potion";
    if (item == Ball) return "Poke Ball";
    if (item == Berry) return "Oran Berry";
    return QString("Item %1").arg(item);
}

// A store written for the tests: each change kept; take_from_crates gives `give` (or refuses with
// `takeError`), put_in refuses with `putError` when set, everything else is ok
struct FakeStore
{
    std::vector<QJsonObject> asked;
    int give = -1;            // -1: what was asked
    QString takeError, putError;

    StoreDoor door()
    {
        return [this](const QJsonObject& c) -> QJsonObject {
            asked.push_back(c);
            const QString what = c["do"].toString();
            if (what == "take_from_crates")
            {
                if (!takeError.isEmpty()) return {{"ok", false}, {"error", takeError}};
                return {{"ok", true}, {"count", give < 0 ? c["count"].toInt() : give}};
            }
            if (what == "put_in" && !putError.isEmpty()) return {{"ok", false}, {"error", putError}};
            return {{"ok", true}, {"left", 0}};
        };
    }
    // how many of `what` the store was asked to move in all
    int total(const char* what) const
    {
        int n = 0;
        for (const QJsonObject& c : asked) if (c["do"].toString() == what) n += c["count"].toInt();
        return n;
    }
};

BagEnd Moved(int n) { return {BagEnd::Kind::Moved, n}; }
BagEnd Refused(int why) { return {BagEnd::Kind::Refused, why}; }
const BagEnd Dropped{BagEnd::Kind::Dropped, 0};

void testTakeOutAllFits()
{
    FakeStore s;
    auto steps = BagMoves::batch({{Ball, 3, Way::Out}});
    const BagMoves::Begun b = BagMoves::begin(s.door(), steps[0], Name);
    check(b.send && b.cmd == CmdPcBagAdd && b.a0 == melonDS::u32(Ball) && b.a1 == 3, "take out: the store first, then CmdPcBagAdd(item, took)");
    check(s.total("take_from_crates") == 3 && s.asked[0]["want"].toInt() == (0x8000 | Ball), "take out: take_from_crates with the item's packed want");
    const BagMoves::Ended e = BagMoves::end(s.door(), steps[0], Moved(3), Name);
    check(s.total("return_to_crates") == 0, "take out: all fitted, nothing back");
    checkSaid(e.said, "Into your Bag: Poke Ball ×3.", "take out all");
}

void testCollectAllStaysCountsWhatStayed()
{
    // three kinds, one Potion with no room: "it stays" (one item stayed), never "they stay"
    FakeStore s;
    auto steps = BagMoves::batch({{Ball, 3, Way::Out}, {Potion, 5, Way::Out}, {Berry, 2, Way::Out}});
    std::optional<QString> said;
    const int got[3] = {3, 4, 2};
    for (int i = 0; i < 3; i++)
    {
        BagMoves::begin(s.door(), steps[i], Name);
        const BagMoves::Ended e = BagMoves::end(s.door(), steps[i], Moved(got[i]), Name);
        check(i == 2 || !e.said, "collect all: only the last move says the batch's line");
        said = e.said;
    }
    check(s.total("return_to_crates") == 1, "collect all: the one Potion the Bag didn't take goes back");
    checkSaid(said, "Into your Bag: Poke Ball ×3, Potion ×4, Oran Berry ×2. No room in your Bag for Potion ×1: it stays in your Crates.",
              "collect all, one stayed");

    FakeStore t;
    auto two = BagMoves::batch({{Ball, 3, Way::Out}, {Potion, 5, Way::Out}});
    BagMoves::begin(t.door(), two[0], Name);
    BagMoves::end(t.door(), two[0], Moved(1), Name);
    BagMoves::begin(t.door(), two[1], Name);
    checkSaid(BagMoves::end(t.door(), two[1], Moved(5), Name).said,
              "Into your Bag: Poke Ball ×1, Potion ×5. No room in your Bag for Poke Ball ×2: they stay in your Crates.", "two stayed: they stay");
}

void testTakeOutRefused()
{
    FakeStore s;
    auto steps = BagMoves::batch({{Potion, 5, Way::Out}});
    BagMoves::begin(s.door(), steps[0], Name);
    checkSaid(BagMoves::end(s.door(), steps[0], Refused(WhyPcBagFull), Name).said, "No room in your Bag for Potion ×5: they stay in your Crates.",
              "a full Bag: all back, said as no room");
    check(s.total("return_to_crates") == 5, "a full Bag: all 5 back into the Crates");

    FakeStore t;
    auto other = BagMoves::batch({{Potion, 5, Way::Out}});
    BagMoves::begin(t.door(), other[0], Name);
    checkSaid(BagMoves::end(t.door(), other[0], Refused(WhyPcNotOnIsland), Name).said,
              "Use the Pocket Key to take things out of your Crates or put them in.", "the game's WhyPcNotOnIsland in its words");
    check(t.total("return_to_crates") == 5, "refused: all back into the Crates");
}

void testCratesGiveNone()
{
    FakeStore s;
    s.takeError = "not_enough";
    auto steps = BagMoves::batch({{Potion, 5, Way::Out}});
    const BagMoves::Begun b = BagMoves::begin(s.door(), steps[0], Name);
    check(!b.send, "none in the Crates: no game half");
    checkSaid(b.said, "Your Crates don't hold Potion any more.", "none in the Crates");
}

void testPutIn()
{
    FakeStore s;
    auto steps = BagMoves::batch({{Potion, 10, Way::In}});
    const BagMoves::Begun b = BagMoves::begin(s.door(), steps[0], Name);
    check(b.send && b.cmd == CmdPcBagSub && b.a1 == 10 && s.asked.empty(), "put in: the game first (CmdPcBagSub), the store nothing yet");
    const BagMoves::Ended e = BagMoves::end(s.door(), steps[0], Moved(7), Name);
    check(s.total("put_in") == 7, "put in: the store gets exactly what the game took");
    checkSaid(e.said, "Into your Crates: Potion ×7.", "put in");
}

void testPutInStoreRefused()
{
    // the store can't be written after the Bag gave: an Undo back into the Bag, said in the
    // store's words (not the game's "can't go in your Crates")
    FakeStore s;
    s.putError = "not_writable";
    auto steps = BagMoves::batch({{Potion, 3, Way::In}});
    BagMoves::begin(s.door(), steps[0], Name);
    BagMoves::Ended e = BagMoves::end(s.door(), steps[0], Moved(3), Name);
    check(!e.said, "store refused: the batch waits for its Undo");
    check(e.undo && e.undo->move.way == Way::Undo && e.undo->move.count == 3 && e.undo->move.item == Potion, "store refused: an Undo of the 3");
    BagStep undo = *e.undo;
    const BagMoves::Begun b = BagMoves::begin(s.door(), undo, Name);
    check(b.send && b.cmd == CmdPcBagAdd && b.a1 == 3, "the Undo: CmdPcBagAdd(item, 3), no store half first");
    e = BagMoves::end(s.door(), undo, Moved(3), Name);
    checkSaid(e.said, "Your Crates couldn't take Potion ×3 (the Pocket Dimension can't be changed just now): they stay in your Bag.",
              "a put in the store refused");
    check(e.said && !e.said->contains("can't go in your Crates"), "never said as the game's WhyPcCantStore");

    // the Undo refused by the game, or never sent: lost, said loudly
    for (const BagEnd how : {Refused(WhyPcBagFull), Dropped})
    {
        FakeStore t;
        t.putError = "not_writable";
        auto one = BagMoves::batch({{Potion, 1, Way::In}});
        BagMoves::begin(t.door(), one[0], Name);
        BagStep u = *BagMoves::end(t.door(), one[0], Moved(1), Name).undo;
        if (how.kind != BagEnd::Kind::Dropped) BagMoves::begin(t.door(), u, Name);
        const QString said = BagMoves::end(t.door(), u, how, Name).said.value_or(QString());
        check(said.contains("Potion ×1 couldn't go back into your Bag: please report this."), "an Undo that failed: lost, said: " + said.toStdString());
    }
}

void testCountOutOfRange()
{
    // the game says more than the Crates gave: nothing goes back (a clamp would have hidden it)
    FakeStore s;
    auto steps = BagMoves::batch({{Ball, 3, Way::Out}});
    BagMoves::begin(s.door(), steps[0], Name);
    checkSaid(BagMoves::end(s.door(), steps[0], Moved(5), Name).said, "Into your Bag: Poke Ball ×5.", "a count past what was given: the game's");
    check(s.total("return_to_crates") == 0, "a count past what was given: nothing back");

    // the game took more out of the Bag than asked: all of it goes into the Crates
    FakeStore t;
    auto in = BagMoves::batch({{Potion, 2, Way::In}});
    BagMoves::begin(t.door(), in[0], Name);
    BagMoves::end(t.door(), in[0], Moved(4), Name);
    check(t.total("put_in") == 4, "a put in past what was asked: the game's count goes in");
}

void testDroppedBatch()
{
    // a Pokemon held in the hand: every move ends unsent, and the batch still says its line
    FakeStore s;
    auto steps = BagMoves::batch({{Ball, 3, Way::Out}, {Potion, 2, Way::Out}, {Berry, 1, Way::In}});
    std::optional<QString> said;
    for (BagStep& st : steps) said = BagMoves::end(s.door(), st, Dropped, Name).said;
    check(s.asked.empty(), "dropped: the store never asked");
    checkSaid(said, "A Pokemon is held in the PC: nothing more could be moved.", "a dropped batch");

    // part sent, then dropped
    FakeStore t;
    auto mixed = BagMoves::batch({{Ball, 3, Way::Out}, {Potion, 2, Way::Out}});
    BagMoves::begin(t.door(), mixed[0], Name);
    BagMoves::end(t.door(), mixed[0], Moved(3), Name);
    checkSaid(BagMoves::end(t.door(), mixed[1], Dropped, Name).said, "Into your Bag: Poke Ball ×3. A Pokemon is held in the PC: nothing more could be moved.",
              "a batch dropped half-way");
}
}  // namespace

int main()
{
    try
    {
        testTakeOutAllFits();
        testCollectAllStaysCountsWhatStayed();
        testTakeOutRefused();
        testCratesGiveNone();
        testPutIn();
        testPutInStoreRefused();
        testCountOutOfRange();
        testDroppedBatch();
    }
    catch (const std::exception& e)
    {
        printf("the tests broke: %s\n", e.what());
        return 1;
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
