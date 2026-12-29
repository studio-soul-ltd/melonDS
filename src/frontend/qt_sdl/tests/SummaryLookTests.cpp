/*
    Duotone: a Pokemon's summary in the new look (SummaryLook.h, MonShapes.h; Duotone docs/UI_LOOK_BUILD.md): its
    page alone, without a game behind it:
      - every tab, button, marking, move, affix and party place has its place to tap, inside the window at every
        size; what isn't there has none;
      - on a phone all of that is larger, none too near another for a finger, its words can be read, and what
        doesn't fit is reached by scrolling, with the sign that it scrolls;
      - where a page that scrolls goes: a finger, a flick, a swipe across it, the stick, the wheel;
      - everything the page says is on it, and in a piece's key: whatever changes alone changes the picture;
      - the Pokemon's next frame draws the Pokemon alone; a marking the markings' side alone;
      - affixes up to eight, with long words, stay on their table;
      - what one paint keeps stays within what a screen may;
      - what a finger asks for last is what a game that drops keys does (SummarySteps.h);
      - the way to the Stats page and back: one page stands until the other shows, and none for ever (StatsTrip.h).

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
#include "StatsTrip.h"
#include "SummarySteps.h"
#include "UiRarityTests.h"
#include "WordsWritten.h"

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
    v.strips.ability = "Blaze";
    v.strips.abilityWords = "Powers up Fire-type moves in a pinch.";
    v.strips.item = "Oran Berry";
    v.strips.itemPicture = item(155);
    v.strips.itemWords = "Held: it restores 10 HP when its HP is low.";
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
    v.evsChange = SummaryView::Evs::Open;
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
    v.evsChange = SummaryView::Evs::Shut;
    v.strips.itemWords = "A Berry to be consumed by Pokémon. If a Pokémon holds one, it can recover its own HP by a little in battle.";
    v.markings = 0x3F;
    v.mark = 2;
    v.foot = "Marked square.";
    v.done = true;
    return v;
}

// Why the EVs can't be changed, just asked: a phone says it in the white box
SummaryView toldWhy()
{
    SummaryView v = info();
    v.evsChange = SummaryView::Evs::Shut;
    v.foot = v.said = "EVs can't be changed during a dungeon run or in a Rift.";
    v.done = true;
    return v;
}

SummaryView phone(SummaryView v)
{
    v.buttons = true;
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
    v.strips.item.clear();
    v.strips.itemWords.clear();
    v.strips.itemPicture = QImage();
    return v;
}

// One just caught, in no list
SummaryView caught()
{
    SummaryView v = boxed();
    v.place = "Goes to the PC: your party is full.";
    v.alone = v.buttons = true;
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
    SummaryLook::Paint(page, art(), rosa, v, v.evsChange == SummaryView::Evs::None ? prompts({{{A}, "MARKINGS"}, {{L, R}, "TABS"}, {{B}, "BACK"}, {{Y}, "TURN IT ROUND"}})
                                                                                                    : prompts({{{A}, "MARKINGS"}, {{Y}, "CHANGE EVS"}, {{L, R}, "TABS"}, {{B}, "BACK"}}));
    return d;
}

std::map<std::string, SummaryView> all()
{
    std::map<std::string, SummaryView> pages = {{"summary-info", info()}, {"summary-info-full", fullInfo()}, {"summary-info-why", toldWhy()}, {"summary-moves", moves()}, {"summary-moves-pc", boxed()}, {"summary-affixes", affixes(2)}, {"summary-affixes-four", affixes(4, true)},
                                                {"summary-affixes-eight", affixes(8, true)}, {"summary-plain", affixes(0)}};
    // (each of the five somewhere, on the plate and in the table)
    pages["summary-plain"].plate.rarity = 0;
    pages["summary-moves"].plate.rarity = 1;
    pages["summary-affixes-four"].plate.rarity = 3;
    pages["summary-affixes-eight"].plate.rarity = pages["summary-info-full"].plate.rarity = 4;
    return pages;
}

void taps()
{
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (const auto& [what, page] : all())
        {
            SummaryView v = page;
            v.buttons = true;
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
            if (v.evsChange != SummaryView::Evs::None) names << "evs";
            for (const QString& name : names)
            {
                const QRectF r = at.rect("summary." + name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == "summary." + name, where + name.toStdString());
            }
            check(at.at(QPointF(2, size.height() / 2)).isEmpty(), where + "beside it is nothing of it");
            check(at.rect("summary.party.5").isEmpty(), where + "an empty place is none to tap");
            check(v.change == !at.rect("summary.change").isEmpty(), where + "moves are changed only where they can be");
        }
    check(paint(info()).targets.rect("summary.up").isEmpty(), "a computer's page has no buttons of its own");
    SummaryView theirs = info();
    theirs.evsChange = SummaryView::Evs::None;
    check(paint(theirs).targets.rect("summary.evs").isEmpty(), "somebody else's Pokemon has no EVs to change");
    // (a phone's window is also painted as a computer's page, for a recording)
    for (const auto& [what, page] : all())
    {
        SummaryView v = page;
        v.phone = true;
        check(paint(v).picture == paint(page).picture, what + ": the computer's page is the same whatever the view says of a phone");
    }
}

using Fact = FactOf<SummaryView>;

// A phone's page, scrolled so far down (grid pixels)
struct PhoneDrawn : OnPhone { QRectF view; PageScroll scroll; bool sign = false, over = false, under = false; };
PhoneDrawn paintPhone(const SummaryView& v, const Phone& glass, qreal down = 0, bool rosa = false)
{
    PhoneDrawn d{};
    UiScroll more;
    PageScroll scroll;
    qreal unit = 1;
    const auto draw = [&](QPainter& p, UiPage& page) { unit = page.unit(); d.view = SummaryLook::PaintPhone(p, page, art(), rosa, v, scroll, more, 0, true); };
    if (down > 0)   // (the first paint says how long it is; the wheel's own way there takes a while)
    {
        onPhone(glass, rosa, false, draw);
        scroll.press({0, 1000}, 0);
        scroll.drag({0, 1000 - down * unit}, 100);
        scroll.letGo();
    }
    static_cast<OnPhone&>(d) = onPhone(glass, rosa, false, draw);
    d.scroll = scroll;
    d.sign = more.state()["shown"].toBool();
    d.over = d.sign && more.state()["over"].toBool();
    d.under = d.sign && more.state()["under"].toBool();
    return d;
}

void onPhones()
{
    const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
    for (const Phone& glass : phones())
        for (const auto& [what, page] : all())
        {
            const SummaryView v = phone(page);
            const std::string where = std::string(glass.name) + ", " + what + ": ";
            const PhoneDrawn top = paintPhone(v, glass), end = paintPhone(v, glass, 9999);
            onThePhone(glass, top, where + "its top: ");
            onThePhone(glass, end, where + "its end: ");
            for (qreal down : {0.0, 200.0, 9999.0})
            {
                UiScroll more;
                PageScroll scroll = paintPhone(v, glass, down).scroll;
                readable(glass, [&, &v = v](QPainter& p, UiPage& page) { SummaryLook::PaintPhone(p, page, art(), false, v, scroll, more, 0, true); }, where + std::to_string(int(down)) + " down: ");
            }
            // (many affixes are longer than the design's page, on any phone; on nearly its rows a short page fits; the white box makes Info longer, Moves has the room for it)
            const bool scrolls = end.scroll.end() > 0;
            check(glass.larger && top.high >= WideRows ? scrolls || v.affixes.size() <= 4 : scrolls == (glass.larger || v.affixes.size() > 4 || (v.tab == Tab::Info && !v.said.isEmpty())), where + "it scrolls when it is longer than the glass");
            check(top.sign == scrolls && top.under == scrolls && !top.over, where + "at its top the sign says it goes on");
            check(end.over == scrolls && !end.under, where + "at its end the sign says it goes back up");
            check(end.scroll.at() == end.scroll.end(), where + "it scrolls to its end");
            QStringList fixed = {"tab.info", "tab.moves", "tab.affixes", "back"}, moves;
            if (v.place.isEmpty()) { for (int i = 0; i < 5; i++) fixed << QString("party.%1").arg(i); }
            else fixed << "up" << "down";
            if (v.change) fixed << "change";
            for (int i = 0; i < 6 && v.tab == Tab::Info; i++) moves << QString("mark.%1").arg(i);
            for (int i = 0; i < 4 && v.tab == Tab::Moves; i++) moves << QString("move.%1").arg(i);
            for (size_t i = 0; i < v.affixes.size(); i++) moves << QString("affix.%1").arg(i);
            const auto whole = [&](const PhoneDrawn& d, const QString& name) {
                const QRectF r = d.targets.rect("summary." + name);
                return !r.isEmpty() && glass.room.contains(r) && d.targets.at(r.center()) == "summary." + name;
            };
            for (const QString& name : fixed) check(whole(top, name) && top.targets.rect("summary." + name) == end.targets.rect("summary." + name), where + name.toStdString() + " stays in its place");
            if (v.evsChange != SummaryView::Evs::None) moves << "evs";
            for (const QString& name : moves) check(whole(top, name) || whole(end, name), where + name.toStdString() + " is reached");
            for (int i = 0; i < 6 && v.tab == Tab::Info; i++) check(end.targets.rect(QString("summary.mark.%1").arg(i)).height() >= 44 * std::min(glass.room.height() / 576, glass.room.width() / 1024) - 0.1, where + "a marking is as large as a finger");   // (44 of the design's 1024 x 576, as UiTargets)
            for (int i = 0; i < 4 && v.tab == Tab::Moves; i++)
            {
                const PhoneDrawn at = paintPhone(v, glass, SummaryLook::MoveTop(i));
                check(whole(at, QString("move.%1").arg(i)) && !at.targets.rect("summary.words").isEmpty(), where + "picked, a move shows with its facts");
            }
            if (dir.isEmpty()) continue;
            const QString file = dir + "/" + QString::fromStdString(what) + "-" + QString(glass.name).remove(' ').remove(',');
            check(top.picture.save(file + ".png") && (!glass.larger || end.picture.save(file + "-end.png")), where + "its pictures");
        }
    // whatever the page says shows here too
    const Phone& glass = phones().front();
    const auto differs = [&](const SummaryView& v, const std::vector<Fact>& facts, qreal down) {
        const PhoneDrawn before = paintPhone(v, glass, down);
        for (const Fact& f : facts)
        {
            if (f.game && !art().whole()) continue;
            SummaryView now = v;
            f.change(now);
            check(!changed(before.picture, paintPhone(now, glass, down).picture).isNull(), std::string("a phone's: ") + f.what);
        }
    };
    differs(phone(info()), {{"the back sign pressed", [](SummaryView& v) { v.held = 2; }}, {"the place shown", [](SummaryView& v) { v.shown = 1; }}, {"one of the party", [](SummaryView& v) { v.party[1].picture = item(4); }}, {"the tab", [](SummaryView& v) { v.tab = Tab::Affixes; }}}, 0);
    differs(phone(info()), {{"a marking", [](SummaryView& v) { v.markings = 1; }}, {"the marking picked", [](SummaryView& v) { v.mark = 0; }}, {"the ribbons", [](SummaryView& v) { v.ribbons = 3; }, true}, {"what was just done", [](SummaryView& v) { v.foot = "Marked heart."; }, true}}, 9999);
    differs(phone(info()), {{"that the EVs can't be changed", [](SummaryView& v) { v.evsChange = SummaryView::Evs::Shut; }}, {"... nor by anybody", [](SummaryView& v) { v.evsChange = SummaryView::Evs::None; }}, {"why", [](SummaryView& v) { v.said = "Take it out of the PC first."; }, true}}, 0);
    differs(phone(moves()), {{"the white box", [](SummaryView& v) { v.said = "Now pick where Ember goes."; }, true}, {"the picked one", [](SummaryView& v) { v.move = 1; }}, {"the button beside the box", [](SummaryView& v) { v.change = false; }}}, 0);
    differs(phone(boxed()), {{"where it is in the PC", [](SummaryView& v) { v.place = "In the PC, place 5"; }, true}, {"up pressed", [](SummaryView& v) { v.held = 0; }}}, 0);
}

void alone()
{
    const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
    const auto onlyBack = [](const UiTargets& at, const QRectF& glass, const std::string& where) {
        const QRectF back = at.rect("summary.back");
        check(!back.isEmpty() && glass.contains(back) && at.at(back.center()) == "summary.back", where + "Back is there");
        for (const char* name : {"summary.up", "summary.down", "summary.party.0"}) check(at.rect(name).isEmpty(), where + "no " + name);
        for (const char* name : {"summary.tab.info", "summary.tab.moves", "summary.tab.affixes", "summary.move.0"}) check(!at.rect(name).isEmpty(), where + name);
    };
    SummaryView elsewhere = caught(), listed = caught();
    elsewhere.place = "It joined your party!";
    listed.alone = false;
    const Drawn desk = paint(caught());
    onlyBack(desk.targets, QRectF(0, 0, 1920, 1080), "alone, on a computer: ");
    const Drawn both = paint(listed);
    const QRectF up = both.targets.rect("summary.up"), down = both.targets.rect("summary.down");
    check(!up.isEmpty() && !down.isEmpty(), "in a list, it has up and down");
    check(!changed(both.picture.copy(up.toRect()), desk.picture.copy(up.toRect())).isNull() && !changed(both.picture.copy(down.toRect()), desk.picture.copy(down.toRect())).isNull(), "alone, on a computer: up and down aren't drawn");
    if (art().whole()) check(!changed(desk.picture, paint(elsewhere).picture).isNull(), "alone, on a computer: where it goes shows");
    for (const Phone& glass : phones())
    {
        const std::string where = std::string("alone, ") + glass.name + ": ";
        const PhoneDrawn drawn = paintPhone(caught(), glass), other = paintPhone(listed, glass);
        onlyBack(drawn.targets, glass.room, where);
        onThePhone(glass, drawn, where);
        const QRectF down = other.targets.rect("summary.down");
        const QRect step = QRectF(down.topLeft() * glass.density, down.size() * glass.density).toRect();   // (its picture is in the screen's own dots)
        check(!step.isEmpty() && !changed(other.picture.copy(step), drawn.picture.copy(step)).isNull(), where + "up and down aren't drawn");
        if (art().whole()) check(!changed(drawn.picture, paintPhone(elsewhere, glass).picture).isNull(), where + "where it goes shows");
        if (!dir.isEmpty()) check(drawn.picture.save(dir + "/summary-alone-" + QString(glass.name).remove(' ').remove(',') + ".png"), where + "its picture");
    }
    if (!dir.isEmpty()) check(desk.picture.save(dir + "/summary-alone.png"), "alone, on a computer: its picture");
}

// Where a page is: 900 long, 700 of it shows, a grid pixel is half a window's
void scrolling()
{
    const auto fresh = [] { PageScroll s; s.layout(0.5, 900, 700); s.step(1000); return s; };
    const auto rest = [](PageScroll& s, qint64 ms) { for (int k = 0; k < 400 && s.moving(); k++) s.step(ms += 16); return s.at(); };
    PageScroll s = fresh();
    check(s.scrolls() && s.at() == 0 && s.end() == 200, "it comes up at its top");
    s.press({50, 300}, 0);
    check(!s.drag({50, 297}, 20) && s.at() == 0 && !s.lift({50, 297}, 40), "a finger that hardly moves is a tap");
    s.press({50, 300}, 0);
    check(s.drag({52, 270}, 50) && s.at() == 60, "it follows the finger");
    s.drag({52, 270}, 400);
    check(s.lift({52, 270}, 500) && !s.moving() && s.at() == 60, "let go at rest it stays, between two rows");
    s.press({50, 300}, 600);
    check(!s.drag({90, 290}, 620) && !s.drag({90, 200}, 640) && !s.lift({90, 200}, 660) && s.at() == 60, "a swipe across it is the page's own");
    s = fresh();
    s.press({50, 300}, 0);
    for (int k = 1; k <= 5; k++) s.drag({50, 300 - 4.0 * k}, 16 * k);
    check(s.lift({50, 280}, 84) && s.moving() && s.at() == 40, "a flick goes on");
    s.step(1016);
    check(rest(s, 1016) > 60 && s.at() <= 200, "... and dies down");
    s.go(1e5);
    s.press({50, 300}, 0);
    check(!s.moving(), "a finger stops it");
    s.letGo();
    s.go(1e5);
    check(rest(s, 2000) == 200, "past its end is its end");
    s.wheel(-1);
    check(rest(s, 9000) == 80, "the wheel: a notch back");
    check(!s.stick(0, 100) && s.stick(1, 150) && s.at() == 150, "the stick, as long as it is pushed");
    check(s.stick(-1, 10000) && s.at() == 10, "a long pause isn't one long push");
    s.layout(0.5, 700, 700);
    check(!s.scrolls() && s.at() == 0, "a page that fits doesn't scroll");
    s.press({50, 300}, 0);
    check(!s.drag({50, 200}, 50) && !s.lift({50, 200}, 60), "... and leaves the finger alone");
}

void kept()
{
    for (const auto& one : all())
        piecesOf(one.first, [&] { paint(one.second); });
}

void differ(const SummaryView& v, const std::vector<Fact>& facts, const std::string& where) { eachShows(v, facts, where, [](const SummaryView& v) { return paint(v).picture; }); }

void facts()
{
    differ(info(), {
        {"the Pokemon's picture", [](SummaryView& v) { v.figure = MonFigure::Of(item(4)); }}, {"that it turns", [](SummaryView& v) { v.figure.wide = 0.4; }}, {"that it is off the ground", [](SummaryView& v) { v.figure.hop = 5; }},
        {"its ball", [](SummaryView& v) { v.plate.ball = item(17); }}, {"its name", [](SummaryView& v) { v.plate.name = "Piggy"; }, true}, {"its gender", [](SummaryView& v) { v.plate.gender = 1; }, true}, {"that it is shiny", [](SummaryView& v) { v.plate.shiny = true; }, true},
        {"its prefix", [](SummaryView& v) { v.plate.before.clear(); }, true}, {"its species", [](SummaryView& v) { v.plate.species = "Pignite"; }, true}, {"its suffix", [](SummaryView& v) { v.plate.behind.clear(); }, true}, {"its level", [](SummaryView& v) { v.plate.level = 8; }, true},
        {"its rarity", [](SummaryView& v) { v.plate.rarity = 4; }}, {"a game without affixes", [](SummaryView& v) { v.plate.rarity = -1; }},
        {"its ability", [](SummaryView& v) { v.strips.ability = "Thick Fat"; }, true}, {"what that does", [](SummaryView& v) { v.strips.abilityWords = "Other words."; }, true}, {"its item", [](SummaryView& v) { v.strips.item = "Leftovers"; }, true}, {"the item's picture", [](SummaryView& v) { v.strips.itemPicture = item(17); }},
        {"what the item does", [](SummaryView& v) { v.strips.itemWords = "Other words."; }, true}, {"that it holds none", [](SummaryView& v) { v.strips.item.clear(); }, true},
        {"the place shown", [](SummaryView& v) { v.shown = 1; }}, {"how many there are", [](SummaryView& v) { v.count = 6; }, true}, {"one of the party", [](SummaryView& v) { v.party[1].picture = item(4); }}, {"an Egg among them", [](SummaryView& v) { v.party[1].egg = true; }}, {"one that is there", [](SummaryView& v) { v.party[5] = {true, false, item(4)}; }},
        {"who made its picture", [](SummaryView& v) { v.credit = "Sprite by N-Kin."; }, true}, {"what was just done", [](SummaryView& v) { v.foot = "Marked heart."; }, true}, {"the buttons", [](SummaryView& v) { v.buttons = true; }}, {"the tab", [](SummaryView& v) { v.tab = Tab::Affixes; }},
    }, "the page: ");
    SummaryView pressed = info();
    pressed.buttons = true;
    differ(pressed, {{"a button pressed", [](SummaryView& v) { v.held = 1; }}}, "a window with buttons: ");
    differ(info(), {
        {"a fact's name", [](SummaryView& v) { v.facts[5].label = "Hatched in"; }, true}, {"a fact", [](SummaryView& v) { v.facts[3].value = "00001"; }, true}, {"a fact's ink", [](SummaryView& v) { v.facts[2].ink = UiInks::Red; }, true}, {"what the nature does", [](SummaryView& v) { v.facts[4].more = "no change"; }, true},
        {"a type", [](SummaryView& v) { v.facts[1].signs[0] = item(4); }}, {"a second type", [](SummaryView& v) { v.facts[1].signs[1] = item(4); }}, {"the experience", [](SummaryView& v) { v.exp[0].value = "303"; }, true}, {"what is banked", [](SummaryView& v) { v.exp[0].more = "+9 banked"; }, true},
        {"the level cap", [](SummaryView& v) { v.cap = "Capped"; }, true}, {"until when", [](SummaryView& v) { v.until.clear(); }, true}, {"how far to the next level", [](SummaryView& v) { v.expNow = 20; }}, {"that the cap holds it", [](SummaryView& v) { v.full = true; }},
        {"a stat", [](SummaryView& v) { v.stats[1].value = "15"; }, true}, {"a stat's EVs", [](SummaryView& v) { v.stats[1].evs = 200; }}, {"what the nature raises", [](SummaryView& v) { v.stats[1].nature = 1; }, true}, {"what an affix adds", [](SummaryView& v) { v.stats[5].why = "▲ +9 from the Swift"; }, true},
        {"... to its HP", [](SummaryView& v) { v.stats[0].why = "▲ +9 from the Stout"; }, true}, {"its HP", [](SummaryView& v) { v.hp = 3; }}, {"all EVs", [](SummaryView& v) { v.evs = "13 / 510"; }, true}, {"the IVs", [](SummaryView& v) { v.ivs = "31 0 31 31 31 31"; }, true}, {"that the EVs can't be changed", [](SummaryView& v) { v.evsChange = SummaryView::Evs::Shut; }}, {"... nor by anybody", [](SummaryView& v) { v.evsChange = SummaryView::Evs::None; }}, {"CHANGE pressed", [](SummaryView& v) { v.evsChange = SummaryView::Evs::Pressed; }},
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

QStringList written(const SummaryView& v) { return wordsWritten([&] { paint(v); }); }

// On the plate's grey band on every tab, and in the affixes' table on paper
void rarityIsRead()
{
    const auto with = [](int rarity) {
        SummaryView v = affixes(2);
        v.plate.rarity = rarity;
        return paint(v).picture;
    };
    rarityInInk(check, "the plate", UiInks::RarityOn::Band, with);
    rarityInInk(check, "the affixes' table", UiInks::RarityOn::Paper, with);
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
        // line breaks of a text's own: as many lines as one of src/affixes.json may have
        SummaryView broken = affixes(count);
        for (auto& a : broken.affixes) a.text = a.plain = "The wanderer\nIts attacks ignore 12.5% of the target's defenses and its raised stats. It is faster.";
        const QStringList lines = written(broken);
        check(lines.count("The wanderer") == count && lines.filter("...").isEmpty(), std::to_string(count) + " affixes keep their own line breaks, whole");
        for (auto& a : broken.affixes) a.subtitle = "Dialga's Champion";
        const QStringList titled = written(broken);
        check(titled.count("Dialga's Champion") == count && titled.count("The wanderer") == count && titled.filter("...").isEmpty(), std::to_string(count) + " affixes have their subtitles too");
    }
}

// The game as SummarySteps.h knows it: it reads a press on its edge, and none while it is busy (it fades in, or loads
// a Pokemon). `late`: the place it shows changes only when that is over.
struct Game
{
    int place, busy;
    bool late;
    SummarySteps steps{};
    int shown = place, back = 0;
    unsigned before = 0;

    void frames(int n)
    {
        for (; n > 0 && !back; n--)
        {
            const unsigned held = steps.held(shown, true), edge = held & ~before;
            before = held;
            if (busy > 0) busy--;
            else if (edge & SummarySteps::B) back = 1;
            else if (edge) { place = qBound(0, place + (edge & SummarySteps::Down ? 1 : -1), 5); busy = 25; }
            if (!late || !busy) shown = place;
        }
    }
    void step(int by) { steps.to(steps.from(shown) + by, shown); }
};

void askedLast()
{
    constexpr int Long = 400;
    for (bool late : {false, true})
        for (int busy : {0, 40})        // (it still fades in)
            for (int between : {0, 1, 3, 7, 12, 30})
            {
                const std::string when = std::string(late ? ", shown late" : "") + (busy ? ", fading in" : "") + ", " + std::to_string(between) + " frames between";
                Game twice{0, busy, late}, turned{0, busy, late}, left{0, busy, late}, kept{0, busy, late};
                twice.step(1); twice.frames(between); twice.step(1); twice.frames(Long);
                check(twice.shown == 2 && !twice.steps.pressing(), "down, down: two on" + when);
                turned.step(1); turned.frames(between); turned.step(-1); turned.frames(Long);
                check(turned.shown == 0 && turned.steps.target() < 0, "down, up: where it was" + when);
                left.step(1); left.frames(between); left.steps.back(); left.frames(60);
                check(left.back, "down, back: it goes back" + when);
                kept.steps.back(); kept.frames(between); kept.step(1); kept.frames(60);
                check(kept.back && kept.place == 0, "back, down: back all the same" + when);
            }
    Game own{0, 40, false};
    own.step(3);
    own.frames(10);
    own.steps.drop();
    own.frames(Long);
    check(own.shown == 0, "the player's own key ends what a finger asked for");
    Game never{0, 100000, false};
    never.steps.back();
    never.frames(Long);
    check(!never.steps.pressing(), "a game that takes no key isn't pressed for ever");
    Game leaves{0, 40, false}, slow{0, 600, false};
    leaves.step(1);
    leaves.steps.leave();
    leaves.steps.back();
    leaves.step(1);
    check(leaves.steps.leaves() && leaves.steps.target() < 0, "on to the Stats page: nothing takes its place");
    leaves.frames(60);
    check(leaves.back && leaves.place == 0, "... and the summary is left");
    slow.steps.leave();
    slow.frames(700);
    check(slow.back, "... however long the game takes no key");
}

void trips()
{
    const auto frames = [](StatsTrip& t, int n, bool page = true) { bool gaveUp = false; for (; n > 0; n--) { gaveUp |= t.step(); t.saw(page); } return gaveUp; };
    StatsTrip t;
    t.go(2);
    check(!t.moves(), "a summary not opened from our party leads nowhere");
    t.setDoor({true, true});
    t.goBack();
    t.arrived();
    check(!t.moves() && !t.there(), "nothing before CHANGE is tapped");
    t.go(2);
    t.go(4);
    check(t.leaving() && t.slot() == 2, "a second tap does nothing");
    t.setDoor({});   // (the party is asked for)
    frames(t, 20);
    t.arrived();
    frames(t, 1);
    check(t.there() && !t.moves() && t.slot() == 2 && t.wayThere().frames == 21 && t.wayThere().bare == 0, "there, for the same Pokemon");
    check(!frames(t, 5 * StatsTrip::Most) && t.there(), "the Stats page may stay up");
    t.goBack();
    t.goBack();
    check(t.returning(), "back, once");
    t.refused();
    check(t.there(), "the game says no: the Stats page is the player's again");
    t.goBack();
    frames(t, 10);
    frames(t, 3, false);
    t.end();
    frames(t, 5);
    check(!t.moves() && t.wayBack().frames == 14 && t.wayBack().bare == 3, "frames without a page are counted, the way's alone");
    for (bool back : {false, true})
    {
        StatsTrip lost;
        lost.setDoor({true, true});
        lost.go(1);
        if (back) { lost.arrived(); lost.goBack(); }
        check(!frames(lost, StatsTrip::Most) && lost.moves(), "a slow way isn't given up");
        check(frames(lost, 1) && !lost.moves() && !lost.there() && lost.timeouts() == 1, "a page that never comes: the one that stands is let go");
    }
}

// The same where the game asks for the Stats page over the summary, which shows all the time
void tripsOver()
{
    StatsTrip t;
    t.setDoor({true, true, true});
    t.go(3);
    check(t.leaving() && t.over() && !t.backAt(true), "over the summary: on the way there");
    t.setDoor({});
    t.unread();
    t.unread();
    t.arrived();
    t.unread();
    check(t.wayThere().unread == 2, "the frames the game left the question unread, on the way there alone");
    check(t.there() && t.over() && !t.backAt(true), "there, though the summary shows");
    t.goBack();
    check(t.returning() && !t.backAt(true), "back only when the game took the answer");
    t.taken();
    check(!t.backAt(false) && t.backAt(true), "... and the summary shows");
    t.refused();
    t.close();
    check(t.closing() && t.moves(), "closed over the summary: the page stands while that is left");
    t.end();
    t.setDoor({true, true});
    t.go(3);
    t.unread();
    t.arrived();
    check(!t.over() && t.wayThere().unread == 0, "an older ROM: the long way, nothing is asked");
    t.goBack();
    check(t.backAt(true), "... back as soon as the summary shows");
    t.refused();
    t.close();
    check(!t.moves() && !t.there(), "... closed at once");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    onPhones();
    alone();
    scrolling();
    kept();
    facts();
    rarityIsRead();
    still();
    askedLast();
    trips();
    tripsOver();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
        for (bool rosa : {false, true})
            for (const auto& [name, v] : all()) check(paint(v, {1920, 1080}, rosa).picture.save(dir + "/" + QString::fromStdString(name) + (rosa ? "-rosa.png" : ".png")), name + " is saved");
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
