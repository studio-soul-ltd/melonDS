/*
    Duotone: the X menu in the new look (MenuXMenuLook.h; Duotone docs/UI_LOOK_BUILD.md): its page
    alone, without a game behind it:
      - every row, button and corner row has its place to tap, inside the window at every size, none
        too near another for a finger; the corner's rows only while it is open;
      - a move draws the picked row and nothing else; sliding in, the taps go with the list;
      - in a video (corner false) there is no "!" corner;
      - the account's button stands before that corner, only where the account pages can be opened;
      - what the game refused is said over the list's foot, and covers nothing that can be tapped;
      - a save's age (SaveAge) and the clock, in words.

        cmake --build <build> --target duotone-xmenulook-tests && [DUO_ROM=<ROM>] <build>/duotone-xmenulook-tests
        (Duotone: make emulator-look-test)

    The Pokemon's icons are this file's own. Prints each failure and "N checks, M failed"; exit 1 when
    any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <functional>
#include <string>
#include <tuple>

#include <QBuffer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>

#include "DeviceFacts.h"
#include "GameData.h"
#include "MenuIcons.h"
#include "MenuPictures.h"
#include "MenuXMenuLook.h"
#include "SaveAge.h"
#include "TouchControls.h"

QImage GameData::MonIconSheet(int)
{
    QImage img(32, 64, QImage::Format_ARGB32);
    img.fill(0);
    QPainter(&img).fillRect(6, 8, 20, 22, QColor(240, 150, 60));
    return img;
}
bool TouchControls::PhoneLayout() { return false; }
QRect MenuIcons::Visible(const QImage&, const QRect&) { return QRect(6, 8, 20, 22); }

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

UiPrompts prompts(const std::vector<UiPrompt>& list)
{
    return UiPrompts([](int action) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), {}, false, action); }, list);
}

XMenuView view()
{
    using Tone = XMenuView::Tone;
    XMenuView v;
    v.rows = {{"pokedex", "xmenu.icon.dex", "POKÉDEX", {{{"Seen", Tone::Dim}, {"142", Tone::White}}, {{"Caught", Tone::Dim}, {"88", Tone::White}}}},
              {"pokemon", "xmenu.icon.pokemon", "POKÉMON", {}}, {"bag", "xmenu.icon.bag", "BAG", {}}, {"trainer", "xmenu.icon.card", "Nate", {}},
              {"save", "xmenu.icon.save", "SAVE", {{{"Saved", Tone::Gold}}, {{"12 hours ago", Tone::Gold}}}}, {"options", "xmenu.icon.options", "OPTIONS", {}}};
    v.buttons = {{"route_dex", "ROUTES"}, {"coop", "CO-OP"}};
    v.picked = 1;
    v.clock = "14:32";
    v.money = "₽128,450";
    v.battery = true;
    v.party = {{1, 40, 40, false}, {2, 12, 40, false}, {3, 3, 40, false}, {4, 0, 0, true}};
    v.cornerRows = {{"send", "SEND A REPORT", "Tell us what happened"}, {"save", "SEND YOUR SAVE", "A copy of your save"}, {"log", "SAVE BATTLE LOG", "The last battle"}};
    return v;
}

struct Drawn { QImage picture; UiTargets targets; };

// a window or a phone: its screen's pixels, how many a window unit is, where the menu may be
struct Glass { QSize pixels; qreal density; UiRoom room; };

Drawn paint(const XMenuView& v, const Glass& on, qreal slide = 1, bool rosa = false)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), rosa, d.targets, true);
    XMenuLook::Paint(page, v, {prompts({{{UiButton::Up, UiButton::Down}, "CHOOSE"}, {{UiButton::A}, "OPEN"}, {{UiButton::B}, "CLOSE"}}), prompts({{{UiButton::Select}, ""}}), prompts({{{UiButton::L}, ""}})}, slide);
    return d;
}

Drawn paint(const XMenuView& v, QSize size = {1920, 1080}, qreal slide = 1, bool rosa = false)
{
    return paint(v, Glass{size, 1, QRectF(QPointF(), size)}, slide, rosa);
}

// where two pictures differ
QRect changed(const QImage& a, const QImage& b)
{
    QRect r;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
    return r;
}

void taps()
{
    XMenuView v = view();
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (bool open : {false, true})
        {
            v.cornerOpen = open;
            const UiTargets at = paint(v, size).targets;
            const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + (open ? ", corner open: " : ": ");
            QStringList names;
            for (const XMenuView::Row& row : v.rows) names << "xmenu." + row.key;
            names << "xmenu.route_dex" << "xmenu.coop" << "corner.button";
            if (open) names << "corner.send" << "corner.save" << "corner.log";
            for (const QString& name : names)
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name.toStdString());
            }
            check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(open != at.rect("corner.send").isEmpty(), where + "the corner's rows only while it is open");
            const QRectF button = at.rect("xmenu.route_dex");
            check(at.at(button.center() + QPointF(0, button.height() * 0.55)) == "xmenu.route_dex", where + "a low button is felt a little beside it");
        }
    v.corner = false;
    check(paint(v).targets.rect("corner.button").isEmpty(), "no corner in a video");
}

// Phones and a tablet, each with a cutout and round corners and with neither (their clear areas: TouchControls::ContentArea)
struct Phone { const char* name; Glass glass; bool larger; };
const std::vector<Phone>& phones()
{
    static const std::vector<Phone> all = {
        {"2340 x 1080", {{2340, 1080}, 3, UiRoom::Phone({54, 17.21, 702.9, 325.58}, XMenuLook::Low)}, true},
        {"2340 x 1080, no cutout", {{2340, 1080}, 3, UiRoom::Phone({6, 6, 768, 348}, XMenuLook::Low)}, true},
        {"2390 x 1100", {{2390, 1100}, 2.75, UiRoom::Phone({54, 17.21, 791.99, 365.58}, XMenuLook::Low)}, true},
        {"3200 x 1440", {{3200, 1440}, 4, UiRoom::Phone({54, 17.21, 722.9, 325.58}, XMenuLook::Low)}, true},
        {"3200 x 1440, no cutout", {{3200, 1440}, 4, UiRoom::Phone({6, 6, 788, 348}, XMenuLook::Low)}, true},
        {"2520 x 1080", {{2520, 1080}, 3, UiRoom::Phone({54, 17.21, 762.9, 325.58}, XMenuLook::Low)}, true},
        {"1920 x 1080, no cutout", {{1920, 1080}, 3, UiRoom::Phone({6, 6, 628, 348}, XMenuLook::Low)}, false},
        {"2560 x 1440, no cutout", {{2560, 1440}, 4, UiRoom::Phone({6, 6, 628, 348}, XMenuLook::Low)}, false},
        {"2133 x 1200, no cutout", {{2133, 1200}, 3, UiRoom::Phone({6, 6, 699, 388}, XMenuLook::Low)}, false},
        {"1920 x 1080", {{1920, 1080}, 3, UiRoom::Phone({54, 17.21, 562.9, 325.58}, XMenuLook::Low)}, false},
        {"a 4:3 tablet", {{2048, 1536}, 2, UiRoom::Phone({54, 17.21, 946.9, 733.58}, XMenuLook::Low)}, false},
        {"a 4:3 tablet, no cutout", {{2048, 1536}, 2, UiRoom::Phone({6, 6, 1012, 756}, XMenuLook::Low)}, false}};
    return all;
}

// On a phone all is larger where there is room for it, and stands as in the approved picture: whole, in order, apart
void onPhones()
{
    XMenuView v = view();
    for (const Phone& phone : phones())
        for (bool open : {false, true})
        {
            v.cornerOpen = open;
            const Glass& glass = phone.glass;
            Glass before = glass;
            before.room.low = PixelCanvas::High;
            MenuPictures::ClearThisThread();
            const UiTargets at = paint(v, glass).targets;
            const qreal kept = qreal(MenuPictures::ThisThread().bytes) / (4 * glass.room.at.width() * glass.room.at.height() * glass.density * glass.density);
            const UiTargets was = paint(v, before).targets;
            const std::string where = std::string(phone.name) + (open ? ", corner open: " : ": ");
            check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(kept <= PixelCanvas::MostCovered, where + std::to_string(kept) + " of its clear area is kept");
            const QRectF list = at.rect("xmenu.list");
            check(glass.room.at.contains(list), where + "the list is whole");
            qreal end = list.top();
            for (const XMenuView::Row& row : v.rows)
            {
                const QRectF r = at.rect("xmenu." + row.key), old = was.rect("xmenu." + row.key);
                check(list.contains(r) && r.top() > end, where + row.key.toStdString() + " in the list, under the one before");
                check(phone.larger ? r.height() > old.height() * 1.1 && r.width() > old.width() * 1.15 : r == old, where + row.key.toStdString() + (phone.larger ? " is larger" : " is as it was"));
                end = r.bottom();
            }
            for (const XMenuView::Button& b : v.buttons)
            {
                const QRectF r = at.rect("xmenu." + b.key);
                check(list.contains(r) && r.top() > end && r.height() >= was.rect("xmenu." + b.key).height(), where + b.key.toStdString() + " under the rows");
            }
            for (const char* name : {"corner.button", "corner.card", "corner.send", "corner.save", "corner.log"})
            {
                const QRectF r = at.rect(name);
                if (!open && QString(name) != "corner.button") check(r.isEmpty(), where + name + " isn't there");
                else check(!r.isEmpty() && glass.room.at.contains(r) && r.right() < list.left(), where + name + " is whole, beside the list");
            }
            check(std::fabs(at.rect("corner.button").top() - list.top()) < 1, where + "the corner's top is the list's");
        }
    // what the game refused still covers no row and no button
    v.cornerOpen = false;
    const Glass& low = phones().front().glass;
    const Drawn quiet = paint(v, low);
    v.message = "The game didn't take that (reason 12).";
    const QRect said = changed(quiet.picture, paint(v, low).picture);
    const auto inPixels = [&](const char* name) { const QRectF r = quiet.targets.rect(name); return QRectF(r.topLeft() * low.density, r.size() * low.density); };
    check(!said.isNull() && inPixels("xmenu.list").contains(said) && !inPixels("xmenu.options").intersects(said) && !inPixels("xmenu.coop").intersects(said), "low: the refusal lies between the rows and the buttons");
}

// The account's button: before the "!" corner, which moves over for it
void account()
{
    const AccountDoor off{true, false, "Connect for free gifts (optional)", {}}, on{true, true, "Connected: ", "route19_runner"};
    const XMenuView none = view();
    std::vector<Phone> all = phones();
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        all.push_back({"a window", {size, 1, QRectF(QPointF(), size)}, false});
    for (const Phone& place : all)
        for (int how = 0; how < 3; how++)   // not picked, picked, the "!" menu open
        {
            XMenuView v = none;
            v.account = off;
            v.accountPicked = how == 1;
            v.cornerOpen = how == 2;
            if (how) v.picked = -1;
            const UiTargets at = paint(v, place.glass).targets, was = paint(none, place.glass).targets;
            const std::string where = std::string(place.name) + " " + std::to_string(place.glass.pixels.width()) + (how == 1 ? ", picked: " : how ? ", corner open: " : ": ");
            const QRectF door = at.rect("account.button"), bang = at.rect("corner.button"), list = at.rect("xmenu.list"), label = at.rect("account.label");
            check(place.glass.room.at.contains(door) && at.at(door.center()) == "account.button", where + "the account's button is whole");
            check(door.topLeft() == was.rect("corner.button").topLeft() && bang.left() > door.right() && bang.right() < list.left(), where + "it stands where the ! was, and the ! after it");
            check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(label.isEmpty() == (how != 1), where + "ACCOUNT SYNC is said while it is picked");
            if (how == 1) check(place.glass.room.at.contains(label) && label.right() < list.left() && label.top() > door.bottom(), where + "... under it, whole");
            if (how == 2) check(at.rect("corner.card").right() < list.left(), where + "the ! menu is beside the list");
        }
    XMenuView v = none;
    check(paint(v).targets.rect("account.button").isEmpty(), "no account pages: no button");
    v.account = off;
    v.corner = false;
    check(paint(v).targets.rect("account.button").isEmpty(), "none in a video");
    v.corner = v.accountPicked = true;
    v.picked = -1;
    const Drawn before = paint(v);
    v.account = on;
    const Drawn after = paint(v);
    const QRect r = changed(before.picture, after.picture);
    check(!r.isNull() && before.targets.rect("account.button").united(before.targets.rect("account.label")).toAlignedRect().contains(r), "connected: its light and its words alone change");
    v.accountPicked = false;
    const Drawn light = paint(v);
    v.account = off;
    const QRect lit = changed(light.picture, paint(v).picture);
    check(!lit.isNull() && lit.width() <= 12 && lit.height() <= 12, "not picked: the light alone");
    v.account.name = "someone's name at Discord, longer than there is room for on a line of the label";
    v.account.says = "Connected: ";
    v.accountPicked = true;
    check(!paint(v).targets.rect("account.label").isEmpty(), "a long name");
}

// What one paint keeps, with everything open: within what a screen may (PixelCanvas.h)
void kept()
{
    XMenuView v = view();
    v.cornerOpen = true;
    v.account = {true, true, "Connected", {}};
    MenuPictures::ClearThisThread();
    paint(v);
    const MenuPictures::Counts c = MenuPictures::ThisThread();
    const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
    check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered,
          std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
    printf("%d pieces cover %.2f screens\n", c.kept, screens);
}

void moves()
{
    const XMenuView v = view();
    const Drawn a = paint(v);
    const Drawn half = paint(v, {1920, 1080}, 0.5), out = paint(v, {1920, 1080}, 0);
    check(half.targets.rect("xmenu.pokedex").x() > a.targets.rect("xmenu.pokedex").x(), "sliding in, a row is felt where it is");
    check(out.targets.rect("xmenu.list").x() >= 1920 && changed(out.picture, paint([&] { XMenuView none = v; none.corner = false; return none; }(), {1920, 1080}, 0).picture).isNull(),
          "before it slides in nothing is there");

    if (!art().whole()) return;   // (the stand-in plates look the same picked or not: main says so)
    XMenuView next = v;
    next.picked = 2;
    const QRect r = changed(a.picture, paint(next).picture);
    const QRectF rows = a.targets.rect("xmenu.pokemon") | a.targets.rect("xmenu.bag");
    check(!r.isNull() && rows.toAlignedRect().contains(r), "a move changes the two rows alone");
    next.picked = int(v.rows.size()) + 1;
    check(changed(a.picture, paint(next).picture).bottom() >= int(a.targets.rect("xmenu.coop").top()), "Duotone's own can be picked");
    XMenuView coop = v;
    coop.coop = true;
    check(!changed(a.picture, paint(coop).picture).isNull(), "a co-op room shows on the bar");
    check(!changed(a.picture, paint(v, {1920, 1080}, 1, true).picture).isNull(), "Rosa's is pink");
}

// What changes on the list by itself: each shows, where it belongs
void facts()
{
    const XMenuView v = view();
    const Drawn before = paint(v);
    const auto differs = [&](const std::function<void(XMenuView&)>& change) {
        XMenuView now = v;
        change(now);
        return changed(before.picture, paint(now).picture);
    };
    const QRect said = differs([](XMenuView& now) { now.message = "The game didn't take that (reason 12)."; });
    check(!said.isNull() && before.targets.rect("xmenu.list").contains(said), "what the game refused is said on the list");
    for (const QString& name : {QString("xmenu.options"), QString("xmenu.route_dex"), QString("xmenu.coop")})
        check(!before.targets.rect(name).intersects(said), "... and doesn't lie over " + name.toStdString());
    if (!art().whole()) return;
    const QRect low = differs([](XMenuView& now) { now.batteryLow = true; }), none = differs([](XMenuView& now) { now.battery = false; });
    check(!low.isNull() && none.contains(low), "a low battery shows in the battery's place");
    // the camera bar says the rest: only the money stays, where it was
    XMenuView alone = v;
    alone.moneyAlone = true;
    XMenuView poorer = alone;
    poorer.money.clear();
    const QImage bare = paint(alone).picture;
    const QRect gone = changed(before.picture, bare), money = changed(bare, paint(poorer).picture);
    check(!gone.isNull() && gone.contains(none) && !money.isNull() && before.picture.copy(money) == bare.copy(money), "beside the camera bar the clock, CO-OP and the battery go, and the money stays where it was");
    alone.clock = "0:00";
    alone.coop = !v.coop;
    check(paint(alone).picture == bare, "... and none of them draws it again");
    check(!differs([](XMenuView& now) { now.party[3].icon = 5; now.party[3].egg = false; }).isNull(), "an egg has no HP bar");
}

void words()
{
    for (const auto& [minutes, said] : std::vector<std::pair<int, QString>>{{-1, ""}, {0, "just now"}, {1, "1 min ago"}, {59, "59 min ago"}, {60, "1 hour ago"},
             {119, "1 hour ago"}, {120, "2 hours ago"}, {24 * 60 - 1, "23 hours ago"}, {24 * 60, "1 day ago"}, {3 * 24 * 60, "3 days ago"}})
        check(SaveAge::Words(minutes) == said, std::to_string(minutes) + " minutes: " + SaveAge::Words(minutes).toStdString());

    for (const auto& [time, day, half] : std::vector<std::tuple<QTime, QString, QString>>{{{0, 5}, "0:05", "12:05"}, {{9, 30}, "9:30", "9:30"}, {{12, 0}, "12:00", "12:00"}, {{23, 59}, "23:59", "11:59"}})
        check(DeviceFacts::Written(time, false) == day && DeviceFacts::Written(time, true) == half, "the clock at " + day.toStdString());
}

// A save with a game in it, one the game has only set up, none at all; and its date
void saves()
{
    const QTemporaryDir dir;
    const QString path = dir.filePath("a.sav");
    const auto write = [&](char fill, int nameAt, qint64 secondsAgo) {
        QByteArray bytes(0x80000, fill);
        if (nameAt) bytes[nameAt] = 'N', bytes[nameAt + 1] = 0;
        QFile f(path);
        check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.flush()
                  && f.setFileTime(QDateTime::currentDateTime().addSecs(-secondsAgo), QFileDevice::FileModificationTime), "a save is written");
    };
    SaveAge age;
    check(!age.of(path.toStdString()).game && age.of(path.toStdString()).known, "no file: no game, never saved");
    write(0, 0, 7200);
    check(!age.of(path.toStdString()).game, "a save the game has only set up holds none");
    write('\xFF', 0, 7100);
    check(!age.of(path.toStdString()).game, "nor does a blank one");
    write(0, 0x19404, 7000);
    SaveAge::Saved s = age.of(path.toStdString());
    check(s.game && s.minutes == 116, "a name: a game, 116 minutes old");
    write(0, 0x19404 + 0x26000, 30);
    s = age.of(path.toStdString());
    check(s.game && s.minutes == 0, "a name in the second copy alone, just now");
    write(0, 0x19404, -30);
    check(age.of(path.toStdString()).minutes == 0, "a clock half a minute behind: just now");
    write(0, 0x19404, -3600);
    s = age.of(path.toStdString());
    check(s.game && s.minutes == -1, "a date ahead of the clock: nobody can say");

#ifndef Q_OS_WIN   // (there a file's permissions don't stop its reading)
    write(0, 0x19404, 600);
    const auto readable = [&](bool on) { check(QFile::setPermissions(path, on ? QFile::ReadOwner | QFile::WriteOwner : QFile::Permissions()), "its permissions"); };
    readable(false);
    check(age.of(path.toStdString()).game && age.of(path.toStdString()).known, "can't be opened now: it held a game when it was last read");
    SaveAge fresh;
    check(!fresh.of(path.toStdString()).game && !fresh.of(path.toStdString()).known, "... never read: nothing is said");
    readable(true);
    s = fresh.of(path.toStdString());
    check(s.game && s.known && s.minutes == 10, "... and it's asked again, not remembered as empty");
#endif
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    if (!art().whole()) printf("without DUO_ROM: what only the game's own art shows is not checked\n");
    taps();
    onPhones();
    account();
    kept();
    moves();
    facts();
    words();
    saves();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved ones
    {
        XMenuView v = view();
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        check(paint(v).picture.save(dir + "/xmenu.png"), "the picture is saved");
        for (const Phone& phone : phones()) check(paint(v, phone.glass).picture.save(dir + "/xmenu-phone-" + QString(phone.name).remove(' ') + ".png"), "a phone's");
        v.message = "The game didn't take that (reason 12).";
        XMenuView alone = v;
        alone.moneyAlone = true;
        check(paint(alone, phones()[0].glass).picture.save(dir + "/xmenu-phone-money.png"), "beside the camera bar");
        check(paint(v).picture.save(dir + "/xmenu-refused.png"), "the refusal's");
        v.message.clear();
        v.account = {true, false, "Connect for free gifts (optional)", {}};
        check(paint(v).picture.save(dir + "/xmenu-account.png"), "the account's button's");
        check(paint(v, phones()[2].glass).picture.save(dir + "/xmenu-account-phone.png"), "... on a phone");
        v.accountPicked = true;
        v.picked = -1;
        check(paint(v).picture.save(dir + "/xmenu-account-picked.png"), "... picked");
        v.account = {true, true, "Connected: ", "route19_runner"};
        check(paint(v).picture.save(dir + "/xmenu-account-connected.png"), "... connected");
        check(paint(v, phones()[2].glass).picture.save(dir + "/xmenu-account-phone-picked.png"), "... picked, on a phone");
        v.accountPicked = false;
        v.cornerOpen = true;
        v.picked = -1;
        v.cornerPicked = 0;
        check(paint(v, {1920, 1080}, 1, true).picture.save(dir + "/xmenu-corner-rosa.png"), "the corner's is saved");
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
