/*
    Duotone: the unit tests of what a screen says of a Pokemon's affixes (AffixLines.h; Duotone
    docs/MENUS.md "The affixes' grades and numbers"):
      - the engine's strengths and the tables' words as lines, the Veteran's type said, an id the
        tables don't have, a battle's view with and without numbers;
      - the EVs page's lines: only the affixes a stat feeds, and one that is at its most;
      - asking: the key held, an affix held, a click that stays and the next that ends it, a hold
        that doesn't stay, a touch that was lost, another Pokemon; a touch at a point, by the places
        the affixes were drawn at;
      - the words' room: the longer of plain and in numbers, the split under the text;
      - the line that says how: a key, a controller's button, no key set, a phone.

        cmake --build <build> --target duotone-affixlines-tests && <build>/duotone-affixlines-tests
        (Duotone: make emulator-affixlines-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include "AffixLines.h"

using namespace AffixLines;

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    printf("FAILED: %s\n", what.c_str());
}

void same(const QString& is, const QString& wanted, const std::string& what)
{
    check(is == wanted, what + ": \"" + is.toStdString() + "\", not \"" + wanted.toStdString() + "\"");
}

const char* Strengths = R"([
 {"id": 27, "name": "the Swift II", "detail": "Its Speed is 17.5% higher.", "split": "15% + 2.5% from Speed EVs",
  "now": "17.5%", "most": "20%", "grade": 2, "grades": 3, "ev_stats": ["spe"], "evs": 126, "numbers": []},
 {"id": 19, "name": "the %type% Veteran I", "detail": "Its %type% moves are 10% stronger.", "split": "",
  "now": "10%", "most": "10%", "grade": 1, "grades": 3, "ev_stats": ["atk", "spa"], "evs": 0, "numbers": []},
 {"id": 4, "name": "the Unshaken", "detail": "It stays calm.", "split": "",
  "now": "", "most": "", "grade": 1, "grades": 1, "ev_stats": ["hp"], "evs": 0, "numbers": []},
 {"id": 63, "name": "the New III", "detail": "Newer than the tables.", "split": "",
  "now": "", "most": "", "grade": 3, "grades": 3, "ev_stats": ["luck"], "evs": 0, "numbers": []}
])";

std::optional<Words> Tables(int id)
{
    if (id == 27) return Words{false, "common", "the Swift", "Its Speed is higher."};
    if (id == 19) return Words{false, "uncommon", "the %type% Veteran", "Its %type% moves are stronger."};
    if (id == 4) return Words{true, "rare", "the Unshaken", "It stays calm."};
    return std::nullopt;
}

void lines()
{
    const auto all = Read(Strengths, Tables, "Fire");
    check(all.size() == 4, "four affixes, four lines");
    if (all.size() != 4) return;
    same(all[0].shown(false).name, "the Swift", "without its grade");
    same(all[0].shown(false).text, "Its Speed is higher.", "the plain text");
    same(all[0].shown(false).split, "", "no numbers, no split");
    same(all[0].shown(true).name, "the Swift II", "with its grade");
    same(all[0].shown(true).split, "15% + 2.5% from Speed EVs", "the split");
    check(all[0].shown(true).numbers && !all[0].shown(false).numbers, "which of the two it is");
    check(!all[0].prefix && all[2].prefix && all[2].weight == "rare", "the tables' kind and weight");
    same(all[1].shown(false).name, "the Fire Veteran", "the Veteran's type, plain name");
    same(all[1].shown(false).text, "Its Fire moves are stronger.", "... plain text");
    same(all[1].shown(true).name, "the Fire Veteran I", "... name in numbers");
    same(all[1].shown(true).text, "Its Fire moves are 10% stronger.", "... detail");
    same(all[3].shown(false).name, "Affix 63", "an id the tables don't have");
    check(all[0].fedBy(3) && !all[0].fedBy(1) && all[1].fedBy(1) && all[1].fedBy(4), "the stats that feed it");
    check(all[3].evStats.empty(), "a stat we don't know is none");
    check(Read("", Tables, "").empty() && Read("nonsense", Tables, "").empty(), "no answer, no lines");
}

void evs()
{
    const auto all = Read(Strengths, Tables, "Fire");
    check(EvLines(all, 3) == QStringList{"The Swift: 17.5% now, 20% at most"}, "the Swift under Speed");
    check(EvLines(all, 1) == QStringList{"The Fire Veteran: 10%, the most it can be"}, "at its most");
    check(EvLines(all, 4) == EvLines(all, 1), "an affix of two stats is under both");
    check(EvLines(all, 0).isEmpty(), "one EVs don't move says nothing");
    check(EvLines(all, 2).isEmpty(), "a stat no affix has");
    check(EvLines(all, 3, 27, "+9 from the Swift") == QStringList{"+9 from the Swift · 17.5% now, 20% at most"}, "one that changes the stat: named once");
    check(EvLines(all, 1, 99, "+9 from another") == QStringList{"+9 from another", "The Fire Veteran: 10%, the most it can be"}, "one the EVs don't feed: first, alone");
    // of two stats only the higher counts (the engine names that one): the other says what it gains alone
    const auto stout = Read(R"([{"id": 28, "name": "the Stout II", "detail": "", "split": "", "now": "12%", "most": "15%",
                                 "grade": 2, "grades": 3, "ev_stats": ["def"], "evs": 100, "numbers": []}])",
                            [](int) { return Words{false, "common", "the Stout", ""}; }, "");
    check(EvLines(stout, 2, 28, "+7 from the Stout") == QStringList{"+7 from the Stout · 12% now, 15% at most"}, "the stat that counts");
    check(EvLines(stout, 5, 28, "+6 from the Stout") == QStringList{"+6 from the Stout"}, "the one that doesn't: what it gains, no numbers");
    check(EvLines(stout, 5).isEmpty(), "... and nothing when it gains nothing");
    auto two = all;
    two.push_back(all[0]);
    two.back().id = 98;
    check(EvLines(two, 3, 98, "+9 from it") == QStringList{"+9 from it · 17.5% now, 20% at most", "The Swift: 17.5% now, 20% at most"}, "it comes first, the others after");
}

// Affixes of several numbers, of which the EVs move one or none (the engine's lines; data of our own)
void severalNumbers()
{
    const auto all = Read(R"([
 {"id": 1, "name": "the Fixed III", "detail": "Ignores 15% of it. 50% damage through a shield.", "split": "",
  "now": "", "most": "", "grade": 3, "grades": 3, "ev_stats": [], "evs": 0, "numbers": [{"name": "a"}, {"name": "b"}]},
 {"id": 2, "name": "the Mixed II", "detail": "Heals 4.2%, or 8.3%. 47.5% chance to be cured.", "split": "40% + 7.5% from Sp. Def EVs",
  "now": "47.5%", "most": "55%", "grade": 2, "grades": 3, "ev_stats": ["spd"], "evs": 126, "numbers": [{"name": "a"}, {"name": "b"}, {"name": "c"}]}
])", [](int) { return Words{true, "rare", "the One", "It does much."}; }, "");
    check(all.size() == 2, "two affixes of several numbers");
    if (all.size() != 2) return;
    same(all[0].shown(true).text, "Ignores 15% of it. 50% damage through a shield.", "two numbers, none moved");
    same(all[0].shown(true).split, "", "... so no split");
    same(all[1].shown(true).split, "40% + 7.5% from Sp. Def EVs", "three numbers: the one that moves is split");
    for (int stat = 0; stat < 6; stat++)
        check(EvLines(all, stat) == (stat == 5 ? QStringList{"The One: 47.5% now, 55% at most"} : QStringList{}), "the EVs page has only the one that moves");
}

void view()
{
    const auto textOf = [](const QString& name) { return std::optional<Words>({name.startsWith("Touched"), "rare", name, "text of " + name}); };
    const QJsonArray names{"Touched by Dialga", "the Swift"};
    const auto foe = ReadView(names, {}, textOf);
    check(foe.size() == 2, "a foe's two");
    same(foe[1].shown(true).name, "the Swift", "a foe's grade is never said");
    same(foe[1].shown(true).text, "text of the Swift", "... nor its numbers");
    check(!foe[1].shown(true).numbers, "... and it says so");
    check(foe[0].prefix && !foe[1].prefix, "the tables' kind");
    const QJsonArray numbers{QJsonObject{{"name", "Touched by Dialga I"}, {"detail", "a"}},
                             QJsonObject{{"name", "the Swift III"}, {"detail", "b"}, {"split", "c"}}};
    const auto ours = ReadView(names, numbers, textOf);
    same(ours[0].shown(true).name, "Touched by Dialga I", "ours in numbers");
    same(ours[1].shown(true).split, "c", "... the split");
    same(ours[1].shown(false).name, "the Swift", "... plain without asking");
    // one that does nothing on this Pokemon now says so without asking too (a Prodigy at its last form)
    const QJsonArray idle{numbers[0], QJsonObject{{"name", "the Swift III"}, {"detail", "Nothing."}, {"text", "Nothing now."}}};
    const auto one = ReadView(names, idle, textOf);
    same(one[1].shown(false).text, "Nothing now.", "a battle's idle affix says so");
    same(one[0].shown(false).text, "text of Touched by Dialga", "... and the others keep the tables' words");
    const auto read = Read(R"([{"id": 27, "name": "the Swift II", "text": "Nothing now.", "detail": "Nothing now."}])",
                           [](int) { return std::optional<Words>({false, "rare", "the Swift", "It is faster."}); }, "");
    same(read[0].shown(false).text, "Nothing now.", "a screen's idle affix says so");
    // ... and the one that gave a move names it, and says which it is
    const auto mew = Read(R"([{"id": 50, "name": "Taught by Mew II", "text": "It knows Surf.", "detail": "It knows Surf.", "taught": 57}])",
                          [](int) { return std::optional<Words>({true, "common", "Taught by Mew", "It knows a move."}); }, "");
    same(mew[0].shown(false).text, "It knows Surf.", "the move's name without asking for numbers");
    check(mew[0].taught == 57 && read[0].taught == 0, "the move, on that affix only");
    check(!ReadView(names, {numbers[0]}, textOf)[0].shown(true).numbers, "numbers that don't fit the names aren't used");
    // a subtitle is the tables' alone, plain and in numbers
    const auto titled = [](const QString& name) { return std::optional<Words>({true, "rare", name, "text", name == "the Swift" ? "" : "Dialga's Champion"}); };
    const auto champion = ReadView(names, numbers, titled);
    same(champion[0].shown(false).subtitle, "Dialga's Champion", "a subtitle");
    same(champion[0].shown(true).subtitle, "Dialga's Champion", "... in numbers too");
    check(champion[1].shown(false).subtitle.isEmpty() && champion[1].shown(true).subtitle.isEmpty(), "most have none");
    const auto byId = Read(R"([{"id": 27, "name": "Chronomancer II", "detail": "a"}])",
                           [](int) { return std::optional<Words>({true, "rare", "Chronomancer", "b", "Dialga's Champion"}); }, "");
    check(byId[0].shown(false).subtitle == "Dialga's Champion" && byId[0].shown(true).subtitle == "Dialga's Champion", "a screen's by its id");
}

void asking()
{
    Asked a;
    check(!a.numbers(0) && !a.numbers(-1), "at first plain");
    a.setHeld(true);
    check(a.numbers(0) && a.numbers(5), "the key held: all of them");
    a.setHeld(false);
    check(!a.numbers(0), "let go: plain");

    a.press(1, 1000);
    check(a.numbers(1) && !a.numbers(0), "an affix held shows its own at once");
    check(!a.heldLong(1000 + Asked::TapMs - 1) && a.heldLong(1000 + Asked::TapMs), "held long enough to be no click");
    check(a.release(false, 1000 + Asked::TapMs), "one was pressed");
    check(!a.numbers(1), "a hold ends when it is let go");
    check(!a.release(false, 1500) && !a.heldLong(9000), "none is pressed any more");

    a.press(1, 2000);
    a.release(false, 2100);
    check(a.numbers(1), "a click stays");
    a.press(0, 3000);
    a.release(false, 3100);
    check(a.numbers(0) && !a.numbers(1), "a click on another moves there");
    a.press(0, 4000);
    a.release(false, 4100);
    check(!a.numbers(0), "the second click ends it");

    a.press(2, 5000);
    check(a.release(true, 5050), "a lost touch was on one");
    check(!a.numbers(2), "... and is no click");
    a.press(2, 6000);
    a.release(true, 9000);
    check(!a.numbers(2) && !a.heldLong(9999), "a lost hold ends too");
    a.toggle(2);
    a.press(2, 7000);
    a.release(true, 7050);
    check(a.numbers(2), "a lost touch leaves what a click had opened");
    a.press(1, 8000);
    a.reset();
    check(!a.numbers(2) && !a.numbers(1) && a.pressedOn() < 0, "another Pokemon starts plain");
}

void places()
{
    Asked a;
    check(a.at({5, 5}) == -1 && !a.press(QPointF(5, 5), 0), "nothing drawn, nothing to press");
    a.setPlaces({QRectF(0, 0, 10, 10), QRectF(), QRectF(0, 20, 10, 10)});
    check(a.at({5, 5}) == 0 && a.at({5, 25}) == 2, "the one under the point");
    check(a.at({0, 0}) == 0 && a.at({5, 15}) == -1, "between them: none");
    check(a.press(QPointF(5, 25), 1000) && a.numbers(2), "pressed by its place");
    check(!a.press(QPointF(50, 50), 1100) && a.pressedOn() < 0, "a press beside them all is on none");
    a.press(QPointF(5, 25), 2000);
    a.release(false, 2100);
    a.setPlaces({});
    check(a.numbers(2) && a.at({5, 25}) == -1, "drawn no more: what was open stays, but nothing takes the touch");
}

void room()
{
    // (a line for every ten letters, ten high)
    const auto height = [](const QString& words) { return qreal((words.size() + 9) / 10 * 10); };
    Line l;
    l.plain = {"the One", "It does a great deal.", {}, false};          // 21 letters: 30
    l.numbered = {"the One II", "It does 5%.", "4% + 1%", true};         // 20, and 10 for the split
    check(WordsHeight(l.shown(false), height, 1) == 30 && WordsHeight(l.shown(true), height, 1) == 31, "the text, the gap, the split");
    check(WordsHeight(l, height, 1) == 31 && WordsHeight(l, height) == 30, "the longer of the two");
    l.plain.text += " And more, and more.";
    check(WordsHeight(l, height, 1) == 50, "... whichever it is");
    check(WordsHeight(Shown{}, height, 1) == 0, "no words, no room");

    std::vector<std::pair<QRectF, QString>> drawn;
    const auto draw = [&](const QRectF& at, const QString& words, bool split) { drawn.push_back({at, split ? "split: " + words : words}); };
    const QRectF r(5, 100, 50, 80);
    PaintWords(r, l.shown(true), height, draw, 1);
    check(drawn.size() == 2 && drawn[0] == std::make_pair(r, QString("It does 5%.")), "the text from the top");
    check(drawn.size() == 2 && drawn[1] == std::make_pair(QRectF(5, 121, 50, 59), QString("split: 4% + 1%")), "the split under it");
    drawn.clear();
    PaintWords(r, l.shown(false), height, draw, 1);
    check(drawn.size() == 1, "no split, nothing under it");
    Shown titled{"the One", "It does 5%.", "4% + 1%", true};
    titled.subtitle = "The first";
    check(WordsHeight(titled, height, 1) == 41, "a subtitle's line over the text");
    drawn.clear();
    PaintWords(r, titled, height, draw, 1);
    check(drawn.size() == 3 && drawn[0] == std::make_pair(r, QString("split: The first")) && drawn[1] == std::make_pair(QRectF(5, 110, 50, 70), QString("It does 5%."))
              && drawn[2] == std::make_pair(QRectF(5, 131, 50, 49), QString("split: 4% + 1%")), "the subtitle, the text, the split");
}

void help()
{
    Key k;
    k.hint.name = "Shift";
    same(HelpFor(k, "an affix").full(), "Hold Shift: numbers", "a key");
    same(HelpFor(k, "a Pokémon", "affixes").full(), "Hold Shift: affixes", "... for a screen that shows more than numbers");
    k.hint.name = "";
    check(HelpFor(k, "an affix").full().contains("Keys page"), "no key set: where to choose one");
    same(HelpFor(k, "a Pokémon", "affixes").full(), "Affixes: choose a key on the Keys page", "... for a screen that shows more than numbers");
    k.phone = true;
    same(HelpFor(k, "an affix").full(), "Hold an affix: numbers", "a phone");
    k.hint.device = KeyBindings::Controller;
    same(HelpFor(k, "an affix").full(), "Hold an affix: numbers", "... with a controller and no name for its button (Android)");
    k.hint.device = KeyBindings::Keyboard;
    k.hint.name = "Shift";
    same(HelpFor(k, "a card").full(), "Hold a card: numbers", "a phone has no Shift");
    k.hint = {KeyBindings::Controller, "Left stick click", {"l3"}, KeyBindings::PadStyle::PlayStation};
    for (const bool phone : {true, false})
    {
        k.phone = phone;
        const Help h = HelpFor(k, "an affix");
        check(h.pictures.size() == 1 && h.style == KeyBindings::PadStyle::PlayStation, "a controller's picture");
        same(h.before + "|" + h.what + "|" + h.after, "Hold|Left stick click|: numbers", "... and the words on its two sides");
        same(h.full(), "Hold Left stick click: numbers", "... all in words");
    }
    k.hint.pictures.clear();
    same(HelpFor(k, "an affix").full(), "Hold Left stick click: numbers", "a button without a picture");
    k.hint.name = "";
    check(HelpFor(k, "an affix").full().contains("Keys page"), "a controller with no button set");
    check(HelpFor(k, "an affix").drawn().contains(QString("the%1Keys%1page").arg(QChar(0xA0))), "drawn, the page's name stays on one line");
}
}

int main()
{
    lines();
    evs();
    severalNumbers();
    view();
    asking();
    places();
    room();
    help();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
