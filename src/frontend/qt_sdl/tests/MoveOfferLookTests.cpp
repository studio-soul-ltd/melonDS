/*
    Duotone: the move offer's card in the new look (MoveOfferLook.h; Duotone docs/UI_LOOK_CARDS.md), alone,
    without a game behind it: every place to tap at every size, each state, the longest texts.

        cmake --build <build> --target duotone-offerlook-tests && [DUO_ROM=<ROM>] <build>/duotone-offerlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <set>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "MoveOfferLook.h"
#include "MenuPictures.h"
#include "MoveButton.h"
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

struct Drawn { QImage picture; UiTargets targets; };

MoveOfferLook::Move move(const char* name, int type, int power, int pp, const char* category = "physical")
{
    MoveOfferLook::Move m;
    m.name = name;
    m.type = type;
    m.power = power;
    m.accuracy = 100;
    m.pp = m.maxPp = pp;
    m.category = category;
    return m;
}

MoveOfferLook::View offer(int picked = -1)
{
    MoveOfferLook::View v;
    v.offered = move("Flame Charge", 9, 50, 20);
    v.about = "The user cloaks itself in flame and attacks. Building up more power, it raises the user's Speed stat.";
    v.known = {move("Tackle", 0, 50, 35), move("Tail Whip", 0, 0, 30, "status"), move("Ember", 9, 40, 25, "special"), move("Odor Sleuth", 0, 0, 40, "status")};
    v.picked = picked;
    v.cursor = picked >= 0;
    v.said = picked < 0 ? "Tepig wants to learn Flame Charge. Pick a move to forget." : "Tepig forgets " + v.known[picked].name + " and learns Flame Charge.";
    return v;
}

MoveOfferLook::View withRoom()
{
    MoveOfferLook::View v = offer();
    v.known[3] = {};
    v.said = "Tepig learns Flame Charge.";
    return v;
}

// the longest there can be: a nickname and two move names, and `about` from the command line's file
MoveOfferLook::View longest(const QString& about)
{
    MoveOfferLook::View v = offer(1);
    v.offered.name = v.known[1].name = "Light That Burns the Sky";
    v.offered.power = v.known[1].power = 250;
    v.about = about;
    v.said = "WWWWWWWWWW forgets Light That Burns the Sky and learns Light That Burns the Sky.";
    return v;
}

Drawn paint(const MoveOfferLook::View& v, const Glass& on = WindowGlass({1920, 1080}), bool rosa = false)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), rosa, d.targets, true);
    MoveOfferLook::Paint(page, v, rosa, MoveOfferLook::OnMap(on.room.phone));
    return d;
}

void taps()
{
    for (const Glass& glass : AllGlasses(PixelCanvas::High))
    {
        const UiTargets at = paint(offer(0), glass).targets;
        for (const char* name : {MoveOfferLook::MoveTarget(0), MoveOfferLook::MoveTarget(1), MoveOfferLook::MoveTarget(2), MoveOfferLook::MoveTarget(3),
                                 MoveOfferLook::LearnTarget, MoveOfferLook::SkipTarget})
        {
            const QRectF r = at.rect(name);
            check(!r.isEmpty() && glass.room.at.contains(r), glass.name + ": " + name + " is on the page");
            check(at.at(r.center()) == name, glass.name + ": a tap in the middle of " + name);
        }
        if (glass.room.phone) check(at.crowded().isEmpty(), glass.name + ": too near another: " + at.crowded().join(' ').toStdString());
    }
    check(paint(withRoom()).targets.rect(MoveOfferLook::MoveTarget(3)).isEmpty(), "a free place isn't tapped");
    for (const bool phone : {false, true})
    {
        const MoveOfferLook::Places& on = MoveOfferLook::PlacesOf(phone);
        const QRect card(QPoint(), on.size);
        for (const QRect& r : {on.head, on.paper, on.below, on.learn, on.skip, on.moves[0], on.moves[1], on.moves[2], on.moves[3]})
            check(card.contains(r), "every part is on the card");
    }
}

void looks()
{
    const QImage none = paint(offer()).picture;
    for (int i = 0; i < 4; i++) check(none != paint(offer(i)).picture, "what is picked shows");
    check(paint(offer(0)).picture != paint(offer(1)).picture, "... and which");
    MoveOfferLook::View still = offer(0);
    still.cursor = false;
    check(paint(offer(0)).picture != paint(still).picture, "the controller's corners show");
    still = offer(0);
    still.onLearn = true;
    check(paint(offer(0)).picture != paint(still).picture, "... on Learn too");
    check(none != paint(withRoom()).picture, "a free place shows");
    const auto learn = [](const MoveOfferLook::View& v) {
        const auto drawn = paint(v);
        return drawn.picture.copy(drawn.targets.rect(MoveOfferLook::LearnTarget).toRect());
    };
    check(learn(offer()) != learn(offer(0)), "Learn lights up with a move picked");
    check(learn(offer()) == learn(withRoom()), "... and only then: a free place alone doesn't light it");
    check(none != paint(offer(), WindowGlass({1920, 1080}), true).picture, "in the player's colour");
    for (const Glass& glass : {WindowGlass({1920, 1080}), PhoneGlasses(PixelCanvas::High).front()})
    {
        MenuPictures::ClearThisThread();
        paint(offer(0), glass);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              glass.name + ": what it keeps is within what a screen may");
    }
}

// Is `c` one of the two colours of a button's middle?
bool middle(QRgb c, MoveButton::Ground ground)
{
    const auto coloursOf = [](MoveButton::Ground g) {
        const QImage button = MoveButton::Picture(0, g, {126, 36});
        std::set<QRgb> colours;
        for (int n = 0; n < 9; n++) colours.insert(button.pixel(63 + n % 3, 18 + n / 3));
        return colours;
    };
    static const std::set<QRgb> plain = coloursOf(MoveButton::Ground::Plain), nate = coloursOf(MoveButton::Ground::Nate);
    return (ground == MoveButton::Ground::Plain ? plain : nate).count(c);
}

// What a button says is free is its middle and nothing of its ends, and all of it
void room()
{
    for (const bool phone : {false, true})
    {
        const QSize size = MoveOfferLook::PlacesOf(phone).button;
        const QImage button = MoveButton::Picture(0, MoveButton::Ground::Plain, size);
        for (int first = 4; first < size.height() - 4; first++)
            for (int last = first; last < size.height() - 4; last++)
            {
                const QRect in = MoveButton::Inside(size, first, last);
                const auto free = [&](int x) {
                    for (int y = first; y <= last; y++)
                        if (!middle(button.pixel(x, y), MoveButton::Ground::Plain)) return false;
                    return true;
                };
                bool all = !in.isEmpty();
                for (int x = in.left(); x <= in.right(); x++) all = all && free(x);
                check(all && !free(in.left() - 1) && !free(in.right() + 1), "a button's room from row " + std::to_string(first) + " to " + std::to_string(last));
            }
    }
}

// The longest name: whole wherever it is written, and on its button clear of the leaning ends (the ROM's letters: others are wider)
void fits()
{
    if (!art().whole()) return;
    for (const Glass& glass : {WindowGlass({1920, 1080}), Glass{"a phone, a pixel for a pixel", {1920, 1080}, 1, UiRoom::Phone(QRectF(0, 0, 1920, 1080))}})
        for (const int picked : {-1, 1})
        {
            MoveOfferLook::View v = longest(offer().about);
            v.picked = picked;
            v.cursor = false;
            const std::string name = glass.name + (picked < 0 ? ", none picked" : ", picked");
            QJsonArray texts, targets;
            {
                TextAudit audit(texts, targets);
                paint(v, glass);
            }
            int whole = 0;
            for (const QJsonValue& t : texts)
            {
                const QString said = t["t"].toString();
                check(!said.contains(QChar(0x2026)), name + ": every word fits: " + said.toStdString());
                whole += said == v.offered.name;
            }
            check(whole == (picked < 0 ? 2 : 3), name + ": the name is whole each time it is written alone");

            const Drawn with = paint(v, glass);
            v.known[1].name = " ";
            const QImage without = paint(v, glass).picture;
            const QRect button = with.targets.rect(MoveOfferLook::MoveTarget(1)).toRect();
            int letters = 0, astray = 0;
            for (int y = button.top(); y <= button.bottom(); y++)
                for (int x = button.left(); x <= button.right(); x++)
                {
                    if (with.picture.pixel(x, y) == without.pixel(x, y)) continue;
                    letters++;
                    astray += !middle(without.pixel(x, y), picked < 0 ? MoveButton::Ground::Plain : MoveButton::Ground::Nate);
                }
            check(letters > 0 && astray == 0, name + ": the name stays on its button's middle (" + std::to_string(astray) + " of its pixels don't)");
        }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    looks();
    room();
    fits();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved ones
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        const Glass phone = PhoneGlasses(PixelCanvas::High).front();
        const QString about = qEnvironmentVariable("DUO_LONGEST_MOVE", offer().about);   // (the longest text of the game's data)
        check(paint(offer()).picture.save(dir + "/offer.png") && paint(offer(0)).picture.save(dir + "/offer-picked.png")
              && paint(offer(0), WindowGlass({1920, 1080}), true).picture.save(dir + "/offer-rosa.png") && paint(withRoom()).picture.save(dir + "/offer-free.png")
              && paint(longest(about)).picture.save(dir + "/offer-longest.png") && paint(longest(about), phone).picture.save(dir + "/offer-longest-phone.png")
              && paint(offer(0), phone).picture.save(dir + "/offer-phone.png") && paint(withRoom(), phone).picture.save(dir + "/offer-free-phone.png"), "the pictures are saved");
    }
    for (const QJsonValue& m : art().report()["mistakes"].toArray()) check(!art().whole(), "asked for as it can't be: " + m.toString().toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
