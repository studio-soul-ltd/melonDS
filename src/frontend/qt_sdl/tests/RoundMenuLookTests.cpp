/*
    Duotone: the menu button, square in battle and round on a phone's map, and its battle menu in the new look (RoundMenuLook.h,
    DebugCardLook.h; Duotone docs/UI_LOOK_BUILD.md), alone, without a game behind them:
      - the button and every row have their place to tap, inside the window at every size; on a phone none too
        near another; the longest menu fits;
      - what a paint keeps is within what a screen may; a move on a phone redraws the menu alone;
      - the key's name at a row's right never runs into its words.

        cmake --build <build> --target duotone-roundlook-tests && [DUO_ROM=<ROM>] <build>/duotone-roundlook-tests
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
#include "RoundMenuLook.h"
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

RoundMenuView menu(bool phone, bool test)
{
    RoundMenuView v;
    v.open = true;
    v.phone = phone;
    v.card.title = "BATTLE MENU";
    v.card.close = phone;
    if (test) v.card.rows.push_back({"end", "END TEST BATTLE", "Back to where you were", phone ? "" : "B"});
    v.card.rows.push_back({"save", "SAVE DEBUG REPORT", "Keeps it on this device", phone ? "" : "F11"});
    v.card.rows.push_back({"log", "SAVE BATTLE LOG", "This battle, turn by turn", ""});
    if (test) v.card.rows.push_back({"capture", "CAPTURE FRAMES", "The next 2 seconds", phone ? "" : "F10"});
    v.card.picked = phone ? 0 : -1;
    return v;
}

struct Drawn { QImage picture; UiTargets targets; };

Drawn paint(const RoundMenuView& v, const Glass& on = WindowGlass({1920, 1080}))
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), v.rosa, d.targets, true);
    const UiPrompts tips([](int) { KeyBindings::Hint h; h.name = "M"; return h; }, {{{KeyBindings::Buttons + HK_DuotoneMenu}, "CLOSE"}});
    RoundMenuLook::Paint(page, v, tips);
    return d;
}

void taps()
{
    for (bool phone : {false, true})
        for (bool test : {false, true})
            for (const Glass& glass : AllGlasses(UiPage::Low))
            {
                if (glass.room.phone && !phone) continue;
                const RoundMenuView v = menu(phone, test);
                const UiTargets at = paint(v, glass).targets;
                const std::string where = std::string(phone ? "phone, " : "") + glass.name + ": ";
                QStringList names{"round.button", "round.card"};
                if (phone) names << "round.close";
                for (const DebugCard::Row& r : v.card.rows) names << "round." + r.key;
                for (const QString& name : names)
                {
                    const QRectF r = at.rect(name);
                    check(!r.isEmpty() && glass.room.at.contains(r), where + name.toStdString());
                    check(name == "round.card" || at.at(r.center()) == name, where + "a tap in the middle of " + name.toStdString());
                }
                if (phone) check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
                const QRectF card = at.rect("round.card");
                check(phone || card.top() > at.rect("round.button").bottom(), where + "the menu hangs under the button");
                check(at.at(QPointF(card.right() + 60 * glass.window().height() / PixelCanvas::High, card.center().y())).isEmpty(), where + "beside the menu is nothing");
            }
    RoundMenuView shut;
    const UiTargets battle = paint(shut).targets;
    check(battle.rect("round.button") == QRectF(30, 30, 104, 104) && battle.rect("round.card").isEmpty(), "in battle the button stands top left, alone");
    shut.stand = RoundMenuView::Stand::OverBox;
    check(paint(shut).targets.rect("round.button") == QRectF(30, 30, 72, 72), "over a box along the foot the map's round one stands top left");
    shut.stand = RoundMenuView::Stand::Map;
    check(paint(shut).targets.rect("round.button") == QRectF(1816, 976, 72, 72), "on a phone's map bottom right");
    check(paint(shut, WindowGlass({2340, 1080})).targets.rect("round.button").right() == 2340 - 32, "... in the corner of a wider one too");
    for (const Glass& glass : PhoneGlasses(UiPage::Low))
    {
        const RoundMenuView open = menu(true, false);
        shut.stand = RoundMenuView::Stand::Battle;
        check(paint(shut, glass).targets.rect("round.button") == paint(open, glass).targets.rect("round.button"), glass.name + ": the button stays as it is when its menu opens");
    }
}

void kept()
{
    for (bool phone : {false, true})
    {
        MenuPictures::ClearThisThread();
        paint(menu(phone, true));
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              "what it keeps is within what a screen may");
    }
    RoundMenuView v = menu(true, true), next = v, close = v;
    next.card.picked = 1;
    close.card.picked = -1;
    close.card.closePicked = true;
    const QImage a = paint(v).picture;
    check(a != paint(next).picture && a != paint(close).picture, "what is picked shows, CLOSE too");
    v.rosa = true;
    check(a != paint(v).picture, "in the player's colour");
}

void words()
{
    if (!art().whole()) return;
    for (bool phone : {false, true})
        for (const DebugCard::Row& r : menu(phone, true).card.rows)
        {
            const int dot = phone ? 3 : 2, room = 188 * dot;
            const UiType small = phone ? UiType::Body : UiType::Note, large = phone ? UiType::Large : UiType::Body;
            check(UiText::Width(art(), r.label, large) <= 190 * dot, "fits its row: " + r.label.toStdString());
            const int press = r.press.isEmpty() ? 0 : UiText::Width(art(), r.press, small) + 6 * dot;
            check(UiText::Width(art(), r.sub, small) + press <= room, "fits beside its key: " + r.sub.toStdString());
        }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    kept();
    words();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved ones
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        check(paint(menu(false, false)).picture.save(dir + "/round-battle.png"), "the picture is saved");
        check(paint(menu(false, true)).picture.save(dir + "/round-test.png"), "the test battle's is saved");
        check(paint(menu(true, false), PhoneGlasses(UiPage::Low).front()).picture.save(dir + "/round-phone.png"), "the phone's is saved");
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
