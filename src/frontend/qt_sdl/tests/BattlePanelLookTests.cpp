/*
    Duotone: the battle's panel in the new look (BattlePanel*Look.h; Duotone docs/UI_LOOK_BUILD.md), alone, without a
    game behind it:
      - every state of the HP boxes, the party balls, the field line, the battle's words, a move's details and the
        details panel is drawn whole, and every button of the battle: large, strip, sign, move and answer, and
        the Bag and the party, on computers and on phones, with the longest names there are;
      - what changes shows, and only that is drawn again.

        cmake --build <build> --target duotone-battlelook-tests && [DUO_ROM=<ROM>] <build>/duotone-battlelook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures; DUO_LOOK_MAP: a battle behind them)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "BattlePanelBoxesLook.h"
#include "BattlePanelCommandLook.h"
#include "BattlePanelSideLook.h"
#include "BattlePanelTextLook.h"
#include "PhoneGlasses.h"
#include "WordsWritten.h"

namespace
{
using BattleBoxesLook::Ball;
using BattleBoxesLook::Box;
using BattleLook::Tag;

const Glass Phone{"a phone", {2340, 1080}, 3, UiRoom::Phone(QRectF(0, 0, 780, 360), PixelCanvas::High)};

QImage canvas(const Glass& on)
{
    QImage img(on.pixels, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(on.density);
    img.fill(0xFF4A8A4A);
    if (const QImage map(qEnvironmentVariable("DUO_LOOK_MAP")); !map.isNull())
    {
        QPainter p(&img);
        p.drawImage(on.window(), map);
    }
    return img;
}

using Draw = std::function<void(QPainter&, UiPage&)>;
QImage paint(const Draw& draw, const Glass& on = WindowGlass({1920, 1080}), bool rosa = false)
{
    QImage img = canvas(on);
    QPainter p(&img);
    UiPage page(p, on.room, art(), rosa);
    draw(p, page);
    return img;
}

void save(const QImage& img, const QString& name)
{
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty()) check(img.save(dir + "/" + name + ".png"), "saved: " + name.toStdString());
}

Box foe(const QString& name = "Thundurus") { return {false, name, 0, 3, 52, false, 120, 154, 0, {}, Box::Role::Waits, false, false, {}}; }
Box mine(const QString& name = "Emboar") { return {true, name, 1, 2, 50, true, 96, 171, 60, {}, Box::Role::Waits, false, false, {}}; }

const char* const Longest = "Crabominable";   // the longest of the 1025 by its letters, as a nickname can be

// ---- the boxes ------------------------------------------------------------------------------------
void everyBox()
{
    const auto show = [](const std::vector<Box>& boxes, bool rosa) {
        return paint([&](QPainter& p, UiPage& page) {
            for (int i = 0; i < int(boxes.size()); i++)
            {
                const BattleBoxesLook::Size size{boxes[i].ours ? BattleBoxesLook::OurWide : BattleBoxesLook::FoeWide, 3, true, false};
                BattleBoxesLook::PaintBox(p, page, {60 + i % 3 * 612, 40 + i / 3 * 170}, size, boxes[i], rosa, UiPage::Left);
            }
        }, WindowGlass({1920, 1080}), rosa);
    };
    std::vector<Box> boxes{foe(), foe(Longest), mine(), mine(Longest), foe("Nidoran♀"), mine("Mr. Mime")};
    boxes[0].tags = {{Tag::Burned, "BRN"}, {Tag::Lowered, "ATK▼1"}, {Tag::Raised, "SPE▲2"}};
    boxes[1].level = 100;
    boxes[1].hp = 20;
    boxes[2].tags = {{Tag::Paralysed, "PAR"}, {Tag::Raised, "SPA▲6"}};
    boxes[3].most = boxes[3].hp = 714;
    boxes[3].level = 100;
    boxes[3].exp = 0;
    boxes[4].hp = 60, boxes[4].gender = 1, boxes[4].rarity = 0;
    boxes[5].hp = 0, boxes[5].tags = {{Tag::Fainted, "FNT"}}, boxes[5].gender = 2, boxes[5].rarity = 4;
    std::vector<Box> choosing{foe(), foe(Longest), mine(), foe("Bronzong"), mine("Emolga"), foe("Klinklang")};
    choosing[0].role = Box::Role::Target, choosing[0].hit = {"38–46%", 8, 0.46};
    choosing[1].role = Box::Role::Aimed, choosing[1].hit = {"KO", 16, 1.0};
    choosing[2].role = Box::Role::User;
    choosing[3].role = Box::Role::Target, choosing[3].hit = {"", 0, 0};
    choosing[4].role = Box::Role::Target, choosing[4].hit = {"12–15%", 1, 0.15};
    choosing[5].role = Box::Role::Far;
    std::vector<Box> held{mine(), mine(), foe(), foe(), foe(), mine()};
    held[0].role = held[1].role = Box::Role::Commanded, held[1].lit = true;
    held[2].open = held[5].open = true;
    held[3].hit = {"breaks sub", 4, 0};
    held[4].hit = {"40–48% of sub", 1, 0};
    for (const bool rosa : {false, true})
    {
        const QString who = rosa ? "-rosa" : "";
        save(show(boxes, rosa), "boxes" + who);
        save(show(choosing, rosa), "boxes-choosing" + who);
        save(show(held, rosa), "boxes-held" + who);
    }
    // each thing a box says shows
    const QImage plain = show({mine()}, false);
    const auto differs = [&](const std::string& what, const std::function<void(Box&)>& change) { Box b = mine(); change(b); check(show({b}, false) != plain, "a box shows " + what); };
    differs("its rarity", [](Box& b) { b.rarity = 4; });
    differs("the sync", [](Box& b) { b.synced = false; });
    differs("its HP", [](Box& b) { b.hp = 20; });
    differs("its EXP", [](Box& b) { b.exp = 10; });
    differs("its gender", [](Box& b) { b.gender = 0; });
    differs("a tag", [](Box& b) { b.tags = {{Tag::Asleep, "SLP"}}; });
    differs("that it is asked for", [](Box& b) { b.role = Box::Role::Commanded; b.lit = true; });
    differs("that it is open", [](Box& b) { b.open = true; });
    // a synced one's mark is its level's ink: what that changes lies where LevelPlace says (a pixel of the game's round it)
    Box free = mine();
    free.synced = false;
    const QImage white = show({free}, false);
    const QRect level = BattleBoxesLook::LevelPlace(art(), {60, 40}, {BattleBoxesLook::OurWide, 3, true, false}, mine()).adjusted(-3, -3, 3, 3);
    bool inside = true;
    for (int y = 0; y < plain.height(); y++)
        for (int x = 0; x < plain.width(); x++) inside = inside && (plain.pixel(x, y) == white.pixel(x, y) || level.contains(x, y));
    check(inside, "a synced one's mark stands where its level does");
}

// The mark of a caught species has its own place in every size of a foe's box: with the longest name, a gender, Lv. 100,
// what a move does and every tag, nothing else is drawn there, and nothing beside it changes with it
void caught()
{
    const std::pair<const char*, BattleBoxesLook::Size> sizes[] = {
        {"on a computer", {BattleBoxesLook::FoeWide, 3, true, false}}, {"on a phone", {BattleBoxesLook::FoeWide, 2, true, false}},
        {"in a triple", {178, 2, true, false}}, {"in a phone's triple", {132, 3, false, true}}};
    for (const auto& of : sizes)
        for (const bool open : {false, true})
        {
            const char* const where = of.first;
            const BattleBoxesLook::Size size = of.second;
            const QPoint at(60, 60);
            const auto show = [&](const Box& b) { return paint([&](QPainter& p, UiPage& page) { BattleBoxesLook::PaintBox(p, page, at, size, b, false, UiPage::Left); }); };
            const std::string what = std::string(" ") + where + (open ? ", its details open" : "");
            Box full = foe(Longest);
            full.gender = 1, full.level = 100, full.rarity = 4, full.open = open;
            full.role = Box::Role::Target, full.hit = {"40–48% of sub", 1, 0};
            if (!open) full.tags = {{Tag::Burned, "BRN"}, {Tag::Lowered, "ATK▼1"}, {Tag::Raised, "SPE▲2"}};
            Box bare = full;
            bare.name.clear(), bare.gender = bare.rarity = 0, bare.level = 1;
            const QImage without = show(full), empty = show(bare);
            full.caught = true;
            const QImage with = show(full);
            const QRect mark = BattleBoxesLook::CaughtPlace(at, size);
            save(with, QString("box-caught-%1-%2%3").arg(size.wide).arg(size.k).arg(open ? "-open" : ""));
            check(with.copy(mark) != without.copy(mark), "a caught one's mark shows" + what);
            check(without.copy(mark) == empty.copy(mark), "no letter reaches into its place" + what);
            int beside = 0;
            for (int y = 0; y < with.height(); y++)
                for (int x = 0; x < with.width(); x++) beside += with.pixel(x, y) != without.pixel(x, y) && !mark.contains(x, y);
            check(beside == 0, "the rest of the box stands as it did" + what);
        }
}

// In a triple and on phones: narrow, the longest names keep their level's figures
void narrow()
{
    Box six[] = {foe(Longest), foe("Accelgor"), foe("Chandelure"), mine(Longest), mine("Emolga"), mine("Carracosta")};
    for (Box& b : six) b.gender = 1, b.level = 100;
    save(paint([&](QPainter& p, UiPage& page) {
        for (int i = 0; i < 6; i++) BattleBoxesLook::PaintBox(p, page, {i < 3 ? 796 + 366 * i : 32 + 366 * (i - 3), i < 3 ? 36 : 920}, {178, 2, true, false}, six[i], false, UiPage::Left);
    }), "triple");
    for (Box& b : six) b.tags.clear();
    six[0].role = Box::Role::Target, six[0].hit = {"38–46%", 8, 0.46};
    save(paint([&](QPainter& p, UiPage& page) {
        for (int i = 0; i < 6; i++) BattleBoxesLook::PaintBox(p, page, {i < 3 ? 80 + 416 * i : 80 + 416 * (i - 3), i < 3 ? 56 : 500}, {132, 3, false, true}, six[i], false, UiPage::Left);
    }), "triple-phone");
    // the most that is said there, of an ally and of a foe
    Box most[] = {mine("Emolga"), mine("Emolga"), foe("Bronzong")};
    most[0].hit = {"97–100%", 4, 1.0}, most[1].hit = most[2].hit = {"40–48% of sub", 1, 0};
    for (Box& b : most) b.role = Box::Role::Target, b.tags.clear();
    save(paint([&](QPainter& p, UiPage& page) {
        for (int i = 0; i < 3; i++) BattleBoxesLook::PaintBox(p, page, {80 + 416 * i, 500}, {132, 3, false, true}, most[i], false, UiPage::Left);
    }), "most-said-phone");
}

// What a move does, at its longest, stays inside every place it is said in, and its times keep clear of its figures
void reach()
{
    using namespace BattleLook;
    struct Place { const char* what; int wide, k; ReachStyle style; bool allyToo; };
    const auto box = [](const BattleBoxesLook::Size& size, bool ours) { return BattleBoxesLook::RowWide(size, ours) * size.k; };
    const auto choice = [](int wide, int k) { return BattleCommandLook::Row{{}, wide, k, UiPage::Right}.inside() * k; };
    const BattleBoxesLook::Size narrow{132, 3, false, true};
    const Place places[] = {
        {"a foe's box", box({BattleBoxesLook::FoeWide, 3}, false), 3, ReachStyle::Tags, true},
        {"our box", box({BattleBoxesLook::OurWide, 3}, true), 3, ReachStyle::Tags, true},
        {"a foe's narrow box", box(narrow, false), 3, ReachStyle::Tags, false},
        {"our narrow box", box(narrow, true), 3, ReachStyle::Tags, false},
        {"a target by the circle", choice(188, 2), 2, ReachStyle::Plain, true},
        {"a target by the circle on a phone", choice(150, 3), 3, ReachStyle::Plain, false},
    };
    int looked = 0;
    paint([&](QPainter&, UiPage& page) {
        page.piece(QRect(0, 0, 9, 9), PictureKey("test.reach"), [&](UiPainter& ui) {
            for (const Place& p : places)
            {
                const std::string where = std::string(" in ") + p.what;
                check(ReachGap * p.k >= ui.width("0", {UiType::Body.face, p.k}) - p.k, "a digit's room before the figures" + where);
                for (const char* const words : {"97–100%", "KO", "breaks sub", "40–48% of sub", "120–141% of sub"})
                    for (const int times4 : {-1, 0, 1, 2, 4, 8, 16})
                    {
                        const Reach fit = FitReach(ui, {words, times4, true}, p.wide, p.style, p.k);
                        check(ReachWidth(ui, fit, p.style, p.k) <= p.wide, std::string(words) + " fits" + where);
                        looked++;
                    }
                const Reach longest = FitReach(ui, {"40–48% of sub", 1, true}, p.wide, p.style, p.k);
                check(longest.times4 == 1 && longest.words.endsWith("sub") && longest.ally == p.allyToo, "the longest keeps its times" + where);
            }
        }, UiPage::Left);
    });
    check(looked > 0, "what a move does was measured");
}

void ballsAndField()
{
    const std::vector<Ball> six{Ball::Able, Ball::Status, Ball::Fainted, Ball::Able, Ball::Empty, Ball::Empty};
    const BattleBoxesLook::Field field{"Tailwind 3 · Reflect 2", "Rain 4 · Trick Room 3", "Spikes ×3 · Stealth Rock"};
    QRect at;
    const QImage a = paint([&](QPainter&, UiPage& page) { BattleBoxesLook::PaintBalls(page, {66, 1022}, 2, six, UiPage::Left); at = BattleBoxesLook::PaintField(page, art(), {28, 836}, 2, field, UiPage::Left); });
    save(a, "balls-field");
    check(!at.isEmpty() && at.x() == 28 && at.x() + at.width() < 1920, "the field line stands inside the page");
    check(a != paint([&](QPainter&, UiPage& page) { BattleBoxesLook::PaintBalls(page, {66, 1022}, 2, six, UiPage::Left); }), "the field shows");
}

// ---- the words ------------------------------------------------------------------------------------
void words()
{
    const QString said = "The foe's Thundurus used\nThunderbolt!";
    const BattleTextLook::Where where{{36, 826}, 344, 3, UiPage::Left};
    QRect whole, half;
    const QImage a = paint([&](QPainter&, UiPage& page) { whole = BattleTextLook::PaintWords(page, art(), where, said, int(said.size()), true); });
    const QImage b = paint([&](QPainter&, UiPage& page) { half = BattleTextLook::PaintWords(page, art(), where, said, 12, false); });
    save(a, "words");
    save(b, "words-half");
    check(whole == half && whole.width() == 1032 && whole.y() + whole.height() == 826, "the box stands while its words are printed");
    check(a != b, "... as far as they are printed");
    QRect four;
    save(paint([&](QPainter&, UiPage& page) { four = BattleTextLook::PaintWords(page, art(), where, QString("Crabominable's Tera Shell made it hard to hurt it any more than that, and its partner's Friend Guard did the rest of the work today!"), 999, true); }), "words-long");
    check(four.height() > whole.height(), "more words, a higher box");
}

BattleTextLook::Move flare()
{
    return {"Flare Blitz", 9, "physical", "120", "100", 12, 15, {{"Thundurus", 4, "61–72%"}, {"Ferrothorn", 16, "KO"}, {"Samurott", 2, "20–24%"}},
            "The user cloaks itself in fire and charges the target. This also damages the user quite a lot. This attack may leave the target with a burn."};
}

void moves()
{
    BattleTextLook::Move move = flare();
    const BattleTextLook::Where where{{36, 826}, 400, 2, UiPage::Left};
    const auto show = [&](const BattleTextLook::Move& m) { return paint([&](QPainter&, UiPage& page) { BattleTextLook::PaintMove(page, art(), where, m); }); };
    const QImage a = show(move);
    save(a, "move");
    move.reach[0].words = "KO";
    check(a != show(move), "what a move does shows");
    move = flare();
    for (int i = 0; i < 2; i++) move.reach.push_back({Longest, 8, "40–48% of sub"});
    move.reach[1].times4 = 2, move.reach[2].times4 = 1;
    move.name = "Never-Ending Nightmare";
    save(show(move), "move-long");
}

BattleTextLook::Details legendary()
{
    BattleTextLook::Details d;
    d.name = "Thundurus", d.rarity = 4, d.level = 52, d.least = 6, d.most = 8;
    const char* const names[] = {"Swift", "of the Titan", "Venomous", "of Echoes", "Prodigy's", "of the Phoenix", "Stalwart", "of Thorns"};
    for (int i = 0; i < 8; i++)
        d.affixes.push_back({{names[i], "Its moves of a type hit harder the more of its partner's HP is gone.", i == 2 ? "15% + 2.5% from Speed EVs" : "", i == 2}, i % 2 == 0, true});
    d.foot = "Sprite and animation: the original game.";
    return d;
}

// Where the panel puts them (Places, BattlePanelLook.cpp), in a double
struct DetailsRoom { BattleTextLook::OwnWhere own; BattleTextLook::FoeWhere foe; };
DetailsRoom detailsRoom(bool phone)
{
    if (phone) return {{{{171, 862}, 364, 3, UiPage::Left}, 194, 1283}, {{QRect(320, 32, 778, 785), QRect(177, 200, 921, 617)}, QRect(177, 200, 1271, 617), 3, UiPage::Left}};
    return {{{{36, 826}, 400, 2, UiPage::Left}, 197, 1084}, {{QRect(139, 42, 559, 774), QRect(34, 145, 664, 671)}, QRect(34, 203, 1080, 613), 2, UiPage::Left}};
}

void details()
{
    const auto show = [](const BattleTextLook::Details& d, const Glass& on, BattleTextLook::DetailsPlaces& places) {
        return paint([&](QPainter&, UiPage& page) {
            const std::string who = d.name.toStdString() + ", " + std::to_string(d.affixes.size()) + " affixes, " + on.name;
            const auto& [own, foe] = detailsRoom(on.room.phone);
            if (d.ours)
            {
                places = BattleTextLook::PaintOwnDetails(page, art(), own, d);
                check(places.frame.top() >= own.top && places.frame.bottom() < own.box.foot.y(), "our own details fit above our boxes: " + who);
                check(places.frame.x() == own.box.foot.x() && places.frame.width() <= own.widest, "... as wide as there is room: " + who);
                return;
            }
            places = BattleTextLook::PaintFoeDetails(page, art(), foe, d);
            const bool beside = std::any_of(foe.beside.begin(), foe.beside.end(), [&](const QRect& r) { return r.contains(places.frame); });
            check(beside || foe.under.contains(places.frame), "a foe's details fit beside the foes' boxes or under them: " + who);
            check(BattleTextLook::FoeDetailsFrame(art(), foe, d) == places.frame, "... and stand where they're said to");
        }, on);
    };
    std::vector<std::pair<QString, BattleTextLook::Details>> all{{"legendary", legendary()}};
    BattleTextLook::Details d = legendary();
    d.affixes.resize(1), d.rarity = 1, d.least = 0, d.most = 2;
    all.push_back({"trained", d});
    d.affixes.clear();
    all.push_back({"none-found", d});
    d.rarity = d.most = 0;
    all.push_back({"plain", d});
    // the longest two there are, with a level sync
    d = legendary();
    d.name = Longest, d.rarity = 2, d.least = 2, d.most = 4, d.level = 50, d.real = 63;
    const QString text = "Its first move after it comes in hits harder, and the more of its team has fainted, the more HP it gets back from it.";
    d.affixes = {{{"Touched by Virizion", text, "20% + 2.5% from Speed EVs", false}, true, true}, {{"of the Hoarder", text, "20% + 2.5% from Speed EVs", false}, false, true}};
    all.push_back({"two-longest", d});
    // with a line under each name and a line break in each text: two of them, and as many as there can be
    d = legendary();
    for (auto& a : d.affixes) a.words.subtitle = "Kyurem's Champion", a.words.text = "The wanderer\nIts attacks ignore 12.5% of the target's defenses.\nIt is faster.";
    all.push_back({"subtitles-eight", d});
    d.affixes.resize(2), d.rarity = 2, d.least = 2, d.most = 4;
    all.push_back({"subtitles", d});
    const size_t foes = all.size();
    for (size_t i = 0; i < foes; i++)
    {
        d = all[i].second;
        d.ours = true, d.help = "Hold an affix: its numbers";
        all.push_back({"ours-" + all[i].first, d});
    }
    for (const auto& [name, one] : all)
        for (const Glass& on : {WindowGlass({1920, 1080}), Phone})
        {
            BattleTextLook::DetailsPlaces at;
            const QStringList lines = wordsWritten([&, &one = one, &name = name] { save(show(one, on, at), "details-" + name + (on.room.phone ? "-phone" : "")); });
            const QString said = lines.join(' ');
            check(lines.filter("...").isEmpty(), "no line of the details is cut off: " + name.toStdString());
            for (const auto& a : one.affixes)   // (the audit keeps 60 letters of a line: only these cases' lines are all shorter)
                check(!art().whole() || !name.contains("subtitles") || said.contains(QString(a.words.text).replace('\n', ' ')), "every word of what an affix does: " + name.toStdString());
            if (name.endsWith("subtitles")) check(!art().whole() || lines.count("Kyurem's Champion") == 2, "both subtitles: " + name.toStdString());
            check(at.affixes.size() == one.affixes.size(), "a place for each affix");
            for (const QRect& r : at.affixes) check(at.frame.contains(r), "... inside the panel");
        }
}

// ---- the buttons ----------------------------------------------------------------------------------
using namespace BattleCommandLook;

QImage swatch(QRgb colour, QSize size) { QImage img(size, QImage::Format_ARGB32_Premultiplied); img.fill(colour); return img; }

using OnDesk = std::function<void(const Desk&)>;
QImage desk(const OnDesk& draw, bool rosa = false, const Glass& on = WindowGlass({1920, 1080}), QPoint by = {})
{
    return paint([&](QPainter& p, UiPage& page) { draw({p, page, art(), rosa, by, UiPage::Right}); }, on, rosa);
}

// The four choices of the battle's own menu, a move's and a target's page, each as `use` says
void command()
{
    const Choice moves[] = {{"Ember", 9, 2, 25}, {"Never-Ending Fire", 9, 12, 25}, {"Thunder Fang", 12, 15, 15}};
    const auto list = [&](const Desk& d, int picked, bool phone) {
        for (int i = 0; i < 4; i++)
        {
            const Row row{QPoint(phone ? 1014 : 1134, phone ? 584 + i * 112 : 709 + i * 80), phone ? 150 : 188, phone ? 3 : 2, UiPage::Right};
            if (i < int(std::size(moves))) PaintChoice(d, row, moves[i], i == picked ? Use::Picked : Use::Ready);
            else PaintNoMove(d, row);
        }
    };
    const auto menu = [](Use fight, Use rest) {
        return [=](const Desk& d) {
            PaintStrip(d, Strip::Pokemon, rest), PaintStrip(d, Strip::Bag, rest), PaintBig(d, {}, fight);
            PaintSign(d, Sign::Run, rest), PaintSign(d, Sign::Fast, rest);
        };
    };
    save(desk(menu(Use::Picked, Use::Ready)), "command");
    save(desk(menu(Use::Ready, Use::Greyed)), "command-greyed");
    save(desk(menu(Use::Ready, Use::Picked), true), "command-picked-rosa");
    save(desk(menu(Use::Ready, Use::Ready), false, Phone, {-37, -46}), "command-phone");
    for (const bool rosa : {false, true})
        for (const bool on : {false, true})
            save(desk([&](const Desk& d) {
                list(d, on ? -1 : 0, false);
                PaintBig(d, {Big::Mega, "Lucario", swatch(0xFFC03028, {20, 20}), on}, on ? Use::Picked : Use::Ready);
                PaintSign(d, Sign::Back, Use::Ready), PaintSign(d, Sign::Fast, Use::Ready, "MAX");
            }, rosa), QString("mega-%1-%2").arg(on ? "on" : "off", rosa ? "rosa" : "nate"));
    save(desk([&](const Desk& d) {
        list(d, 1, true);
        PaintBig(d, {Big::Who, Longest, swatch(0xFFC03028, {24, 24}), false}, Use::Ready);
        PaintSign(d, Sign::Back, Use::Ready), PaintSign(d, Sign::Fast, Use::Ready, "x3"), PaintSign(d, Sign::Shift, Use::Ready);
    }, false, Phone, {-37, -46}), "moves-phone");
    save(desk([&](const Desk& d) {   // the longest names there are, one held by a finger
        const char* const longest[] = {"Precipice Blades", "Parabolic Charge", "Electric Terrain", "Hyperspace Fury"};
        for (int i = 0; i < 4; i++) PaintChoice(d, {{1014, 584 + i * 112}, 150, 3, UiPage::Right}, {longest[i], 13, 10, 10}, i == 1 ? Use::Held : Use::Ready);
        PaintBig(d, {Big::What, longest[1], swatch(0xFFC03028, {32, 16}), false}, Use::Ready);
        PaintSign(d, Sign::Back, Use::Ready), PaintSign(d, Sign::Fast, Use::Ready, "MAX");
    }, false, Phone, {-37, -46}), "held-phone");
    save(desk([&](const Desk& d) {
        PaintBig(d, {Big::What, "Never-Ending Fire", swatch(0xFFC03028, {32, 16}), false}, Use::Ready);
        PaintSign(d, Sign::Back, Use::Picked), PaintSign(d, Sign::Fast, Use::Greyed);
        PaintNote(d, {1776, 998}, 2, "The room's host decides", UiPage::Right);
        PaintChoice(d, {{1134, 789}, 188, 2, UiPage::Right}, {"Yes", 13}, Use::Ready);
        PaintChoice(d, {{1134, 869}, 188, 2, UiPage::Right}, {"No", 10}, Use::Picked);
    }), "target-and-answers");
    save(desk([&](const Desk& d) {   // targets beside the circle: the usual line, and the longest there is
        const Choice at[] = {{"Patrat", 0, 0, 0, {}, {"97–100%", 4}}, {Longest, 13, 0, 0, {}, {"40–48% of sub", 1}}, {"Serperior", 11, 0, 0, {}, {"40–48% of sub", 1, true}}, {"Charizard", 9, 0, 0, "the user"}};
        for (int i = 0; i < 4; i++) PaintChoice(d, {{1134, 709 + i * 80}, 188, 2, UiPage::Right}, at[i], i == 3 ? Use::Greyed : Use::Ready);
        for (int i = 0; i < 4; i++) PaintChoice(d, {{600, 584 + i * 112}, 150, 3, UiPage::Right}, at[i], i == 3 ? Use::Greyed : Use::Ready);
    }), "targets-by-circle");
    save(desk([](const Desk& d) { PaintBig(d, {Big::GiveUp, {}, {}, false}, Use::Ready); }), "give-up");

    // what a button is in shows, and a press lands on what was drawn
    const auto fight = [&](Use use) { return desk([&](const Desk& d) { PaintBig(d, {}, use); }); };
    check(fight(Use::Ready) != fight(Use::Picked) && fight(Use::Ready) != fight(Use::Greyed), "FIGHT! shows whether it is picked or greyed");
    const auto move = [&](Use use) { return desk([&](const Desk& d) { PaintChoice(d, {{1014, 584}, 150, 3, UiPage::Right}, moves[0], use); }, false, Phone); };
    check(move(Use::Held) != move(Use::Ready) && move(Use::Held) != move(Use::Picked), "a move held by a finger is lit, without the cursor's brackets");
    const auto fast = [&](const QString& speed) { return desk([&](const Desk& d) { PaintSign(d, Sign::Fast, Use::Ready, speed); }); };
    check(fast({}) != fast("MAX") && fast("MAX") != fast("x3"), "fast forward shows whether it runs, and how fast");
    const QImage grey = desk([](const Desk& d) { PaintSign(d, Sign::Back, Use::Greyed); });
    const QRgb middle = grey.pixel(1840, 760);
    check(qRed(middle) == qGreen(middle) && qGreen(middle) == qBlue(middle), "a greyed button has no colour left");
    desk([](const Desk& d) {
        const QRect big = PaintBig(d, {}, Use::Ready), run = PaintSign(d, Sign::Run, Use::Ready), bag = PaintStrip(d, Strip::Bag, Use::Ready);
        check(big.size() == QSize(376, 368) && run.center().x() > 1830 && bag.bottom() < 1002, "the buttons say where they stand");
    });
}

// ---- the Bag and the party over the battle --------------------------------------------------------
namespace Side = BattleSideLook;

constexpr UiPlace SideRight{UiPlace::Right, UiPlace::Centre};

using OnCard = std::function<void(const Side::Card&)>;
QImage card(const OnCard& draw, bool rosa = false, const Glass& on = WindowGlass({1920, 1080}), const std::function<QRect(const Side::Places&)>& cursor = {})
{
    return paint([&](QPainter&, UiPage& page) {
        const Side::Places at({1916 - Side::Places::Wide, 40});
        Side::Card c{page, art(), rosa, at, SideRight, 0, {}};
        if (cursor) c.cursor = cursor(at);
        draw(c);
    }, on, rosa);
}

QImage icon32(QRgb colour)
{
    QImage img = swatch(0, {32, 32});
    QPainter(&img).fillRect(6, 8, 20, 22, QColor::fromRgb(colour));
    return img;
}

std::vector<Side::Pocket> pockets() { return {{"Poké Balls", item(4), 3}, {"HP / PP", item(17), 14}, {"Status", item(27), 1}, {"Battle items", item(57), 0}}; }

Side::Items itemsPage()
{
    Side::Items v;
    v.pocket = "HP / PP", v.pages = 2;
    const int counts[] = {3, 12, 1, 999, 7, 2, 1, 4, 30, 5, 99, 1};
    for (int i = 0; i < Side::Places::Page; i++) v.shown.push_back({item(17 + i), counts[i]});
    v.picked = 0, v.name = "Potion", v.count = 3, v.usable = true;
    v.about = "A spray-type medicine for wounds.\nIt restores the HP of one Pokémon by\njust 20 points.";
    return v;
}

Side::Party team()
{
    Side::Party v;
    const auto one = [&](int i, const QString& name, int gender, int rarity, int level, int hp, int most, int status, bool out) {
        v.members[i] = {true, false, out, name, icon32(QColor::fromHsv(i * 57, 160, 220).rgb()), gender, rarity, level, hp, most, status};
    };
    one(0, "Emboar", 0, 2, 50, 96, 171, 0, true);
    one(1, Longest, 1, 4, 100, 714, 714, 0, true);
    one(2, Longest, 0, 3, 100, 20, 714, 1, false);
    one(3, "Stoutland", 1, -1, 50, 0, 160, 0, false);
    one(4, "Nidoran♀", 1, 0, 5, 9, 18, 4, false);
    v.members[5].there = v.members[5].egg = true;
    v.members[5].icon = icon32(0xFFF0E8D0);
    v.line = {{"Choose one to send in.", Side::Words}};
    return v;
}

Side::Party asked(int member, bool can)
{
    Side::Party v = team();
    v.picked = member, v.can = can;
    const auto name = [&](int i) { return UiRun{v.members[i].name, Side::Words, true}; };
    if (can) v.line = {name(member), {" replaces ", Side::Words}, name(1), {".", Side::Words}};
    else v.line = {name(member), {" is in battle already.", Side::Words}};
    return v;
}

Side::Party forItem(const QString& name)
{
    Side::Party v = team();
    v.forItem = true;
    v.shorter = {{"Use it on which Pokémon?", Side::Words}};
    v.line = {{QString("Use the %1 on which Pokémon?").arg(name), Side::Words}};
    return v;
}

void bagPictures()
{
    using Places = Side::Places;
    const auto items = [](const Side::Items& v) { return [v](const Side::Card& c) { Side::PaintItems(c, v); }; };
    const auto tiles = [](const Side::Card& c) { Side::PaintPockets(c, pockets()); };
    for (const bool rosa : {false, true})
    {
        const QString who = rosa ? "-rosa" : "";
        save(card(tiles, rosa, WindowGlass({1920, 1080}), [](const Places& at) { return at.cats[1]; }), "side-pockets" + who);
        save(card(items(itemsPage()), rosa), "side-items" + who);
    }
    save(card(tiles, false, Phone), "side-pockets-phone");
    save(card(items(itemsPage()), false, Phone), "side-items-phone");

    // our own items at their longest, one that can't be used, none picked, none there, the second page
    Side::Items v = itemsPage();
    v.name = "Fragment of Space", v.count = 999, v.usable = false;
    v.about = "A stone a Trainer wears close. Its glow\nreaches a partner holding the matching\nMega Stone and lets it Mega Evolve.";
    save(card(items(v)), "side-item-longest");
    v = itemsPage();
    v.page = 1, v.shown.resize(2), v.picked = -1, v.name.clear(), v.usable = false, v.about = "Pick an item.";
    save(card(items(v), true, WindowGlass({1920, 1080}), [](const Places& at) { return at.next; }), "side-items-page2");
    v.pages = 1, v.page = 0, v.shown.clear(), v.about = "Nothing here.";
    save(card(items(v)), "side-items-empty");
}

void partyPictures()
{
    const auto party = [](const Side::Party& v) { return [v](const Side::Card& c) { Side::PaintParty(c, v); }; };
    for (const bool rosa : {false, true})
    {
        const QString who = rosa ? "-rosa" : "";
        save(card(party(team()), rosa), "side-party" + who);
        save(card(party(asked(2, true)), rosa), "side-party-picked" + who);
    }
    save(card(party(asked(0, false))), "side-party-cannot");
    save(card(party(forItem("Potion"))), "side-party-item");
    save(card(party(forItem("Fragment of Space"))), "side-party-item-longest");
    save(card(party(asked(2, true)), false, Phone), "side-party-picked-phone");
    save(card(party(team()), false, Phone, [](const Side::Places& at) { return at.mons[4]; }), "side-party-phone");
    Side::Party two = team();
    for (int i = 2; i < 6; i++) two.members[i] = {};
    two.line = {{"Send in which Pokémon? (1 of 2)", Side::Words}};
    save(card(party(two)), "side-party-of-two");
}

// Whatever the two panels say shows, each by itself
void sideShows()
{
    const auto bag = [](const Side::Items& v) { return card([&](const Side::Card& c) { Side::PaintItems(c, v); }); };
    const auto party = [](const Side::Party& v) { return card([&](const Side::Card& c) { Side::PaintParty(c, v); }); };
    eachShows<Side::Items>(itemsPage(), {
        {"which item is picked", [](Side::Items& v) { v.picked = 3; }},
        {"whether it can be used", [](Side::Items& v) { v.usable = false; }},
        {"how many there are", [](Side::Items& v) { v.shown[5].count = 8; }, true},
        {"the page", [](Side::Items& v) { v.page = 1; }, true},
        {"fewer items", [](Side::Items& v) { v.shown.pop_back(); }},
    }, "the Bag shows ", bag);
    eachShows<Side::Party>(team(), {
        {"HP", [](Side::Party& v) { v.members[0].hp = 20; }},
        {"who is out", [](Side::Party& v) { v.members[0].out = false; }},
        {"a status", [](Side::Party& v) { v.members[0].status = 2; }},
        {"who fainted", [](Side::Party& v) { v.members[0].hp = 0; }},
        {"an Egg", [](Side::Party& v) { v.members[0].egg = true; }},
        {"rarity", [](Side::Party& v) { v.members[0].rarity = 4; }, true},
        {"the level", [](Side::Party& v) { v.members[0].level = 51; }, true},
    }, "the party shows ", party);
    check(party(asked(2, true)) != party(asked(2, false)), "Switch in shows whether it can be done");
    // an item is for the fainted too: then they aren't faint
    const auto fainted = [&](bool forIt) { Side::Party v = team(); v.forItem = forIt; return party(v).copy(QRect(Side::Places({1127, 40}).mons[3])); };
    check(fainted(true) != fainted(false), "a fainted one is there for an item, and faint for a switch");
}

// On every glass a card stands whole on the screen, no part covers another, a finger finds each, and it stays kept
void sidePlaces()
{
    const Side::Places at({1127, 40});
    std::vector<QRect> bag(std::begin(at.items), std::end(at.items)), tiles(std::begin(at.cats), std::end(at.cats)), party(std::begin(at.mons), std::end(at.mons)), asks = party;
    for (const QRect& r : {at.desc, at.use, at.prev, at.close, at.next}) bag.push_back(r);
    tiles.push_back(at.catClose);
    for (const QRect& r : {at.box, at.monClose}) party.push_back(r);
    for (const QRect& r : {at.box, at.switchIn, at.summary, at.back}) asks.push_back(r);
    for (const auto& parts : {bag, tiles, party, asks})
        for (size_t i = 0; i < parts.size(); i++)
        {
            check(at.card.contains(parts[i]), "a part stands on its card");
            for (size_t k = 0; k < i; k++) check(!parts[i].intersects(parts[k]), "no part covers another");
        }
    for (const Glass& on : AllGlasses(PixelCanvas::High))
        card([&](const Side::Card& c) {
            check(on.window().adjusted(-1, -1, 1, 1).contains(c.page.toWindow(c.at.card, c.place)), "the card is whole on " + on.name);
        }, false, on);
    piecesOf("the Bag's items", [] { card([](const Side::Card& c) { Side::PaintItems(c, itemsPage()); }); });
    piecesOf("the party", [] { card([](const Side::Card& c) { Side::PaintParty(c, asked(2, true)); }); });
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    everyBox();
    caught();
    narrow();
    reach();
    ballsAndField();
    words();
    moves();
    details();
    command();
    bagPictures();
    partyPictures();
    sideShows();
    sidePlaces();
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    for (const QJsonValue& m : mistakes) fprintf(stderr, "%s\n", qPrintable(m.isString() ? m.toString() : QString::fromUtf8(QJsonDocument(QJsonArray{m}).toJson(QJsonDocument::Compact))));
    check(!art().whole() || mistakes.isEmpty(), "every part and every word is drawn as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
