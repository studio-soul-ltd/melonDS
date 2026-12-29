/*
    Duotone: the caught page in the new look (CaughtLook.h; Duotone docs/UI_LOOK_CARDS.md), alone, without a game.

        cmake --build <build> --target duotone-caughtlook-tests && [DUO_ROM=<ROM>] <build>/duotone-caughtlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "CaughtLook.h"
#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "TouchControls.h"
#include "UiRarityTests.h"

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

// The words are CaughtScreenLook.cpp's.
CaughtLook::View patrat()
{
    CaughtLook::View v;
    v.head = "Pokédex registration completed.";
    v.lit = true;
    v.figure = block({60, 70}, 0xFFA07040);
    v.at = {-30, -70};
    v.room = QRect(-36, -76, 72, 80);
    v.number = "010";
    v.name = "Patrat";
    v.kind = "Scout Pokémon";
    v.gender = 0;
    v.level = "Lv. 5";
    v.types = {block({32, 14}, 0xFFA8A878)};
    v.tall = "1'08\"";
    v.heavy = "25.6 lbs.";
    v.rarity = 1;
    v.rarityWord = "Uncommon";
    v.affix = "Swift";
    v.anyAffix = true;
    v.foot = block({12, 12}, 0xFF000000);
    v.words = "It hides nuts under the grass and never forgets where. It waves its tail to tell the others what it has seen.";
    v.nickname = "Give a nickname";
    v.details = "Details";
    v.done = "Done";
    return v;
}

CaughtLook::View longest()
{
    CaughtLook::View v = patrat();
    v.head = "Gotcha! Fletchinder was caught!";
    v.lit = false;
    v.name = "Fletchinder";
    v.kind = "Pumpkin Spirit Pokémon";
    v.level = "Lv. 100";
    v.types = {block({32, 14}, 0xFFA8A878), block({32, 14}, 0xFFF08030)};
    v.tall = "47'07\"";
    v.heavy = "2094.4 lbs.";
    v.rarity = 4;
    v.rarityWord = "Legendary";
    v.affix = "Spurred by Terrakion";
    v.foot = QImage();
    v.words = "It lives where the river meets the sea and gathers warm stones for its nest. When the wind turns, it moves them all to a hill.";   // (the longest entry has 122 letters)
    v.goes = "Goes to the PC: your party and the Pocket Dimension are full.";
    v.picked = 2;
    return v;
}

CaughtLook::View waiting()
{
    CaughtLook::View v = patrat();
    v.words = "Patrat joined your party!";
    v.waits = true;
    return v;
}

CaughtLook::View plain()   // a game without affixes, a Pokemon without a sprite, a sex or a footprint
{
    CaughtLook::View v = patrat();
    v.figure = v.foot = QImage();
    v.gender = 2;
    v.rarity = -1;
    v.rarityWord.clear();
    v.affix.clear();
    v.anyAffix = false;
    return v;
}

const std::vector<std::pair<std::string, CaughtLook::View>>& states()
{
    static const std::vector<std::pair<std::string, CaughtLook::View>> all = {{"new", patrat()}, {"longest", longest()}, {"waiting", waiting()}, {"plain", plain()}};
    return all;
}

struct Shown
{
    QImage picture;
    UiTargets targets;
};
Shown shown(const CaughtLook::View& v, const Glass& glass, bool rosa = false)
{
    Shown s;
    s.picture = QImage(glass.pixels, QImage::Format_ARGB32_Premultiplied);
    s.picture.setDevicePixelRatio(glass.density);
    s.picture.fill(0xFF4A8A4A);
    QPainter p(&s.picture);
    UiPage page(p, glass.room, art(), rosa, s.targets, true);
    CaughtLook::Paint(page, glass.window(), v, rosa);
    return s;
}

// `moved`: the same page a moment later
void kept(const CaughtLook::View& v, const CaughtLook::View& moved, int parts, const std::string& what)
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
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (const auto& [name, v] : states())
        {
            const std::string at = glass.name + ", " + name + ": ";
            const UiTargets t = shown(v, glass).targets;
            const QRectF card = t.rect(CaughtLook::Card), words = t.rect(CaughtLook::Words);
            check(!card.isEmpty() && glass.window().contains(card), at + "the card is in the window");
            check(!words.isEmpty() && glass.window().contains(words) && !words.intersects(card), at + "the words are under it");
            for (const char* button : CaughtLook::Buttons)
            {
                const QRectF r = t.rect(button);
                check(v.waits == r.isEmpty(), at + button + (v.waits ? " can't be tapped" : " can be tapped"));
                check(r.isEmpty() || (glass.window().contains(r) && !r.intersects(words)), at + button + " is in the window, under the words");
            }
        }
}

void tells()
{
    for (const Glass& glass : {Computer, PhoneGlasses(UiPage::Low).front()})
    {
        const QImage full = shown(patrat(), glass).picture;
        const auto differs = [&](const char* what, auto change) {
            CaughtLook::View v = patrat();
            change(v);
            check(shown(v, glass).picture != full, glass.name + ": it shows " + what);
        };
        differs("a known Pokemon's grey band", [](CaughtLook::View& v) { v.lit = false; });
        differs("the black shape", [](CaughtLook::View& v) { v.light = 0; });
        differs("the rarity", [](CaughtLook::View& v) { v.rarity = 2; });
        differs("the affix", [](CaughtLook::View& v) { v.affix = "3 affixes"; });
        differs("the footprint", [](CaughtLook::View& v) { v.foot = QImage(); });
        differs("where it goes", [](CaughtLook::View& v) { v.goes = "It goes to the PC."; });
        differs("the picked button", [](CaughtLook::View& v) { v.picked = 1; });
        check(shown(patrat(), glass, true).picture != full, glass.name + ": Rosa has her colour");
        rarityInInk(check, glass.name + ", the card", UiInks::RarityOn::Paper, [&](int rarity) {
            CaughtLook::View v = patrat();
            v.rarity = rarity;
            return shown(v, glass).picture;
        });
    }
}

void keeps()
{
    const CaughtLook::View now = patrat();
    CaughtLook::View later = now;
    later.figure = block({60, 70}, 0xFFA07848);
    kept(now, later, 1, "the Pokemon's next frame");
    later = now;
    later.picked = 1;
    kept(now, later, 3, "another button");   // (the two and the corner round it)
}

// Every state; texts that don't fit are among the mistakes the end asks for
void pictures(const QString& dir)
{
    std::vector<std::pair<QString, QImage>> all;
    for (const auto& [name, glass] : {std::pair<QString, Glass>{"", Computer}, {"phone-", PhoneGlasses(UiPage::Low).front()}})
        for (const auto& [state, v] : states()) all.push_back({name + QString::fromStdString(state), shown(v, glass).picture});
    all.push_back({"rosa", shown(patrat(), Computer, true).picture});
    if (!dir.isEmpty()) for (const auto& [name, img] : all) check(img.save(dir + "/caught-" + name + ".png"), "saved: " + name.toStdString());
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
