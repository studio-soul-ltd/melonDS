/*
    Duotone: the level-up card in the new look (LevelUpLook.h; Duotone docs/UI_LOOK_CARDS.md), alone, without a
    battle behind it: where it stands, both its pages, the longest name and the highest numbers.

        cmake --build <build> --target duotone-leveluplook-tests && [DUO_ROM=<ROM>] <build>/duotone-leveluplook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "LevelUpLook.h"
#include "MenuPictures.h"
#include "PhoneGlasses.h"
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

LevelUpLook::View tepig(bool totals = false)
{
    LevelUpLook::View v;
    v.name = "Tepig";
    v.species = 498;
    v.from = 11;
    v.to = 12;
    v.totals = totals;
    const int before[6] = {36, 21, 16, 17, 16, 17}, after[6] = {39, 23, 17, 18, 17, 18};
    std::copy(before, before + 6, v.before);
    std::copy(after, after + 6, v.after);
    return v;
}

// the longest name and the highest numbers there can be
LevelUpLook::View most(bool totals)
{
    LevelUpLook::View v = tepig(totals);
    v.name = "WWWWWWWWWW";
    v.from = 99;
    v.to = 100;
    for (int i = 0; i < 6; i++) { v.before[i] = 100; v.after[i] = 999; }
    return v;
}

QImage paint(const LevelUpLook::View& v, const Glass& on = WindowGlass({1920, 1080}), bool rosa = false, QPointF shift = {})
{
    QImage out(on.pixels, QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(on.density);
    out.fill(0xFF4A8A4A);
    QPainter p(&out);
    UiPage page(p, on.room, art(), rosa);
    LevelUpLook::Paint(page, v, rosa, shift);
    return out;
}

void stands()
{
    const qreal unit = 0.8;
    const QPointF foot(40, 500);
    const QRectF room = LevelUpLook::Room(foot, 5000, unit);
    const auto onScreen = [](const QRectF& r) {
        const qreal u = r.width() / PixelCanvas::Wide;
        return QRectF(r.topLeft() + QPointF(LevelUpLook::Card.topLeft()) * u, QSizeF(LevelUpLook::Card.size()) * u);
    };
    const QRectF card = onScreen(room);
    check(qAbs(card.left() - foot.x()) < 0.01 && qAbs(card.bottom() - foot.y()) < 0.01, "it stands on the text box's edge");
    check(qAbs(card.width() - LevelUpLook::Card.width() * unit) < 0.01, "as large as the battle screen says");
    const QRectF narrow = onScreen(LevelUpLook::Room(foot, 300, unit));
    check(narrow.width() < 300.01 && qAbs(narrow.bottom() - foot.y()) < 0.01, "no wider than its place, still on the edge");
}

void looks()
{
    const QImage gains = paint(tepig());
    check(gains != paint(tepig(true)), "the two pages differ");
    check(gains != paint(tepig(), WindowGlass({1920, 1080}), true), "in the player's colour");
    check(gains != paint(tepig(), WindowGlass({1920, 1080}), false, QPointF(0, 30)), "on its way up it stands lower");
    LevelUpLook::View other = tepig();
    other.after[5]++;
    if (art().whole()) check(gains != paint(other), "every stat shows");
    for (const Glass& glass : {WindowGlass({1920, 1080}), PhoneGlasses(UiPage::Low).front()})
        for (const bool totals : {false, true})
        {
            MenuPictures::ClearThisThread();
            paint(most(totals), glass);
            const MenuPictures::Counts c = MenuPictures::ThisThread();
            check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
                  glass.name + ": what it keeps is within what a screen may");
        }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    stands();
    looks();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved ones
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        check(paint(tepig()).save(dir + "/levelup-gains.png") && paint(tepig(true)).save(dir + "/levelup-totals.png")
              && paint(tepig(), WindowGlass({1920, 1080}), true).save(dir + "/levelup-rosa.png")
              && paint(most(false)).save(dir + "/levelup-most-gains.png") && paint(most(true)).save(dir + "/levelup-most-totals.png")
              && paint(tepig(), PhoneGlasses(UiPage::Low).front()).save(dir + "/levelup-phone.png"), "the pictures are saved");
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
