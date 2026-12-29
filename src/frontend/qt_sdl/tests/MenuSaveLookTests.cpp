/*
    Duotone: Save in the new look (MenuSaveLook.h; Duotone docs/UI_LOOK_BUILD.md): its card alone, without a game behind it:
      - wherever the player stands and at every size, the card is inside the window and not over their face; on the map as
        it is framed today it is over their head with its tail on it; where they usually stand outside, as large as approved;
      - its form stays while the page is up, whatever pixel the player's head comes out on; a window of another size
        chooses again, a picture of another size only for itself;
      - YES and NO have their place to tap while it asks, and only then, on every phone too;
      - everything the card says is on it, and in its key: whatever changes alone changes the picture;
      - what one paint keeps stays within what a screen may; the longest words of each place fit.

        cmake --build <build> --target duotone-savelook-tests && [DUO_ROM=<ROM>] <build>/duotone-savelook-tests
        (Duotone: make emulator-look-test)

    With DUO_MOCKUPS = the mock-ups' art folder the Pokemon and the player have the game's pictures, and
    DUO_LOOK_PICTURES = a folder gets the approved pictures' own states to lay beside them. Prints each failure and
    "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "MenuPictures.h"
#include "MenuSaveLook.h"

namespace
{
QImage mockup(const QString& name, QSize size)
{
    const QImage img(qEnvironmentVariable("DUO_MOCKUPS", "/no/such") + "/" + name + ".png");
    return img.isNull() ? fromMockups(name, size) : img;
}

MenuSaveView asks(bool rosa = false)
{
    MenuSaveView v;
    v.title = "Save here?";
    v.date = "12/25/2026";
    v.clock = "7:42";
    v.place = "Route 19";
    v.badges = "3";
    v.dex = "21";
    v.time = "4:12";
    for (const char* mon : {"tepig", "cottonee", "riolu", "pidove"}) v.party.push_back(mockup(QString("a-pi-") + mon, QSize(32, 32)));
    v.player = mockup(rosa ? "c-rosa-intro" : "c-nate-intro", QSize(80, 180));
    v.asks = true;
    return v;
}

MenuSaveView saving()
{
    MenuSaveView v = asks();
    v.asks = false;
    v.title = "Saving…";
    v.aside = "Don’t turn off the power.";
    return v;
}

MenuSaveView waits(const char* line = "Waiting for room in a PC box…")
{
    MenuSaveView v = saving();
    v.title = line;
    v.aside.clear();
    v.warns = true;
    return v;
}

// the last save isn't in the file yet (SaveNews.cpp's words, the longer reason)
MenuSaveView stuck()
{
    MenuSaveView v = asks();
    v.note = "Your last save isn't in the file yet.";
    v.why = "Your save file can't be written. Is its folder read-only, or is another program using it?";
    return v;
}

// ... while the game saves again
MenuSaveView savingStuck()
{
    MenuSaveView v = saving();
    v.note = stuck().note;
    v.why = stuck().why;
    return v;
}

MenuSaveView saved()
{
    MenuSaveView v = saving();
    v.title = "Saved!";
    v.aside.clear();
    return v;
}

const std::map<std::string, MenuSaveView>& all()
{
    static const std::map<std::string, MenuSaveView> v = {{"ask", asks()}, {"rosa", asks(true)}, {"saving", saving()}, {"pocket", waits()}, {"saved", saved()}, {"stuck", stuck()}, {"saving-stuck", savingStuck()}};
    return v;
}

// The player's head as the map is framed outside, in a window of that size; lower: the map stands so many of the design's rows lower
SaveSpot outside(QSizeF window, qreal lower = 0) { return {true, {window.width() / 2, window.height() * (72.5 / 192 + lower / 1080)}, window.height() / 192}; }
QRectF faceOf(const SaveSpot& s) { return QRectF(s.head.x() - 7 * s.dot, s.head.y() + 2 * s.dot, 14 * s.dot, 14 * s.dot); }

UiPrompts tips()
{
    using namespace UiButton;
    return prompts({{{Up, Down}, "CHOOSE"}, {{A}, "OK"}, {{B}, "CANCEL"}});
}

MenuSaveLook::Places placesOn(const UiPage& page, const SaveSpot& player) { return {page, player, MenuSaveLook::FormFor(page, player)}; }

// kept: the page's, as MenuSave holds it; settled: the window's own paint, the player at rest
struct Drawn { QImage picture; UiTargets targets; MenuSaveLook::Places at; };
Drawn paint(const MenuSaveView& v, const SaveSpot& player, QSize size, MenuSaveLook::KeptForm& kept, bool settled = true)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(0xFF4A8A4A);
    QPainter p(&img);
    UiTargets targets;
    const UiRoom room(QRectF(QPointF(), size));
    UiPage page(p, room, art(), false, targets, true);
    const MenuSaveLook::Places at(page, player, kept.in(room, page, player, settled));
    MenuSaveLook::Paint(p, page, v, at, tips());
    p.end();
    return {img, targets, at};
}
Drawn paint(const MenuSaveView& v, const SaveSpot& player, QSize size = {1920, 1080})
{
    MenuSaveLook::KeptForm none;
    return paint(v, player, size, none);
}
Drawn paint(const MenuSaveView& v) { return paint(v, outside(QSizeF(1920, 1080), 72)); }

void places()
{
    const QSize design(1920, 1080);
    check(!paint(asks(), outside(design)).at.form.close || paint(asks(), outside(design)).at.tail == 8, "on the map as it is framed today: over the head, with all of its tail");
    const Drawn lower = paint(asks());
    check(!lower.at.form.close && !lower.at.form.under && lower.at.card == QRect(408, 14, 1104, 428), "with the map 72 rows lower (the drawing's 40 units): as approved");
    for (const QSize size : {design, QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (qreal across : {0.02, 0.3, 0.5, 0.97})
            for (qreal down : {0.05, 0.2, 0.3776, 0.45, 0.6, 0.9})
            {
                const SaveSpot player = {true, {size.width() * across, size.height() * down}, size.height() / 192.0};
                const Drawn d = paint(asks(), player, size);
                const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + ", the player at " + std::to_string(across) + ", " + std::to_string(down) + ": ";
                const QRectF card = d.targets.rect("save.card");
                check(!card.isEmpty() && QRectF(QPointF(), size).contains(card), where + "the card is in the window");
                check(!card.intersects(faceOf(player)), where + "the face is seen");
                check(d.at.tailAt >= 16 && d.at.tailAt < 276 - 16 && d.at.tail >= 0 && d.at.tail <= 8, where + "its tail stands on the card");
                for (const char* name : {"save.yes", "save.no"})
                {
                    const QRectF r = d.targets.rect(name);
                    check(!r.isEmpty() && card.contains(r) && d.targets.at(r.center()) == name, where + name);
                }
                check(d.targets.crowded().isEmpty(), where + "too near another: " + d.targets.crowded().join(' ').toStdString());
            }
    const Drawn nobody = paint(asks(), {});
    check(nobody.at.tail == 0 && nobody.at.card.center().x() / 2 == 479, "without the map it stands in the middle, no tail");
    for (const auto& [what, v] : all()) check(paint(v).targets.rect("save.yes").isEmpty() != v.asks, what + ": YES and NO only while it asks");
}

// Where the player usually stands outside with the map lower (Route 19: DS row 71 1/3, and 40 of 600 units), on
// whole window pixels as MenuScreens::playerHead gives it; off: so many pixels lower
SaveSpot usual(QSize window, int off = 0)
{
    const qreal dot = window.height() / 192.0;
    return {true, {window.width() / 2.0, std::round((71.0 + 1.0 / 3 + 192 * 40.0 / 600) * dot) + off}, dot};
}

void form()
{
    using MenuSaveLook::KeptForm;
    const QSize small(1280, 720), large(1920, 1080);
    const auto name = [](const Drawn& d) { return std::string(d.at.form.name()); };
    for (const QSize size : {small, large, QSize(2560, 1440)})
        for (int off : {0, -1})   // (-1: the map's last pixel is still on its way)
        {
            const Drawn d = paint(asks(), usual(size, off), size);
            check(name(d) == "large" && d.at.tail >= 7, "the usual place at " + std::to_string(size.height()) + ", " + std::to_string(off) + ": as large as approved, " + name(d) + ", tail " + std::to_string(d.at.tail));
        }
    const Drawn approved = paint(asks(), usual(small), small);
    check(usual(small).head.y() == 316 && approved.at.tail == 8 && approved.at.card.y() == 8, "at 720, head 316: all of its tail, the card where it was");

    int limit = 0;   // the first pixel, from the top, that leaves room for the approved one
    for (int off = -60; !limit && off < 0; off++)
        if (name(paint(asks(), usual(small, off), small)) == "large") limit = off;
    check(limit < -1 && name(paint(asks(), usual(small, limit - 1), small)) == "close", "a pixel higher than the limit it is the closer one");
    for (int first : {limit - 1, limit})
    {
        const int then = first == limit ? limit - 1 : limit;
        const std::string where = "opened " + std::string(first == limit ? "at the limit" : "a pixel over it") + ", then the other: ";
        KeptForm kept;
        const Drawn was = paint(asks(), usual(small, first), small, kept), now = paint(asks(), usual(small, then), small, kept);
        check(name(was) != name(paint(asks(), usual(small, then), small)), where + "by itself it would change");
        check(name(was) == name(now), where + "the same form");
        for (const char* answer : {"save.yes", "save.no"})
        {
            const QPointF finger = was.targets.rect(answer).center();
            check(now.targets.at(finger) == answer, where + answer + " is where it was");
            check(std::abs(now.targets.rect(answer).center().y() - finger.y()) <= 4, where + answer + " moves with the head at most");
        }
        check(!now.targets.rect("save.card").intersects(faceOf(usual(small, then))), where + "the face is seen");
        kept.forget();
        check(name(paint(asks(), usual(small, then), small, kept)) != name(was), where + "opened again it chooses again");
    }

    const SaveSpot high = usual(small, limit - 1);
    KeptForm kept;
    check(name(paint(asks(), usual(small), small, kept, false)) == "large" && name(paint(asks(), high, small, kept)) == "close", "a paint before all is at rest keeps nothing");
    check(name(paint(asks(), usual(large), large, kept, false)) == "large", "a picture of another size: what fits there");
    check(name(paint(asks(), usual(small), small, kept)) == "close", "... and the window's stays");
    check(name(paint(asks(), usual(large), large, kept)) == "large", "the window gets another size: it chooses again");
    check(name(paint(asks(), usual(small), small, kept)) == "large", "... and again when it is as before");

    KeptForm unknown;
    paint(asks(), {}, small, unknown);
    check(name(paint(asks(), high, small, unknown)) == "close", "without the player's place it keeps nothing");
    QImage img(small, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    const UiRoom window(QRectF(QPointF(), small)), phone = UiRoom::Phone(window.at);
    KeptForm turned;
    {
        const UiPage page(p, window, art(), false);
        turned.in(window, page, high, true);
        check(turned.in(window, page, usual(small), true).close, "the same room: kept");
    }
    const UiPage page(p, phone, art(), false);
    check(!turned.in(phone, page, usual(small), true).close, "a phone's layout comes on: it chooses again");
}

void onPhones()
{
    for (const Phone& phone : phones())
        for (const auto& [what, v] : all())
        {
            const std::string where = std::string(phone.name) + ", " + what + ": ";
            const SaveSpot player = outside(QSizeF(phone.pixels) / phone.density);
            const auto draw = [&, &v = v](QPainter& p, UiPage& page) { MenuSaveLook::Paint(p, page, v, placesOn(page, player), UiPrompts({}, {})); };
            const OnPhone d = onPhone(phone, false, true, draw);
            const QRectF card = d.targets.rect("save.card");
            check(phone.room.adjusted(-0.1, -0.1, 0.1, 0.1).contains(card) && !card.intersects(faceOf(player)), where + "in the clear area, and the face is seen");
            check(d.targets.crowded().isEmpty(), where + "too near another: " + d.targets.crowded().join(' ').toStdString());
            // today's bubble has its answers 48 of a phone's 1280 x 576 units high, 118 and 92 wide (MenuSave.cpp paintBubble),
            // on a canvas that is the clear area and the design's gutters (MakeCanvas)
            const qreal unit = std::min(phone.room.width() / 1200, phone.room.height() / 544);
            for (const auto& [name, wide] : {std::pair("save.yes", 118), std::pair("save.no", 92)})
                if (const QRectF r = d.targets.rect(name); v.asks)
                    check(r.width() >= wide * unit && r.height() >= 48 * unit, where + name + ": a finger has at least today's room, " + std::to_string(r.width()) + " x " + std::to_string(r.height()) + " to " + std::to_string(wide * unit) + " x " + std::to_string(48 * unit));
            const OnPhone lower = onPhone(phone, false, true, [&, &v = v](QPainter& p, UiPage& page) {
                const SaveSpot down = outside(QSizeF(phone.pixels) / phone.density, 79.2);
                check(!placesOn(page, down).form.close, where + "with the map lower (a phone's 44 units): as large as approved");
                MenuSaveLook::Paint(p, page, v, placesOn(page, down), UiPrompts({}, {}));
            });
            check(phone.room.adjusted(-0.1, -0.1, 0.1, 0.1).contains(lower.targets.rect("save.card")), where + "... and in the clear area");
            check(d.kept <= PixelCanvas::MostCovered, where + std::to_string(d.kept) + " of its clear area is kept");
            if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty() && &phone == &phones()[0])
                check(d.picture.save(dir + "/save-phone-" + QString::fromStdString(what) + ".png") && lower.picture.save(dir + "/save-phone-lower-" + QString::fromStdString(what) + ".png"), where + "saved");
        }
}

void facts()
{
    using Fact = FactOf<MenuSaveView>;
    const auto differ = [](const MenuSaveView& v, const std::vector<Fact>& facts, const std::string& where) { eachShows(v, facts, where, [](const MenuSaveView& v) { return paint(v).picture; }); };
    differ(asks(), {{"what it asks", [](MenuSaveView& v) { v.title = "Save?"; }, true}, {"the date", [](MenuSaveView& v) { v.date = "1/1/2027"; }, true}, {"the clock", [](MenuSaveView& v) { v.clock = "7:43"; }, true},
                    {"the place", [](MenuSaveView& v) { v.place = "Virbank City"; }, true}, {"the badges", [](MenuSaveView& v) { v.badges = "4"; }, true}, {"the Pokedex", [](MenuSaveView& v) { v.dex = "22"; }, true},
                    {"the time", [](MenuSaveView& v) { v.time = "4:13"; }, true}, {"one of the party", [](MenuSaveView& v) { v.party[1] = v.party[0]; }}, {"one less in the party", [](MenuSaveView& v) { v.party.pop_back(); }},
                    {"who plays", [](MenuSaveView& v) { v.player = asks(true).player; }}, {"a small picture of who plays", [](MenuSaveView& v) { v.whole = false; }}, {"NO picked", [](MenuSaveView& v) { v.picked = 1; }, true}, {"none picked", [](MenuSaveView& v) { v.picked = -1; }, true},
                    {"the game's no", [](MenuSaveView& v) { v.refused = "The game didn't take that (reason 3)."; }, true}}, "asking: ");
    differ(saving(), {{"what goes with it", [](MenuSaveView& v) { v.aside = "Wait."; }, true}, {"a warning", [](MenuSaveView& v) { v.warns = true; }, true}, {"its reason", [](MenuSaveView& v) { v.reason = "Is a directory"; }, true}}, "saving: ");
    differ(stuck(), {{"what waits", [](MenuSaveView& v) { v.note = "Your save waits."; }, true}, {"why", [](MenuSaveView& v) { v.why = "Your disk is full. Make some room and your game gets saved."; }, true}, {"NO picked", [](MenuSaveView& v) { v.picked = 1; }, true}}, "the last save waits: ");
    differ(savingStuck(), {{"that it saves", [](MenuSaveView& v) { v.title = "Saved!"; }, true}, {"what goes with it", [](MenuSaveView& v) { v.aside = "Wait."; }, true}, {"why", [](MenuSaveView& v) { v.why = "Your disk is full. Make some room and your game gets saved."; }, true}}, "it saves, the last save waits: ");
    differ(waits("Couldn't save the Pocket Dimension. Trying again…"), {{"its second line", [](MenuSaveView& v) { v.title = "Couldn't save the Pocket Dimension. Trying more…"; }, true}}, "a long warning: ");
}

void kept()
{
    for (const auto& one : all()) piecesOf(one.first, [&] { paint(one.second); });
}

void words()
{
    if (!art().whole()) return;
    for (qreal lower : {0.0, 72.0})
    {
        MenuSaveView v = asks();
        v.place = "Driftveil Drawbridge";
        v.date = "12/28/2028";
        v.clock = "20:48";
        v.badges = "8";
        v.dex = "649";
        v.time = "999:59";
        v.party.resize(6, v.party[0]);
        v.refused.clear();
        paint(v, outside(QSizeF(1920, 1080), lower));
        v.refused = "The game didn't take that (reason 100).";
        paint(v, outside(QSizeF(1920, 1080), lower));
        paint(stuck(), outside(QSizeF(1920, 1080), lower));   // (its words whole: a cut one is a mistake)
        paint(savingStuck(), outside(QSizeF(1920, 1080), lower));
        paint(waits("Couldn't save the Pocket Dimension. Trying again…"), outside(QSizeF(1920, 1080), lower));
        MenuSaveView why = waits("Couldn't save the Pocket Dimension. Trying again…");
        why.reason = "No space left on device (os error 28)";
        paint(why, outside(QSizeF(1920, 1080), lower));
    }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    places();
    form();
    onPhones();
    kept();
    facts();
    words();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
        for (const auto& [name, v] : all())
        {
            const QString file = dir + "/save-" + QString::fromStdString(name);
            check(paint(v).picture.save(file + ".png"), name + " is saved");
            check(paint(v, outside(QSizeF(1920, 1080))).picture.save(file + "-today.png"), name + " is saved, the map where it stands today");
        }
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
