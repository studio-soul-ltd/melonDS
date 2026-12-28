/*
    Duotone: the partner's VS question on the map in the new look (VsPromptLook.h, VsAnswers.h; Duotone
    docs/UI_LOOK_BUILD.md), alone, without a game behind it:
      - ACCEPT and DECLINE have their place to tap, inside the window at every size, on a phone none too near the other;
      - what is picked shows, in the player's colour, and nothing else is drawn again for it;
      - a long name is cut, never what it wants;
      - how it is answered: A, B, the D-pad, a finger; nothing by a press that began too soon.

        cmake --build <build> --target duotone-vslook-tests && [DUO_ROM=<ROM>] <build>/duotone-vslook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "TouchControls.h"
#include "VsAnswers.h"
#include "VsPromptLook.h"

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

Drawn paint(const VsPromptLook::View& v, const Glass& on = WindowGlass({1920, 1080}), bool rosa = false)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    if (const QImage map(qEnvironmentVariable("DUO_LOOK_MAP")); !map.isNull())   // (to look at beside the approved picture)
    {
        QPainter back(&d.picture);
        back.drawImage(on.window(), map);
    }
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), rosa, d.targets, true);
    VsPromptLook::Paint(page, art(), v);
    return d;
}

void taps()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
    {
        const UiTargets at = paint({"Rosa", true, 0}, glass).targets;
        for (const char* name : {"vs.accept", "vs.decline"})
        {
            const QRectF r = at.rect(name);
            check(!r.isEmpty() && glass.room.at.contains(r), glass.name + ": " + name);
            check(at.at(r.center()) == name, glass.name + ": a tap in the middle of " + name);
        }
        if (glass.room.phone) check(at.crowded().isEmpty(), glass.name + ": too near another: " + at.crowded().join(' ').toStdString());
        check(at.at(glass.window().center()).isEmpty(), glass.name + ": the middle of the map isn't the question's");
    }
    check(paint({}).targets.rect("vs.accept") == QRectF(1248, 268, 432, 96), "ACCEPT stands as approved");
    check(paint({}, WindowGlass({2560, 1080})).targets.rect("vs.accept").x() == 1248 + 320, "... in the middle of a wider window too");
}

void looks()
{
    const VsPromptLook::View v{"Rosa", true, 0};
    VsPromptLook::View second = v, none = v, own = v;
    second.picked = 1;
    none.picked = -1;
    own.level50 = false;
    const QImage a = paint(v).picture;
    check(a != paint(second).picture && a != paint(none).picture && paint(second).picture != paint(none).picture, "what is picked shows");
    check(a != paint(v, WindowGlass({1920, 1080}), true).picture, "in the player's colour");
    if (art().whole()) check(a != paint(own).picture, "at which levels shows");
    for (const Glass& glass : {WindowGlass({1920, 1080}), PhoneGlasses(UiPage::Low).front()})
    {
        MenuPictures::ClearThisThread();
        paint(v, glass);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              glass.name + ": what it keeps is within what a screen may");
    }
    if (!art().whole()) return;
    // (the end of the first line, where "you!" stands for a name that is cut)
    const QRect end(1284, 102, 352, 60);
    const VsPromptLook::View far{QString(60, 'W'), true, 0}, farther{QString(90, 'W'), true, 0};
    check(paint(far).picture.copy(end) == paint(farther).picture.copy(end) && paint(far).picture.copy(end) != a.copy(end), "a long name is cut, what it wants isn't");
}

void answers()
{
    using Answer = VsAnswers::Answer;
    constexpr int Stands = UiFreshGuard::StandsMs;
    const auto asked = [](bool free, int stood) { VsAnswers q; q.standFor(stood); q.now(true, free); return q; };

    VsAnswers q = asked(true, Stands);
    check(q.takesButtons() && q.pointed() == VsAnswers::Accept, "free on the map: its buttons, on ACCEPT");
    check(q.a() == VsAnswers::Accept, "A: ACCEPT");
    check((q.point(VsAnswers::Decline), q.pointed()) == VsAnswers::Decline, "down: on DECLINE");
    check(q.a() == VsAnswers::Decline, "A there: DECLINE");
    check((q.point(VsAnswers::Accept), q.a()) == VsAnswers::Accept, "up again, A: ACCEPT");
    check(q.b() == VsAnswers::Decline, "B: DECLINE, wherever it is");

    q = asked(true, Stands - 1);
    check(q.a() == VsAnswers::None && q.b() == VsAnswers::None, "neither A nor B answers what has just come up");
    q.fingerDown();
    check(q.lifted(VsAnswers::Accept) == VsAnswers::None, "a finger neither");
    q.standFor(Stands);
    check(q.lifted(VsAnswers::Accept) == VsAnswers::None, "... one that still rests there");
    check(q.a() == VsAnswers::Accept && q.lifted(VsAnswers::Decline) == VsAnswers::None, "... nor after A was pressed");
    q.fingerDown();
    check(q.lifted(VsAnswers::Decline) == VsAnswers::Decline && q.lifted(VsAnswers::None) == VsAnswers::None, "the next finger does");

    q = asked(false, Stands);
    check(!q.takesButtons() && q.pointed() == VsAnswers::None, "in a talk the buttons are the game's");
    q.fingerDown();
    check(q.lifted(VsAnswers::Accept) == VsAnswers::Accept, "... a finger answers");
    q.now(true, true);
    check(q.lifted(VsAnswers::Accept) == VsAnswers::None && q.takesButtons(), "the talk ends: new again, with its buttons");
    q.point(VsAnswers::Decline);
    q.now(true, true);
    check(q.pointed() == VsAnswers::Decline, "it stays where it is from frame to frame");
    q.fingerDown();
    q.now(true, true, 2);
    check(q.pointed() == VsAnswers::Accept && q.lifted(VsAnswers::Accept) == VsAnswers::None, "another question in its place: new again, the finger that rests there answers nothing");
    q.now(false, true, 2);
    check(!q.takesButtons(), "gone: no buttons");
    q.now(true, true);
    check(q.pointed() == VsAnswers::Accept, "the next question: on ACCEPT");
    static_assert(Answer(0) == VsAnswers::Accept && Answer(1) == VsAnswers::Decline, "as VsPromptLook counts them");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    looks();
    answers();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved one
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        check(paint({"Rosa", true, 0}).picture.save(dir + "/vs.png"), "the picture is saved");
        check(paint({"Nate", false, 1}, WindowGlass({1920, 1080}), true).picture.save(dir + "/vs-rosa.png"), "Rosa's is saved");
        check(paint({"Rosa", true, 0}, PhoneGlasses(UiPage::Low).front()).picture.save(dir + "/vs-phone.png"), "the phone's is saved");
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
