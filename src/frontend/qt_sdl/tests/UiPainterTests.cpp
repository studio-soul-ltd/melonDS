/*
    Duotone: the new look's painter, pages and what is tapped on them (UiPainter.h, UiPage.h, UiText.h;
    Duotone docs/UI_LOOK_BUILD.md):
      - every shape stays inside its rectangle, on whole pixels of the game's, drawn at 2 and at 4;
      - with DUO_MOCKUPS = the mock-ups' art folder: the shapes are the approved pictures', pixel for pixel;
      - a ground's lines repeat from its corner; the scroll handle and the bars at their ends;
      - a piece keeps to its side on a wide window; the player and the parts are in its key;
      - a finger finds the target it is in, else the nearest near enough; crowded ones are named;
      - with DUO_ROM = a ROM: the letters' distances, lines broken to a width, inks of a line, what doesn't fit;
      - no file that draws a screen has a colour of its own outside its block of colours.

        cmake --build <build> --target duotone-uipainter-tests && [DUO_ROM=<ROM>] <build>/duotone-uipainter-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QThread>

#include "MenuPictures.h"
#include "MenuScroll.h"
#include "PageScroll.h"
#include "PanelStyle.h"
#include "TextAudit.h"
#include "MovingParts.h"
#include "UiPage.h"
#include "UiScroll.h"
#include "UiShape.h"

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

const RomArt& noRom()
{
    static const RomArt art("/no/such.nds");
    return art;
}

QImage drawn(QSize size, const std::function<void(UiPainter&)>& draw, const RomArt& art = noRom(), bool rosa = false)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    QPainter p(&img);
    UiPainter ui(p, art, rosa);
    draw(ui);
    return img;
}

// ---- shapes --------------------------------------------------------------------------------------

void shapes()
{
    const QRect r(20, 20, 200, 120);
    struct Case { const char* what; std::function<void(UiPainter&)> draw; int below; };
    const Case cases[] = {
        {"window", [&](UiPainter& ui) { ui.window(r, UiGround::Charcoal()); }, 0},
        {"panel", [&](UiPainter& ui) { ui.panel(r, UiGround::Blueprint()); }, 0},
        {"sheet", [&](UiPainter& ui) { ui.sheet(r); }, 0},
        {"band", [&](UiPainter& ui) { ui.band(r); }, 0},
        {"table", [&](UiPainter& ui) { ui.table(r, 80, {12, 12}); }, 0},
        {"card", [&](UiPainter& ui) { ui.card(r, 40, UiState::Plain); }, 0},
        {"tabbed card", [&](UiPainter& ui) { ui.tabCard(r, 120, 40, UiState::Plain); }, 0},
        {"slanted message", [&](UiPainter& ui) { ui.message(r, QString(), UiPainter::BoxKind::Slanted); }, 2},
        {"scroll bar, long handle", [&](UiPainter& ui) { ui.scrollBar(r, 3, 5, 20, UiColours::ScrollBlue); }, 0},
        {"title bar", [&](UiPainter& ui) { ui.titleBar(r); }, 0},
        {"prompt bar", [&](UiPainter& ui) { ui.promptBar(r); }, 0},
        {"well", [&](UiPainter& ui) { ui.well(r); }, 0},
        {"row", [&](UiPainter& ui) { ui.row(r, UiState::Plain, 100); }, 0},
        {"thin row", [&](UiPainter& ui) { ui.row(r, UiState::LockedPicked, 100, UiPainter::RowKind::Thin); }, 0},
        {"item row", [&](UiPainter& ui) { ui.itemRow(r, UiState::Picked); }, 0},
        {"message", [&](UiPainter& ui) { ui.message(r); }, 2},   // (its shadow)
        {"octagon", [&](UiPainter& ui) { ui.octagon(r, 9, UiState::Picked); }, 0},
        {"plate", [&](UiPainter& ui) { ui.plate(r, QString(), false); }, 0},
        {"item's box", [&](UiPainter& ui) { ui.itemBox(r, QString()); }, 0},
        {"speech box", [&](UiPainter& ui) { ui.speech(r); }, 0},
        {"dotted window", [&](UiPainter& ui) { ui.window(r, UiGround::Dots(false), UiColours::DotsRim(false)); }, 0},
        {"scroll bar", [&](UiPainter& ui) { ui.scrollBar(QRect(100, 20, 32, 120), 3, 5, 20); }, 0},
        {"bar", [&](UiPainter& ui) { ui.bar(r, 5, 9, UiColours::Healthy); }, 0},
    };
    for (const Case& c : cases)
        for (int dot : {2, 4})
        {
            const QImage img = drawn(QSize(240, 180), [&](UiPainter& ui) { UiPainter sized = ui.at(dot); c.draw(sized); });
            const QRect may = r.adjusted(0, 0, 0, c.below * dot);
            bool inside = true, whole = true, any = false;
            for (int y = 0; y < img.height(); y++)
                for (int x = 0; x < img.width(); x++)
                {
                    const QRgb q = img.pixel(x, y);
                    any = any || q;
                    if (q && !may.contains(x, y)) inside = false;
                    if (q != img.pixel(x / dot * dot, y / dot * dot)) whole = false;
                }
            const std::string what = std::string(c.what) + " at " + std::to_string(dot);
            check(any && inside, what + ": inside its rectangle");
            check(whole, what + ": on whole pixels of the game's");
        }

    const QImage window = drawn(QSize(240, 180), cases[0].draw);
    check(!window.pixel(20 + 7, 20) && window.pixel(20 + 8, 20) == UiColours::Black, "a window's corner is cut by 4 DS pixels");
    check(window.pixel(120, 22) == UiColours::RingBlue && window.pixel(22, 80) == UiColours::RingBlue, "the ring is blue along the top and the left");
    check(window.pixel(120, 137) == UiColours::RingPink && window.pixel(217, 80) == UiColours::RingPink, "and pink along the bottom and the right");
    check(window.pixel(120, 24) == UiColours::Rim, "the rim inside it");
    const QImage panel = drawn(QSize(240, 180), cases[1].draw);
    check(panel.pixel(120, 22) == UiColours::Rim, "a panel has no ring");

    // the picked colours are the player's
    auto octagon = [](UiPainter& ui) { ui.octagon(QRect(0, 0, 86, 86), 9, UiState::Picked); };
    check(drawn(QSize(86, 86), octagon).pixel(43, 43) == 0xFF1C4F9C && drawn(QSize(86, 86), octagon, noRom(), true).pixel(43, 43) == 0xFF9C2440, "Nate's blue, Rosa's pink");
    check(!drawn(QSize(86, 86), octagon).pixel(17, 0) && drawn(QSize(86, 86), octagon).pixel(18, 0), "a close button's corner is cut by 9 DS pixels");

    // tiny ones don't fall over
    for (int side = 0; side < 12; side += 2)
        drawn(QSize(40, 40), [&](UiPainter& ui) {
            const QRect s(4, 4, side, side);
            ui.window(s, UiGround::Paper()); ui.sheet(s); ui.table(s, 4, {9, 9}); ui.band(s); ui.octagon(s, 9, UiState::Plain); ui.bar(s, 1, 2, UiColours::Hurt); ui.message(s);
            ui.card(s, 4, UiState::Plain); ui.row(s, UiState::Plain, 4); ui.row(s, UiState::Plain, 4, UiPainter::RowKind::Thin); ui.itemRow(s, UiState::Plain); ui.well(s);
            ui.titleBar(s); ui.promptBar(s); ui.tabCard(s, 4, 2, UiState::Plain); ui.plate(s, QString(), true); ui.itemBox(s, QString(), true); ui.speech(s, {UiPainter::Tail::ToLeft, 0}); ui.window(s, UiGround::Dots(true)); ui.message(s, QString(), UiPainter::BoxKind::Slanted); ui.scrollBar(s, 1, 2, 9, UiColours::ScrollBlue);
        });
    check(true, "tiny shapes");
    check(QColor::fromRgba(UiColours::RingBlue) == PanelStyle::Duo::Blue && QColor::fromRgba(UiColours::RingPink) == PanelStyle::Duo::Pink, "the ring is the Duotone look's own blue and pink");
}

int mistakes() { return int(noRom().report()["mistakes"].toArray().size()); }

void oddSizes()
{
    const int before = mistakes();
    drawn(QSize(80, 80), [](UiPainter& ui) { ui.window(QRect(0, 0, 41, 40), UiGround::Paper()); });
    drawn(QSize(80, 80), [](UiPainter& ui) { ui.at(4).card(QRect(0, 0, 64, 42), 8, UiState::Plain); });
#ifdef IRON_RELEASE
    check(mistakes() == before, "a player's build says nothing");
#else
    check(mistakes() == before + 2, "a size that isn't whole pixels is said, once each");
#endif
}

// Every state has its look, and a locked one can still be the picked one
void states()
{
    constexpr UiState all[] = {UiState::Plain, UiState::Picked, UiState::Locked, UiState::LockedPicked, UiState::Warn, UiState::WarnPicked};
    const QRect r(0, 0, 120, 60);
    struct Control { const char* what; std::function<void(UiPainter&, UiState)> draw; int kinds; };
    const Control controls[] = {
        {"octagon", [&](UiPainter& ui, UiState s) { ui.octagon(r, 9, s); }, 6},
        {"row", [&](UiPainter& ui, UiState s) { ui.row(r, s, 60); }, 4},   // (nothing to warn of among the options, the items and the cards)
        {"item row", [&](UiPainter& ui, UiState s) { ui.itemRow(r, s); }, 3},
        {"card", [&](UiPainter& ui, UiState s) { ui.card(r, 20, s); }, 4},
    };
    for (const Control& c : controls)
    {
        std::vector<QImage> seen;
        for (UiState s : all)
            if (const QImage img = drawn(r.size(), [&](UiPainter& ui) { c.draw(ui, s); }); std::find(seen.begin(), seen.end(), img) == seen.end()) seen.push_back(img);
        check(int(seen.size()) == c.kinds, std::string(c.what) + ": its states look different: " + std::to_string(seen.size()));
    }
    check(UiInks::On(UiState::LockedPicked).letter == UiInks::Dim.letter && UiInks::On(UiState::Picked).letter == UiInks::White.letter, "a state gives its ink");
}

// The approved pictures (DUO_MOCKUPS/../groupA/...): each shape, drawn over nothing, is what they show in `where`
void approved(const QString& art, const RomArt& rom)
{
    // where: in r. empty: how many pixels of it the shape leaves (cut corners; the ground shows): a corner cut too far has more
    struct Case { const char *what, *picture; QRect r; std::function<void(UiPainter&, const QRect&)> draw; std::vector<QRect> where; int empty = 0; };
    auto corners = [](const QRect& r, int n) {
        return std::vector<QRect>{{0, 0, n, n}, {r.width() - n, 0, n, n}, {0, r.height() - n, n, n}, {r.width() - n, r.height() - n, n, n}};
    };
    const QRect window(34, 34, 1852, 1012), message(78, 918, 808, 86), card(78, 154, 556, 232), other(656, 154, 556, 232), empty(656, 664, 556, 232), hers(656, 410, 556, 232), head(1242, 154, 608, 192),
        table(634, 154, 592, 616), low(634, 818, 592, 196), sheet(1292, 280, 530, 168), row(48, 236, 1824, 88), picked(48, 140, 1824, 88), locked(48, 620, 1824, 88),
        well(48, 812, 1824, 124), thin(44, 205, 908, 62), item(704, 238, 552, 80), itemOn(1274, 422, 552, 80), close(1668, 918, 86, 86), scroll(1836, 238, 12, 356),
        asks(78, 918, 652, 86), rules(754, 154, 1096, 746), him(78, 154, 872, 746), she(978, 154, 872, 746), long_(1800, 282, 20, 550), yes(1610, 818, 240, 96), no(1610, 914, 240, 96),
        pill(1242, 364, 194, 76), box(702, 650, 1148, 250), plate(78, 910, 608, 96), toggle(702, 154, 210, 60), tabOn(464, 48, 196, 80), tabOff(664, 48, 252, 80);
    const std::vector<QRect> dotsAt = {{0, 0, 1852, 36}, {0, 0, 12, 200}, {8, 760, 20, 252}, {0, 980, 1852, 32}},
                             boxAt = {{0, 0, 360, 132}, {790, 0, 358, 132}, {0, 130, 34, 120}, {520, 62, 26, 64}, {600, 62, 28, 64}, {200, 206, 700, 44}};
    // (the pictures' tabs have lost their first column, their pills the last: a slip of the mock-ups)
    auto options = [](UiState s) { return [s](UiPainter& ui, const QRect& r) { ui.at(4).row(r, s, 932); }; };
    const std::vector<QRect> rowParts = {{0, 0, 20, 88}, {900, 0, 60, 88}, {1200, 0, 100, 16}, {1780, 0, 44, 88}}, itemParts = {{0, 0, 14, 80}, {60, 0, 24, 80}, {120, 0, 100, 16}, {536, 0, 16, 80}};
    const Case cases[] = {
        {"window", "groupA/party-list", window, [](UiPainter& ui, const QRect& r) { ui.window(r, UiGround::Blueprint(), UiColours::CardOf(UiState::Plain, false).edge); }, corners(window, 40), 160},
        {"message", "groupA/party-list", message, [](UiPainter& ui, const QRect& r) { ui.message(r); }, {{0, 0, 14, 90}, {790, 0, 18, 90}}, 8},
        {"message's words", "groupA/party-list", message, [](UiPainter& ui, const QRect& r) { ui.message(r, "C"); }, {{0, 0, 28, 90}}, 8},
        {"card, picked", "groupA/party-list", card, [](UiPainter& ui, const QRect& r) { ui.card(r, 104, UiState::Picked); }, corners(card, 24), 388},
        {"card, plain", "groupA/party-list", other, [](UiPainter& ui, const QRect& r) { ui.card(r, 104, UiState::Plain); }, {{0, 0, 30, 126}, {526, 0, 30, 10}, {530, 100, 26, 132}, {0, 200, 556, 32}}, 596},
        {"card, empty", "groupA/party-list", empty, [](UiPainter& ui, const QRect& r) { ui.card(r, 104, UiState::Locked); }, {{0, 0, 556, 232}}, 396},
        {"card, Rosa's", "groupA/party-rosa", hers, [](UiPainter& ui, const QRect& r) { ui.card(r, 104, UiState::Picked); }, corners(card, 24), 388},
        {"card, high", "groupA/party-list", head, [](UiPainter& ui, const QRect& r) { ui.card(r, 60, UiState::Plain); }, {{0, 0, 30, 192}, {500, 60, 108, 132}}, 396},
        {"table", "groupA/summary-info", table, [](UiPainter& ui, const QRect& r) { ui.table(r, 200, {16, 0}); }, {{0, 0, 10, 60}, {100, 0, 120, 24}, {460, 0, 132, 60}, {180, 602, 240, 14}}, 864},
        {"table, cut below", "groupA/summary-info", low, [](UiPainter& ui, const QRect& r) { ui.table(r, 200, {0, 8}); }, {{0, 172, 100, 24}, {500, 0, 92, 60}}, 224},
        {"sheet", "groupA/card-medals", sheet, [](UiPainter& ui, const QRect& r) { ui.sheet(r); }, {{0, 0, 530, 30}, {300, 0, 230, 168}}},
        {"band", "groupA/summary-info", QRect(300, 542, 296, 40), [](UiPainter& ui, const QRect& r) { ui.band(r); }, {{0, 0, 150, 40}}, 328},   // (its right end has every line twice: a slip)
        {"title bar", "groupA/options-game", QRect(40, 40, 1840, 96), [](UiPainter& ui, const QRect& r) { ui.at(4).titleBar(r); }, {{4, 0, 40, 96}, {300, 0, 100, 96}}},
        {"prompt bar", "groupA/options-game", QRect(40, 944, 1840, 96), [](UiPainter& ui, const QRect& r) { ui.at(4).promptBar(r); }, {{900, 0, 600, 96}}},
        {"row", "groupA/options-game", row, options(UiState::Plain), rowParts, 192},
        {"row, picked", "groupA/options-game", picked, options(UiState::Picked), rowParts, 192},
        {"row, locked", "groupA/options-game", locked, options(UiState::Locked), rowParts, 192},
        {"mark, lit", "groupA/options-game", QRect(1012, 264, 20, 28), [](UiPainter& ui, const QRect& r) { ui.at(4).bullet(r.topLeft(), UiState::Plain, true); }, {{0, 0, 20, 28}}, 64},
        {"mark, not lit", "groupA/options-game", QRect(1420, 264, 20, 28), [](UiPainter& ui, const QRect& r) { ui.at(4).bullet(r.topLeft(), UiState::Plain, false); }, {{0, 0, 20, 28}}, 64},
        {"mark, lit, picked", "groupA/options-game", QRect(1276, 168, 20, 28), [](UiPainter& ui, const QRect& r) { ui.at(4).bullet(r.topLeft(), UiState::Picked, true); }, {{0, 0, 20, 28}}, 64},
        {"mark, not lit, picked", "groupA/options-game", QRect(1012, 168, 20, 28), [](UiPainter& ui, const QRect& r) { ui.at(4).bullet(r.topLeft(), UiState::Picked, false); }, {{0, 0, 20, 28}}, 64},
        {"mark, lit, locked", "groupA/options-game", QRect(1012, 648, 20, 28), [](UiPainter& ui, const QRect& r) { ui.at(4).bullet(r.topLeft(), UiState::Locked, true); }, {{0, 0, 20, 28}}, 64},
        {"mark, not lit, locked", "groupA/options-game", QRect(1420, 648, 20, 28), [](UiPainter& ui, const QRect& r) { ui.at(4).bullet(r.topLeft(), UiState::Locked, false); }, {{0, 0, 20, 28}}, 64},
        {"arrow beside a value, right", "groupA/options-game", QRect(1008, 548, 32, 32), [](UiPainter& ui, const QRect& r) { ui.at(4).valueArrow(r.topLeft(), true); }, {{0, 0, 32, 32}}, 320},
        {"arrow beside a value, left", "groupA/options-video", QRect(1008, 260, 32, 32), [](UiPainter& ui, const QRect& r) { ui.at(4).valueArrow(r.topLeft(), false); }, {{0, 0, 32, 32}}, 320},
        {"crosses", "groupA/options-sound", QRect(40, 520, 1840, 288), [](UiPainter& ui, const QRect& r) { ui.at(4).crosses(r); }, {{0, 0, 400, 288}, {1700, 0, 140, 288}}},
        {"well", "groupA/options-game", well, [](UiPainter& ui, const QRect& r) { ui.at(4).well(r); }, {{0, 0, 24, 124}, {1780, 0, 44, 124}}, 192},
        {"thin row", "groupA/keys-keyboard", thin, [](UiPainter& ui, const QRect& r) { ui.row(r, UiState::Plain, 526, UiPainter::RowKind::Thin); }, {{0, 0, 20, 62}, {400, 0, 126, 62}, {898, 0, 10, 62}}, 96},
        {"item row", "groupA/bag-list", item, [](UiPainter& ui, const QRect& r) { ui.itemRow(r, UiState::Plain); }, itemParts, 304},
        {"item row, picked", "groupA/bag-list", itemOn, [](UiPainter& ui, const QRect& r) { ui.itemRow(r, UiState::Picked); }, itemParts, 304},
        {"octagon", "groupA/party-list", close, [](UiPainter& ui, const QRect& r) { ui.octagon(r, 9, UiState::Plain, "sign.close"); }, {{0, 0, 86, 86}}, 720},
        // (letters stand closer than in the pictures: compared beside the words)
        {"dotted page", "groupA/bag-list", window, [](UiPainter& ui, const QRect& r) { ui.window(r, UiGround::Dots(false), UiColours::DotsRim(false)); }, dotsAt, 80},
        {"dotted page, Rosa's", "groupA/bag-rosa-list", window, [](UiPainter& ui, const QRect& r) { ui.window(r, UiGround::Dots(true), UiColours::DotsRim(true)); }, dotsAt, 80},
        {"item's box", "groupA/bag-list", box, [](UiPainter& ui, const QRect& r) { ui.itemBox(r, "A"); }, boxAt},
        {"item's box, Rosa's", "groupA/bag-rosa-list", box, [](UiPainter& ui, const QRect& r) { ui.itemBox(r, "A"); }, boxAt},
        {"item's box, a move's", "groupA/bag-tms-list", box, [](UiPainter& ui, const QRect& r) { ui.itemBox(r, "A", true); }, {{0, 200, 34, 48}, {470, 200, 80, 48}, {1118, 200, 30, 48}}},
        {"plate", "groupA/bag-list", plate, [](UiPainter& ui, const QRect& r) { ui.at(4).plate(r, "ITEMS", true); }, {{0, 0, 180, 96}, {440, 0, 150, 96}}, 992},
        {"plate's word", "groupA/bag-list", plate, [](UiPainter& ui, const QRect& r) { ui.at(4).plate(r, "ITEMS", true); }, {{220, 12, 168, 72}}},
        {"scroll bar", "groupA/bag-list", scroll, [](UiPainter& ui, const QRect& r) { ui.scrollBar(r, 0, 8, 20); }, {{0, 40, 12, 316}, {0, 2, 12, 28}}},
        {"pill", "groupA/party-list", pill, [](UiPainter& ui, const QRect& r) { ui.pill(r, "SUMMARY", UiState::Plain, UiPainter::Left); }, {{0, 0, 38, 76}}, 248},
        {"toggle", "groupA/bag-list", toggle, [](UiPainter& ui, const QRect& r) { ui.toggle(r, "", false, false); }, {{0, 0, 18, 60}, {60, 0, 100, 14}}, 248},
        // (Kyurem's picture is black where the window is compared)
        {"window, seen through", "groupC/setup-duotone", window, [](UiPainter& ui, const QRect& r) { ui.fill(r, UiColours::Black); ui.window(r, UiGround::Blueprint().seeThrough(0.6), UiColours::RimViolet); }, {{8, 8, 500, 10}, {2, 8, 30, 300}}},
        {"message, slanted", "groupC/setup-duotone", asks, [](UiPainter& ui, const QRect& r) { ui.message(r, QString(), UiPainter::BoxKind::Slanted); }, {{0, 0, 652, 28}, {0, 0, 28, 90}, {0, 60, 652, 30}}, 592},
        // (what is cut off, and beside the tail, is the map)
        {"speech box", "groupA/shop-clerk", QRect(12, 776, 1896, 292), [](UiPainter& ui, const QRect& r) { ui.at(4).speech(r); }, {{0, 0, 60, 40}, {1836, 252, 60, 40}}, 1152},
        {"speech box's tail", "groupA/shop-clerk", QRect(1280, 692, 104, 96), [](UiPainter& ui, const QRect&) { ui.at(4).speech(QRect(12, 776, 1896, 292), {UiPainter::Tail::ToLeft, 1268}); }, {{0, 0, 104, 96}}, 5984},
        {"tabbed card", "groupC/setup-duotone", rules, [](UiPainter& ui, const QRect& r) { ui.tabCard(r, 296, 656, UiState::Plain); }, {{0, 0, 1096, 36}, {0, 0, 16, 746}, {1080, 0, 16, 746}, {0, 722, 1096, 24}}, 20060},
        {"tabbed card, Nate's, picked", "groupC/picker-nate", him, [](UiPainter& ui, const QRect& r) { ui.tabCard(r, 472, 184, UiState::Picked, UiPainter::Stripes::Nate); }, {{0, 0, 872, 14}, {400, 0, 472, 36}, {840, 0, 32, 746}, {600, 722, 272, 24}}, 16088},
        {"tabbed card, Rosa's", "groupC/picker-nate", she, [](UiPainter& ui, const QRect& r) { ui.tabCard(r, 472, 184, UiState::Plain, UiPainter::Stripes::Rosa); }, {{0, 0, 872, 14}, {400, 0, 472, 36}, {840, 0, 32, 746}}, 15892},
        {"tabbed card, Rosa's, picked", "groupC/picker-rosa", she, [](UiPainter& ui, const QRect& r) { ui.tabCard(r, 472, 184, UiState::Picked, UiPainter::Stripes::Rosa); }, {{0, 0, 872, 14}, {400, 0, 472, 36}, {840, 0, 32, 746}}, 15892},
        // (each word's letters stand closer than in the pictures: the shapes alone. The dot is too small to compare so: below, in rarities())
        {"rarity's triangle", "groupA/party-list", QRect(1049, 179, 200, 24), [](UiPainter& ui, const QRect& r) { ui.rarity(r, 1, "Trained"); }, {{0, 0, 24, 24}}, 268},
        {"rarity's square", "groupA/party-list", QRect(486, 179, 200, 24), [](UiPainter& ui, const QRect& r) { ui.rarity(r, 2, "Gifted"); }, {{0, 0, 24, 24}}, 184},
        {"rarity's pentagon", "groupA/party-list", QRect(1034, 435, 200, 24), [](UiPainter& ui, const QRect& r) { ui.rarity(r, 3, "Champion"); }, {{0, 0, 24, 24}}, 204},
        {"rarity's hexagon", "groupA/party-list", QRect(435, 689, 200, 24), [](UiPainter& ui, const QRect& r) { ui.rarity(r, 4, "Legendary"); }, {{0, 0, 24, 24}}, 120},
        {"card of a save", "groupC/saves-nate", QRect(78, 154, 652, 116), [](UiPainter& ui, const QRect& r) { ui.card(r, 42, UiState::Plain); }, {{0, 0, 22, 116}, {620, 0, 32, 116}}, 396},
        {"scroll bar, long handle", "groupC/setup-more", long_, [](UiPainter& ui, const QRect& r) { ui.scrollBar(r, 0, 5, 8, UiColours::ScrollBlue); }, {{0, 0, 20, 550}}},
        {"scroll bar, long handle, down", "groupC/setup-more-down", long_, [](UiPainter& ui, const QRect& r) { ui.scrollBar(r, 3, 5, 8, UiColours::ScrollBlue); }, {{0, 0, 20, 550}}},
        {"scroll bar, bare", "groupC/credits2-licences", QRect(1852, 156, 16, 768), [](UiPainter& ui, const QRect& r) { ui.at(4).scrollBar(r, 0, 14, 192, UiColours::ScrollTeal); }, {{0, 0, 16, 768}}, 5696},
        {"arrow under a list", "groupC/setup-more", QRect(1794, 836, 32, 32), [](UiPainter& ui, const QRect& r) { ui.at(4).moreArrow(r.topLeft(), true); }, {{0, 0, 32, 32}}, 320},
        {"arrow over a list", "groupC/setup-more-down", QRect(1794, 246, 32, 32), [](UiPainter& ui, const QRect& r) { ui.at(4).moreArrow(r.topLeft(), false); }, {{0, 0, 32, 32}}, 320},
        {"arrow over a list, its start", "groupC/setup-more", rules, [](UiPainter& ui, const QRect& r) { ui.tabCard(r, 296, 656, UiState::Plain); ui.at(4).moreArrow(QPoint(1794, 246), false, false); }, {{1040, 92, 32, 32}}},
        {"arrow under a list, its end", "groupC/setup-more-down", rules, [](UiPainter& ui, const QRect& r) { ui.tabCard(r, 296, 656, UiState::Plain); ui.at(4).moreArrow(QPoint(1794, 836), true, false); }, {{1040, 682, 32, 32}}},
        {"arrow under the options", "groupA/options-video", QRect(1828, 768, 32, 32), [](UiPainter& ui, const QRect& r) { ui.at(4).moreArrow(r.topLeft(), true); }, {{0, 0, 32, 32}}, 320},
        // (not their words: the mock-up has them half a pixel of the game's too high. The game: 8 rows from the top. Nor
        // the right end: the mock-up's is a column of the game's short)
        {"pill at 4, picked", "groupA/bag-confirm", yes, [](UiPainter& ui, const QRect& r) { ui.at(4).pill(r, "Y", UiState::Picked, UiPainter::Left); }, {{0, 0, 30, 96}, {160, 0, 48, 96}}, 992},
        {"pill at 4", "groupA/bag-confirm", no, [](UiPainter& ui, const QRect& r) { ui.at(4).pill(r, "N", UiState::Plain, UiPainter::Left); }, {{0, 0, 30, 96}, {160, 0, 48, 96}}, 992},
        {"tab, on", "groupA/options-game", tabOn, [](UiPainter& ui, const QRect& r) { ui.at(4).tab(r, "", true); }, {{8, 0, 26, 80}, {40, 0, 60, 12}, {170, 0, 26, 80}}, 1376},
        {"tab, off", "groupA/options-game", tabOff, [](UiPainter& ui, const QRect& r) { ui.at(4).tab(r, "", false); }, {{8, 0, 26, 80}, {40, 0, 60, 12}, {224, 0, 28, 80}}, 1376},
    };
    for (const Case& c : cases)
    {
        const QImage picture = QImage(art + "/../" + c.picture + ".png").convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (!picture.isNull() && picture.size() == QSize(1920, 1080)) {}
        else { check(false, std::string(c.picture) + ": the approved picture is there"); continue; }
        const QImage ours = drawn(picture.size(), [&](UiPainter& ui) { c.draw(ui, c.r); }, rom, QString(c.picture).contains("-rosa"));
        int wrong = 0, compared = 0, empty = 0;
        QString first;
        for (const QRect& in : c.where)
            for (int y = 0; y < in.height(); y++)
                for (int x = 0; x < in.width(); x++)
                {
                    const QPoint at = c.r.topLeft() + in.topLeft() + QPoint(x, y);
                    const QRgb q = ours.pixel(at), want = picture.pixel(at);
                    if (!q) { empty++; continue; }
                    compared++;
                    // (one step of a colour: the pictures' cards were mixed in floats)
                    if (std::abs(qRed(q) - qRed(want)) <= 1 && std::abs(qGreen(q) - qGreen(want)) <= 1 && std::abs(qBlue(q) - qBlue(want)) <= 1) continue;
                    if (!wrong++) first = QString("first at %1,%2: %3, not %4").arg(at.x() - c.r.x()).arg(at.y() - c.r.y()).arg(q, 8, 16).arg(want, 8, 16);
                }
        check(empty == c.empty, QString("%1 leaves %2 pixels of what is compared, not %3").arg(c.what).arg(empty).arg(c.empty).toStdString());
        check(compared > 200 && wrong == 0, QString("%1 is the approved picture's: %2 of %3 differ, %4").arg(c.what).arg(wrong).arg(compared).arg(first).toStdString());
    }
}

void grounds()
{
    const QImage img = drawn(QSize(64, 40), [](UiPainter& ui) { ui.fill(QRect(6, 4, 50, 30), UiGround{0xFF101010, {{4, 1, 0xFF202020, false}, {5, 2, 0xFF303030, true}}}); });
    check(img.pixel(6, 4) == 0xFF101010 && img.pixel(8, 4) == 0xFF202020 && img.pixel(9, 5) == 0xFF202020 && img.pixel(16, 4) == 0xFF202020, "columns repeat from the ground's corner");
    check(img.pixel(8, 8) == 0xFF303030 && img.pixel(30, 18) == 0xFF303030, "rows too, and lie over them");
    check(!img.pixel(56, 8) && !img.pixel(30, 34) && img.pixel(55, 8), "and end with it");
    // seen through: what lies behind shows in its lines as in its colour, and the frame stays whole
    auto window = [](QRgb behind, double solid) {
        return drawn(QSize(200, 200), [&](UiPainter& ui) { ui.fill(QRect(0, 0, 200, 200), behind); ui.window(QRect(20, 20, 160, 160), UiGround::Blueprint().seeThrough(solid)); });
    };
    const QImage whole = window(0xFF000000, 1), half = window(0xFFC86432, 0.6);
    bool mixed = true;
    for (int y = 30; y < 170; y++)
        for (int x = 30; x < 170; x++)
            for (int shift : {0, 8, 16})
                mixed = mixed && std::abs(int(half.pixel(x, y) >> shift & 255) - (0.6 * (whole.pixel(x, y) >> shift & 255) + 0.4 * (0xFFC86432 >> shift & 255))) <= 2;
    check(mixed, "a ground at 60% leaves 40% of what is behind it, its lines too");
    check(half.pixel(100, 24) == UiColours::Rim && half.pixel(100, 22) == UiColours::RingBlue && half.pixel(100, 20) == UiColours::Black, "... the window's frame is solid over it");
    // the page's grid goes on under and in what lies on it
    const QImage page = drawn(QSize(400, 200), [](UiPainter& ui) { ui.fill(QRect(40, 40, 360, 160), UiGround::Blueprint()); ui.fill(QRect(74, 50, 100, 100), UiGround::Over(0xFF3C4165)); });
    check(page.pixel(94, 45) == 0xFF303841 && page.pixel(95, 60) == 0xFF50557A && page.pixel(158, 60) == 0xFF50557A && page.pixel(110, 60) == 0xFF41466A && page.pixel(112, 60) == 0xFF3C4165,
          "a card shows the page's lines where they are");
}

void rarities()
{
    std::vector<QImage> seen;
    for (int rarity = 0; rarity <= 4; rarity++)
    {
        int wide = 0;
        QImage img = drawn(QSize(60, 24), [&](UiPainter& ui) { wide = ui.rarity(QRect(0, 0, 60, 24), rarity, QString()); });
        const QRgb letter = UiInks::Rarity(rarity).letter;
        int own = 0;
        for (int y = 0; y < img.height(); y++)
            for (int x = 0; x < img.width(); x++)
            {
                own += img.pixel(x, y) == letter;
                img.setPixel(x, y, img.pixel(x, y) == letter ? 0xFFFFFFFF : 0);
            }
        check(wide == (rarity ? 36 : 24) && own > 60, "a rarity's shape and the gap to its word: " + std::to_string(rarity));
        check(std::find(seen.begin(), seen.end(), img) == seen.end(), "it tells apart from the others without its colour: " + std::to_string(rarity));
        seen.push_back(img);
        const QImage right = drawn(QSize(60, 24), [&](UiPainter& ui) { ui.rarity(QRect(0, 0, 60, 24), rarity, QString(), UiPainter::Right); });
        check(!right.pixel(60 - wide - 1, 12) && right.pixel(60 - wide + 6, 12) == letter, "against the right edge: " + std::to_string(rarity));
    }
}

// A colour's lightness as WCAG has it, and how far two stand apart (1: the same)
double lightness(QRgb c)
{
    const auto one = [](int v) { return v <= 10 ? v / 255.0 / 12.92 : std::pow((v / 255.0 + 0.055) / 1.055, 2.4); };
    return 0.2126 * one(qRed(c)) + 0.7152 * one(qGreen(c)) + 0.0722 * one(qBlue(c));
}
double apart(QRgb a, QRgb b)
{
    const double x = lightness(a), y = lightness(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

// Its word and shape can be read on what they stand on (on the grey, in the middle between black and white, the shadow helps)
void raritiesAreRead()
{
    using UiInks::RarityOn;
    struct Ground { RarityOn on; QRgb colour; double least; };
    for (const Ground& g : {Ground{RarityOn::Dark, 0xFF3C4165, 3.8}, {RarityOn::Paper, UiGround::Paper().base, 4.3}, {RarityOn::Band, UiColours::Band, 2.4}})
        for (int rarity = 0; rarity <= 4; rarity++)
        {
            const UiInk ink = UiInks::Rarity(rarity, g.on);
            const std::string what = "rarity " + std::to_string(rarity) + " on ground " + std::to_string(int(g.on));
            check(apart(ink.letter, g.colour) >= g.least, what + " stands out: " + std::to_string(apart(ink.letter, g.colour)));
            if (g.on == RarityOn::Band) check(apart(ink.letter, ink.shadow) >= 7, what + ": its shadow too");
        }
}

void barsAndScroll()
{
    auto bar = [](int now, int most) {
        const QImage img = drawn(QSize(104, 12), [&](UiPainter& ui) { ui.bar(QRect(0, 0, 104, 12), now, most, UiColours::Healthy); });
        int n = 0;
        for (int x = 0; x < 104; x++) n += img.pixel(x, 3) == UiColours::Healthy.light;
        return n;
    };
    check(bar(0, 100) == 0, "nothing: an empty bar");
    check(bar(1, 1000) == 2, "a little always shows");
    check(bar(50, 100) == 50 && bar(100, 100) == 100 && bar(200, 100) == 100, "half, full, never over");
    check(bar(2000000000, 2000000000) == 100, "big numbers");
    check(&UiColours::Hp(51, 100) == &UiColours::Healthy && &UiColours::Hp(50, 100) == &UiColours::Hurt && &UiColours::Hp(20, 100) == &UiColours::Danger, "HP's colours change at half and a fifth");

    auto handle = [](int first, int seen, int all) {
        const QImage img = drawn(QSize(16, 200), [&](UiPainter& ui) { ui.scrollBar(QRect(2, 0, 12, 200), first, seen, all); });
        for (int y = 0; y < 200; y++) if (img.pixel(8, y) == UiColours::Handle) return y;
        return -1;
    };
    check(handle(0, 10, 10) == -1, "no handle while everything is seen");
    check(handle(0, 10, 30) == 4 && handle(20, 10, 30) == 200 - 32 + 4 && handle(99, 10, 30) == 200 - 32 + 4, "the handle at the start, at the end and never past it");
    const std::vector<QRect> stack = UiPainter::Stack(QPoint(100, 200), 2, QSize(60, 20));
    check(stack.size() == 2 && stack[0] == QRect(40, 160, 60, 20) && stack[1] == QRect(40, 180, 60, 20), "a stack's last answer stands on its end");
}

// ---- pages ---------------------------------------------------------------------------------------

void sides()
{
    QImage img(2300, 1100, QImage::Format_ARGB32_Premultiplied);   // (380 wider, 20 higher than the design)
    img.fill(0);
    QPainter p(&img);
    UiTargets targets;
    UiPage page(p, QRectF(0, 0, 2300, 1100), noRom(), false, targets, true);
    auto red = [](UiPainter& ui) { ui.fill(QRect(0, 0, 100, 100), 0xFFFF0000); };
    const QRect r(0, 0, 100, 100);
    page.piece(r, PictureKey("t"), red, UiPage::Left);
    page.piece(r, PictureKey("t"), red, UiPage::Middle);
    page.piece(r, PictureKey("t"), red, UiPage::Right);
    auto is = [&](int x) { return img.pixel(x, 10) == 0xFFFF0000 && !img.pixel(x, 9) && !img.pixel(x + 100, 10) && (x == 0 || !img.pixel(x - 1, 10)); };
    check(is(0) && is(190) && is(380), "a piece keeps to its side, in the middle up and down");
    page.piece(QRect(900, 980, 100, 100), PictureKey("foot"), [](UiPainter& ui) { ui.fill(QRect(900, 980, 100, 100), 0xFF00FF00); }, UiPage::Foot);
    check(img.pixel(1090, 1099) == 0xFF00FF00 && img.pixel(1090, 1000) == 0xFF00FF00 && !img.pixel(1090, 999), "one at the foot stands on the window's end");
    check(page.all() == QRect(-190, -10, 2300, 1100), "the whole grid in the design's coordinates");
    {
        QImage phone(2400, 1200, QImage::Format_ARGB32_Premultiplied);
        phone.fill(0);
        QPainter on(&phone);
        UiPage(on, QRectF(140, 60, 2200, 1100), noRom(), false).back(0xFF112233);
        check(phone.pixel(0, 0) == 0xFF112233 && phone.pixel(2399, 1199) == 0xFF112233, "the map is dimmed to the window's edges, past a phone's clear area");
    }
    page.touch("left", r, UiPage::Left);
    page.touch("right", r, UiPage::Right, QPointF(5, 0));
    check(targets.rect("left") == QRectF(0, 10, 100, 100) && targets.rect("right") == QRectF(385, 10, 100, 100) && targets.rect("none").isEmpty(), "a target where its piece is");
    UiPage(p, QRectF(0, 0, 500, 400), noRom(), false, targets, false).touch("video", QRect(0, 0, 1920, 1080));
    check(targets.rect("video").isEmpty() && targets.at(QPointF(50, 50)) == "left", "a video's paint leaves the window's targets");
    {
        QJsonArray texts, seen;
        TextAudit listening(texts, seen);
        UiPage(p, QRectF(0, 0, 500, 400), noRom(), false, targets, false).touch("audited", QRect(0, 0, 1920, 1080));
        check(seen.size() == 1 && seen[0].toObject()["name"] == "audited" && targets.rect("audited").isEmpty(), "... and ui_audit, which paints as one, hears of its own");
        check(!listening.missedTargets(), "... of one at least");
        UiPage(p, QRectF(0, 0, 500, 400), noRom(), false).back(0);
        check(!listening.missedTargets(), "a picture nobody taps needs none");
        UiPage(p, QRectF(0, 0, 500, 400), noRom(), false, targets, false).back(0);
        check(listening.missedTargets(), "a page that is tapped and lists none is said to ui_audit");
    }
    UiPage(p, QRectF(0, 0, 2300, 1100), noRom(), false, targets, true);
    check(targets.at(QPointF(50, 50)).isEmpty(), "a new paint forgets the last one's targets");
    {
        // how dark the map is, the page says; at rest it is exactly that
        QImage map(1280, 720, QImage::Format_ARGB32_Premultiplied);
        map.fill(0xFFC8C8C8);
        QPainter on(&map);
        UiPage(on, QRectF(0, 0, 1280, 720), noRom(), false).back(0x38000000);
        check(std::abs(qRed(map.pixel(640, 360)) - 156) <= 1 && map.pixel(0, 0) == map.pixel(1279, 719), "22% black over the map");
    }
}

// The four corners and a band, on a window higher than the design (4:3) and one wider (a phone)
void places()
{
    for (const QSize window : {QSize(1920, 1440), QSize(2340, 1080)})
    {
        QImage img(window, QImage::Format_ARGB32_Premultiplied);
        img.fill(0);
        QPainter p(&img);
        UiPage page(p, QRectF(QPointF(0, 0), window), noRom(), false);
        const QRect box(0, 0, 100, 60);
        for (UiPlace::Across across : {UiPlace::Left, UiPlace::Right})
            for (UiPlace::Down down : {UiPlace::Top, UiPlace::Foot})
            {
                const UiPlace corner{across, down};
                const QRect r = box.translated(across == UiPlace::Right ? 1820 : 0, down == UiPlace::Foot ? 1020 : 0);
                page.piece(r, PictureKey("corner"), [&](UiPainter& ui) { ui.fill(r, 0xFF00FF00); }, corner);
                const QPoint at(across == UiPlace::Right ? window.width() - 1 : 0, down == UiPlace::Foot ? window.height() - 1 : 0);
                check(img.pixel(at) == 0xFF00FF00 && page.toWindow(r, corner).contains(QPointF(at) + QPointF(0.5, 0.5)), "a piece stands in the window's corner");
            }
        page.band(1000, 80, 0xFFFF0000, UiPage::Foot);
        check(img.pixel(0, window.height() - 1) == 0xFFFF0000 && img.pixel(window.width() - 1, window.height() - 80) == 0xFFFF0000 && img.pixel(window.width() / 2, window.height() - 81) != 0xFFFF0000,
              "a band goes from edge to edge");
    }
}

void keys()
{
    MenuPictures::ClearThisThread();
    QImage img(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    int draws = 0;
    auto paint = [&](bool rosa, int key) {
        UiPage(p, QRectF(0, 0, 1920, 1080), noRom(), rosa).piece(QRect(0, 0, 40, 40), PictureKey("k") << key, [&](UiPainter& ui) { draws++; ui.octagon(QRect(0, 0, 40, 40), 9, UiState::Picked); });
        return img.pixel(20, 20);
    };
    paint(false, 1); paint(false, 1); paint(false, 1); paint(false, 1);
    check(draws == 1, "drawn once, then copied: " + std::to_string(draws));
    check(paint(true, 1) != paint(false, 1), "the player is in the key");
}

// A page on fewer rows, on a phone: its foot stands on the end, the rest counts from the top
void lowPages()
{
    for (const QSize window : {QSize(2340, 1080), QSize(2760, 1080), QSize(1920, 1080), QSize(1920, 1440)})
    {
        const bool wide = window.width() > 1920;
        QImage img(window, QImage::Format_ARGB32_Premultiplied);
        img.fill(0);
        QPainter p(&img);
        UiTargets t;
        const QRectF glass(QPointF(0, 0), window);
        const UiRoom low = UiRoom::Phone(glass, UiPage::Low);
        UiPage page(p, low, noRom(), false, t, true);
        const std::string what = std::to_string(window.width()) + " x " + std::to_string(window.height()) + ": ";
        const int high = page.high();
        const UiPage picture(p, low, noRom(), false), full(p, UiRoom::Phone(glass), noRom(), false), plain(p, glass, noRom(), false);
        check(picture.high() == high && picture.unit() == page.unit(), what + "a picture nobody taps is laid out the same");
        check(plain.high() == PixelCanvas::High && full.high() == PixelCanvas::High && full.unit() == plain.unit(), what + "... and as ever without a `low`");
        check(page.onPhone() && full.onPhone() && !plain.onPhone(), what + "a phone is one with 1080 rows too, a computer never");
        check(wide ? high == (window.width() == 2340 ? 884 : 840) : high == PixelCanvas::High, what + std::to_string(high) + " rows");
        const qreal finger = page.finger() * page.unit(), was = UiTargets::Least * window.height() / qreal(PixelCanvas::High);
        check(wide ? finger >= was && finger < was * 1.02 : page.finger() == UiTargets::Least, what + "a finger is as large on the glass: " + std::to_string(page.finger()));

        const QRect head(0, 0, 100, 60), foot(0, PixelCanvas::High - 60, 100, 60), whole(200, 0, 100, high);
        page.piece(head, PictureKey("head"), [&](UiPainter& ui) { ui.fill(head, 0xFFFF0000); }, UiPage::Top);
        page.piece(foot, PictureKey("foot"), [&](UiPainter& ui) { ui.fill(foot, 0xFF00FF00); }, UiPage::Foot);
        page.piece(whole, PictureKey("whole"), [&](UiPainter& ui) { ui.fill(whole, 0xFF0000FF); });
        const auto end = [&](const QRect& r, UiPlace place) { return page.toWindow(r, place); };
        check(end(head, UiPage::Top).top() <= 2 && window.height() - end(foot, UiPage::Foot).bottom() <= 3 && end(foot, UiPage::Foot).bottom() <= window.height() + 0.5, what + "head and foot at the window's edges");
        const int x = int(end(head, UiPage::Top).center().x());
        check(img.pixel(x, 3) == 0xFFFF0000 && img.pixel(x, window.height() - 4) == 0xFF00FF00, what + "... and drawn there");
        const QRectF all = end(whole, UiPage::Middle);
        check(std::fabs(all.top() - (window.height() - all.bottom())) <= 1.5 && (!wide || all.top() <= 2), what + "a piece as high as the page fills it, in the middle of a higher window");
        page.touch("foot", foot, UiPage::Foot);
        check(t.at(QPointF(x, window.height() - 4)) == "foot", what + "a target at the foot is where its piece is");
    }
    QImage img(2340, 1080, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    UiTargets t;
    UiPage page(p, UiRoom::Phone({0, 0, 2340, 1080}, UiPage::Low), noRom(), false, t, true);
    const int finger = page.finger();
    for (int i = 0; i < 3; i++) page.touch(QString("near %1").arg(i), QRect(300 + i * finger, 100, 30, 30));
    check(t.crowded().isEmpty(), "a finger apart: not crowded");
    page.touch("nearer", QRect(300 + 3 * finger - 4, 100, 30, 30));
    check(t.crowded().size() == 2, "four pixels less: crowded");
}

// The sign that a page scrolls (UiScroll.h): when it is there, what it says, when its arrow moves
void scrolls()
{
    const QRect view(100, 100, 800, 600);
    struct Shown { QImage picture; QRect moving; QJsonObject state; QRect rest; };
    const auto painted = [&](UiScroll& more, const UiScroll::Length& l, qint64 now = 350, bool keep = true, bool phone = true) {   // (350: the arrow is furthest down)
        Shown s{QImage(1920, 1080, QImage::Format_ARGB32_Premultiplied), {}, {}, {}};
        s.picture.fill(0);
        QPainter p(&s.picture);
        UiTargets t;
        UiPage page(p, phone ? UiRoom::Phone({0, 0, 1920, 1080}) : UiRoom({0, 0, 1920, 1080}), noRom(), false, t, keep);
        MovingParts::RecordBegin(p.device());
        more.paint(page, view, l, now, keep);
        s.moving = MovingParts::RecordEnd();
        s.state = more.state();
        s.rest = UiScroll::beside(page, view, l);
        return s;
    };
    const auto drawnIn = [](const QImage& img, const QRect& r) {
        QRect in;
        for (int y = r.top(); y <= r.bottom(); y++)
            for (int x = r.left(); x <= r.right(); x++)
                if (img.pixel(x, y)) in |= QRect(x, y, 1, 1);
        return in;
    };
    const auto yOf = [](const QJsonValue& r) { return r.toArray()[1].toDouble(); };
    const auto endOf = [](const QJsonValue& r) { return r.toArray()[1].toDouble() + r.toArray()[3].toDouble(); };
    const QRect everywhere(0, 0, 1920, 1080), column(844, 100, UiScroll::Wide, 600), above(844, 100, UiScroll::Wide, 60), below(844, 640, UiScroll::Wide, 60);

    UiScroll more;
    Shown s = painted(more, {6, 6, 0});
    check(drawnIn(s.picture, everywhere).isNull() && s.rest == view && !s.state["shown"].toBool() && s.moving.isNull(), "all of it shows: no sign, no room lost");
    s = painted(more, {20, 6, 0}, 350, true, false);
    check(drawnIn(s.picture, everywhere).isNull() && s.rest == view, "on a computer: no sign");

    more.opened();
    s = painted(more, {20, 6, 0});
    check(s.rest == QRect(100, 100, 800 - UiScroll::Wide, 600), "beside the sign: a column less");
    check(column.contains(drawnIn(s.picture, everywhere)), "all of it lies in its column");
    check(drawnIn(s.picture, above).isNull() && !drawnIn(s.picture, below).isNull(), "at the top: an arrow below only");
    check(yOf(s.state["handle"]) == yOf(s.state["bar"]), "... and the handle at the bar's top");
    const double share = s.state["handle"].toArray()[3].toDouble() / s.state["bar"].toArray()[3].toDouble();
    check(std::fabs(share - 6 / 20.0) < 0.02, "the handle is as long as what shows: " + std::to_string(share));
    check(s.state["bobs"].toBool() && !s.moving.isNull() && below.adjusted(-3, -3, 3, 3).contains(s.moving), "the arrow below moves, and only its place is painted again");
    check(drawnIn(painted(more, {20, 6, 0}, 1050).picture, below).top() < drawnIn(s.picture, below).top() - 8, "it goes up and down");
    painted(more, {20, 6, 3}, 350, false);
    check(painted(more, {20, 6, 0}).state["bobs"].toBool(), "a video's paint isn't the player's scroll");

    // looked at and not scrolled it bobs six times, then the page is painted no more
    constexpr qint64 Bobbed = UiScroll::Bobs * 1400;
    check(painted(more, {20, 6, 0}, Bobbed - 1).state["bobs"].toBool(), "it moves for some seconds");
    s = painted(more, {20, 6, 0}, Bobbed + 350);
    check(!s.state["bobs"].toBool() && s.moving.isNull() && !drawnIn(s.picture, below).isNull(), "then the arrow is there and stands still");
    check(s.picture == painted(more, {20, 6, 0}, Bobbed + 1050).picture, "... in one place");

    s = painted(more, {20, 6, 7});
    check(!drawnIn(s.picture, above).isNull() && !drawnIn(s.picture, below).isNull(), "in the middle: both arrows");
    check(!s.state["bobs"].toBool() && s.moving.isNull(), "scrolled once: the arrow stands still");
    check(std::fabs((yOf(s.state["handle"]) + endOf(s.state["handle"])) - (yOf(s.state["bar"]) + endOf(s.state["bar"]))) <= 8, "... the handle in the middle");
    s = painted(more, {20, 6, 14});
    check(!drawnIn(s.picture, above).isNull() && drawnIn(s.picture, below).isNull() && endOf(s.state["handle"]) == endOf(s.state["bar"]), "at the end: an arrow above only, the handle at the foot");
    check(!painted(more, {20, 6, 0}).state["bobs"].toBool(), "back at the top it stays still");
    more.opened();
    check(painted(more, {20, 6, 5}).state["bobs"].toBool(), "opened again, further down: it moves");
    check(painted(more, {12, 6, 2}).state["bobs"].toBool(), "another list on the page, before any scroll: it still moves");
    s = painted(more, {400, 6, 0});
    check(s.state["handle"].toArray()[3].toDouble() >= 48, "a very long list: a handle that can be seen");

    QImage img(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    const UiPage page(p, UiRoom::Phone({0, 0, 1920, 1080}), noRom(), false), desk(p, QRectF(0, 0, 1920, 1080), noRom(), false);
    check(UiScroll::cut(page, 600, 580, 92) == 600, "it fits: all of the room");
    check(UiScroll::cut(desk, 600, 2000, 92, 30) == 600, "on a computer: all of the room");
    const int cut = UiScroll::cut(page, 600, 2000, 92, 30);
    check(cut <= 600 && cut > 600 - 92 && (cut - 30) % 92 == 46, "it doesn't: half a row at the foot: " + std::to_string(cut));
}

// What the stick does to a list of rows and to a page that scrolls freely: as fast, no further than the end
void sticks()
{
    qint64 ms = 5000;
    PageScroll page;
    page.layout(0.5, 3440, 860);
    MenuScroll list;
    list.layout(43, 10, 40);   // (rows of 86 grid pixels: as high a view)
    const auto push = [&](float y, int frames) { bool moved = false; while (frames--) { ms += 16; moved = list.stick(y, ms); moved = page.stick(y, ms) || moved; } return moved; };
    push(0, 1);
    check(push(1, 30) && page.at() > 600 && std::fabs(list.at() * 86 - page.at()) < 0.05 * page.at(), "half a second down: " + std::to_string(page.at()) + ", the list " + std::to_string(list.at() * 86));
    const qreal was = list.at();
    check(list.moving() && was != std::floor(was), "the list stops between two rows");
    list.step();
    check(list.at() == was, "... not drawn to a row while it is pushed");
    check(push(-0.5f, 5) && list.at() < was, "half way up: slower, up");
    check(!push(0, 3), "at rest: neither moves");
    QThread::msleep(80);
    for (int i = 0; i < 200 && list.moving(); i++) { list.step(); QThread::msleep(5); }
    check(!list.moving() && list.at() == std::floor(list.at()), "let go: the list settles on a row");
    push(1, 300);
    check(page.at() == page.end() && list.at() == list.maxTop() && !push(1, 1), "at the end neither goes on");
    list.press({10, 10}, {0, 0, 100, 400});
    page.press({10, 10}, ms);
    check(!push(-1, 5), "a finger has it: the stick does nothing");
}

void fingers()
{
    QImage img(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    UiTargets t;
    UiPage page(p, QRectF(0, 0, 1920, 1080), noRom(), false, t, true);
    page.touch("small", QRect(100, 100, 40, 40));
    page.touch("over", QRect(400, 400, 200, 200));
    page.touch("on it", QRect(450, 450, 90, 90));
    check(t.at({110, 110}) == "small" && t.at({100 - 21, 120}) == "small" && t.at({100 - 23, 120}).isEmpty(), "a small one is felt 84 pixels wide");
    check(t.at({420, 420}) == "over" && t.at({500, 500}) == "on it", "the later one lies on top");
    check(t.at({398, 500}).isEmpty(), "a big one ends at its edge");
    page.touch("low", QRect(545, 560, 50, 30));
    check(t.at({570, 555}) == "low" && t.at({570, 594}) == "low" && t.at({570, 530}) == "over", "a low one in a big one is felt a little beside it too");
    check(t.crowded().isEmpty(), "none of them crowded");
    page.touch("close", QRect(100, 150, 40, 40));   // 10 under "small"
    check(t.at({120, 144}) == "small" && t.at({120, 147}) == "close", "between two: the nearer");
    check(t.crowded() == QStringList({"small", "close"}), "both are crowded: " + t.crowded().join(", ").toStdString());

    {
        UiTargets o;
        UiPage lying(p, QRectF(0, 0, 1920, 1080), noRom(), false, o, true);
        lying.touch("one", QRect(0, 0, 200, 200));
        lying.touch("slipped over it", QRect(190, 0, 200, 200));
        check(o.crowded().size() == 2, "two that lie partly over each other are crowded, however big");
    }

    QJsonArray texts, seen;
    {
        const TextAudit listening(texts, seen);
        UiPage again(p, QRectF(0, 0, 1920, 1080), noRom(), false, t, true);
        again.touch("one", QRect(0, 0, 100, 100));
    }
    check(seen.size() == 1 && seen[0].toObject()["name"] == "one" && !seen[0].toObject()["crowded"].toBool(), "ui_audit hears of them");
}

// ---- letters (a ROM) -----------------------------------------------------------------------------

void drawnAs(UiTargets& t, const std::vector<std::pair<QString, QRect>>& all)
{
    QImage img(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    UiPage page(p, QRectF(0, 0, 1920, 1080), noRom(), false, t, true);
    for (const auto& [name, r] : all) page.touch(name, r);
}

// A touch: down, moved, lifted or lost
void touches()
{
    UiTargets t;
    drawnAs(t, {{"a", QRect(100, 100, 200, 100)}, {"b", QRect(100, 400, 200, 100)}});
    const QPointF a(150, 150), b(150, 450), none(1000, 1000);
    t.press(a);
    check(t.pressed() == "a" && t.lift(a) == "a" && t.pressed().isEmpty(), "a tap");
    t.press(a); t.drag(b);
    check(t.pressed().isEmpty() && t.lift(b).isEmpty(), "slid onto another: no tap of either");
    t.press(a); t.drag(none); t.drag(a);
    check(t.pressed() == "a" && t.lift(a) == "a", "off it and back: a tap");
    t.press(none);
    check(t.lift(b).isEmpty(), "from beside it: none");
    t.press(a); t.lost();
    check(t.pressed().isEmpty() && t.lift(a).isEmpty(), "a lost touch presses nothing and holds nothing");
    check(t.lift(a).isEmpty(), "nor does a lift whose press another screen had");
    t.press(a);
    drawnAs(t, {{"b", QRect(100, 100, 200, 100)}});
    check(t.lift(a).isEmpty(), "what stands there now isn't what was pressed");
    t.slides = true;
    t.press(b); t.drag(a);
    check(t.pressed() == "b" && t.lift(a) == "b", "a keyboard: the key slid onto");
    t.press(a); t.lost(); t.drag(a);
    check(t.pressed().isEmpty() && t.lift(a).isEmpty(), "... and a lost one presses none");
}

void letters(const RomArt& art)
{
    const int a = UiText::Width(art, "A", UiType::Note), two = UiText::Width(art, "AA", UiType::Note);
    DuoGlyph g;
    check(art.letter(0, 'A', g) == RomArt::Letter::Itself && a == 2 * g.advance && two == 2 * a, "a letter is as far from the next as the game says");
    check(UiText::Width(art, "AA", UiType::Body) == 3 * a, "three grid pixels a font pixel, or two");
    check(UiText::Width(art, "", UiType::Body) == 0, "no words, no width");

    const QString words = "The quick brown Pokemon jumps over the lazy Snorlax, again and again";
    const int wide = 400;
    const QStringList lines = UiText::Wrap(art, words, wide, UiType::Body);
    bool fits = lines.size() > 2;
    for (const QString& l : lines) fits = fits && UiText::Width(art, l, UiType::Body) <= wide;
    check(fits && lines.join(" ") == words, "lines no wider than asked, no word lost");
    const QStringList cut = UiText::Wrap(art, "Wwwwwwwwwwwwwwwwwwwwwww", 100, UiType::Body);
    check(cut.size() > 1 && cut.join("") == "Wwwwwwwwwwwwwwwwwwwwwww", "a word too wide is cut");
    check(UiText::Wrap(art, "A\n\nB", wide, UiType::Body) == QStringList({"A", "", "B"}), "its own line ends stay");
    check(UiText::Wrap(art, "", wide, UiType::Body).isEmpty(), "no words take no line");
    check(!UiText::Wrap(art, QString::fromUtf8("\xF0\x9F\x98\x80\xF0\x9F\x98\x80"), 1, UiType::Body).isEmpty(), "no room at all ends too");

    const UiInk one = {0xFF112233, 0xFF445566}, other = {0xFFAA0000, 0xFF00BB00};
    QJsonArray texts, targets;
    const QImage img = drawn(QSize(400, 60), [&](UiPainter& ui) {
        const TextAudit listening(texts, targets);
        ui.text(QRect(0, 0, 400, 60), UiLine{{"Ab", one}, {"Cd", other}}, UiType::Body, UiPainter::Right);
    }, art);
    bool first = false, second = false, order = true;
    for (int y = 0; y < 60; y++)
        for (int x = 0, late = 0; x < 400; x++)
        {
            const QRgb q = img.pixel(x, y);
            if (q == one.letter) { first = true; order = order && !late; }
            if (q == other.letter) { second = true; late = 1; }
        }
    check(first && second && order, "a line in two inks");
    check(texts.size() == 1 && texts[0].toObject()["t"] == "AbCd" && texts[0].toObject()["px"].toDouble() == 30, "ui_audit reads it as one line");
    const QImage full = drawn(QSize(200, 200), [&](UiPainter& ui) { check(!ui.paragraph(QRect(0, 0, 100, 60), words, one), "a paragraph says when it didn't fit"); }, art);
    bool under = false;
    for (int x = 0; x < 200; x++) for (int y = 60; y < 200; y++) under = under || full.pixel(x, y);
    check(!under, "and stays in its rectangle");

    // what our own strings write is there; an accent of its own, a kind of space
    for (UiType type : {UiType::Body, UiType::Small, UiType::Capitals})
        check(UiText::Lacks(art, QString::fromUtf8("Pok\u00E9mon e\u0301 \u00B7 \u2022 \u2013 \u2014 \u25C0\u25B6 \u25B2\u25BC \u2026 \u2019 \u00D7 \u20BD 10\u202F444\u00A0"), type).isEmpty(), "every sign our strings use");
    check(UiText::Width(art, QString::fromUtf8("e\u0301"), UiType::Body) == UiText::Width(art, QString::fromUtf8("\u00E9"), UiType::Body), "an accent written apart is the same letter");
    check(UiText::Lacks(art, QString::fromUtf8("ok \u0142"), UiType::Body) == QString::fromUtf8("\u0142"), "a letter the font hasn't got is named");

    // our own money sign stands on the line the game's figures stand on, as in the approved pictures
    for (int face : {0, 1, 2})
    {
        const auto rows = [&](uint letter) {
            DuoGlyph g;
            art.letter(face, letter, g);
            std::pair<int, int> r{-1, -1};
            for (int y = 0; y < g.high; y++)
                for (int x = 0; x < g.width; x++)
                    if (g.shades[y * g.wide + x] == 1) r = {r.first < 0 ? y : r.first, y};
            return r;
        };
        check(rows(0x20BD) == rows('1') && rows(0x20BD) == rows('8'), "the money sign's rows are the figures', font " + std::to_string(face));
    }

    // what doesn't fit is cut and said; another's name is only cut
    const int before = mistakes();
    const QRect narrow(10, 10, 120, 60);
    for (UiPainter::Align align : {UiPainter::Left, UiPainter::Centre, UiPainter::Right})
    {
        const QImage name = drawn(QSize(400, 80), [&](UiPainter& ui) { ui.text(narrow, UiLine{{QString::fromUtf8("Wolfgang \u0142\u0142"), one, true}}, UiType::Body, align); }, art);
        bool any = false, out = false;
        for (int y = 0; y < name.height(); y++)
            for (int x = 0; x < name.width(); x++)
                if (name.pixel(x, y)) (narrow.contains(x, y) ? any : out) = true;
        check(any && !out, "a long name stays in its room");
    }
    check(mistakes() == before, "a player's name is no mistake of ours");
    drawn(QSize(400, 40), [](UiPainter& ui) {
        ui.text(QRect(0, 0, 100, 40), UiLine{{"WWWWWWWWWWWW", UiInks::White, true}, {" Lv.7", UiInks::White}});
        ui.message(QRect(0, 0, 200, 40), UiLine{{"Do it with ", UiInks::Soft}, {QString(40, 'W') + QChar(0x20AC), UiInks::Soft, true}, {"?", UiInks::Soft}});
    }, art);
    check(mistakes() == before, "nor are our words beside it, in a line or in the message box");
    auto said = [&](const UiLine& line) { return drawn(QSize(400, 60), [&](UiPainter& ui) { ui.message(QRect(0, 0, 400, 50), line); }, art); };
    check(said({{"", UiInks::Soft, true}, {"Hello", UiInks::Soft}}) == said({{"Hello", UiInks::Soft}}) && said({{"Hello", UiInks::Soft}}) != said({}), "an empty name leaves our words in the message box");
#ifndef IRON_RELEASE
    drawn(QSize(400, 80), [&](UiPainter& ui) { ui.text(narrow, "Words of ours, too long", one); ui.text(QRect(0, 0, 400, 60), QString::fromUtf8("\u0142"), one); }, art);
    check(mistakes() == before + 2, "words of ours that don't fit, and a letter the font lacks");
    drawn(QSize(400, 80), [&](UiPainter& ui) { ui.paragraph(QRect(0, 0, 120, 60), words, one); }, art);
    check(mistakes() == before + 3, "a paragraph that doesn't fit");
    drawn(QSize(400, 200), [](UiPainter& ui) { ui.paragraph(QRect(0, 0, 400, 200), QString("A long text with a ") + QChar(0x2713), UiInks::White); }, art);
    check(mistakes() == before + 4, "... and one with a letter the font lacks");
#endif
    // the parts the painter names itself
    for (const char* name : {"tab", "sign.close", "sign.back", "sign.up", "sign.down", "sign.left", "sign.right"})
        check(!art.report()["missing"].toObject().contains(name) && art.part(name).height() > 8, std::string(name) + " is a part");
}

// ---- everything once, for its mistakes; to look at with DUO_LOOK_PICTURES = a folder -------------------

constexpr UiState States[] = {UiState::Plain, UiState::Picked, UiState::Locked, UiState::LockedPicked, UiState::Warn, UiState::WarnPicked};
const char* const Names[] = {"Plain", "Picked", "Locked", "Locked, on", "Warn", "Warn, picked"};

// (a ball of the test's own, with the empty border an item's picture has)
QImage drawnBall()
{
    QImage ball(24, 24, QImage::Format_ARGB32_Premultiplied);
    ball.fill(0);
    QPainter p(&ball);
    p.setPen(Qt::black);
    p.setBrush(QColor(200, 120, 40));
    p.drawEllipse(3, 3, 17, 17);
    return ball;
}

void gallery(const RomArt& art)
{
    const int before = mistakes();
    const QImage small = drawn(QSize(1920, 1080), [](UiPainter& ui) {
        ui.window(QRect(20, 20, 920, 1040), UiGround::Charcoal());
        ui.heading(QRect(60, 50, 840, 26), "CONTROLS");
        for (int i = 0; i < 6; i++)
        {
            const int y = 90 + i * 94;
            ui.tile(QRect(60, y, 420, 90), States[i]);
            ui.text(QRect(180, y, 290, 90), Names[i], UiInks::On(States[i]));
            ui.pill(QRect(510, y + 8, 230, 76), Names[i], States[i]);
            ui.octagon(QRect(770, y + 4, 86, 86), 9, States[i], i % 2 ? "sign.back" : "sign.close");
        }
        ui.toggle(QRect(60, 670, 224, 60), "MEDICINE", true, false);
        ui.toggle(QRect(310, 670, 224, 60), "BERRIES", false, false);
        ui.toggle(QRect(570, 670, 224, 60), "PICKED", true, true);
        ui.tab(QRect(60, 760, 188, 40), "GAME", true);
        ui.tab(QRect(256, 760, 188, 40), "VIDEO", false);
        for (int i = 0; i < 4; i++) ui.part(QPoint(480 + i * 50, 756), 2, (const char* const[]){"sign.up", "sign.down", "sign.left", "sign.right"}[i]);
        ui.bar(QRect(60, 830, 240, 12), 80, 100, UiColours::Hp(80, 100));
        ui.bar(QRect(60, 850, 240, 12), 40, 100, UiColours::Hp(40, 100));
        ui.bar(QRect(60, 870, 240, 12), 5, 100, UiColours::Hp(5, 100));
        ui.bar(QRect(60, 890, 240, 12), 60, 100, UiColours::Experience);
        ui.scrollBar(QRect(330, 820, 12, 200), 3, 5, 20);
        ui.scrollBar(QRect(346, 820, 20, 200), 3, 5, 20, UiColours::ScrollBlue);
        for (int i = 0; i < 4; i++) ui.at(4).moreArrow(QPoint(700 + i * 44, 756), i % 2, i < 2);
        ui.message(QRect(370, 830, 520, 80), "What do you want to do?", UiPainter::BoxKind::Slanted);
        for (const QRect& r : UiPainter::Stack(QPoint(890, 1034), 2, QSize(216, 48))) ui.pill(r, r.y() < 960 ? "YES" : "NO", r.y() < 960 ? UiState::Picked : UiState::Plain, UiPainter::Left);
        ui.rule(60, 1020, 240);
        ui.sheet(QRect(970, 20, 920, 420));
        ui.band(QRect(1010, 50, 780, 40));
        ui.text(QRect(1040, 50, 500, 40), "TRAINER MEMO", UiInks::White, UiType::Capitals);
        ui.paragraph(QRect(1010, 110, 820, 300), "A line of the game's words on its paper, long enough to be broken at the edge of the sheet, and one more to see the space between them.", UiInks::Soft, UiType::Body, 6);
        ui.tabCard(QRect(1010, 256, 400, 150), 200, 60, UiState::Plain);
        ui.tabCard(QRect(1430, 256, 400, 150), 200, 60, UiState::Picked, UiPainter::Stripes::Rosa);
        ui.table(QRect(970, 460, 920, 300), 260, {16, 16});
        const std::pair<const char*, UiInk> rows[] = {{"HP", UiInks::Ink}, {"Attack", UiInks::Red}, {"Speed", UiInks::Name}};
        for (int i = 0; i < 3; i++)
        {
            ui.text(QRect(1010, 500 + i * 76, 220, 60), rows[i].first, UiInks::White);
            ui.text(QRect(1250, 500 + i * 76, 600, 60), UiLine{{"120", rows[i].second}, {" / 252", UiInks::Soft}});
        }
        ui.panel(QRect(970, 780, 920, 280), UiGround::Blueprint());
        const std::pair<const char*, UiInk> inks[] = {{"White", UiInks::White}, {"Dim", UiInks::Dim}, {"Pale", UiInks::Pale}, {"Gold", UiInks::Gold}, {"Cyan", UiInks::Cyan},
                                                       {"Raised", UiInks::Raised}, {"Lowered", UiInks::Lowered}, {"Alarm", UiInks::Alarm}, {"Nate", UiInks::Player(false)}, {"Rosa", UiInks::Player(true)}};
        for (int i = 0; i < 10; i++) ui.text(QRect(1010 + i % 5 * 170, 810 + i / 5 * 60, 160, 50), inks[i].first, inks[i].second);
        ui.text(QRect(1010, 940, 400, 40), "Small: \u20BD12,345  0123456789", UiInks::White, UiType::Small);
        ui.text(QRect(1010, 990, 800, 40), "Note: Seen 214, caught 101 \u2642\u2640", UiInks::White, UiType::Note);
    }, art);
    const QImage large = drawn(QSize(1920, 1080), [](UiPainter& ui) {
        UiPainter four = ui.at(4);
        ui.window(QRect(34, 34, 1852, 1012), UiGround::Flat(UiColours::Well));
        four.titleBar(QRect(40, 40, 1840, 96));
        four.text(QRect(94, 40, 340, 88), "OPTIONS", UiInks::White, UiType::Large);
        const std::pair<const char*, int> tabs[] = {{"GAME", 196}, {"BATTLE", 252}, {"SOUND", 224}, {"VIDEO", 212}, {"CONTROLS", 308}, {"MORE", 188}};
        for (int i = 0, x = 464; i < 6; x += tabs[i++].second + 4) four.tab(QRect(x, 48, tabs[i].second, 80), tabs[i].first, i == 0);
        for (int i = 0; i < 4; i++)
        {
            const QRect r(48, 140 + i * 96, 1824, 88);
            four.row(r, States[i], 932);
            four.text(r.adjusted(20, 0, 0, 0), Names[i], UiInks::Row(States[i]), UiType::Large);
            four.text(r.adjusted(988, 0, 0, 0), "ON", UiInks::Row(States[i]), UiType::Large);
            four.text(r.adjusted(1396, 0, 0, 0), "OFF", UiInks::RowOther(States[i]), UiType::Large);
            four.bullet(QPoint(r.x() + 964, r.y() + 28), States[i], true);
            four.bullet(QPoint(r.x() + 1372, r.y() + 28), States[i], false);
            four.valueArrow(QPoint(r.x() + 1600 + i * 40, r.y() + 24), i % 2);
        }
        const QImage ball = drawnBall();
        for (int i = 0; i < 4; i++)
        {
            const QRect r(48 + i % 2 * 570, 532 + i / 2 * 92, 552, 80);
            ui.itemRow(r, States[i], ball);
            ui.text(r.adjusted(UiPainter::ItemWords * 2, 0, -18, 0), Names[i], UiInks::Item(States[i]), UiType::Note);
            ui.row(QRect(1200, 526 + i * 67, 660, 62), States[i], 400, UiPainter::RowKind::Thin);
            ui.card(QRect(46 + i * 290, 720, 276, 120), 44, States[i]);
            ui.text(QRect(80 + i * 290, 730, 230, 50), Names[i], UiInks::On(States[i]));
        }
        ui.toggle(QRect(1210, 806, 210, 60), "BALLS", false, false, ball);
        ui.toggle(QRect(1440, 806, 210, 60), "BALLS", true, true, ball);
        ui.pill(QRect(1670, 800, 200, 76), "BALL", UiState::Plain, UiPainter::Left, ball);
        four.well(QRect(48, 852, 1120, 88));
        four.text(QRect(76, 852, 1070, 88), QString::fromUtf8("Signs \u00B7 \u2014 \u25C0\u25B6 \u25B2\u25BC \u20BD10,444"), UiInks::White, UiType::Large);
        ui.text(QRect(1200, 890, 660, 40), QString::fromUtf8("Small \u00B7 \u2014 \u25C0\u25B6 \u25B2\u25BC"), UiInks::White, UiType::Small);
        four.promptBar(QRect(40, 944, 1840, 96));
        ui.part(QPoint(1684, 960), 4, "sign.close");
        ui.part(QPoint(1782, 960), 4, "sign.back");
    }, art);
    check(mistakes() == before, "everything drawn is asked for as it can be: " + QJsonDocument(noRom().report()["mistakes"].toArray()).toJson(QJsonDocument::Compact).toStdString());
    if (const QString folder = qEnvironmentVariable("DUO_LOOK_PICTURES"); !folder.isEmpty())
        check(small.save(folder + "/painter.png") && large.save(folder + "/painter-large.png"), "the pictures are saved");
}

// ---- colours -------------------------------------------------------------------------------------

// A file that draws in the new look writes no colour but in one block, `namespace SomethingColours { ... }` (UiColours.h
// is the shared one): a colour in the middle of a screen is one nobody finds again
// The on-screen buttons' shapes: as large as they are told, the same on both sides, a pixel of edge all round
void cutShapes()
{
    const QRect disc(8, 8, 37 * 4, 37 * 4), plate(0, 0, 52 * 4, 21 * 4), cross(4, 0, 81 * 4, 81 * 4);
    const struct { const char* what; QRect r; UiShape shape; bool ends; } cases[] = {
        {"a circle", disc, UiShape::Round(disc, 4), true},
        {"a plate with two points", plate, UiShape::Pointed(plate, 4, 6, 6), true},
        {"a plate with one point", plate, UiShape::Pointed(plate, 4, 0, 9), false},
        {"a cross", cross, UiShape::Cross(cross, 4, 29), true}};
    for (const auto& c : cases)
    {
        check(c.shape.region().boundingRect() == c.r, std::string(c.what) + " is as large as its place");
        const UiShape inner = c.shape.smaller();
        const int last = c.shape.high() - 1;
        for (int y = 0; y <= last; y++)
        {
            const UiShape::Row row = c.shape.rows[y], under = c.shape.rows[last - y];
            check(row.from == under.from && row.to == under.to, std::string(c.what) + " is the same above and below");
            check(!c.ends || row.from == c.shape.wide() - 1 - row.to, std::string(c.what) + " is the same left and right");
            if (y > 0 && y < last) check(inner.rows[y].from > row.from && inner.rows[y].to < row.to, std::string(c.what) + " has an edge all round");
        }
    }
}

void ownColours()
{
    const QDir source(DUO_SOURCE_DIR);
    const QRegularExpression look("#include \"(Ui(Painter|Page|Colours|Keys|NamePage)|BeforeGameLook|TouchControlsLook)\\.h\""), colour("\\b0x[0-9A-Fa-f]{8}\\b"), block("^namespace \\w*Colours\\b"),
        code("\\brd32\\(0x[0-9A-Fa-f]{8}\\) == 0x[0-9A-Fa-f]{8}\\b");   // a word of the game's memory and what it must be: no colour
    int files = 0;
    for (const QString& name : source.entryList({"*.cpp", "*.h"}, QDir::Files))
    {
        QFile file(source.filePath(name));
        if (name == "UiColours.h" || !file.open(QIODevice::ReadOnly)) continue;
        const QString text = QString::fromUtf8(file.readAll());
        if (!text.contains(look)) continue;
        files++;
        bool inside = false;
        int number = 0;
        for (QString line : text.split('\n'))
        {
            line.remove(code);
            number++;
            if (line.contains(block)) inside = true;
            check(inside || !line.contains(colour), QString("%1:%2 has a colour outside its block of colours").arg(name).arg(number).toStdString());
            if (line.startsWith('}')) inside = false;
        }
    }
    check(files >= 3, "the files that draw are looked at: " + std::to_string(files));
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    shapes();
    oddSizes();
    states();
    grounds();
    rarities();
    raritiesAreRead();
    barsAndScroll();
    sides();
    places();
    lowPages();
    scrolls();
    sticks();
    keys();
    fingers();
    touches();
    cutShapes();
    ownColours();
    const bool mockups = qEnvironmentVariableIsSet("DUO_MOCKUPS");
    if (qEnvironmentVariableIsSet("DUO_ROM"))
    {
        const RomArt art(qEnvironmentVariable("DUO_ROM"));
        letters(art);
        gallery(art);
        if (mockups) approved(qEnvironmentVariable("DUO_MOCKUPS"), art);
        else printf("(DUO_MOCKUPS isn't set: not compared with the approved pictures)\n");
    }
    else printf("(DUO_ROM isn't set: no letters%s)\n", mockups ? ", and nothing was compared with the approved pictures" : "");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
