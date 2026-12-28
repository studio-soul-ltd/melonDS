/*
    Duotone: the party in the new look (MenuPartyLook.h; Duotone docs/UI_LOOK_BUILD.md): its page alone, without
    a game behind it:
      - every card, button and affix has its place to tap, inside the window at every size, none too near another
        for a finger; while the page asks only the answers have; what does nothing now has none;
      - everything the page says is on it, and in a piece's key: whatever changes alone changes the picture;
      - a move draws the two cards and the right side; the list of what to give stays between its ends;
      - the paper takes a second and a third column when it has more to say, and says when even that is too little;
      - what one paint keeps stays within what a screen may.

        cmake --build <build> --target duotone-partylook-tests && [DUO_ROM=<ROM>] <build>/duotone-partylook-tests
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
#include "MenuPartyLook.h"
#include "MenuPictures.h"
#include "WordsWritten.h"

namespace
{
using Tag = PartyCard::Tag;

QImage pokemon(const QString& name) { return fromMockups("../a-pi-" + name, QSize(32, 32)); }

PartyCard mon(const char* name, int gender, int level, int hp, int most, const std::vector<int>& types, int rarity, const char* held = "", const char* status = "")
{
    PartyCard c;
    c.there = true;
    c.name = name;
    c.picture = pokemon(c.name.toLower());
    c.gender = gender;
    c.level = level;
    c.hp = hp;
    c.maxHp = most;
    for (size_t i = 0; i < types.size() && i < 2; i++) c.types[i] = GameData::TypeIcon(types[i]);
    c.rarity = rarity;
    c.item = held;
    if (!c.item.isEmpty()) c.itemPicture = item(155);
    c.status = status;
    return c;
}

PartyView party(int picked = 0)
{
    PartyView v;
    v.tier.known = true;
    v.tier.tier = 2;
    v.tier.next = 3;
    v.tier.words = "GIFTED PARTY";
    v.tier.count = "2 / 3 ";
    v.tier.nextWord = "Champion";
    v.cards = {mon("Tepig", 0, 7, 26, 26, {9}, 2, "Oran Berry"), mon("Cottonee", 1, 5, 19, 19, {11, 17}, 1), mon("Riolu", 0, 6, 9, 22, {1}, 0, "", "PSN"),
               mon("Pidove", 1, 6, 21, 21, {0, 2}, 3), mon("Lillipup", 0, 4, 17, 17, {0}, 4), PartyCard()};
    v.picked = picked;
    v.ability = "Blaze";
    v.buttons = {{"party.do.summary", "SUMMARY", "", {}, UiState::Plain, 0, 2}, {"party.do.moves", "MOVES", "", {}, UiState::Plain, 1, 2}, {"party.do.stats", "STATS", "", {}, UiState::Plain, 0, 3},
                 {"party.do.dress", "DRESS UP", "", {}, UiState::Plain, 1, 3}, {"party.do.switch", "SWITCH", "", {}, UiState::Plain, 2, 3}, {"party.do.item", "ORAN BERRY", "Held item", item(155)}, {"party.do.game", "GAME SCREEN", "Other"}};
    v.said = "Choose a Pokémon.";
    return v;
}

// With `count` field moves, four at most: the most there is to do
PartyView flying(int count, int focus = -1)
{
    PartyView v = party(3);
    v.buttons.resize(5);
    constexpr const char* Moves[] = {"FLY", "CUT", "STRENGTH", "FLASH"};
    for (int i = 0; i < count; i++) v.buttons.push_back({QString("party.do.%1").arg(i), Moves[i], "Field moves", {}, UiState::Plain, i % 2 == 0 && i + 1 == count ? -1 : i % 2, 2});
    v.buttons.push_back({"party.do.item", "GIVE AN ITEM", "Held item", {}, UiState::Plain, 0, 2});
    v.buttons.push_back({"party.do.game", "GAME SCREEN", "Other", {}, UiState::Plain, 1, 2});
    if (focus >= 0) v.buttons[focus].state = UiState::Picked;
    v.said = "Do what with Pidove?";
    return v;
}

PartyView heldItem()
{
    PartyView v = party();
    v.buttons = {{"party.do.give", "GIVE ANOTHER ITEM", "Held item", {}, UiState::Picked}, {"party.do.take", "TAKE ORAN BERRY", "Held item"}, {"party.do.item_back", "BACK", ""}};
    v.said = "Do what with the item?";
    return v;
}

PartyView moving()
{
    PartyView v = party(1);
    v.cards[0].tag = Tag::Moving;
    v.cards[0].faded = true;
    v.off = true;
    v.said = "Move Tepig to where?";
    return v;
}

PartyView teaching()
{
    PartyView v = party();
    v.head = false;
    v.buttons.clear();
    v.held = {item(328), GameData::TypeIcon(16), "TM01", "Hone Claws", "Power --  Accuracy --  PP 15", "The user sharpens its claws to boost its Attack stat and accuracy.", true};
    const Tag tags[] = {Tag::Able, Tag::NotAble, Tag::Able, Tag::Learned, Tag::NotAble};
    for (int i = 0; i < 5; i++) { v.cards[i].tag = tags[i]; v.cards[i].faded = tags[i] == Tag::NotAble; }
    v.said = "Teach which Pokémon?";
    return v;
}

PartyView currency()
{
    PartyView v = teaching();
    v.held = {item(92), {}, "Ragged Tooth", "×1 in the Bag", "", "One random affix of a Pokémon becomes a new one."};
    for (PartyCard& c : v.cards) { c.tag = c.there ? Tag::Able : Tag::None; c.faded = false; c.rarityBelow = c.there; }
    v.cards[2].tag = Tag::NotAble;
    v.cards[2].faded = true;
    v.buttons = {{"party.do.use_item", "USE IT ON TEPIG", "", {}, UiState::Picked}};
    v.paper = {PaperPart::Who("Tepig", "Gifted"), PaperPart::Words("One of its affixes (2 now) becomes a new one. Which one is luck."), PaperPart::Words("Lit by Victini, the Swift", PaperPart::Tone::Now)};
    v.said = "Use on which Pokémon?";
    return v;
}

PartyView candy()
{
    PartyView v = currency();
    for (PartyCard& c : v.cards) { c.rarityBelow = false; c.gain = c.tag == Tag::Able ? "+12 EVs" : ""; }
    v.paper = {PaperPart::Who("Tepig"), PaperPart::Words("It gains 12 EVs in HP."), PaperPart::Number("HP EVs", "20", "32"), PaperPart::Number("Max. HP", "26", "27"), PaperPart::Number("All EVs (of 510)", "40", "52")};
    return v;
}

PaperPart affix(int i, const QString& name, const QString& text, const QString& behind = {}, const QString& split = {})
{
    PaperPart p = PaperPart::Affix(name, i % 2 ? PaperPart::Tone::Suffix : PaperPart::Tone::Prefix);
    p.text = text;
    p.split = split;
    p.behind = behind;
    p.affix = i;
    return p;
}

PartyView done(int stay = 1)
{
    PartyView v = party();
    v.whole = true;
    v.paper = {PaperPart::Who("Tepig", "Gifted"), PaperPart::Section("BEFORE", PaperPart::Tone::Gone), PaperPart::Affix("Lit by Victini", PaperPart::Tone::Gone), PaperPart::Section("AFTER", PaperPart::Tone::Now),
               affix(0, "Watched by Cresselia", "It heals a little after\neach turn.")};
    for (int i = 1; i <= stay; i++) v.paper.push_back(affix(i, "the Swift", "", "stays."));
    v.said = "One of Tepig's affixes changed.";
    return v;
}

// The longest result there is: every affix of a Legendary for another (the longest names and texts of src/affixes.json),
// and what became of its moves (CurrencyPick.cpp, MovesSaid)
PartyView rerolled(const QString& moves)
{
    constexpr const char* Now[][2] = {{"Graced by Virizion", "It heals a little when its moves work, more with status moves, and may cure its own status at the end of each turn."},
                                      {"the Hoarder", "The first Berry it eats in a battle works twice, and its Berries heal more and soften hits more."},
                                      {"Kindled by Entei", "Its attacks are stronger at half HP or below, or while it or its target has a status. A burn doesn't weaken them."},
                                      {"the Marksman", "Its moves that don't make contact are more accurate and may land critical hits more easily."},
                                      {"Marked by Giratina", "Its attacks ignore part of the target's defenses and its raised stats. Most hit through Protect for less damage."},
                                      {"the Scrapper", "Its Attack rises when a foe lowers its stats, a few times a battle at most."},
                                      {"Cleansed by Suicune", "When it comes out, its partner heals some HP and may be cured of its status."},
                                      {"the Electric Veteran", "Its moves of that type are stronger, and moves of that type hurt it less."}};
    PartyView v = party();
    v.whole = true;
    v.paper = {PaperPart::Who("Fletchinder", "Legendary"), PaperPart::Words(moves), PaperPart::Section("BEFORE", PaperPart::Tone::Gone)};
    for (const char* gone : {"Watched by Cresselia", "Spurred by Terrakion", "Struck by Thundurus", "Carried by Tornadus", "the Weathered", "the Stubborn", "the Swift", "the Fighting Veteran"})
        v.paper.push_back(PaperPart::Affix(gone, PaperPart::Tone::Gone));
    v.paper.push_back(PaperPart::Section("AFTER", PaperPart::Tone::Now));
    for (int i = 0; i < int(std::size(Now)); i++) v.paper.push_back(affix(i, Now[i][0], Now[i][1]));
    v.said = "Fletchinder's affixes changed.";
    return v;
}

// A Pokemon's affixes in numbers, `count` of them
PartyView numbers(int count)
{
    PartyView v = party();
    v.whole = true;
    v.paper = {PaperPart::Who("Tepig", "Legendary")};
    for (int i = 0; i < count; i++) v.paper.push_back(affix(i, i % 2 ? "the Swift III" : "Watched by Cresselia II", "It heals 6% of its HP after each turn, and 9% while its HP is under a half.", {}, "6% + 1.5% from HP EVs"));
    return v;
}

// ... every one with a subtitle too
PartyView titled(PartyView v)
{
    for (PaperPart& p : v.paper)
        if (p.affix >= 0) p.subtitle = "Dialga's Champion";
    return v;
}

// ... and a line break in what it does
PartyView broken(PartyView v)
{
    for (PaperPart& p : v.paper)
        if (p.affix >= 0) p.text[p.text.indexOf(' ', p.text.size() / 3)] = '\n';
    return v;
}

PartyView giving(int count, int picked = 2)
{
    PartyView v = heldItem();
    v.said = "Choose an item to give.";
    PartyView::Give& g = v.give;
    g.open = true;
    g.title = "Give to Tepig";
    g.all = (count + PartyLook::GiveColumns - 1) / PartyLook::GiveColumns;
    constexpr int Ids[] = {4, 17, 155, 151, 234, 538};
    for (int i = 0; i < std::min(count, PartyLook::GiveColumns * PartyLook::GiveRows); i++) g.items.push_back({QString("party.give.%1").arg(i), QString("×%1").arg(i + 1), item(Ids[i % 6])});
    g.picked = count ? picked : -1;
    if (count) { g.name = "Oran Berry"; g.words = "Restores 10 HP in a pinch."; }
    return v;
}

PartyView swapping()
{
    PartyView v = heldItem();
    v.ask.kind = BagAsk::Kind::YesNo;
    v.ask.name = "party.ask";
    v.ask.words = "Tepig is already holding one Oran Berry. Would you like to switch the two items?";
    v.ask.answers = {{"party.ask.yes", "YES"}, {"party.ask.no", "NO"}};
    return v;
}

struct Drawn { QImage picture; UiTargets targets; };

void draw(QPainter& p, UiPage& page, const PartyView& v, bool rosa)
{
    using namespace UiButton;
    const bool list = v.head && !v.whole && !v.off && !v.ask && !v.give.open;
    PartyLook::Paint(p, page, art(), rosa, v, list ? prompts({{{A}, "CHOOSE"}, {{Select}, "SWITCH"}, {{L, R}, "SUMMARY"}, {{B}, "BACK"}}) : prompts({{{A}, "CHOOSE"}, {{B}, "BACK"}}),
                     prompts(v.help.isEmpty() ? std::vector<UiPrompt>{{{KeyBindings::Buttons + HK_AffixNumbers}, "HOLD FOR AFFIXES"}} : std::vector<UiPrompt>{}));
}

Drawn paint(const PartyView& v, QSize size = {1920, 1080}, bool rosa = false)
{
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.fill(QColor(74, 138, 74));
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), rosa, d.targets, true);
    draw(p, page, v, rosa);
    return d;
}

std::map<std::string, PartyView> all()
{
    std::map<std::string, PartyView> pages = {{"party", party()}, {"party-field", flying(1, 5)}, {"party-field-four", flying(4)}, {"party-item", heldItem()}, {"party-switch", moving()}, {"party-teach", teaching()}, {"party-currency", currency()},
                                              {"party-candy", candy()}, {"party-currency-done", done()}, {"party-numbers", numbers(2)}, {"party-numbers-eight", numbers(8)},
                                              {"party-rerolled-forgot", rerolled("It forgot Dazzling Gleam and learned Water Shuriken.")}, {"party-rerolled-waits", rerolled("It knows four moves, so Dazzling Gleam waits on its Moves page.")},
                                              {"party-numbers-titled", titled(numbers(8))}, {"party-rerolled-titled", titled(rerolled("It forgot Dazzling Gleam and learned Water Shuriken."))},
                                              {"party-rerolled-broken", broken(titled(rerolled("It forgot Dazzling Gleam and learned Water Shuriken.")))},
                                              {"party-give", giving(6)}, {"party-give-many", giving(40)},
                                              {"party-give-none", giving(0)}, {"party-swap", swapping()}};
    PartyView ill = party(2);
    constexpr const char* Ails[] = {"SLP", "BRN", "FRZ", "PAR", "FNT"};
    for (int i = 0; i < 5; i++) ill.cards[i].status = Ails[i];
    ill.cards[4].hp = 0;
    ill.cards[4].faded = true;
    ill.cards[5].there = ill.cards[5].egg = true;
    ill.cards[5].name = "Egg";
    pages["party-ill"] = ill;
    return pages;
}

// Its paper is so wide that it lies over the cards
bool wide(const std::string& page) { return page == "party-numbers-eight" || page == "party-numbers-titled" || page.find("rerolled") != std::string::npos; }

// cards: a wide paper lies over them
QStringList names(const PartyView& v, bool cards)
{
    if (v.ask) return {"party.ask.yes", "party.ask.no"};
    QStringList all;
    if (v.give.open)
    {
        all << "party.give.back";
        for (const PartyView::Give::Item& one : v.give.items) all << one.target;
        return all;
    }
    all << "party.close" << "party.back";
    if (!v.off && !v.whole)
        for (const PartyView::Button& b : v.buttons) all << b.target;
    for (const PaperPart& part : v.paper)
        if (part.affix >= 0) all << QString("party.affix.%1").arg(part.affix);
    if (cards) all << "party.mon.0" << "party.mon.4";
    return all;
}

// A phone's paper that is longer than the page, pulled to its end by steps: every affix comes into view, whole, in
// order; at the end nothing is left below
void pulled(const Phone& phone, PartyView v, const PartyLook::LongPaper& paper, const std::string& where)
{
    std::map<int, qreal> tallest;
    const qreal end = paper.all - paper.view.height();
    QImage last;
    for (int step = 0; step <= 12; step++)
    {
        v.paperAt = end * step / 12;
        const OnPhone d = onPhone(phone, false, false, [&](QPainter& p, UiPage& page) { draw(p, page, v, false); });
        const QRectF sheet = d.targets.rect("party.paper");
        for (const PaperPart& part : v.paper)
            if (const QRectF r = d.targets.rect(QString("party.affix.%1").arg(part.affix)); part.affix >= 0 && !r.isEmpty())
            {
                check(sheet.contains(r) && d.targets.at(r.center()) == QString("party.affix.%1").arg(part.affix), where + "an affix is felt on the paper alone");
                tallest[part.affix] = std::max(tallest[part.affix], r.height());
            }
        check(d.targets.crowded().isEmpty(), where + "pulled: too near another: " + d.targets.crowded().join(' ').toStdString());
        check(step == 0 || d.picture != last, where + "every pull moves it");
        last = d.picture;
        if (step == 12) check(!d.targets.rect("party.affix.7").isEmpty() && d.targets.rect("party.affix.7").height() >= tallest[7], where + "at its end the last affix is whole");
    }
    check(tallest.size() == 8, where + "all eight affixes come into view, " + std::to_string(tallest.size()));
    v.paperAt = 1e6;
    const OnPhone past = onPhone(phone, false, false, [&](QPainter& p, UiPage& page) { draw(p, page, v, false); });
    check(past.picture == last, where + "and no further than its end");
}

// On every phone: everything there is on a computer, in reach and readable, and nothing over the foot
void onPhones()
{
    std::map<std::string, PartyView> pages = all();
    pages["party-help"] = party();
    pages["party-help"].tier.partners = true;
    pages["party-help"].help = "Hold a Pokémon: its affixes";
    for (const Phone& phone : phones())
        for (const auto& one : pages)
        {
            const std::string where = std::string(phone.name) + ", " + one.first + ": ";
            PartyView v = one.second;
            v.finger = true;
            bool signs = false, fits = true;
            UiScroll more;
            PartyLook::LongPaper paper;
            const auto paints = [&](QPainter& p, UiPage& page) {
                draw(p, page, v, false);
                paper = PartyLook::LongPaperOf(page, art(), v);
                if (paper.all) more.paint(page, paper.view, {qreal(paper.all), qreal(paper.view.height()), v.paperAt}, 0, true);
                if (v.give.open) more.paint(page, PartyLook::GivePlaces(page, v.give.all).scroll, {qreal(v.give.all), qreal(PartyLook::GiveRows), 0}, 0, true);
                signs = more.state()["shown"].toBool();
                fits = !v.whole || PartyLook::Fits(page, art(), v.paper, true);
            };
            const OnPhone d = onPhone(phone, false, false, paints);
            onThePhone(phone, d, where);
            readable(phone, paints, where);
            check(fits, where + "the paper has room for all of it");
            check(!paper.all || (paper.view.height() < paper.all && (one.first.find("rerolled") != std::string::npos || one.first.find("titled") != std::string::npos)), where + "only the longest results scroll");
            check(signs == (paper.all || (v.give.open && v.give.all > PartyLook::GiveRows)), where + "the sign is there when there is more, and only then");
            if (paper.all)
            {
                pulled(phone, v, paper, where);
                v.paper.clear();   // (its affixes: there)
            }
            for (const QString& name : names(v, one.first.find("numbers") == std::string::npos && !wide(one.first)))
            {
                const QRectF r = d.targets.rect(name);
                check(!r.isEmpty() && phone.room.adjusted(-0.1, -0.1, 0.1, 0.1).contains(r) && d.targets.at(r.center()) == name, where + name.toStdString());
                if (name.startsWith("party.do.")) check(r.bottom() < d.targets.rect("party.back").top(), where + name.toStdString() + " is clear of the foot");
            }
            if (!one.second.paper.empty()) check(d.targets.rect("party.paper").bottom() < d.targets.rect("party.back").top(), where + "the paper is clear of the foot");
            if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty() && (&phone == &phones()[0] || &phone == &phones()[4]))
                check(d.picture.save(dir + "/phone-" + QString::fromStdString(one.first) + (&phone == &phones()[0] ? ".png" : "-low.png")), where + "saved");
        }
}

void taps()
{
    const PartyView finger = done(4);
    std::map<std::string, PartyView> pages = all();
    pages["done, for a finger"] = finger;
    for (auto& [what, v] : pages) v.finger = true;   // (with a mouse the affixes stand closer)
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (const auto& [what, v] : pages)
        {
            const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + ", " + what + ": ";
            const UiTargets at = paint(v, size).targets;
            for (const QString& name : names(v, !wide(what)))
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name.toStdString());
            }
            check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(at.at(QPointF(2, size.height() / 2)).isEmpty(), where + "beside it is nothing of it");
            check((v.give.open || v.ask) == at.rect("party.window").isEmpty(), where + "the page's own only while it asks nothing");
            if (v.off) check(at.rect("party.do.summary").isEmpty(), where + "no button does anything while a place is picked");
            if (!v.cards[5].there) check(at.rect("party.mon.5").isEmpty(), where + "an empty place is none to tap");
        }
}

void kept()
{
    for (const auto& one : all())
        piecesOf(one.first, [&] { paint(one.second); });
}

using Fact = FactOf<PartyView>;
void differ(const PartyView& v, const std::vector<Fact>& facts, const std::string& where) { eachShows(v, facts, where, [](const PartyView& v) { return paint(v).picture; }); }

void facts()
{
    const std::vector<Fact> page = {
        {"the tier", [](PartyView& v) { v.tier.tier = 3; }}, {"its words", [](PartyView& v) { v.tier.words = "NO TIER"; }, true}, {"how many reach the next", [](PartyView& v) { v.tier.count = "1 / 3 "; }, true},
        {"the next one", [](PartyView& v) { v.tier.nextWord = "Legendary"; }, true}, {"that it is the highest", [](PartyView& v) { v.tier.next = -1; }, true}, {"that it is the partner's", [](PartyView& v) { v.tier.partners = true; }, true},
        {"a game without affixes", [](PartyView& v) { v.tier.known = false; }}, {"how to see the affixes", [](PartyView& v) { v.help = "Hold a Pokémon: affixes"; }, true},
    };
    // the card `i`: the picked one is a piece of its own, the others are on the page
    const auto card = [](int i) {
        return std::vector<Fact>{
            {"a name", [i](PartyView& v) { v.cards[i].name = "Emboar"; }, true}, {"a level", [i](PartyView& v) { v.cards[i].level = 99; }, true}, {"a gender", [i](PartyView& v) { v.cards[i].gender = 2; }, true}, {"HP", [i](PartyView& v) { v.cards[i].hp = 2; }},
            {"the most HP", [i](PartyView& v) { v.cards[i].maxHp = 300; }}, {"a picture", [i](PartyView& v) { v.cards[i].picture = item(17); }}, {"a type", [i](PartyView& v) { v.cards[i].types[0] = item(4); }},
            {"a second type", [i](PartyView& v) { v.cards[i].types[1] = item(4); }}, {"a held item", [i](PartyView& v) { v.cards[i].item = "Leftovers"; }, true}, {"its picture", [i](PartyView& v) { v.cards[i].item = "Oran Berry"; v.cards[i].itemPicture = item(4); }},
            {"a rarity", [i](PartyView& v) { v.cards[i].rarity = 4; }}, {"that it can", [i](PartyView& v) { v.cards[i].tag = Tag::Able; }, true}, {"that it can't", [i](PartyView& v) { v.cards[i].tag = Tag::NotAble; }, true},
            {"that it knows it", [i](PartyView& v) { v.cards[i].tag = Tag::Learned; }, true}, {"that it moves", [i](PartyView& v) { v.cards[i].tag = Tag::Moving; }, true}, {"what it gets", [i](PartyView& v) { v.cards[i].gain = "+12 EVs"; }, true},
            {"its rarity below", [i](PartyView& v) { v.cards[i].rarityBelow = true; }}, {"an ailment", [i](PartyView& v) { v.cards[i].status = "SLP"; }}, {"an Egg", [i](PartyView& v) { v.cards[i].egg = true; }}, {"an empty place", [i](PartyView& v) { v.cards[i].there = false; }}};
    };
    const std::vector<Fact> side = {{"the ability", [](PartyView& v) { v.ability = "Thick Fat"; }, true}, {"a button's words", [](PartyView& v) { v.buttons[0].words = "OTHER"; }, true}, {"the button picked", [](PartyView& v) { v.buttons[1].state = UiState::Picked; }, true},
                                    {"one that is off", [](PartyView& v) { v.buttons[1].state = UiState::Locked; }, true}, {"a button's picture", [](PartyView& v) { v.buttons[0].icon = item(17); }}, {"a section", [](PartyView& v) { v.buttons.back().section = "More"; }, true},
                                    {"a button fewer", [](PartyView& v) { v.buttons.pop_back(); }, true}, {"that they are off", [](PartyView& v) { v.off = true; }, true}};
    const Fact words = {"the white box", [](PartyView& v) { v.said = "That can't be done."; }, true}, picked = {"the picked one", [](PartyView& v) { v.picked = 1; }};
    differ(party(), page, "the page: ");
    differ(party(), card(0), "the picked card: ");
    differ(party(), card(1), "a card: ");
    differ(party(), side, "the right side: ");
    differ(party(), {words, picked}, "the page: ");
    // while it asks all of that is in one piece, dimmed
    const std::vector<Fact> seen = card(0);   // (what of it the list leaves to be seen)
    differ(giving(40), {seen[0], seen[1], seen[5]}, "behind the list: ");
    differ(swapping(), page, "behind the question: ");
    differ(swapping(), card(0), "behind the question: ");
    differ(swapping(), {side[0], side[1], side[7], words, picked}, "behind the question: ");
    differ(swapping(), {{"what is asked", [](PartyView& v) { v.ask.words = "Switch them?"; }, true}, {"the answer picked", [](PartyView& v) { v.ask.picked = 1; }, true}}, "the question: ");
    differ(giving(40), {{"to whom", [](PartyView& v) { v.give.title = "Give to Riolu"; }, true}, {"the item's name", [](PartyView& v) { v.give.name = "Potion"; }, true}, {"what it does", [](PartyView& v) { v.give.words = "Other words."; }, true},
                        {"how many", [](PartyView& v) { v.give.items[0].count = "×99"; }, true}, {"a picture", [](PartyView& v) { v.give.items[0].picture = item(328); }}, {"the item picked", [](PartyView& v) { v.give.picked = 3; }}, {"where the list is", [](PartyView& v) { v.give.top = 3; }}},
           "what to give: ");
    differ(teaching(), {{"the item", [](PartyView& v) { v.held.name = "TM02"; }, true}, {"its picture", [](PartyView& v) { v.held.picture = item(17); }}, {"the move", [](PartyView& v) { v.held.second = "Dragon Claw"; }, true}, {"its type", [](PartyView& v) { v.held.type = item(4); }},
                        {"its numbers", [](PartyView& v) { v.held.facts = "Power 80  Accuracy 100  PP 15"; }, true}, {"what it does", [](PartyView& v) { v.held.words = "Other words."; }, true}}, "the item: ");
    differ(candy(), {{"who", [](PartyView& v) { v.paper[0].words = "Riolu"; }, true}, {"what will happen", [](PartyView& v) { v.paper[1].words = "Nothing."; }, true}, {"that it can't", [](PartyView& v) { v.paper[1].tone = PaperPart::Tone::Alarm; }, true},
                     {"a number's name", [](PartyView& v) { v.paper[2].words = "Speed EVs"; }, true}, {"a number", [](PartyView& v) { v.paper[2].now = "21"; }, true}, {"what becomes of it", [](PartyView& v) { v.paper[2].then = "33"; }, true}, {"that it stays", [](PartyView& v) { v.paper[2].then.clear(); }, true}}, "the paper: ");
    differ(done(), {{"a rarity that rose", [](PartyView& v) { v.paper[0].then = "Champion"; }, true}, {"a heading", [](PartyView& v) { v.paper[1].words = "THEN"; }, true}, {"an affix", [](PartyView& v) { v.paper[4].words = "Struck by Thundurus"; }, true}, {"what it does", [](PartyView& v) { v.paper[4].text = "Other words."; }, true},
                    {"where that comes from", [](PartyView& v) { v.paper[4].split = "6% + 1%"; }, true}, {"what became of one", [](PartyView& v) { v.paper[5].behind = "is stronger."; }, true}}, "the result: ");
    check(!changed(paint(party()).picture, paint(party(), {1920, 1080}, true).picture).isNull(), "Rosa's card is hers");
    // (the longest result has no line for a subtitle: beside the name, none left out)
    differ(all()["party-rerolled-titled"], {
        {"the first subtitle", [](PartyView& v) { std::find_if(v.paper.begin(), v.paper.end(), [](const PaperPart& p) { return p.affix >= 0; })->subtitle = "Virizion's Champion"; }},
        {"the last one", [](PartyView& v) { v.paper.back().subtitle = "The old hand"; }}}, "the longest result, ");
}

void moves()
{
    const Drawn a = paint(party(0)), b = paint(party(3));
    const QRect cards = (a.targets.rect("party.mon.0") | a.targets.rect("party.mon.3")).toAlignedRect(), side(1242, 142, 608, 762), all = changed(a.picture, b.picture);
    check(!all.isNull() && (cards.adjusted(0, -12, 0, 0) | side).contains(all), "a move changes cards and the right side alone");
    check(changed(a.picture.copy(cards.x(), 664, cards.width(), 232), b.picture.copy(cards.x(), 664, cards.width(), 232)).isNull(), "... and no other card");
    check(changed(paint(done()).picture.copy(78, 154, 1134, 740), paint(party()).picture.copy(78, 154, 1134, 740)).isNull(), "a paper beside the cards leaves them as they are");

    // on its way: half a row up, one row more in view
    PartyView still = giving(40), half = still;
    for (int i = 0; i < PartyLook::GiveColumns; i++) half.give.items.push_back({QString("party.give.%1").arg(18 + i), "×1", item(4)});
    half.give.pushed = 0.5;
    const Drawn at = paint(half), rest = paint(still);
    const QRect way = changed(at.picture, rest.picture), list = QRect(548, 200, 852, 523);   // (the approved picture's, its bar too)
    check(!way.isNull() && list.contains(way), "the list on its way stays between its ends");
    check(at.targets.rect("party.give.8").y() < rest.targets.rect("party.give.8").y() && !at.targets.rect("party.give.20").isEmpty(), "and its items are felt where they are");
}

void papers()
{
    if (!art().whole()) return;   // (how long the words are is the ROM's to say)
    QImage none(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&none);
    const UiPage page(p, QRectF(none.rect()), art(), false);
    int last = 0;
    for (int count : {2, 4, 8})
    {
        const PartyView v = numbers(count);
        const int wide = qRound(paint(v).targets.rect("party.paper").width());
        check(wide >= last && PartyLook::Fits(page, art(), v.paper, false), std::to_string(count) + " affixes have room, " + std::to_string(wide) + " wide");
        last = wide;
    }
    for (const auto& [name, v] : all())
        if (v.whole) check(PartyLook::Fits(page, art(), v.paper, false) && PartyLook::Fits(page, art(), v.paper, true), name + ": all of the paper has room");
    // where no line is left for them the subtitles go beside the names, then the breaks go: every subtitle is written, and
    // every word of what an affix does
    for (const PartyView& v : {titled(numbers(8)), titled(rerolled("It forgot Dazzling Gleam and learned Water Shuriken.")), broken(titled(rerolled("It forgot Dazzling Gleam and learned Water Shuriken.")))})
    {
        const QStringList lines = wordsWritten([&] { paint(v); });
        check(lines.count("Dialga's Champion") == 8, "eight subtitles are written, " + std::to_string(lines.count("Dialga's Champion")));
        const QString all = lines.join(' ');
        for (const PaperPart& one : v.paper)
            if (one.affix >= 0) check(all.contains(QString(one.text).replace('\n', ' ')), one.words.toStdString() + ": all of its words are written");
    }
    check(last > 608, "eight affixes take more than the right side");
    check(!PartyLook::Fits(page, art(), numbers(30).paper, false), "too many say so");
    paint(numbers(30));   // (and draw no further than the paper)
    check(qRound(paint(done()).targets.rect("party.paper").height()) == 444, "the result's paper is as high as in the approved picture");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    onPhones();
    kept();
    facts();
    moves();
    papers();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
        for (bool rosa : {false, true})
            for (const auto& [name, v] : all()) check(paint(v, {1920, 1080}, rosa).picture.save(dir + "/" + QString::fromStdString(name) + (rosa ? "-rosa.png" : ".png")), name + " is saved");
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
