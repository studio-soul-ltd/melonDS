/*
    Duotone: the PC's boxes in the new look (MenuPCLook.h; Duotone docs/UI_LOOK_BUILD.md): its page alone, without
    a game behind it:
      - every space, button, tile and sign has its place to tap, inside the window at every size and on every
        phone; there none is too near another for a finger; with something open, only that can be tapped, and beside it is the page;
      - what a paint keeps is within what a screen may;
      - picking another Pokemon draws the boxes and the facts, not the top or the party; one being carried moves
        without drawing anything again;
      - an affix stands where it stood while its text turns to numbers; from none to eight, none lies on BACK;
      - long names, a sign the font lacks, an Egg, 24 boxes don't break anything.

        cmake --build <build> --target duotone-pclook-tests && [DUO_ROM=<ROM>] <build>/duotone-pclook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "MenuPCLook.h"
#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "TouchControls.h"
#include "WordsWritten.h"

bool TouchControls::PhoneLayout() { return false; }

using namespace PcLook;
using Over = View::Over;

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

UiPrompts prompts(bool phone)   // (a phone names no keys)
{
    if (phone) return UiPrompts([](int) { return KeyBindings::Hint(); }, {});
    return UiPrompts([](int action) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), {}, false, action); },
                     {{{UiButton::A}, "PICK, MOVE"}, {{UiButton::L, UiButton::R}, "BOX"}, {{UiButton::B}, "BACK"}});
}

QImage blob(int w, int h, QRect drawn = {})
{
    QImage img(w, h, QImage::Format_ARGB32);
    img.fill(0);
    if (drawn.isNull()) drawn = img.rect();
    for (int y = drawn.top(); y <= drawn.bottom(); y++)
        for (int x = drawn.left(); x <= drawn.right(); x++) img.setPixel(x, y, 0xFFF0963C);
    return img;
}

Slot mon(int tier = 0, bool item = false)
{
    static const QImage icon = blob(32, 32, QRect(6, 6, 20, 22));
    Slot s;
    s.there = true;
    s.icon = icon;
    s.tier = tier;
    s.item = item;
    return s;
}

QString win(int id) { return QString("pc.win.%1").arg(1000 + id); }

View box(bool phone = false)
{
    View v;
    v.phone = phone;
    v.title = "POKÉMON STORAGE";
    v.message = "Patrat is selected.";
    v.party[0] = {mon(), "Tepig", "Lv.5", 23, 23};
    v.party[1] = {mon(), "Mienfoo", "Lv.5", 21, 21};
    for (int k = 0; k < 22; k++) v.cells[size_t(k)] = mon(k == 3 ? 2 : k == 8 ? 3 : 0, k == 3);
    v.picked = 3;
    v.box = "BOX 1";
    v.count = "22 / 30";
    v.where = "1 of 8";
    const char* const words[] = {"MOVE", "ITEM", "MARKING", "RELEASE", "DETAILS", "GAME'S PC"};
    for (int k = 0; k < 6; k++) v.actions[size_t(k)] = {QString("pc.action.%1").arg(200 + k), words[k], k == 0 ? UiState::Picked : UiState::Plain};
    v.search = {"pc.box.302", "SEARCH"};
    v.boxes = {"pc.box.303", "BOXES"};
    static const QImage type = blob(32, 16, QRect(0, 2, 32, 12)), sprite = blob(44, 40);
    v.facts = {true, false, false, "No.010", "Patrat", "Patrat", "Naive", "Run Away", "Oran Berry", "Lv.5", 1, {type}, 3, 2, "Gifted", sprite};
    return v;
}

View details(int affixes)
{
    View v = box();
    v.over = Over::Details;
    for (int i = 0; i < affixes; i++)
    {
        const QString plain = i % 2 ? "It is a little faster." : "It heals a little when its moves work, more with status moves, and may cure its own status at the end of each turn.";
        v.affixes.push_back({i % 2 ? "of the Swift" : "Graced by Virizion", plain, plain, i % 2 ? "It is 17.5% faster.  15% + 2.5% from Speed EVs" : plain});
    }
    v.help = "Hold Shift: numbers";
    v.buttons = {{win(1), "BACK", UiState::Picked}};
    return v;
}

View items(bool phone = false)
{
    View v = box();
    v.over = Over::Items;
    v.heading = "Patrat holds an Oran Berry.";
    static const QImage potion = blob(32, 32, QRect(8, 6, 16, 20));
    for (int k = 0; k < 8; k++) v.items.push_back({win(100 + k), "Sitrus Berry", "×3", potion, k == 0});
    v.itemRows = 9;
    v.buttons = {{win(2), "TAKE ITEM"}, {win(1), "CANCEL"}};
    if (!phone) v.buttons.insert(v.buttons.end(), {{win(3), "sign.up"}, {win(4), "sign.down"}});   // (a phone has the scroll sign)
    return v;
}

void tabs(View& v)
{
    const char* const words[] = {"JUMP", "RENAME", "WALLPAPER"};
    for (int k = 0; k < 3; k++) v.buttons.push_back({win(20 + k), words[k], k == 0 ? UiState::Picked : UiState::Plain, k == 1});
}

View jump(int boxes)
{
    View v = box();
    v.over = Over::Jump;
    tabs(v);
    for (int k = 0; k < boxes; k++)
        v.all.push_back({win(200 + k), QString("BOX %1").arg(k + 1), k ? "0/30" : "22/30", k ? "" : "12", k % 16, k == 0, false, k > 0, std::vector<QRgb>(30, k ? 0 : 0xFF61A241)});
    return v;
}

View walls()
{
    View v = box();
    v.over = Over::Wallpaper;
    tabs(v);
    for (int k = 0; k < 16; k++) v.walls.push_back({win(400 + k), "Poké Center", k == 0, k == 5});
    return v;
}

View rename()
{
    View v = box();
    v.over = Over::Rename;
    tabs(v);
    v.heading = "BOX 1";
    v.typed = "Duo B";
    v.room = "5 / 8";
    v.buttons.push_back({win(7), "SAVE", UiState::Picked});
    v.buttons.push_back({win(1), "CANCEL"});
    return v;
}

View marks()
{
    View v = box();
    v.over = Over::Marks;
    v.heading = "Marks for Patrat";
    v.marks = 5;
    v.markFocus = 1;
    v.buttons = {{win(2), "CONFIRM", UiState::Picked}, {win(1), "CANCEL"}};
    return v;
}

View release()
{
    View v = box();
    v.over = Over::Ask;
    v.message = "Release Patrat? It won't come back. Its Oran Berry goes into the Bag.";
    v.buttons = {{win(2), "YES"}, {win(1), "NO", UiState::Picked}};
    return v;
}

View search()
{
    View v = box();
    v.over = Over::Search;
    v.title = "SEARCH";
    v.found = "3 Pokémon found in 1 box";
    const char* const words[] = {"Any", "Trained", "Gifted", "Champion", "Legendary"};
    for (int k = 0; k < 5; k++) v.tiers.push_back({win(30 + k), words[k], k == 0 ? UiState::Picked : UiState::Plain});
    static const QImage type = blob(32, 16, QRect(0, 2, 32, 12));
    for (int k = 0; k < 18; k++) v.types.push_back({win(40 + k), type, k == 0, false});
    v.buttons = {{win(3), "RESET"}, {win(1), "SHOW", UiState::Picked}};
    return v;
}

struct Drawn { QImage picture; UiTargets targets; QJsonObject sign; };

Drawn paint(const View& v, const Glass& on)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}, {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), false, d.targets, true);
    View shown = v;
    shown.phone = page.onPhone();
    Paint(page, art(), shown, prompts(page.onPhone()));
    UiScroll sign;
    PaintSign(page, shown, sign, 0, true);
    d.sign = sign.state();
    return d;
}
Drawn paint(const View& v, QSize size = {1920, 1080}) { return paint(v, WindowGlass(size)); }

QRect changed(const QImage& a, const QImage& b)
{
    QRect r;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
    return r;
}

// Every state, and the names it has to offer
struct State { std::string what; View view; QStringList names; };
std::vector<State> states(bool phone)
{
    const auto ids = [](int from, int count) { QStringList n; for (int k = 0; k < count; k++) n << win(from + k); return n; };
    QStringList page{"pc.box.300", "pc.box.301", "pc.box.302", "pc.box.303", "pc.box.305"};
    for (int k = 0; k < 30; k++) page << QString("pc.cell.%1").arg(k);
    for (int k = 0; k < 6; k++) page << QString("pc.party.%1").arg(100 + k) << QString("pc.action.%1").arg(200 + k);
    std::vector<State> all = {{"the boxes", box(), page},
                              {"details", details(2), QStringList{"pc.affix.0", "pc.affix.1", win(1)}},
                              {"details, 6 affixes", details(6), QStringList{"pc.affix.0", "pc.affix.5", win(1)}},
                              {"items", items(phone), ids(1, phone ? 2 : 4) + ids(100, 8)},
                              {"jump", jump(8), ids(20, 3) + ids(200, 8)},
                              {"jump, 24 boxes", jump(24), ids(20, 3) + ids(200, 24)},
                              {"wallpapers", walls(), ids(20, 3) + ids(400, 16)},
                              {"rename", rename(), ids(20, 3) + QStringList{win(1), win(7), win(8)}},
                              {"marks", marks(), ids(1, 2) + ids(10, 6)},
                              {"release", release(), ids(1, 2)},
                              {"search", search(), QStringList{win(1), win(3), win(8)} + ids(30, 5) + ids(40, 18)}};
    for (State& s : all)
        s.names << "pc.close.304" << "pc.back.307";
    return all;
}

void taps()
{
    for (const Glass& glass : AllGlasses(LowRows))
    {
        const bool phone = glass.room.phone;
        for (const State& s : states(phone))
        {
            const UiTargets at = paint(s.view, glass).targets;
            const std::string where = s.what + ", " + glass.name + ": ";
            for (const QString& name : s.names)
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && (phone ? QRectF(glass.room.at) : glass.window()).contains(r) && at.at(r.center()) == name, where + name.toStdString() + ", there is " + at.at(r.center()).toStdString());
            }
            if (phone) check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(at.at(QPointF(2, 2)).isEmpty(), where + "beside the page is nothing");
            check(at.rect("pc.cell.0").isEmpty() == (s.view.over != Over::None), where + "what lies under something open can't be tapped");
            if (s.view.over != Over::None && s.view.over != Over::Search)
                check(at.at(at.rect("pc.page").topLeft() + QPointF(20, at.rect("pc.page").height() / 2)) == "pc.page", where + "beside what is open is the page");
        }
    }
    View moving = items();
    moving.itemsUp = 90;
    const UiTargets at = paint(moving).targets;
    check(at.rect(win(100)).isEmpty() && !at.rect(win(102)).isEmpty(), "while the list moves, a row mostly out of it has no place");
    check(!paint(items()).sign["shown"].toBool(), "a computer's list has its two arrows, not the sign");
    for (const Glass& phone : PhoneGlasses(LowRows))
    {
        View list = items(true);
        const QJsonObject top = paint(list, phone).sign;
        check(top["shown"].toBool() && top["under"].toBool() && !top["over"].toBool(), phone.name + ": more items than fit: the sign says there are more below");
        list.itemsAt = list.itemRows - ItemRows;
        const QJsonObject foot = paint(list, phone).sign;
        check(!foot["under"].toBool() && foot["over"].toBool(), phone.name + ": at the list's end, more above");
        list.itemRows = ItemRows;
        check(!paint(list, phone).sign["shown"].toBool(), phone.name + ": all of them fit: no sign");
    }
}

void kept()
{
    for (const State& s : states(false))
    {
        MenuPictures::ClearThisThread();
        paint(s.view);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, s.what + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
        printf("%s: %d pieces cover %.2f screens\n", s.what.c_str(), c.kept, screens);
    }
}

void moves()
{
    const View v = box();
    View next = v;
    next.picked = 4;
    const Drawn a = paint(v);
    const QRect r = changed(a.picture, paint(next).picture);
    check(!r.isNull() && r.left() >= 512 && r.right() < 1172 && r.top() >= 144 && r.bottom() < 936, "another one picked changes the box alone");

    View carried = v;
    carried.picked = -1;
    carried.cells[3].lifted = true;
    carried.carried = mon(2);
    carried.put = 22;
    const Drawn over = paint(carried);
    const int before = MenuPictures::ThisThread().kept;
    carried.byFinger = true;
    carried.finger = {900, 500};
    paint(carried);
    carried.finger = {1000, 300};
    const QImage there = paint(carried).picture;
    check(MenuPictures::ThisThread().kept <= before + 1, "a carried one is one picture, wherever it is");
    check(!changed(over.picture, there).isNull(), "and it moves");
}

void affixes()
{
    for (const Glass& on : {WindowGlass({1920, 1080}), PhoneGlasses(LowRows)[0]})
        for (int count = 0; count <= 8; count++)
        {
            const View plain = details(count);
            const UiTargets at = paint(plain, on).targets;
            const QRectF back = at.rect(win(1));
            QRectF last;
            for (int i = 0; i < count; i++)
            {
                const QRectF r = at.rect(QString("pc.affix.%1").arg(i));
                check(!r.isEmpty() && at.rect("pc.dialog").contains(r) && !r.intersects(back) && !r.intersects(last), std::to_string(count) + " affixes: " + std::to_string(i) + " has its own place");
                last = r;
            }
            View numbers = plain;
            for (View::Affix& a : numbers.affixes) a.text = a.numbers;
            const UiTargets then = paint(numbers, on).targets;
            for (int i = 0; i < count; i++) check(at.rect(QString("pc.affix.%1").arg(i)) == then.rect(QString("pc.affix.%1").arg(i)), "in numbers it stands where it stood");
        }
}

QStringList written(const View& v, const Glass& on) { return wordsWritten([&] { paint(v, on); }); }

// A text with line breaks of its own: as many lines as one of src/affixes.json may have
void brokenLines()
{
    if (!art().whole()) return;   // (how wide a line is is the ROM's letters')
    const QString text = "The wanderer\nWhen it comes out, the Speed of every foe next to it falls by one stage, and its own rises.";
    for (const Glass& on : {WindowGlass({1920, 1080}), PhoneGlasses(LowRows)[0]})
        for (int count = 1; count <= 8; count++)
        {
            View v = details(count);
            for (View::Affix& a : v.affixes) a.text = a.plain = a.numbers = text;
            const QStringList lines = written(v, on);
            const std::string where = std::to_string(count) + (on.room.phone ? " affixes with line breaks on a phone: " : " affixes with line breaks: ");
            const int own = int(lines.count("The wanderer"));
            // (a phone has no small letters: where its rows are full a text goes without its breaks)
            check(own == count || (on.room.phone && own == 0 && count > 2), where + "the first line stands alone, " + std::to_string(own));
            check(lines.filter("...").isEmpty(), where + "nothing is cut");
            for (View::Affix& a : v.affixes) a.subtitle = "Dialga's Champion";
            const QStringList titled = written(v, on);
            const int subtitles = int(titled.count("Dialga's Champion"));
            check(subtitles == count, where + "subtitles, " + std::to_string(subtitles));
            check(titled.filter("...").isEmpty(), where + "nothing is cut under a subtitle");
        }
    // a subtitle beside a name stays or goes with both names, whichever shows
    const Glass on = WindowGlass({1920, 1080});
    View v = details(8);
    for (View::Affix& a : v.affixes) a.text = a.plain = a.numbers = text;
    int stayed = 0, gone = 0;
    for (int letters = 20; letters <= 80; letters++)
    {
        const QString subtitle = QString(letters, 'n');
        const auto shown = [&](const QString& name, const QString& other) {
            for (View::Affix& a : v.affixes) { a.name = name; a.otherName = other; a.subtitle = subtitle; }
            return int(written(v, on).count(subtitle));
        };
        const int plain = shown("the Swift", "the Swift III"), numbered = shown("the Swift III", "the Swift");
        check(plain == numbered, "a subtitle of " + std::to_string(letters) + " letters: " + std::to_string(plain) + " in words, " + std::to_string(numbered) + " in numbers");
        (plain ? stayed : gone)++;
    }
    check(stayed && gone, "of 61 subtitles " + std::to_string(stayed) + " fit beside the name and " + std::to_string(gone) + " don't");
}

void odd()
{
    View v = box();
    v.party[0].name = "Wwwwwwwwww";
    v.party[1].slot.egg = true;
    v.party[1].name = "Egg";
    v.party[1].level.clear();
    v.party[1].most = 0;
    v.box = "\u0416\u4E2DWWWWWW";   // (the font has neither)
    v.facts.name = "Wwwwwwwwww";
    v.facts.ability = "Lightning Rod and more";
    v.facts.shiny = true;
    v.message = QString("a very long line of the page ").repeated(5);
    v.aside = "LOCKED";
    paint(v);
    v.facts = {};
    v.facts.there = v.facts.egg = true;
    v.facts.name = v.facts.species = "Egg";
    paint(v);
    v.over = Over::Details;
    paint(v);
    View none = items();
    none.items.clear();
    none.buttons = {{}, {win(1), "CANCEL"}};
    check(paint(none).targets.rect(win(2)).isEmpty(), "nothing held: nothing to take");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    kept();
    moves();
    affixes();
    brokenLines();
    odd();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved ones
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        for (const State& s : states(false)) check(paint(s.view).picture.save(dir + "/pc-" + QString::fromStdString(s.what).remove(',').replace(' ', '-') + ".png"), s.what + ": the picture is saved");
        for (const State& s : states(true))
            check(paint(s.view, PhoneGlasses(LowRows)[0]).picture.save(dir + "/pc-phone-" + QString::fromStdString(s.what).remove(',').replace(' ', '-') + ".png"), s.what + ": a phone's is saved");
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
