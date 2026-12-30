/*
    Duotone: the red "!" of a battle and its menu in the new look (BugCornerLook.h; Duotone docs/EMULATOR_BATTLE_UI.md "The
    bug button"), alone, without a game behind them:
      - the button, its words and every row have their place to tap, inside the clear area at every size; on a phone the
        button is large enough for a thumb and nothing is too near another;
      - it stands under the menu button, as large and in line with it, and never touches it;
      - the words, the open menu, the row that is picked and a ticked checkbox each show;
      - every word fits its row.

        cmake --build <build> --target duotone-bugcornerlook-tests && [DUO_ROM=<ROM>] <build>/duotone-bugcornerlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "BugCornerLook.h"
#include "PhoneGlasses.h"
#include "RoundMenuLook.h"
#include "RunLook.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return false; }

namespace
{
constexpr UiPlace Corner{UiPlace::Left, UiPlace::Top};
// BattleBugButton::place: under the menu button, in a dungeon run under the badge that stands there
const QPoint InBattle = QPoint(RoundMenuLook::InBattle.x(), RoundMenuLook::UnderInBattle) - BugCornerLook::Button.topLeft();
const QPoint InRun = InBattle + QPoint(0, RunLook::BadgeTop + RunLook::BadgeHigh + 14 - RoundMenuLook::UnderInBattle);
// Window units. The page is as wide as the clear area lets it: the "!" is 38.1 high on the 2340 x 1080 phone, 37.5 on the
// small one (a finger needs 44 of 576 rows, UiTargets::Least: 27.5 on a phone 360 high)
constexpr int Thumb = 37, NarrowThumb = 30;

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

BugCornerView view(bool open, bool words, bool checkbox = true)
{
    BugCornerView v;
    v.open = open;
    v.words = words;
    v.rows = {{"send", "SEND A BUG REPORT", "Tell us what went wrong"}, {"save", "SAVE DEBUG REPORT", "Keeps it on this device"}, {"log", "SAVE BATTLE LOG", "The last battle, turn by turn"}};
    if (checkbox) v.rows.push_back({"words", "SHOW FULL BUTTON", "", true, true});
    return v;
}

struct Drawn { QImage picture; UiTargets round, corner; };

Drawn paint(const BugCornerView& v, const Glass& on = WindowGlass({1920, 1080}), QPoint at = InBattle)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}, {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    {
        UiPage page(p, on.room, art(), false, d.round, true);
        RoundMenuLook::Paint(page, {}, UiPrompts({}, {}));
    }
    UiPage page(p, on.room, art(), false, d.corner, true);
    BugCornerLook::Paint(page, v, UiPrompts({}, {}), Corner, at, at);
    return d;
}

void taps()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (bool open : {false, true})
            for (bool words : {false, true})
            {
                const BugCornerView v = view(open, words);
                const Drawn d = paint(v, glass);
                const UiTargets& at = d.corner;
                const std::string where = glass.name + (open ? ", open" : "") + (words ? ", with its words: " : ": ");
                QStringList names{"corner.button"};
                if (open)
                    for (const BugCornerView::Row& r : v.rows) names << "corner." + QString::fromStdString(r.key);
                for (const QString& name : names)
                {
                    const QRectF r = at.rect(name);
                    check(!r.isEmpty() && glass.room.at.contains(r), where + name.toStdString() + " is whole");
                    check(at.at(r.center()) == name, where + "a tap in the middle of " + name.toStdString());
                }
                check(open == glass.room.at.contains(at.rect("corner.card")) && open != at.rect("corner.card").isEmpty(), where + "the whole menu, only while it is open");
                const QRectF button = at.rect("corner.button"), menu = d.round.rect("round.button");
                check(!menu.isEmpty() && button.top() > menu.bottom(), where + "under the menu button, apart from it");
                // (its words are tapped too, so with them it is wider)
                check(std::abs(button.left() - menu.left()) < 0.01 && (words || std::abs(button.width() - menu.width()) < 0.01) && std::abs(button.height() - menu.height()) < 0.01,
                      where + "as large as the menu button, in line with it");
                if (glass.room.phone)
                {
                    // (a clear area narrower than 16:9 has the whole page smaller)
                    const bool narrow = glass.room.at.width() * 9 < glass.room.at.height() * 16;
                    check(button.height() >= (narrow ? NarrowThumb : Thumb), where + "the ! is a thumb high");
                    check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
                }
            }
    check(paint(view(false, true)).corner.rect("corner.button").width() > paint(view(false, false)).corner.rect("corner.button").width(), "the words are tapped too");
    check(paint(view(true, false, false)).corner.rect("corner.words").isEmpty(), "no checkbox once there is nothing to turn off");
}

// The lowest place it has, with all its rows, on the page with the fewest: whole, and nothing too near another
void run()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (bool checkbox : {false, true})
        {
            const BugCornerView v = view(true, false, checkbox);
            const UiTargets at = paint(v, glass, InRun).corner;
            const std::string where = glass.name + ", in a run, " + std::to_string(v.rows.size()) + " rows: ";
            check(glass.room.at.contains(at.rect("corner.card")), where + "the whole menu");
            for (const BugCornerView::Row& r : v.rows) check(at.rect("corner.card").contains(at.rect("corner." + QString::fromStdString(r.key))), where + r.key + " is in it");
            if (glass.room.phone) check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
        }
    const BugCornerView v = view(true, false);
    check(BugCornerLook::GapOn(v, 1080) == BugCornerLook::Gap, "room enough: the rows stand as approved");
}

void shows()
{
    const QImage shut = paint(view(false, false)).picture, open = paint(view(true, false)).picture;
    check(shut != paint(view(false, true)).picture, "the words show");
    check(shut != open, "the open menu shows");
    BugCornerView v = view(true, false);
    v.rows.back().on = false;
    check(open != paint(v).picture, "the checkbox without its tick shows");
    for (int i = 0; i < int(v.rows.size()); i++)
    {
        v = view(true, false);
        v.picked = i;
        check(open != paint(v).picture, "what is picked shows: " + v.rows[i].key);
    }
}

void words()
{
    if (!art().whole()) return;
    const BugCornerView v = view(true, true);
    const int room = BugCornerLook::RowAt(v, 0).width() - 114 - 12;   // (a row's words stand 114 in)
    for (const BugCornerView::Row& r : v.rows)
    {
        check(UiText::Width(art(), r.label, UiType::Body) <= room, "fits its row: " + r.label.toStdString());
        check(UiText::Width(art(), r.sub, UiType::Note) <= room, "fits its row: " + r.sub.toStdString());
    }
    const int plate = BugCornerLook::Words.right() - BugCornerLook::Button.right() - 24;
    check(UiText::Width(art(), "FOUND AN ISSUE?", UiType::Body) <= plate, "the words fit beside the !");
    check(UiText::Width(art(), "Tell us about it here", UiType::Note) <= plate, "the small ones too");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    run();
    shows();
    words();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved ones
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        const Glass phone = PhoneGlasses(UiPage::Low).front();
        check(paint(view(false, true)).picture.save(dir + "/bug-words.png"), "the picture with the words is saved");
        check(paint(view(true, true)).picture.save(dir + "/bug-open.png"), "the open menu's is saved");
        check(paint(view(true, true), phone).picture.save(dir + "/bug-open-phone.png"), "the phone's is saved");
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
