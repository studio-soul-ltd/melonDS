/*
    Duotone: the gadgets in the new look (MenuPalPadLook.h, MenuXtransceiverLook.h, MenuMedalsLook.h; Duotone docs/UI_LOOK_BUILD.md): their pages alone,
    without a game behind them:
      - what can be tapped has its place, inside the window at every size, none too near another for a finger;
      - what a paint keeps is within what a screen may;
      - a move draws what it is about and nothing else;
      - long names and a sign the font lacks don't break anything; our own words all fit.

        cmake --build <build> --target duotone-gadgetslook-tests && [DUO_ROM=<ROM>] <build>/duotone-gadgetslook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <functional>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "MenuMedalsLook.h"
#include "MenuPalPadLook.h"
#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "MenuXtransceiverLook.h"
#include "TouchControls.h"
#include "UiText.h"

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

UiPrompts prompts(const std::vector<UiPrompt>& list)
{
    return UiPrompts([](int action) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), {}, false, action); }, list);
}

struct Drawn { QImage picture; UiTargets targets; };
using Paints = std::function<void(UiPage&)>;

Drawn paint(const Paints& what, const Glass& on)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), false, d.targets, true);
    what(page);
    return d;
}
Drawn paint(const Paints& what, QSize size = {1920, 1080}) { return paint(what, WindowGlass(size)); }

QRect changed(const QImage& a, const QImage& b)
{
    QRect r;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
    return r;
}

std::vector<Glass> windows() { return {WindowGlass({1920, 1080}), WindowGlass({1280, 720}), WindowGlass({1024, 768}), WindowGlass({2560, 1080}), WindowGlass({869, 400})}; }

// Every one of `names` has its place on each of these, and a finger is sure of each
void taps(const std::string& what, const Paints& paints, const QStringList& names, const std::vector<Glass>& glasses = windows())
{
    for (const Glass& glass : glasses)
    {
        const UiTargets at = paint(paints, glass).targets;
        const std::string where = what + ", " + glass.name + ": ";
        for (const QString& name : names)
        {
            const QRectF r = at.rect(name);
            check(!r.isEmpty() && glass.room.at.contains(r) && at.at(r.center()) == name, where + name.toStdString());
        }
        check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
        check(at.at(QPointF(2, 2)).isEmpty(), where + "beside the page is nothing");
    }
}

void kept(const std::string& what, const Paints& paints)
{
    MenuPictures::ClearThisThread();
    paint(paints);
    const MenuPictures::Counts c = MenuPictures::ThisThread();
    const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
    check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, what + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
    printf("%s: %d pieces cover %.2f screens\n", what.c_str(), c.kept, screens);
}

void save(const char* name, const Paints& paints, const Paints& hand, int low)
{
    if (!qEnvironmentVariableIsSet("DUO_LOOK_PICTURES")) return;   // to look at beside the approved ones
    const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
    check(paint(paints).picture.save(QString("%1/%2.png").arg(dir, name)), std::string(name) + ": the picture is saved");
    check(paint(hand, PhoneGlasses(low).front()).picture.save(QString("%1/%2-phone.png").arg(dir, name)), std::string(name) + ": a phone's is saved");
}
void save(const char* name, const Paints& paints) { save(name, paints, paints, UiPage::Low + 8); }

// A list as its page shows it: from the row it is moved to, as many as its height has room for
struct Listed { int seen, from; };
Listed listed(UiScroll::Length& length, int all, int seen, double at)
{
    length = {qreal(all), qreal(seen), std::clamp(at, 0.0, double(std::max(0, all - seen)))};
    return {seen, int(length.at)};
}

// ---- the Pal Pad ---------------------------------------------------------------------------------
namespace pal
{
using namespace PalPadLook;

View some()
{
    View v;
    v.partners = {{"Alex", "Today", "3", "2"}, {"Kit", "3 days ago", "1", "0"}, {"Robin", "9 Dec 2026", "6", "4"}, {}, {}, {}};
    v.picked = 0;
    v.name = "Nate";
    v.id = "17386";
    v.count = "3";
    v.sessions = "10";
    v.battles = "6";
    v.says = "Friend Codes were for Nintendo WFC, which is gone. They stay in the save: see the game’s Pal Pad.";
    return v;
}
View full()
{
    View v = some();
    for (Partner& w : v.partners) w = {"Partner", "59 days ago", "1,204", "999"};
    v.partners[1].here = true;
    v.partners[1].last = "With you now";
    v.pages = 4;
    v.page = 1;
    v.picked = -1;
    v.now = true;
    v.with = "with Partner";
    v.coop = UiState::Picked;
    v.says = "Host on this Wi-Fi, join a game nearby, or use a room code.";
    return v;
}
View nobody()
{
    View v = some();
    for (Partner& w : v.partners) w = {};
    v.picked = -1;
    v.count = v.sessions = v.battles = "0";
    v.coop = UiState::LockedPicked;
    v.none = "Nobody yet. People you play co-op with are listed here.";
    v.says = "Co-op isn't in this build.";
    v.warns = true;
    return v;
}
// ... of a phone: 24 partners, from the one the list is moved to
Paints scrolled(double at)
{
    return [at](UiPage& page) {
        View v = full();
        const Listed l = listed(v.list, 24, SeenOn(page.high()), at);
        v.partners.assign(l.seen, {"Partner", "59 days ago", "1,204", "999"});
        Paint(page, v, prompts({{{UiButton::A}, "OPEN"}, {{UiButton::B}, "BACK"}}));
        UiScroll().paint(page, ListAt(page.high()), v.list, 0, true);
    };
}
Paints of(const View& v)
{
    return [v](UiPage& page) { Paint(page, v, prompts({{{UiButton::A}, "OPEN"}, {{UiButton::L, UiButton::R}, "PAGE"}, {{UiButton::B}, "BACK"}})); };
}

void all()
{
    const QStringList always{"palpad.coop", "palpad.game", "palpad.close", "palpad.back"};
    taps("pal pad", of(some()), always);
    taps("pal pad, four pages", of(full()), always + QStringList{"palpad.key.1", "palpad.key.2", "palpad.key.3", "palpad.key.4"});
    for (const double at : {0.0, 10.0, 20.0}) taps("pal pad, scrolled", scrolled(at), always, PhoneGlasses(PhoneRows));
    check(paint(scrolled(0), PhoneGlasses(PhoneRows).front()).targets.rect("palpad.key.1").isEmpty(), "pal pad: a phone's list scrolls, it has no pages to tap");
    check(SeenOn(PixelCanvas::High) == Seen && SeenOn(PhoneRows) == 4, "pal pad: six partners, on the widest phone four");
    check(paint(of(some())).targets.rect("palpad.key.1").isEmpty(), "pal pad: one page has no keys to tap");
    View two = full();
    two.pages = 2;
    check(paint(of(two)).targets.rect("palpad.key.3").isEmpty(), "pal pad: nor has a page that isn't there");
    kept("pal pad", of(full()));

    const Drawn a = paint(of(some()));
    View next = some();
    next.picked = 1;
    const QRect moved = changed(a.picture, paint(of(next)).picture);
    check(moved.isNull() ? !art().whole() : QRect(112, 184, 1096, 228).contains(moved), "pal pad: a move changes the two rows alone");
    next = some();
    next.coop = UiState::Picked;
    const QRect button = changed(a.picture, paint(of(next)).picture);
    check(button.isNull() ? !art().whole() : a.targets.rect("palpad.coop").toAlignedRect().contains(button), "pal pad: a picked button changes it alone");
    next = full();
    next.first = 40;
    paint(of(next));   // (between two rows)

    View odd = full();
    odd.name = odd.partners[0].name = QString("a very long name ").repeated(4);
    odd.partners[2].name = "\u0416\u4E2D";   // (the font has neither)
    odd.with = "with " + QString("somebody and ").repeated(6);
    paint(of(odd));
    paint(of(nobody()));
    save("palpad", of(some()));
    save("palpad-coop", of(full()));
    save("palpad-list", scrolled(10));
    save("palpad-none", of(nobody()));
}
}
// ---- the Xtransceiver ----------------------------------------------------------------------------
namespace xtr
{
using namespace XtransceiverLook;

View some()
{
    View v;
    v.contacts = {"Professor Juniper", "Hugh", "Cheren", "Bianca", "Mom", "Yancy"};
    v.picked = 0;
    v.face = Face::Juniper;
    v.name = v.contacts[0];
    v.role = "The Pokémon Professor";
    v.about = "Ask how one of your Pokémon evolves, or about your Pokédex.";
    return v;
}
View bianca()
{
    View v = some();
    v.picked = 3;
    v.face = Face::Bianca;
    v.name = v.contacts[3];
    v.role = "The Professor's assistant";
    v.about = "Ask how friendly your Pokémon are, and what held items do.";
    return v;
}
View says(const char* words)
{
    View v = some();
    v.says = words;
    return v;
}
View nobody()
{
    View v;
    v.says = "Nobody to call yet. People are added as you meet them in the story.";
    return v;
}
View incoming()
{
    View v;
    v.incoming = true;
    return v;
}
Paints of(const View& all, double at = 0)
{
    return [all, at](UiPage& page) {
        View v = all;
        const int seen = SeenOn(page.high());
        listed(v.list, seen == Rows ? Rows : int(v.contacts.size()) + 1, seen, at);
        Paint(page, art(), v, prompts({{{UiButton::A}, "CALL"}, {{UiButton::Y}, "THE GAME’S LIST"}, {{UiButton::B}, "BACK"}}));
        if (!v.incoming) UiScroll().paint(page, ListAt(page.high()), v.list, 0, true);
    };
}

void all()
{
    const QStringList always{"xtr.video", "xtr.call", "xtr.game", "xtr.back"};
    QStringList contacts;
    for (int i = 0; i < 6; i++) contacts << QString("xtr.contact.%1").arg(i);
    taps("xtransceiver", of(some()), always + contacts);
    taps("xtransceiver, nobody", of(nobody()), always, AllGlasses(PhoneRows));
    const QStringList foot{"xtr.call", "xtr.game", "xtr.back"};
    taps("xtransceiver, its start", of(some()), foot + contacts.mid(0, 5), PhoneGlasses(PhoneRows));
    taps("xtransceiver, its end", of(some(), 9), foot + contacts.mid(2) + QStringList{"xtr.video"}, PhoneGlasses(PhoneRows));
    View two = some();
    two.contacts.resize(2);
    taps("xtransceiver, two people", of(two), foot + contacts.mid(0, 2) + QStringList{"xtr.video"}, AllGlasses(PhoneRows));
    taps("xtransceiver, a call comes in", of(incoming()), {"xtr.answer"}, AllGlasses(PhoneRows));
    check(paint(of(incoming())).targets.rect("xtr.call").isEmpty(), "xtransceiver: an incoming call can only be answered");
    check(paint(of(nobody())).targets.rect("xtr.contact.0").isEmpty(), "xtransceiver: nobody is nobody to tap");
    kept("xtransceiver", of(some()));
    kept("xtransceiver, a call comes in", of(incoming()));

    const Drawn a = paint(of(some()));
    const QRect message = changed(a.picture, paint(of(says("The call has ended."))).picture);
    check(message.isNull() ? !art().whole() : QRect(944, 600, 912, 248).contains(message), "xtransceiver: a message changes the paper alone");
    View other = some();
    other.face = Face::Hugh;
    const QRect face = changed(a.picture, paint(of(other)).picture);
    check(face.isNull() ? !art().whole() : QRect(1092, 248, 552, 296).contains(face), "xtransceiver: another face changes the device's screen alone");

    for (const Face f : {Face::None, Face::Juniper, Face::Hugh, Face::Cheren, Face::Bianca, Face::Mom, Face::Audio}) { other.face = f; paint(of(other)); }
    paint(of(says("Video chat with other players used DS wireless and Nintendo WFC, which are gone. Co-op takes its place.")));
    paint(of(says("The game didn't take that (reason 90).")));
    View odd = some();
    odd.contacts[1] = odd.name = QString("a very long name ").repeated(4);
    paint(of(odd));
    save("xtrans", of(some()));
    save("xtrans-end", of(bianca(), 9));
    save("xtrans-bianca", of(bianca()));
    save("xtrans-none", of(nobody()));
    save("xtrans-incoming", of(incoming()));
}
}
// ---- the Medal Box -------------------------------------------------------------------------------
namespace med
{
using namespace MedalsLook;

View some()
{
    static constexpr int Pictures[] = {20, 21, 22, 0, 1, 6, 7, 11, 12, 10, 17, 26};
    View v;
    for (int i = 0; i < Columns(false) * Seen; i++)
    {
        const bool got = i < 12 || i % 3 == 0, hint = !got && i % 3 == 1;
        v.cells.push_back({i, got || hint, got ? Pictures[i % 12] : hint ? HintPicture : -1, false, i == 2 || i == 9, i == 5});
    }
    v.picked = 0;
    v.collected = "93 / 255";
    v.rank = "Rank Elite";
    v.hints = "Hints 81";
    v.chosen = true;
    v.picture = 20;
    v.name = "First Step";
    v.number = "No. 1  Special";
    v.about = {"A Medal given to all Medal Rally", "participants at the beginning.", "A symbol of a Trainer's potential."};
    v.status = "Collected";
    v.dated = "Date obtained";
    v.date = "12/1/2026";
    v.says = "Mr. Medal has 2 new Medals for you.";
    return v;
}
View hint()
{
    View v = some();
    v.kind = 2;
    v.picked = 13;
    v.picture = HintPicture;
    v.name = "Hint Medal";
    v.number = "No. 14  Adventure";
    v.about = {"Use the mysterious power of Pass Power", "for the first time!"};
    v.status = "Not earned yet";
    v.dated = "Date received";
    v.says = "Hint Medals show how to earn them.";
    return v;
}
View waits()
{
    View v = some();
    for (Cell& c : v.cells) { c.waits = c.medal % 2; if (c.waits && c.medal % 4 == 1) c.picture = -1; }
    v.picked = 1;
    v.picture = -1;
    v.mine = true;
    v.name = "?????";
    v.number = "No. 255  Entertainment ★";
    v.about = {"You have earned this one.", "Mr. Medal is waiting to hand it over."};
    v.status = "At Mr. Medal";
    v.date.clear();
    v.says = "Medals you earn by playing. Collect them from Mr. Medal in any Pokémon Center.";
    return v;
}
View nothing()
{
    View v;
    v.collected = "0 / 255";
    v.rank = "Rank Trainee";
    v.hints = "Hints 0";
    v.none = "No medals yet. Mr. Medal hands them out in Pokémon Centers.";
    v.says = "Mr. Medal gives you the Medal Box in Aspertia City's Pokémon Center.";
    return v;
}
// (as the page does it: on a phone fewer in a row, fewer rows, and one prompt)
Paints phoned(const View& all, double at)
{
    return [all, at](UiPage& page) {
        View v = all;
        const Listed l = listed(v.list, 37, SeenOn(page.high()), at);
        v.cells.resize(std::min(int(v.cells.size()), Columns(true) * l.seen));
        Paint(page, art(), v, prompts({{{UiButton::B}, "BACK"}}), prompts({{{UiButton::Y}, ""}}), prompts({{{UiButton::Select}, ""}}));
        UiScroll().paint(page, ListAt(page.high()), v.list, 0, true);
    };
}
Paints of(const View& v)
{
    return [v](UiPage& page) { Paint(page, art(), v, prompts({{{UiButton::L, UiButton::R}, "KIND"}, {{UiButton::B}, "BACK"}}), prompts({{{UiButton::Y}, ""}}), prompts({{{UiButton::Select}, ""}})); };
}

void all()
{
    QStringList always{"medals.mine", "medals.game", "medals.prev", "medals.next", "medals.slider", "medals.close", "medals.back"}, cells;
    for (int i = 0; i < Kinds; i++) always << QString("medals.kind.%1").arg(i);
    for (int i = 0; i < Columns(false) * Seen; i++) cells << QString("medals.cell.%1").arg(i);
    taps("medal box", of(some()), always + cells);
    taps("medal box, empty", of(nothing()), always);
    QStringList hand{"medals.mine", "medals.game", "medals.close", "medals.back"};
    for (int i = 0; i < Kinds; i++) hand << QString("medals.kind.%1").arg(i);
    for (const double at : {0.0, 15.0, 34.0}) taps("medal box, scrolled", phoned(some(), at), hand + cells.mid(0, Columns(true) * 3), PhoneGlasses(PhoneRows));
    check(paint(phoned(some(), 0), PhoneGlasses(PhoneRows).front()).targets.rect("medals.slider").isEmpty(), "medal box: a phone has the sign for the slider");
    check(SeenOn(PixelCanvas::High) == Seen && SeenOn(PhoneRows) == 3, "medal box: four rows, on the widest phone three");
    kept("medal box", of(waits()));

    const Drawn a = paint(of(some()));
    View next = some();
    next.kind = 3;
    const QRect kinds = changed(a.picture, paint(of(next)).picture);
    check(kinds.isNull() ? !art().whole() : QRect(64, 152, 1784, 68).contains(kinds), "medal box: another kind changes the two pills alone");
    next = some();
    next.picked = 1;
    const QRect moved = changed(a.picture, paint(of(next)).picture);
    check(moved.isNull() ? !art().whole() : QRect(56, 240, 312, 224).contains(moved), "medal box: a move changes the two cells alone");
    next = some();
    next.first = 60;
    for (int i = 0; i < Columns(false); i++) next.cells.push_back({Columns(false) * Seen + i, true, i, false, false, false});
    const Drawn between = paint(of(next));   // (between two rows)
    check(between.targets.rect("medals.cell.0").isEmpty() && !between.targets.rect("medals.cell.8").isEmpty(), "medal box: a cell half out of sight is nothing to tap");
    for (int i = 0; i < Pictures; i++) { next.picture = i; paint(of(next)); }
    save("medals", of(some()), phoned(some(), 15), PhoneRows);
    save("medals-hint", of(hint()), phoned(hint(), 15), PhoneRows);
    View brief = waits();
    brief.says = "Mr. Medal has your Medal Box, in Aspertia's Pokémon Center.";   // (the longest that a phone's says)
    check(!art().whole() || UiText::Width(art(), brief.says, UiType::Note) <= 166 * 4, "medal box: what a phone says fits its line");
    save("medals-waits", of(waits()), phoned(brief, 15), PhoneRows);
    save("medals-none", of(nothing()), phoned(nothing(), 15), PhoneRows);
}
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    pal::all();
    xtr::all();
    med::all();
    if (art().whole())
        for (const QJsonValue& m : art().report()["mistakes"].toArray()) check(false, "asked for as it can't be: " + m.toString().toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
