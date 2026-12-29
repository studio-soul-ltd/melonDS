/*
    Duotone: Party > Moves in the new look (MovesLook.h; Duotone docs/MOVES_SCREEN.md), alone, without a game behind it:
    every place to tap at every size, each state, the longest texts.

        cmake --build <build> --target duotone-moveslook-tests && [DUO_ROM=<ROM>] <build>/duotone-moveslook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "GameData.h"
#include "MenuPictures.h"
#include "MovesLook.h"
#include "PhoneGlasses.h"
#include "TextAudit.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return false; }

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

const RomArt& art()
{
    static const RomArt a(qEnvironmentVariable("DUO_ROM", "/no/such.nds"));
    return a;
}

QImage block(int wide, int high, QRgb colour)
{
    QImage img(wide, high, QImage::Format_ARGB32_Premultiplied);
    img.fill(colour);
    return img;
}
}

// Without the game's data: the type and kind pictures are plain blocks (as in BagShapesTests.h).
QImage GameData::TypeIcon(int) { return block(32, 16, 0xFFE07830); }
QImage GameData::CategoryIcon(const QString&) { return block(32, 16, 0xFFC03028); }

namespace
{
struct Drawn { QImage picture; UiTargets targets; MovesLook::List list; };

MovesLook::Move move(const QString& name, const QString& power, int pp)
{
    static const QImage type = block(32, 14, 0xFFE07830), kind = block(32, 16, 0xFFC03028);
    return {name, type, kind, power, "100", "0", "One next to it", "The target is attacked with a small flame. This may also leave it with a burn.", pp, pp};
}

// The places, then the list: with `rows` of them, the first two known
MovesLook::View places(int rows = 14)
{
    static const QImage mon = block(60, 70, 0xFFE07830), icon = block(32, 32, 0xFFE07830), ball = block(16, 16, 0xFFD02020);
    MovesLook::View v;
    v.home = "Party";
    v.figure = MonFigure::Of(mon);
    v.icon = icon;
    v.plate.ball = ball;
    v.plate.name = v.plate.species = "Pignite";
    v.plate.gender = 0;
    v.plate.level = 28;
    v.credit = "Picture by somebody";
    v.known = {move("Tackle", "50", 35), move("Ember", "40", 25), move("Defense Curl", "-", 40), move("Flame Charge", "50", 20)};
    for (int i = 0; i < rows; i++)
    {
        MovesLook::Row row;
        row.known = i == 1 || i == 2;
        row.move = i == 1 ? *v.known[3] : i == 2 ? *v.known[1] : move(QString("Arm Thrust %1").arg(i), i % 3 ? "15" : "-", 20);
        row.from = i == 0 ? MovesLook::From::Asked : i == 3 ? MovesLook::From::Mew : i % 4 == 0 ? MovesLook::From::Earlier : MovesLook::From::Level;
        row.when = i == 0 ? QString("New") : i == 3 ? QString("Taught by Mew") : i % 4 == 0 ? QString("Tepig Lv. %1").arg(30 - i) : QString("Lv. %1").arg(30 - i);
        v.rows.push_back(row);
    }
    v.said = rows ? "Pick the move to replace." : "Nothing to learn for now.";
    return v;
}

MovesLook::View list(int picked = 0, int first = 0)
{
    MovesLook::View v = places();
    v.slot = 1;
    v.picked = picked;
    v.first = first;
    v.offered = v.rows[picked].move;
    v.said = v.offered->name + " goes in Ember's place, with full PP.";
    return v;
}

MovesLook::View asked(MovesLook::Answers lit = MovesLook::Answers::Learn)
{
    MovesLook::View v = list();
    v.answers = lit;
    v.said = "Pignite forgets Ember and learns " + v.offered->name + ".";
    return v;
}

MovesLook::View freePlace(MovesLook::Answers answers = MovesLook::Answers::Learn)
{
    MovesLook::View v = list();
    v.slot = 3;
    v.known[3].reset();
    v.answers = answers;
    v.said = answers != MovesLook::Answers::None ? "Pignite learns Arm Thrust 0." : "Arm Thrust 0 goes in the empty place, with full PP.";
    return v;
}

MovesLook::View refused()
{
    MovesLook::View v = places();
    v.said = "Couldn't change it here.";
    v.refused = true;
    return v;
}

MovesLook::View longest(const QString& about)
{
    const QString name = "Light That Burns the Sky";
    MovesLook::View v = list();
    v.plate.name = "WWWWWWWWWW";
    v.offered = v.known[1] = v.rows[0].move = move(name, "250", 64);
    v.offered->name += "!";   // (another move, so both columns show)
    v.offered->words = about;
    v.offered->target = "Both foes and its ally";
    v.rows[0].from = MovesLook::From::Earlier;
    v.rows[0].when = "Fletchinder Lv. 100";
    v.answers = MovesLook::Answers::Learn;
    v.said = v.plate.name + " forgets " + name + " and learns " + name + ".";
    return v;
}

Drawn paint(MovesLook::View v, const Glass& on = WindowGlass({1920, 1080}), bool rosa = false)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}, {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), rosa, d.targets, true);
    v.phone = on.room.phone;
    d.list = MovesLook::ListOf(page);
    // (the page hands over the rows in view alone)
    v.all = int(v.rows.size());
    v.first = std::clamp(v.first, 0, std::max(0, v.all - d.list.rows));
    v.rows = {v.rows.begin() + v.first, v.rows.begin() + std::min(v.all, v.first + d.list.rows)};
    UiScroll more;
    MovesLook::Paint(page, rosa, v, UiPrompts([](int) { KeyBindings::Hint h; h.name = "J"; return h; }, on.room.phone ? std::vector<UiPrompt>{} : std::vector<UiPrompt>{{{UiButton::B}, "BACK"}}),
                     more, 0, true);
    return d;
}

void taps()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
    {
        const auto found = [&](const UiTargets& at, const QString& name) {
            const QRectF r = at.rect(name);
            check(!r.isEmpty() && glass.room.at.contains(r), glass.name + ": " + name.toStdString() + " is on the page");
            check(at.at(r.center()) == name, glass.name + ": a tap in the middle of " + name.toStdString());
        };
        const Drawn d = paint(freePlace(), glass);
        check(d.list.rows >= 6, glass.name + ": enough rows show");
        check(d.list.at.height() >= d.list.rows * d.list.rowHigh, glass.name + ": the rows shown are whole");
        for (int i = 0; i < 4; i++) found(d.targets, MovesLook::SlotTarget + QString::number(i));
        found(d.targets, MovesLook::Learn);
        found(d.targets, MovesLook::No);
        found(d.targets, MovesLook::RowTarget + QString::number(0));
        found(d.targets, MovesLook::RowTarget + QString::number(d.list.rows - 1));
        check(d.targets.rect(MovesLook::RowTarget + QString::number(1)).isEmpty(), glass.name + ": a move it knows isn't tapped");
        check(d.targets.rect(MovesLook::RowTarget + QString::number(d.list.rows)).isEmpty(), glass.name + ": nor a row out of view");
        check(d.targets.rect(MovesLook::Back).isEmpty() != glass.room.phone, glass.name + ": a phone has its arrow back");
        if (glass.room.phone) check(d.targets.crowded().isEmpty(), glass.name + ": too near another: " + d.targets.crowded().join(' ').toStdString());

        const UiTargets down = paint(list(13, 99), glass).targets;
        found(down, MovesLook::RowTarget + QString::number(13));
        check(down.rect(MovesLook::RowTarget + QString::number(0)).isEmpty(), glass.name + ": scrolled down, the first row is gone");
        check(down.rect(MovesLook::Learn).isEmpty() && down.rect(MovesLook::No).isEmpty(), glass.name + ": no buttons where there is nothing to answer");
    }
}

// A computer's bar: only beside a longer list, its handle at the top as it begins and at the foot as it ends
void bar()
{
    const auto handleAt = [](int rows, int first) {
        MovesLook::View v = places(rows);
        v.first = first;
        const Drawn d = paint(v);
        for (int y = 0; y < d.list.bar.height(); y++)
            if (d.picture.pixel(d.list.bar.center().x(), d.list.bar.y() + y) == UiColours::Handle) return y;
        return -1;
    };
    const Drawn d = paint(places());
    check(!d.list.bar.isEmpty() && d.list.bar.x() > d.list.at.x() + d.list.at.width(), "the bar stands beside the list");
    check(handleAt(d.list.rows, 0) < 0, "a list that fits has no bar");
    const int start = handleAt(30, 0), later = handleAt(30, 5), end = handleAt(30, 99);
    check(start >= 0 && start < 10, "the list begins: the handle is at the top");
    check(later > start && end > later, "further on, it is lower");
    check(end > d.list.bar.height() - 40, "the list ends: it is at the foot");
    check(paint(places(), PhoneGlasses(UiPage::Low).front()).list.bar.isEmpty(), "a phone has none");
}

void looks()
{
    for (const Glass& glass : {WindowGlass({1920, 1080}), PhoneGlasses(UiPage::Low).front()})
    {
        const auto differ = [&](const MovesLook::View& a, const MovesLook::View& b, const char* what) { check(paint(a, glass).picture != paint(b, glass).picture, glass.name + ": " + what); };
        MovesLook::View second = places();
        second.slot = 1;
        differ(places(), second, "the picked place shows");
        differ(second, list(), "the row the cursor is on shows");
        differ(list(), list(3), "... and which");
        differ(list(3), list(3, 3), "how far the list is shows");
        differ(freePlace(), freePlace(MovesLook::Answers::None), "Learn and Back show");
        differ(asked(), asked(MovesLook::Answers::Back), "... and which of them is lit");
        differ(places(), places(0), "an empty list shows");
        differ(places(), refused(), "what went wrong shows");
        check(paint(list(), glass).picture != paint(list(), glass, true).picture, glass.name + ": in the player's colour");

        MenuPictures::ClearThisThread();
        paint(list(), glass);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              glass.name + ": what it keeps is within what a screen may");
    }
}

// The longest name: whole wherever the page writes it (the ROM's letters: others are wider)
void fits()
{
    if (!art().whole()) return;
    for (const Glass& glass : {WindowGlass({1920, 1080}), PhoneGlasses(UiPage::Low).front()})
    {
        const MovesLook::View v = longest(places().known[0]->words);
        QJsonArray texts, targets;
        {
            TextAudit audit(texts, targets);
            paint(v, glass);
        }
        const QString name = v.known[1]->name;
        int whole = 0;
        for (const QJsonValue& t : texts)
        {
            const QString said = t["t"].toString();
            check(!said.contains(QChar(0x2026)), glass.name + ": every word fits: " + said.toStdString());
            whole += said == name || said == name + "!";
        }
        check(whole == 3, glass.name + ": the name is whole on its place, in the list and over its words");
    }
}

void pictures(const QString& dir)
{
    const QString about = qEnvironmentVariable("DUO_LONGEST_MOVE", places().known[0]->words);   // (the longest text of the game's data)
    const std::pair<const char*, MovesLook::View> all[] = {
        {"places", places()}, {"list", list()}, {"scrolled", list(9, 5)}, {"free", freePlace()}, {"free-pad", freePlace(MovesLook::Answers::None)}, {"question", asked()}, {"question-back", asked(MovesLook::Answers::Back)}, {"nothing", places(0)}, {"refused", refused()}, {"longest", longest(about)}};
    for (const auto& [name, view] : all)
    {
        check(paint(view).picture.save(QString("%1/moves-%2.png").arg(dir, name)), "a picture is saved");
        check(paint(view, PhoneGlasses(UiPage::Low).front()).picture.save(QString("%1/moves-%2-phone.png").arg(dir, name)), "a phone's picture is saved");
    }
    check(paint(list(), WindowGlass({1920, 1080}), true).picture.save(dir + "/moves-rosa.png"), "Rosa's picture is saved");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    bar();
    looks();
    fits();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES")) pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));   // to look at beside the approved ones
    for (const QJsonValue& m : art().report()["mistakes"].toArray()) check(!art().whole(), "asked for as it can't be: " + m.toString().toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
