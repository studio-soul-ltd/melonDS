/*
    Duotone: the button label fit's unit tests (MenuLabelFit.h; Duotone docs/MENUS.md "Gadgets",
    card ifss81pm):
      - a label that fits is shown whole, unchanged;
      - a longer one keeps its start (the name: "Mine · 20 Stone…") and ends in "…", never wider
        than its room, and as long as the room allows;
      - trailing spaces before the "…" are dropped ("Mine…", not "Mine …");
      - a room for "…" alone gives "…"; a room smaller than that gives nothing;
      - wide letters (a stand-in where "★" is three units) are measured as they are.

        cmake --build <build> --target duotone-labelfit-tests && <build>/duotone-labelfit-tests
        (Duotone: make emulator-labelfit-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QString>

#include "MenuLabelFit.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (!ok)
    {
        g_failed++;
        printf("FAIL %s\n", what.c_str());
    }
}

// one unit a letter (the stand-in font), "★" three
double units(const QString& s)
{
    double w = 0;
    for (QChar ch : s) w += ch == QChar(0x2605) ? 3 : 1;
    return w;
}

std::string str(const QString& s) { return s.toStdString(); }

void testFits()
{
    const QString label = "Sawmill · 10 Wood";
    check(MenuLabel::Fit(label, units(label), units) == label, "a label exactly its room's width is whole");
    check(MenuLabel::Fit(label, 100, units) == label, "a label in a wide room is whole");
}

void testShortened()
{
    const QString label = "Mine · 20 Stone (0 of 20), 10 Planks (0 of 10) · needs 3 badges";
    for (int room = 2; room < int(units(label)); room++)
    {
        const QString got = MenuLabel::Fit(label, room, units);
        check(units(got) <= room, "room " + std::to_string(room) + ": " + str(got) + " fits");
        check(got.endsWith(MenuLabel::Ellipsis()), "room " + std::to_string(room) + ": " + str(got) + " ends in the mark");
        const QString head = got.left(got.size() - 1);
        check(label.startsWith(head), "room " + std::to_string(room) + ": " + str(got) + " is the label's start");
        check(!head.endsWith(' '), "room " + std::to_string(room) + ": no space before the mark");
        // as long as the room allows: one more letter wouldn't fit (spaces dropped don't count)
        QString longer = label.left(head.size() + 1);
        while (longer.size() < label.size() && longer.back().isSpace()) longer = label.left(longer.size() + 1);
        check(units(longer + MenuLabel::Ellipsis()) > room || longer.size() >= label.size(),
              "room " + std::to_string(room) + ": " + str(got) + " is the longest start that fits");
    }
    check(MenuLabel::Fit(label, 8, units).startsWith("Mine"), "a small room keeps the name");
    check(MenuLabel::Fit(label, 7, units) == "Mine ·…", "room 7: the name and the dot");
    check(MenuLabel::Fit(label, 6, units) == "Mine…", "room 6: the space before the mark dropped");
}

void testTiny()
{
    check(MenuLabel::Fit("Kiln", 1, units) == MenuLabel::Ellipsis(), "a room for the mark alone gives the mark");
    check(MenuLabel::Fit("Kiln", 0.5, units).isEmpty(), "a room smaller than the mark gives nothing");
    check(MenuLabel::Fit("", 0, units).isEmpty(), "an empty label stays empty");
}

void testWideLetters()
{
    const QString label = QString("Pidove  ") + QString(4, QChar(0x2605));   // "Pidove  ★★★★"
    const QString got = MenuLabel::Fit(label, 12, units);
    check(units(got) <= 12, "stars measured wide: " + str(got) + " fits 12");
    check(got.startsWith("Pidove"), "stars measured wide: the name kept");
}
}  // namespace

int main()
{
    testFits();
    testShortened();
    testTiny();
    testWideLetters();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
