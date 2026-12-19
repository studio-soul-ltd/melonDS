/*
    Duotone: the cards' row pager's unit tests (MenuPCIslandPager.h; Duotone docs/POCKET_DIMENSION.md
    "Built: Build's rows a page at a time", card ssq33dpt):
      - a list that fits its room is shown whole, no More;
      - a longer list: never more rows than the room (the rows' hit ids stay in the card's range
        for rows, whatever the catalog grows to), More last, each page one fewer of the list;
      - More's pages reach every row once and come back to the first; a smaller room (a phone's
        window) still reaches every row; the least room is one row and More;
      - another list starts on its first page;
      - a page turned stays turned when the same list is asked at another room (card ssq33dpt's
        review H1: a paint measuring at room 8 reset a short list's page, so More did nothing on
        a small window); a list keyed by a tuple (the factory card's) compares whole.

        cmake --build <build> --target duotone-pager-tests && <build>/duotone-pager-tests
        (Duotone: make emulator-pager-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <functional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include <QString>

#include "MenuPCIslandPager.h"

using namespace PcPage;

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

// a row as a card's: its words and what choosing it does (More's: the next page)
struct Row
{
    QString label;
    std::function<void()> choose;
};

std::vector<Row> List(int n)
{
    std::vector<Row> out;
    for (int i = 0; i < n; i++) out.push_back({QString("Offer %1").arg(i), {}});
    return out;
}

std::vector<Row> Page(RowPager<int>& pager, int n, int room, int list = 0)
{
    return pager.page(List(n), room, list, [](const QString& words, std::function<void()> next) { return Row{words, std::move(next)}; });
}

bool IsMore(const Row& r)
{
    return r.label.startsWith("More (");
}

void testFits()
{
    RowPager<int> pager;
    const auto rows = Page(pager, 8, 8);
    check(rows.size() == 8, "eight offers in a room of eight: all of them");
    check(!IsMore(rows.back()), "and no More");
}

// every row of a list of `n` reached through More in a room of `room`, each page within the room
void reachesAll(int n, int room)
{
    RowPager<int> pager;
    std::set<QString> seen;
    const std::string at = std::to_string(n) + " offers, room " + std::to_string(room);
    for (int turn = 0; turn < n + 1; turn++)
    {
        const auto rows = Page(pager, n, room);
        check(int(rows.size()) <= std::max(room, RowPager<int>::RoomLeast), at + ": a page keeps to its room");
        check(!rows.empty() && IsMore(rows.back()), at + ": More last");
        for (size_t i = 0; i + 1 < rows.size(); i++) check(!IsMore(rows[i]), at + ": More only last");
        for (size_t i = 0; i + 1 < rows.size(); i++) seen.insert(rows[i].label);
        if (int(seen.size()) == n) break;
        rows.back().choose();
    }
    check(int(seen.size()) == n, at + ": every offer on some page");
    // the page after the last is the first again
    bool back = false;
    for (int turn = 0; turn < n + 1 && !back; turn++)
    {
        Page(pager, n, room).back().choose();
        back = Page(pager, n, room).front().label == "Offer 0";
    }
    check(back, at + ": More comes back to the first page");
}

void testOutgrown()
{
    // (the Kiln was the ninth offer in a room of eight: its hit id ran into BuildOn's)
    reachesAll(9, 8);
    {
        RowPager<int> pager;
        const auto first = Page(pager, 9, 8);
        check(first.size() == 8 && first.back().label == "More (1–7 of 9)", "nine in eight: seven and More (1–7 of 9)");
        first.back().choose();
        const auto second = Page(pager, 9, 8);
        check(second.size() == 3 && second[1].label == "Offer 8" && second.back().label == "More (8–9 of 9)",
              "the next page: the eighth and ninth (the Kiln), and More (8–9 of 9)");
    }
    reachesAll(20, 8);
    reachesAll(9, 4);   // (a phone's window)
    reachesAll(9, 1);   // (less than the least: one row and More)
}

void testAnotherList()
{
    RowPager<int> pager;
    Page(pager, 9, 8, 1).back().choose();
    check(Page(pager, 9, 8, 1).front().label == "Offer 7", "the same list keeps its page");
    check(Page(pager, 9, 8, 2).front().label == "Offer 0", "another list starts on its first page");
    pager.reset();
    check(Page(pager, 9, 8, 2).front().label == "Offer 0", "reset: the first page");
}
void testPageKeptAcrossRooms()
{
    // six rows on a window with room for five: More, then the same list asked at room 8 (a
    // measure) and at room 5 again (the paint) shows the second page
    RowPager<int> pager;
    Page(pager, 6, 5).back().choose();
    Page(pager, 6, 8);
    const auto second = Page(pager, 6, 5);
    check(second.front().label == "Offer 4" && second.back().label == "More (5–6 of 6)",
          "the page turned stays turned when the list is asked at another room");
    // every row of a short list reached at a small room
    for (int n = 4; n <= 8; n++) reachesAll(n, 3);
    // a shrunk list (the second page starts at the fifth; three rows now): back to its first page
    check(Page(pager, 3, 5).front().label == "Offer 0", "a list shorter than the page's first: the first page");
}

void testTupleKey()
{
    using Key = std::tuple<int, int>;
    RowPager<Key> pager;
    const auto more = [](const QString& words, std::function<void()> next) { return Row{words, std::move(next)}; };
    pager.page(List(9), 8, Key{1, 2}, more).back().choose();
    check(pager.page(List(9), 8, Key{1, 2}, more).front().label == "Offer 7", "the same key keeps its page");
    check(pager.page(List(9), 8, Key{2, 1}, more).front().label == "Offer 0", "a key differing anywhere: the first page");
}
}  // namespace

int main()
{
    testFits();
    testOutgrown();
    testAnotherList();
    testPageKeptAcrossRooms();
    testTupleKey();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
