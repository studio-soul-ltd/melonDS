/*
    Duotone: the cards' row pager's unit tests (MenuPCIslandPager.h; Duotone docs/POCKET_DIMENSION.md
    "Built: Build's rows a page at a time", card ssq33dpt):
      - a list that fits its room is shown whole, no More;
      - a longer list: never more rows than the room (the rows' hit ids stay in the card's range
        for rows, whatever the catalog grows to), More last, each page one fewer of the list;
      - More's pages reach every row once and come back to the first; a smaller room (a phone's
        window) still reaches every row; the least room is one row and More;
      - another list starts on its first page.

        cmake --build <build> --target duotone-pager-tests && <build>/duotone-pager-tests
        (Duotone: make emulator-pager-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <functional>
#include <set>
#include <string>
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

std::vector<Row> Page(RowPager& pager, int n, int room, int list = 0)
{
    return pager.page(List(n), room, list, [](const QString& words, std::function<void()> next) { return Row{words, std::move(next)}; });
}

bool IsMore(const Row& r)
{
    return r.label.startsWith("More (");
}

void testFits()
{
    RowPager pager;
    const auto rows = Page(pager, 8, 8);
    check(rows.size() == 8, "eight offers in a room of eight: all of them");
    check(!IsMore(rows.back()), "and no More");
}

// every row of a list of `n` reached through More in a room of `room`, each page within the room
void reachesAll(int n, int room)
{
    RowPager pager;
    std::set<QString> seen;
    const std::string at = std::to_string(n) + " offers, room " + std::to_string(room);
    for (int turn = 0; turn < n + 1; turn++)
    {
        const auto rows = Page(pager, n, room);
        check(int(rows.size()) <= std::max(room, RowPager::RoomLeast), at + ": a page keeps to its room");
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
        RowPager pager;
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
    RowPager pager;
    Page(pager, 9, 8, 1).back().choose();
    check(Page(pager, 9, 8, 1).front().label == "Offer 7", "the same list keeps its page");
    check(Page(pager, 9, 8, 2).front().label == "Offer 0", "another list starts on its first page");
    pager.reset();
    check(Page(pager, 9, 8, 2).front().label == "Offer 0", "reset: the first page");
}
}  // namespace

int main()
{
    testFits();
    testOutgrown();
    testAnotherList();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
