/*
    Duotone: the new look's painter, pages and what is tapped on them (UiPainter.h, UiPage.h, UiText.h;
    Duotone docs/UI_LOOK_BUILD.md):
      - every shape stays inside its rectangle, on whole DS pixels, its corners cut as the game's;
      - a ground's lines repeat from its corner; the scroll handle and the bars at their ends;
      - a piece keeps to its side on a wide window; the player and the parts are in its key;
      - a finger finds the target it is in, else the nearest near enough; crowded ones are named;
      - with DUO_ROM = a ROM: the letters' distances, lines broken to a width, inks of a line.

        cmake --build <build> --target duotone-uipainter-tests && [DUO_ROM=<ROM>] <build>/duotone-uipainter-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <functional>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>

#include "MenuPictures.h"
#include "TextAudit.h"
#include "UiPage.h"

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
        {"panel", [&](UiPainter& ui) { ui.panel(r, UiGround::Navy()); }, 0},
        {"sheet", [&](UiPainter& ui) { ui.sheet(r, {20, 14}); }, 0},
        {"band", [&](UiPainter& ui) { ui.band(r); }, 0},
        {"table", [&](UiPainter& ui) { ui.table(r, 80, {12, 12}); }, 0},
        {"message", [&](UiPainter& ui) { ui.message(r); }, 4},   // (its shadow)
        {"octagon", [&](UiPainter& ui) { ui.octagon(r, 9, UiState::Picked); }, 0},
        {"scroll bar", [&](UiPainter& ui) { ui.scrollBar(QRect(100, 20, 12, 120), 3, 5, 20); }, 0},
        {"bar", [&](UiPainter& ui) { ui.bar(r, 5, 9, UiColours::Healthy); }, 0},
    };
    for (const Case& c : cases)
    {
        const QImage img = drawn(QSize(240, 180), c.draw);
        const QRect may = r.adjusted(0, 0, 0, c.below);
        bool inside = true, whole = true, any = false;
        for (int y = 0; y < img.height(); y++)
            for (int x = 0; x < img.width(); x++)
            {
                const QRgb q = img.pixel(x, y);
                any = any || q;
                if (q && !may.contains(x, y)) inside = false;
                if (q != img.pixel(x / 2 * 2, y / 2 * 2)) whole = false;
            }
        check(any && inside, std::string(c.what) + ": inside its rectangle");
        check(whole, std::string(c.what) + ": on whole DS pixels");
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
            ui.window(s, UiGround::Paper()); ui.sheet(s, {9, 9}); ui.table(s, 4, {9, 9}); ui.band(s); ui.octagon(s, 9, UiState::Plain); ui.bar(s, 1, 2, UiColours::Hurt); ui.message(s);
        });
    check(true, "tiny shapes");
}

void grounds()
{
    const QImage img = drawn(QSize(64, 40), [](UiPainter& ui) { ui.fill(QRect(6, 4, 50, 30), UiGround{0xFF101010, {{4, 1, 0xFF202020, false}, {5, 2, 0xFF303030, true}}}); });
    check(img.pixel(6, 4) == 0xFF101010 && img.pixel(8, 4) == 0xFF202020 && img.pixel(9, 5) == 0xFF202020 && img.pixel(16, 4) == 0xFF202020, "columns repeat from the ground's corner");
    check(img.pixel(8, 8) == 0xFF303030 && img.pixel(30, 18) == 0xFF303030, "rows too, and lie over them");
    check(!img.pixel(56, 8) && !img.pixel(30, 34) && img.pixel(55, 8), "and end with it");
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
    UiPage page(p, QRectF(0, 0, 2300, 1100), noRom(), false, &targets);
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
    UiPage(p, QRectF(0, 0, 2300, 1100), noRom(), false, &targets);
    check(targets.at(QPointF(50, 50)).isEmpty(), "a new paint forgets the last one's targets");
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

void fingers()
{
    QImage img(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    UiTargets t;
    UiPage page(p, QRectF(0, 0, 1920, 1080), noRom(), false, &t);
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

    QJsonArray texts, seen;
    {
        const TextAudit listening(texts, seen);
        UiPage again(p, QRectF(0, 0, 1920, 1080), noRom(), false, &t);
        again.touch("one", QRect(0, 0, 100, 100));
    }
    check(seen.size() == 1 && seen[0].toObject()["name"] == "one" && !seen[0].toObject()["crowded"].toBool(), "ui_audit hears of them");
}

// ---- letters (a ROM) -----------------------------------------------------------------------------

void letters(const RomArt& art)
{
    const int a = UiText::Width(art, "A", UiType::Note), two = UiText::Width(art, "AA", UiType::Note);
    DuoGlyph g;
    check(art.letter(0, 'A', g) && a == 2 * g.advance && two == 2 * a, "a letter is as far from the next as the game says");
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
    const QImage full = drawn(QSize(200, 200), [&](UiPainter& ui) { check(!ui.paragraph(QRect(0, 0, 200, 60), words, one), "a paragraph says when it didn't fit"); }, art);
    bool under = false;
    for (int x = 0; x < 200; x++) for (int y = 60; y < 200; y++) under = under || full.pixel(x, y);
    check(!under, "and stays in its rectangle");
    // the parts the painter names itself
    for (const char* name : {"tab", "sign.close", "sign.back", "sign.up", "sign.down", "sign.left", "sign.right"})
        check(!art.report()["missing"].toObject().contains(name) && art.part(name).height() > 8, std::string(name) + " is a part");
}

// ---- a picture of everything, to look at (DUO_LOOK_PICTURES = a folder) ----------------------------

void gallery(const RomArt& art, const QString& folder)
{
    const QImage img = drawn(QSize(1920, 1080), [](UiPainter& ui) {
        ui.window(QRect(20, 20, 920, 1040), UiGround::Charcoal());
        ui.heading(QRect(60, 50, 840, 26), "CONTROLS");
        constexpr UiState states[] = {UiState::Plain, UiState::Picked, UiState::Locked, UiState::Warn, UiState::WarnPicked};
        const char* const names[] = {"Plain", "Picked", "Locked", "Warn", "Warn, picked"};
        for (int i = 0; i < 5; i++)
        {
            const int y = 90 + i * 112;
            ui.tile(QRect(60, y, 420, 100), states[i]);
            ui.text(QRect(180, y, 290, 100), names[i], UiInks::White);
            ui.pill(QRect(510, y + 10, 230, 76), names[i], states[i]);
            ui.octagon(QRect(770, y + 6, 86, 86), 9, states[i], i % 2 ? "sign.back" : "sign.close");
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
        ui.message(QRect(370, 830, 520, 80), "What do you want to do?");
        for (const QRect& r : UiPainter::Stack(QPoint(890, 1034), 2, QSize(216, 48))) ui.pill(r, r.y() < 960 ? "YES" : "NO", r.y() < 960 ? UiState::Picked : UiState::Plain, UiPainter::Left);
        ui.rule(60, 1020, 240);
        ui.sheet(QRect(970, 20, 920, 420), {28, 28});
        ui.band(QRect(1010, 50, 780, 40));
        ui.text(QRect(1040, 50, 500, 40), "TRAINER MEMO", UiInks::White, UiType::Capitals);
        ui.paragraph(QRect(1010, 110, 820, 300), "A line of the game's words on its paper, long enough to be broken at the edge of the sheet, and one more to see the space between them.", UiInks::Soft, UiType::Body, 6);
        ui.table(QRect(970, 460, 920, 300), 260, {16, 16});
        const std::pair<const char*, UiInk> rows[] = {{"HP", UiInks::Ink}, {"Attack", UiInks::Red}, {"Speed", UiInks::Name}};
        for (int i = 0; i < 3; i++)
        {
            ui.text(QRect(1010, 500 + i * 76, 220, 60), rows[i].first, UiInks::White);
            ui.text(QRect(1250, 500 + i * 76, 600, 60), UiLine{{"120", rows[i].second}, {" / 252", UiInks::Soft}});
        }
        ui.panel(QRect(970, 780, 920, 280), UiGround::Navy());
        const std::pair<const char*, UiInk> inks[] = {{"White", UiInks::White}, {"Dim", UiInks::Dim}, {"Pale", UiInks::Pale}, {"Gold", UiInks::Gold}, {"Cyan", UiInks::Cyan},
                                                       {"Raised", UiInks::Raised}, {"Lowered", UiInks::Lowered}, {"Alarm", UiInks::Alarm}, {"Nate", UiInks::Player(false)}, {"Rosa", UiInks::Player(true)}};
        for (int i = 0; i < 10; i++) ui.text(QRect(1010 + i % 5 * 170, 810 + i / 5 * 60, 160, 50), inks[i].first, inks[i].second);
        ui.text(QRect(1010, 940, 400, 40), "Small: \u20BD12,345  0123456789", UiInks::White, UiType::Small);
        ui.text(QRect(1010, 990, 800, 40), "Note: Seen 214, caught 101 \u2642\u2640", UiInks::White, UiType::Note);
    }, art);
    check(img.save(folder + "/painter.png"), "the picture is saved");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    shapes();
    grounds();
    barsAndScroll();
    sides();
    keys();
    fingers();
    if (qEnvironmentVariableIsSet("DUO_ROM"))
    {
        const RomArt art(qEnvironmentVariable("DUO_ROM"));
        letters(art);
        if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES")) gallery(art, qEnvironmentVariable("DUO_LOOK_PICTURES"));
        check(art.report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    }
    else printf("(DUO_ROM isn't set: no letters)\n");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
