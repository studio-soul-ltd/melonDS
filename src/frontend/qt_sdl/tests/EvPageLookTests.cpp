/*
    Duotone: the Stats page in the new look (EvPageLook.h, MonShapes.h; Duotone docs/UI_LOOK_BUILD.md): its page alone,
    without a game behind it:
      - every stat, each of its four buttons, the cross and the arrow has its place to tap, inside the window at every
        size;
      - on a phone all of that is larger, none too near another for a finger, and what doesn't fit is reached by
        scrolling, with the sign that it scrolls;
      - everything the page says is on it, and in a piece's key: whatever changes alone changes the picture;
      - the Pokemon's next frame draws the Pokemon alone; another stat picked leaves the left column alone;
      - affixes up to eight, with long words, stay on their paper; a sentence that has room in two lines of the
        page's own letters has them, a longer one the small ones;
      - what one paint keeps stays within what a screen may.

        cmake --build <build> --target duotone-evpagelook-tests && [DUO_ROM=<ROM>] <build>/duotone-evpagelook-tests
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
#include "EvPageLook.h"
#include "MenuPictures.h"
#include "TextAudit.h"
#include "UiRarityTests.h"

namespace
{
const QString Longest = "Heals 12.5% of its HP with an attack that works, 25% with a status move. 62.5% chance to cure its status each turn.";
constexpr int Numbers[] = {0, 1, 2, 4, 5, 3};   // the rows' stats

// The approved pictures' Tepig
EvPageView tepig(int picked = 5, int affixes = 2)
{
    EvPageView v;
    v.figure = MonFigure::Of(fromMockups("../a-sp-tepig", QSize(33, 39)));
    v.plate = {item(4), "Tepig", 0, false, "Kissed by Reshiram", "Tepig", "the Swift", 50, 2};
    v.hp = 134;
    v.maxHp = 141;
    v.evs = 400;
    constexpr const char* Names[] = {"HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed"};
    constexpr int Values[] = {141, 115, 71, 78, 65, 72}, Evs[] = {8, 252, 0, 100, 0, 40};
    for (int i = 0; i < 6; i++) v.rows.push_back({Names[i], Numbers[i], i == 2 ? 1 : i == 5 ? -1 : 0, Values[i], i == 5 ? "▲ +9 from the Swift" : "", Evs[i], Evs[i], {Evs[i] > 0, Evs[i] > 0, false, false}});
    v.picked = picked;
    const EvPageView::Affix kinds[] = {{true, "Kissed by Reshiram", "Its attacks have a 12% chance to burn.", "12%", "15%", "10% + 2% from Sp. Atk EVs", picked == 3}, {false, "the Swift", "Its Speed is 15.8% higher.", "15.8%", "20%", "15% + 0.8% from Speed EVs", picked == 5},
                                       {true, "Struck by Thundurus", "Its first two attacks go first.", "", "", "", false}, {false, "the Stout", "Its Defense and Sp. Def are 10% higher.", "10%", "15%", "", picked == 2 || picked == 4}};
    for (int i = 0; i < affixes; i++) v.affixes.push_back(kinds[i % 4]);
    std::stable_sort(v.affixes.begin(), v.affixes.end(), [](const auto& a, const auto& b) { return a.prefix && !b.prefix; });
    v.said = "Speed never had more than this. Battles and candies raise it.";
    return v;
}

EvPageView ceiling()
{
    EvPageView v = tepig(1, 0);
    v.may = 144;
    v.rows[1].evs = 144;
    v.rows[1].once = 252;
    v.plate.before.clear();
    v.plate.behind.clear();
    v.plate.rarity = 0;
    v.said = "Attack once had 252 EVs. 144 is the most for now: another badge raises that.";
    return v;
}

// As much as it can have to say
EvPageView full(int affixes)
{
    EvPageView v = tepig(1, affixes);
    for (EvPageView::Row& r : v.rows)
    {
        r.why = "▲ +19 from the Shieldbearer";
        r.can = {true, true, true, true};
    }
    for (EvPageView::Affix& a : v.affixes) a = {a.prefix, a.prefix ? "Spurred by Terrakion" : "the Electric Veteran", Longest, "62.5%", "87.5%", "62.5% + 12.5% from Sp. Def EVs", true};
    v.plate.name = "Fluffernutter";
    v.plate.shiny = true;
    v.plate.rarity = 4;   // (its word is the longest)
    v.said = "Attack once had 252 EVs, but a Pokémon can't have more than 510 in all. Lower another stat first.";
    return v;
}

struct Drawn { QImage picture; UiTargets targets; };

Drawn paint(const EvPageView& v, QSize size = {1920, 1080}, bool rosa = false)
{
    using namespace UiButton;
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.fill(QColor(74, 138, 74));
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), rosa, d.targets, true);
    EvPageLook::Paint(page, art(), rosa, v, prompts({{{Left, Right}, "LESS, MORE"}, {{L}, "NONE"}, {{R}, "MAX"}, {{B}, "BACK"}}));
    return d;
}

std::map<std::string, EvPageView> all()
{
    return {{"stats-full", tepig()}, {"stats-four", tepig(4, 4)}, {"stats-eight", tepig(1, 8)}, {"stats-ceiling", ceiling()}, {"stats-long", full(4)}, {"stats-long-eight", full(8)}, {"stats-unread", EvPageView()}};
}

void taps()
{
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (const auto& [what, v] : all())
        {
            const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + ", " + what + ": ";
            const UiTargets at = paint(v, size).targets;
            QStringList names = {"party.close", "party.back"};
            for (size_t i = 0; i < v.rows.size(); i++)
                for (const char* key : {"none", "less", "more", "most"}) names << QString("%1%2:%3").arg(EvPageLook::Target, key).arg(Numbers[i]);
            for (const QString& name : names)
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name.toStdString());
            }
            for (size_t i = 0; i < v.rows.size(); i++)
            {
                const QString name = QString("%1row:%2").arg(EvPageLook::Target).arg(Numbers[i]);
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && at.at(QPointF(r.left() + r.width() / 8, r.center().y())) == name, where + name.toStdString());
            }
        }
}

// A phone's page, so many window units down
struct PhoneDrawn : OnPhone { QJsonObject sign; qreal down = 0; PageScroll scroll; };
PhoneDrawn paintPhone(EvPageView v, const Phone& glass, qreal down = 0, bool rosa = false)
{
    PhoneDrawn d{};
    UiScroll more;
    PageScroll scroll;
    v.phone = true;
    const auto draw = [&](QPainter& p, UiPage& page) { EvPageLook::PaintPhone(p, page, art(), rosa, v, scroll, more, 0, true); };
    onPhone(glass, rosa, false, draw);   // (it says how long the page is)
    if (down > 0) { scroll.press({0, 1000}, 0); scroll.drag({0, 1000 - down}, 100); scroll.letGo(); }
    static_cast<OnPhone&>(d) = onPhone(glass, rosa, false, draw);
    d.sign = more.state();
    d.down = scroll.at();
    d.scroll = scroll;
    return d;
}

void onPhones()
{
    const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
    for (const Phone& glass : phones())
        for (const auto& [what, v] : all())
        {
            const std::string where = std::string(glass.name) + ", " + what + ": ";
            const PhoneDrawn top = paintPhone(v, glass), end = paintPhone(v, glass, 1000);
            onThePhone(glass, top, where + "its top: ");
            onThePhone(glass, end, where + "its end: ");
            for (qreal down : {0.0, 200.0, 1000.0})
            {
                UiScroll more;
                PageScroll scroll = paintPhone(v, glass, down).scroll;
                EvPageView shown = v;
                shown.phone = true;
                readable(glass, [&](QPainter& p, UiPage& page) { EvPageLook::PaintPhone(p, page, art(), false, shown, scroll, more, 0, true); }, where + std::to_string(int(down)) + " down: ");
            }
            // (words that need more than the design's room make it longer, on any phone; on nearly its rows a short page fits)
            const bool scrolls = top.sign["shown"].toBool(), lengthy = v.affixes.size() > 2 && v.affixes.size() <= 4;
            check((scrolls || !glass.larger || top.high >= WideRows) && (glass.larger || lengthy || !scrolls), where + "it scrolls when it is longer than the glass");
            check(!scrolls || (top.sign["under"].toBool() && !top.sign["over"].toBool() && end.sign["over"].toBool() && !end.sign["under"].toBool()), where + "the sign says which way it goes on");
            check((end.down > 0) == scrolls, where + "it scrolls");
            const auto whole = [&](const PhoneDrawn& d, const QString& name) {
                const QRectF r = d.targets.rect(name);
                return !r.isEmpty() && glass.room.contains(r) && d.targets.at(r.center()) == name;
            };
            // (a row can be cut off at the top and be past it at the end: a finger stops anywhere between)
            const auto reached = [&, &v = v](const QString& name) {
                if (whole(top, name) || whole(end, name)) return true;
                for (qreal down = 20; down < end.down; down += 20)
                    if (whole(paintPhone(v, glass, down), name)) return true;
                return false;
            };
            for (const char* name : {"party.close", "party.back"}) check(whole(top, name) && top.targets.rect(name) == end.targets.rect(name), where + name + " stays in its place");
            for (size_t i = 0; i < v.rows.size(); i++)
                for (const char* key : {"none", "less", "more", "most"})
                {
                    const QString name = QString("%1%2:%3").arg(EvPageLook::Target, key).arg(Numbers[i]);
                    check(reached(name), where + name.toStdString() + " is reached");
                }
            if (dir.isEmpty()) continue;
            const QString file = dir + "/" + QString::fromStdString(what) + "-" + QString(glass.name).remove(' ').remove(',');
            check(top.picture.save(file + ".png") && (!glass.larger || end.picture.save(file + "-end.png")), where + "its pictures");
        }
    const Phone& glass = phones().front();
    for (qreal down = 0; down < 120; down += 5)   // (wherever it stops, what is cut off is felt only where a finger has room)
        check(paintPhone(tepig(), glass, down).targets.crowded().isEmpty(), "too near another, " + std::to_string(int(down)) + " down");
    // the frame at its foot is one colour a row from corner to corner: nothing of the ground lies over it
    const PhoneDrawn one = paintPhone(tepig(), glass);
    const QRectF window = one.targets.rect("party.window");
    const qreal grid = window.height() / one.high;
    const int left = int((window.left() + 80 * grid) * glass.density), right = int((window.right() - 80 * grid) * glass.density);
    bool whole = true;
    for (int row = 1; row < 6; row++)
    {
        const int y = int((window.bottom() - (16 + row) * grid) * glass.density);
        for (int x = left; x < right; x++) whole = whole && one.picture.pixel(x, y) == one.picture.pixel(left, y);
    }
    check(!window.isEmpty() && whole, "the frame at its foot is whole");
    EvPageView said = tepig();
    said.said = "It's too hurt for fewer HP EVs. Heal it first.";
    check(!art().whole() || !changed(paintPhone(tepig(), glass).picture, paintPhone(said, glass).picture).isNull(), "a phone's white box");
    check(!changed(paintPhone(tepig(1), glass).picture, paintPhone(tepig(2), glass).picture).isNull(), "a phone's picked stat");
}

void kept()
{
    for (const auto& one : all())
        piecesOf(one.first, [&] { paint(one.second); });
}

void facts()
{
    const EvPageView v = tepig();
    const Drawn before = paint(v);
    const std::vector<FactOf<EvPageView>> facts = {
        {"the Pokemon's picture", [](EvPageView& v) { v.figure = MonFigure::Of(item(4)); }}, {"its name", [](EvPageView& v) { v.plate.name = "Piggy"; }, true}, {"its level", [](EvPageView& v) { v.plate.level = 51; }, true},
        {"its HP", [](EvPageView& v) { v.hp = 20; }}, {"its most HP", [](EvPageView& v) { v.maxHp = 300; }}, {"all its EVs", [](EvPageView& v) { v.evs = 401; }, true}, {"how many it may have", [](EvPageView& v) { v.evsMost = 508; }, true},
        {"the most in one stat for now", [](EvPageView& v) { v.may = 144; }}, {"the stat picked", [](EvPageView& v) { v.picked = 1; }}, {"a stat's name", [](EvPageView& v) { v.rows[0].name = "HP now"; }, true}, {"what the nature does", [](EvPageView& v) { v.rows[1].nature = 1; }, true},
        {"a stat", [](EvPageView& v) { v.rows[1].value = 116; }, true}, {"what an affix adds", [](EvPageView& v) { v.rows[1].why = "▲ +9 from the Stout"; }, true}, {"its EVs", [](EvPageView& v) { v.rows[1].evs = 100; }}, {"those it once had", [](EvPageView& v) { v.rows[2].once = 100; }},
        {"a button for none", [](EvPageView& v) { v.rows[2].can[0] = true; }}, {"... for less", [](EvPageView& v) { v.rows[2].can[1] = true; }}, {"... for more", [](EvPageView& v) { v.rows[2].can[2] = true; }}, {"... for the most", [](EvPageView& v) { v.rows[2].can[3] = true; }},
        {"an affix", [](EvPageView& v) { v.affixes[0].name = "Lit by Victini"; }, true}, {"that it stands behind", [](EvPageView& v) { v.affixes[0].prefix = false; }, true}, {"what it does", [](EvPageView& v) { v.affixes[0].text = "Other words."; }, true}, {"what its EVs add", [](EvPageView& v) { v.affixes[0].split = "10% + 5% from Sp. Atk EVs"; }, true},
        {"the most that can be", [](EvPageView& v) { v.affixes[0].most = "25%"; }, true}, {"that EVs don't change it", [](EvPageView& v) { v.affixes[0].now.clear(); }, true}, {"that the picked stat feeds it", [](EvPageView& v) { v.affixes[0].lit = true; }}, {"one fewer", [](EvPageView& v) { v.affixes.pop_back(); }},
        {"the white box", [](EvPageView& v) { v.said = "It's too hurt for fewer HP EVs. Heal it first."; }, true},
    };
    eachShows(v, facts, {}, [](const EvPageView& v) { return paint(v).picture; });
    EvPageView many = tepig(1, 8), now = many;
    now.affixes[0].now = "13%";
    check(!art().whole() || !changed(paint(many).picture, paint(now).picture).isNull(), "of many affixes each one's number");
    check(!changed(before.picture, paint(v, {1920, 1080}, true).picture).isNull(), "Rosa's stat is hers");
}

QJsonArray audited(const EvPageView& v)
{
    MenuPictures::ClearThisThread();   // (a kept piece writes nothing)
    QJsonArray texts, targets;
    {
        const TextAudit listening(texts, targets);
        paint(v);
    }
    return texts;
}

QStringList written(const EvPageView& v)
{
    QStringList all;
    for (const QJsonValue& text : audited(v)) all << text["t"].toString();
    return all;
}

// How high the letters of an affix's sentence are, its first line's
qreal lettersOf(const EvPageView& v, const QString& starts)
{
    for (const QJsonValue& text : audited(v))
        if (text["t"].toString().startsWith(starts)) return text["px"].toDouble();
    return 0;
}

void letters()
{
    if (!art().whole()) return;   // (the letters are the ROM's)
    const EvPageView four = tepig(4, 4), lengthy = full(4);
    const qreal name = lettersOf(four, "the Swift");
    check(name > 0, "an affix's name is written");
    for (const EvPageView::Affix& a : four.affixes)
        check(lettersOf(four, a.text.section(' ', 0, 1)) == name, a.text.toStdString() + ": in the letters of its name");
    const qreal low = lettersOf(lengthy, Longest.section(' ', 0, 1));
    check(low > 0 && low < name, "a sentence too long for two lines: in the small letters");
    // line breaks of a text's own: as many lines as one of src/affixes.json may have
    for (int count : {2, 4})
    {
        EvPageView broken = tepig(4, count);
        for (EvPageView::Affix& a : broken.affixes) a.text = "The wanderer\nWhen it comes out, the Speed of every foe next to it falls by one stage, and its own rises.";
        const QStringList lines = written(broken);
        check(lines.count("The wanderer") == count && lines.filter("...").isEmpty(), std::to_string(count) + " affixes keep their own line breaks, whole");
        for (EvPageView::Affix& a : broken.affixes) a.subtitle = "Dialga's Champion";
        const QStringList titled = written(broken);
        check(titled.count("Dialga's Champion") == count && titled.count("The wanderer") == count && titled.filter("...").isEmpty(), std::to_string(count) + " affixes have their subtitles too");
    }
}

void rarityIsRead()
{
    rarityInInk(check, "the plate", UiInks::RarityOn::Band, [](int rarity) {
        EvPageView v = tepig();
        v.plate.rarity = rarity;
        return paint(v).picture;
    });
}

void still()
{
    const QImage before = paint(tepig()).picture;
    EvPageView v = tepig();
    v.figure = MonFigure::Of(item(155));
    const QRect frame = changed(before, paint(v).picture);
    check(!frame.isNull() && MonShapes::FigureAt.contains(frame), "the Pokemon's next frame draws nothing else");
    v = tepig();
    v.picked = 0;
    const QRect rows = changed(before, paint(v).picture);
    check(!rows.isNull() && QRect(622, 136, 826, 768).contains(rows), "another stat picked draws the stats alone");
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
    letters();
    rarityIsRead();
    still();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
        for (bool rosa : {false, true})
            for (const auto& [name, v] : all()) check(paint(v, {1920, 1080}, rosa).picture.save(dir + "/" + QString::fromStdString(name) + (rosa ? "-rosa.png" : ".png")), name + " is saved");
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
