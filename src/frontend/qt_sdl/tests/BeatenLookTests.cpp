/*
    Duotone: the beaten page in the new look (BeatenLook.h; Duotone docs/UI_LOOK_BUILD.md), alone, without a game.

        cmake --build <build> --target duotone-beatenlook-tests && [DUO_ROM=<ROM>] <build>/duotone-beatenlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "BeatenLook.h"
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

const Glass Computer = WindowGlass({1920, 1080});

// A picture of `size` in one colour, standing in for one of the game's
QImage block(QSize size, QRgb colour)
{
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(colour);
    return out;
}

// The page's words are MenuBeaten.cpp's
BeatenLook::View won(int party = 6)
{
    BeatenLook::View v;
    v.logo = block({600, 150}, 0xFFE0E0F0);
    v.champion = block({96, 96}, 0xFF8050A0);
    v.head = "You've beaten Duotone";
    v.title = "Champion of Unova!";
    v.line = "You beat Iris and the Elite Four. That's the end of the story so far.";
    v.next = "There's more to come, and your save carries over.";
    v.explore = "Unova is still open: keep training, catching and exploring.";
    v.button = "Keep exploring";
    v.time = "999:59";
    v.caught = "649";
    v.badges = "8";
    v.team = "WWWWWWW's team";
    for (int i = 0; i < party; i++) v.party.push_back({block({32, 32}, 0xFF4070C0 + 0x101010 * i), "Lv100"});
    return v;
}

struct Shown
{
    QImage picture;
    UiTargets targets;
};
Shown shown(const BeatenLook::View& v, const Glass& glass, bool rosa = false)
{
    Shown s;
    s.picture = QImage(glass.pixels, QImage::Format_ARGB32_Premultiplied);
    s.picture.setDevicePixelRatio(glass.density);
    s.picture.fill(0xFF4A8A4A);
    QPainter p(&s.picture);
    UiPage page(p, glass.room, art(), rosa, s.targets, true);
    BeatenLook::Paint(page, v, rosa);
    return s;
}

// `moved`: the same page a moment later
void kept(const BeatenLook::View& v, const BeatenLook::View& moved, int parts, const std::string& what)
{
    for (const Glass& glass : {Computer, PhoneGlasses(UiPage::Low).front()})
    {
        const std::string at = glass.name + ", " + what + ": ";
        MenuPictures::ClearThisThread();
        shown(v, glass);
        const MenuPictures::Counts once = MenuPictures::ThisThread();
        shown(v, glass);
        check(MenuPictures::ThisThread().made == once.made, at + "unchanged, nothing is painted again");
        check(once.kept > 0 && once.kept <= PixelCanvas::MostPieces && qreal(once.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              at + "what it keeps is within what a screen may");
        shown(moved, glass);
        const long long more = MenuPictures::ThisThread().made - once.made;
        check(more >= 1 && more <= parts, at + "a moment later only what moved is painted, " + std::to_string(more));
    }
}

void stands()
{
    BeatenLook::View bare = won(0);   // nothing of the game's to be had
    bare.logo = bare.champion = QImage();
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (const auto& [name, v] : std::vector<std::pair<std::string, BeatenLook::View>>{{"a full party", won()}, {"one Pokemon", won(1)}, {"nothing to show", bare}})
        {
            const std::string at = glass.name + ", " + name + ": ";
            const UiTargets t = shown(v, glass).targets;
            const QRectF card = t.rect(BeatenLook::Card), button = t.rect(BeatenLook::Button);
            check(!card.isEmpty() && glass.window().contains(card), at + "the card is in the window");
            check(!button.isEmpty() && card.contains(button), at + "Keep exploring is on it");
        }
}

void tells()
{
    const QImage full = shown(won(), Computer).picture;
    check(shown(won(5), Computer).picture != full, "it shows the sixth of the party");
    check(shown(won(), Computer, true).picture != full, "Rosa has her colour");
    BeatenLook::View other = won();
    other.badges = "7";
    check(shown(other, Computer).picture != full, "it shows the Badges");
}

void keeps()
{
    const BeatenLook::View now = won();
    BeatenLook::View later = now;
    later.tick = 1;
    kept(now, later, 1, "the confetti's next step");
}

// Every state; texts that don't fit are among the mistakes the end asks for
void pictures(const QString& dir)
{
    BeatenLook::View bare = won(1);
    bare.logo = bare.champion = QImage();
    std::vector<std::pair<QString, QImage>> all;
    for (const auto& [name, glass] : {std::pair<QString, Glass>{"", Computer}, {"phone-", PhoneGlasses(UiPage::Low).front()}})
    {
        all.push_back({name + "full", shown(won(), glass).picture});
        all.push_back({name + "bare", shown(bare, glass).picture});
    }
    all.push_back({"rosa", shown(won(), Computer, true).picture});
    if (!dir.isEmpty()) for (const auto& [name, img] : all) check(img.save(dir + "/beaten-" + name + ".png"), "saved: " + name.toStdString());
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    stands();
    tells();
    keeps();
    pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part drawn is asked for as it can be, every text fits");
    if (art().whole()) for (const QJsonValue& m : mistakes) fprintf(stderr, "  %s\n", qPrintable(m.toString()));
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
