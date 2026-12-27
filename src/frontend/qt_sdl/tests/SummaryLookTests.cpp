/*
    Duotone: a Pokemon's summary in the new look (SummaryLook.h, MonShapes.h; Duotone docs/UI_LOOK_BUILD.md): its
    page alone, without a game behind it:
      - every tab, button, marking, move, affix and party place has its place to tap, inside the window at every
        size, none too near another for a finger; what isn't there has none;
      - everything the page says is on it, and in a piece's key: whatever changes alone changes the picture;
      - the Pokemon's next frame draws the Pokemon alone; a marking the markings' side alone;
      - affixes up to eight, with long words, stay on their table;
      - what one paint keeps stays within what a screen may.

        cmake --build <build> --target duotone-summarylook-tests && [DUO_ROM=<ROM>] <build>/duotone-summarylook-tests
        (Duotone: make emulator-look-test)

    With DUO_MOCKUPS = the mock-ups' art folder the Pokemon and items have the game's pictures, and
    DUO_LOOK_PICTURES = a folder gets the approved pictures' own states to lay beside them. Prints each failure
    and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <functional>

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "MenuPictures.h"
#include "SummaryLook.h"

namespace
{
using Tab = SummaryView::Tab;

QImage pokemon(const QString& name) { return fromMockups("../a-pi-" + name, QSize(32, 32)); }

// The approved pictures' Tepig
SummaryView tepig(Tab tab)
{
    SummaryView v;
    v.tab = tab;
    v.figure = MonFigure::Of(fromMockups("../a-sp-tepig", QSize(33, 39)));
    v.plate.ball = item(4);
    v.plate.name = v.plate.species = "Tepig";
    v.plate.gender = 0;
    v.plate.before = "Lit by Victini";
    v.plate.behind = "the Swift";
    v.plate.level = 7;
    v.plate.rarity = 2;
    v.ability = "Blaze";
    v.abilityWords = "Powers up Fire-type moves in a pinch.";
    v.item = "Oran Berry";
    v.itemPicture = item(155);
    v.itemWords = "Held: it restores 10 HP when its HP is low.";
    constexpr const char* Party[] = {"tepig", "cottonee", "riolu", "pidove", "lillipup"};
    for (int i = 0; i < 5; i++) v.party[i] = {true, false, pokemon(Party[i])};
    v.count = 5;
    v.credit = "Sprite and animation: the original game.";
    return v;
}

SummaryView info()
{
    SummaryView v = tepig(Tab::Info);
    v.facts = {{"Dex No.", "004"}, {"Type"}, {"OT", "Nate", UiInks::Name}, {"ID No.", "29958"}, {"Nature", "Gentle", UiInks::Name, "+SpD -Def"}, {"Met in", "Aspertia City", UiInks::Name},
               {"Met on", "21 Nov 2026"}, {"Met at", "Lv. 5"}, {"Trait", "Highly curious"}, {"Pokérus", "None"}};
    v.facts[1].signs[0] = GameData::TypeIcon(9);
    v.exp = {{"Exp. Points", "302"}, {"To Next Lv.", "12"}};
    v.cap = "Cap Lv. 17";
    v.until = "until Cheren is beaten";
    v.expNow = 72;
    v.expMost = 100;
    v.stats = {SummaryView::Stat{"HP", "26 / 26", "", 0, 4}, {"Attack", "14", "", 0, 8}, {"Defense", "9", "", -1, 0}, {"Sp. Atk", "12", "", 0, 0}, {"Sp. Def", "12", "", 1, 0}, {"Speed", "11", "", 0, 0}};
    v.hp = v.maxHp = 26;
    v.evs = "12 / 510";
    v.ivs = "31 in every stat";
    v.markings = 8;
    return v;
}

// All that Info can have to say at once
SummaryView fullInfo()
{
    SummaryView v = info();
    v.plate.shiny = true;
    v.plate.before = "Spurred by Terrakion";
    v.plate.behind = "the Shieldbearer";
    v.facts[1].signs[1] = GameData::TypeIcon(2);
    v.facts[5].label = "Hatched in";
    v.facts[7] = {"Egg from", "Pokémon Day Care", UiInks::Name, "21 Nov 2026"};
    v.exp[0].more = "+1204 banked";
    v.exp[1].value = "held at the cap";
    v.cap = "Capped";
    v.full = true;
    for (SummaryView::Stat& s : v.stats) s.why = "▲ +9 from the Swift";
    v.ivs = "31 0 31 30 7 31";
    v.itemWords = "A Berry to be consumed by Pokémon. If a Pokémon holds one, it can recover its own HP by a little in battle.";
    v.markings = 0x3F;
    v.mark = 2;
    v.foot = "Marked square.";
    v.done = true;
    return v;
}

SummaryView phone(SummaryView v)
{
    v.finger = v.buttons = true;
    return v;
}

SummaryView moves()
{
    SummaryView v = tepig(Tab::Moves);
    v.moves = {SummaryView::Move{true, false, "Tackle", "35/35", GameData::TypeIcon(0)}, {true, false, "Tail Whip", "30/30", GameData::TypeIcon(0)}, {true, false, "Thunder Fang", "15/15", GameData::TypeIcon(12)}, {true, false, "Ember", "25/25", GameData::TypeIcon(9)}};
    v.move = 2;
    v.facing = {"Thunder Fang", "65", "95", "0", "One foe", "A bite with electric fangs. It may paralyze the target or make it flinch.", GameData::CategoryIcon("physical")};
    for (const char* name : {"Work Up", "Hone Claws", "Protect", "Rest", "Odor Sleuth", "Defense Curl"}) v.learns.push_back({name, "Lv. 9", GameData::TypeIcon(0)});
    v.learnsMore = 12;
    v.said = "Pick a move up to swap it.";
    v.change = true;
    return v;
}

SummaryView affixes(int count, bool numbers = false)
{
    SummaryView v = tepig(Tab::Affixes);
    const QString plain = "Its attacks land critical hits more easily.", most = "Its attacks ignore 12.5% of the target's defenses and its raised stats. Most hit through Protect for 30% of their damage.", split = "10% + 2.5% from Attack EVs";
    for (int i = 0; i < count; i++)
    {
        const bool prefix = i < (count + 1) / 2;
        v.affixes.push_back({prefix, prefix ? "Lit by Victini" : "the Swift", prefix ? "rare" : "common", numbers ? most : plain, numbers ? split : QString(), plain, numbers || count > 2 ? most : QString(), numbers || count > 2 ? split : QString()});
    }
    return v;
}

SummaryView boxed()
{
    SummaryView v = moves();
    v.place = "In the PC, place 4";
    v.party = {};
    v.count = 0;
    v.change = false;
    v.item.clear();
    v.itemWords.clear();
    v.itemPicture = QImage();
    return v;
}

struct Drawn { QImage picture; UiTargets targets; };

Drawn paint(const SummaryView& v, QSize size = {1920, 1080}, bool rosa = false)
{
    using namespace UiButton;
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.fill(QColor(74, 138, 74));
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), rosa, d.targets, true);
    SummaryLook::Paint(page, art(), rosa, v, prompts({{{A}, "MARKINGS"}, {{L, R}, "TABS"}, {{B}, "BACK"}, {{Y}, "TURN IT ROUND"}}));
    return d;
}

std::map<std::string, SummaryView> all()
{
    std::map<std::string, SummaryView> pages = {{"summary-info", info()}, {"summary-info-full", fullInfo()}, {"summary-moves", moves()}, {"summary-moves-pc", boxed()}, {"summary-affixes", affixes(2)}, {"summary-affixes-four", affixes(4, true)},
                                                {"summary-affixes-eight", affixes(8, true)}, {"summary-plain", affixes(0)}};
    for (const char* name : {"summary-info", "summary-moves", "summary-affixes-eight"}) pages[std::string(name) + "-phone"] = phone(pages[name]);
    pages["summary-plain"].plate.rarity = 0;
    return pages;
}

void taps()
{
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (const auto& [what, page] : all())
        {
            const SummaryView v = phone(page);
            const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + ", " + what + ": ";
            const UiTargets at = paint(v, size).targets;
            QStringList names = {"tab.info", "tab.moves", "tab.affixes", "up", "down", "back", "figure"};
            for (int i = 0; i < 6; i++)
            {
                if (v.party[i].there) names << QString("party.%1").arg(i);
                if (v.tab == Tab::Info) names << QString("mark.%1").arg(i);
                if (v.tab == Tab::Moves && i < 4) names << QString("move.%1").arg(i);
            }
            for (size_t i = 0; i < v.affixes.size(); i++) names << QString("affix.%1").arg(i);
            if (v.change) names << "change";
            for (const QString& name : names)
            {
                const QRectF r = at.rect("summary." + name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == "summary." + name, where + name.toStdString());
            }
            check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(at.at(QPointF(2, size.height() / 2)).isEmpty(), where + "beside it is nothing of it");
            check(at.rect("summary.party.5").isEmpty(), where + "an empty place is none to tap");
            check(v.change == !at.rect("summary.change").isEmpty(), where + "moves are changed only where they can be");
        }
    check(paint(info()).targets.rect("summary.up").isEmpty(), "a computer's page has no buttons of its own");
}

void kept()
{
    for (const auto& [what, v] : all())
    {
        MenuPictures::ClearThisThread();
        paint(v);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, what + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
        printf("%s: %d pieces cover %.2f screens\n", what.c_str(), c.kept, screens);
    }
}

// Whatever the page says shows, each by itself (a key that forgot one would show the old picture)
struct Fact { const char* what; std::function<void(SummaryView&)> change; bool game = false; };   // game: only with the ROM's letters
void differ(const SummaryView& v, const std::vector<Fact>& facts, const std::string& where)
{
    const Drawn before = paint(v);
    for (const Fact& f : facts)
    {
        if (f.game && !art().whole()) continue;
        SummaryView now = v;
        f.change(now);
        check(!changed(before.picture, paint(now).picture).isNull(), where + f.what);
    }
}

void facts()
{
    differ(info(), {
        {"the Pokemon's picture", [](SummaryView& v) { v.figure = MonFigure::Of(item(4)); }}, {"that it turns", [](SummaryView& v) { v.figure.wide = 0.4; }}, {"that it is off the ground", [](SummaryView& v) { v.figure.hop = 5; }},
        {"its ball", [](SummaryView& v) { v.plate.ball = item(17); }}, {"its name", [](SummaryView& v) { v.plate.name = "Piggy"; }, true}, {"its gender", [](SummaryView& v) { v.plate.gender = 1; }, true}, {"that it is shiny", [](SummaryView& v) { v.plate.shiny = true; }, true},
        {"its prefix", [](SummaryView& v) { v.plate.before.clear(); }, true}, {"its species", [](SummaryView& v) { v.plate.species = "Pignite"; }, true}, {"its suffix", [](SummaryView& v) { v.plate.behind.clear(); }, true}, {"its level", [](SummaryView& v) { v.plate.level = 8; }, true},
        {"its rarity", [](SummaryView& v) { v.plate.rarity = 4; }}, {"a game without affixes", [](SummaryView& v) { v.plate.rarity = -1; }},
        {"its ability", [](SummaryView& v) { v.ability = "Thick Fat"; }, true}, {"what that does", [](SummaryView& v) { v.abilityWords = "Other words."; }, true}, {"its item", [](SummaryView& v) { v.item = "Leftovers"; }, true}, {"the item's picture", [](SummaryView& v) { v.itemPicture = item(17); }},
        {"what the item does", [](SummaryView& v) { v.itemWords = "Other words."; }, true}, {"that it holds none", [](SummaryView& v) { v.item.clear(); }, true},
        {"the place shown", [](SummaryView& v) { v.shown = 1; }}, {"how many there are", [](SummaryView& v) { v.count = 6; }, true}, {"one of the party", [](SummaryView& v) { v.party[1].picture = item(4); }}, {"an Egg among them", [](SummaryView& v) { v.party[1].egg = true; }}, {"one that is there", [](SummaryView& v) { v.party[5] = {true, false, item(4)}; }},
        {"who made its picture", [](SummaryView& v) { v.credit = "Sprite by N-Kin."; }, true}, {"what was just done", [](SummaryView& v) { v.foot = "Marked heart."; }, true}, {"the buttons", [](SummaryView& v) { v.buttons = true; }}, {"the tab", [](SummaryView& v) { v.tab = Tab::Affixes; }},
    }, "the page: ");
    differ(phone(info()), {{"a button pressed", [](SummaryView& v) { v.held = 1; }}, {"a marking", [](SummaryView& v) { v.markings = 1; }}, {"the ribbons", [](SummaryView& v) { v.ribbons = 3; }, true}}, "a phone's: ");
    differ(info(), {
        {"a fact's name", [](SummaryView& v) { v.facts[5].label = "Hatched in"; }, true}, {"a fact", [](SummaryView& v) { v.facts[3].value = "00001"; }, true}, {"a fact's ink", [](SummaryView& v) { v.facts[2].ink = UiInks::Red; }, true}, {"what the nature does", [](SummaryView& v) { v.facts[4].more = "no change"; }, true},
        {"a type", [](SummaryView& v) { v.facts[1].signs[0] = item(4); }}, {"a second type", [](SummaryView& v) { v.facts[1].signs[1] = item(4); }}, {"the experience", [](SummaryView& v) { v.exp[0].value = "303"; }, true}, {"what is banked", [](SummaryView& v) { v.exp[0].more = "+9 banked"; }, true},
        {"the level cap", [](SummaryView& v) { v.cap = "Capped"; }, true}, {"until when", [](SummaryView& v) { v.until.clear(); }, true}, {"how far to the next level", [](SummaryView& v) { v.expNow = 20; }}, {"that the cap holds it", [](SummaryView& v) { v.full = true; }},
        {"a stat", [](SummaryView& v) { v.stats[1].value = "15"; }, true}, {"a stat's EVs", [](SummaryView& v) { v.stats[1].evs = 200; }}, {"what the nature raises", [](SummaryView& v) { v.stats[1].nature = 1; }, true}, {"what an affix adds", [](SummaryView& v) { v.stats[5].why = "▲ +9 from the Swift"; }, true},
        {"... to its HP", [](SummaryView& v) { v.stats[0].why = "▲ +9 from the Stout"; }, true}, {"its HP", [](SummaryView& v) { v.hp = 3; }}, {"all EVs", [](SummaryView& v) { v.evs = "13 / 510"; }, true}, {"the IVs", [](SummaryView& v) { v.ivs = "31 0 31 31 31 31"; }, true},
        {"a marking", [](SummaryView& v) { v.markings = 1; }}, {"the marking picked", [](SummaryView& v) { v.mark = 0; }}, {"the one picked that is on", [](SummaryView& v) { v.mark = 3; }}, {"the ribbons", [](SummaryView& v) { v.ribbons = 3; }, true},
    }, "Info: ");
    differ(moves(), {
        {"a move", [](SummaryView& v) { v.moves[0].name = "Pound"; }, true}, {"its PP", [](SummaryView& v) { v.moves[0].pp = "1/35"; }, true}, {"its type", [](SummaryView& v) { v.moves[0].sign = item(4); }}, {"an empty place", [](SummaryView& v) { v.moves[3].there = false; }}, {"one picked up", [](SummaryView& v) { v.moves[1].lifted = true; }},
        {"the picked one", [](SummaryView& v) { v.move = 1; }}, {"the name of what is told", [](SummaryView& v) { v.facing.name = "Ember"; }, true}, {"its power", [](SummaryView& v) { v.facing.power = "40"; }, true}, {"its accuracy", [](SummaryView& v) { v.facing.accuracy = "100"; }, true}, {"its priority", [](SummaryView& v) { v.facing.priority = "+1"; }, true},
        {"its target", [](SummaryView& v) { v.facing.target = "The user"; }, true}, {"its words", [](SummaryView& v) { v.facing.words = "Other words."; }, true}, {"its category", [](SummaryView& v) { v.facing.category = item(4); }}, {"one it can learn", [](SummaryView& v) { v.learns[0].name = "Pound"; }, true},
        {"when", [](SummaryView& v) { v.learns[0].when = "evolving"; }, true}, {"its type there", [](SummaryView& v) { v.learns[0].sign = item(4); }}, {"how many more", [](SummaryView& v) { v.learnsMore = 13; }, true}, {"that there are none", [](SummaryView& v) { v.learns.clear(); v.learnsMore = 0; }},
        {"the white box", [](SummaryView& v) { v.said = "Now pick where Ember goes."; }, true}, {"the button beside it", [](SummaryView& v) { v.change = false; }}, {"where it is in the PC", [](SummaryView& v) { v.place = "In the PC, place 4"; }},
    }, "Moves: ");
    differ(affixes(2), {
        {"an affix", [](SummaryView& v) { v.affixes[0].name = "Lit by Victini II"; }, true}, {"how often it comes", [](SummaryView& v) { v.affixes[0].often = "common"; }, true}, {"what it does", [](SummaryView& v) { v.affixes[1].text = "Other words."; }, true}, {"where that comes from", [](SummaryView& v) { v.affixes[1].numbers = v.affixes[1].text; v.affixes[1].numbersSplit = v.affixes[1].split = "10% + 2% from Speed EVs"; }, true},
        {"that it stands behind", [](SummaryView& v) { v.affixes[0].prefix = false; }, true}, {"one fewer", [](SummaryView& v) { v.affixes.pop_back(); }}, {"how to see the numbers", [](SummaryView& v) { v.foot = "Hold an affix: numbers"; }, true},
    }, "Affixes: ");
    check(!changed(paint(moves()).picture, paint(moves(), {1920, 1080}, true).picture).isNull(), "Rosa's plate is hers");
}

void still()
{
    SummaryView v = info();
    const QImage before = paint(v).picture;
    v.figure = MonFigure::Of(item(155));
    const QRect frame = changed(before, paint(v).picture);
    check(!frame.isNull() && MonShapes::FigureAt.contains(frame), "the Pokemon's next frame draws nothing else");
    v = info();
    v.markings = 0;
    const QRect mark = changed(before, paint(v).picture);
    check(!mark.isNull() && QRect(1258, 818, 592, 196).contains(mark), "a marking changes its own frame alone");
    // the numbers asked for: the same rows, only their words
    if (!art().whole()) return;
    for (int count : {2, 4, 5, 8})
    {
        const Drawn plain = paint(affixes(count)), numbers = paint(affixes(count, true));
        bool same = true;
        for (int i = 0; i < count; i++) same &= count == 2 || plain.targets.rect(QString("summary.affix.%1").arg(i)) == numbers.targets.rect(QString("summary.affix.%1").arg(i));
        check(same, std::to_string(count) + " affixes stand still while their numbers show");
        const QRectF last = numbers.targets.rect(QString("summary.affix.%1").arg(count - 1));
        check(last.bottom() <= 1004 && last.height() >= 84, std::to_string(count) + " affixes have room on their table");
    }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    kept();
    facts();
    still();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
        for (bool rosa : {false, true})
            for (const auto& [name, v] : all()) check(paint(v, {1920, 1080}, rosa).picture.save(dir + "/" + QString::fromStdString(name) + (rosa ? "-rosa.png" : ".png")), name + " is saved");
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
