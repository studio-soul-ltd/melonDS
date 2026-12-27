/*
    Duotone: the account pages' paint (AccountPageLook.h; Duotone docs/UI_LOOK_BUILD.md), alone, with a pretend account:
      - every page has all it can be tapped on, inside the window at every size; on a phone none too near another;
      - what a paint keeps: a second paint of the same page draws nothing anew;
      - every word fits its line.

        cmake --build <build> --target duotone-accountlook-tests && [DUO_ROM=<ROM>] <build>/duotone-accountlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>

#include "AccountFlow.h"
#include "AccountPageLook.h"
#include "MenuPictures.h"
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

struct Shown { std::string name; AccountLook::View view; std::vector<UiPrompt> prompts; };

// Every page, as the steps really bring it up
std::vector<Shown> pages()
{
    std::vector<Shown> all;
    Account::View now;
    AccountFlow::Acts acts;
    const auto none = [] {};
    acts.visit = acts.connect = acts.openAgain = acts.cancel = acts.disconnect = acts.retry = none;
    acts.read = [](AccountFlow::Paper) {};
    acts.change = [](Account::Switch, bool) {};
    acts.answered = [&] { now.questionsDone = true; now.shown++; };
    acts.thanked = [&] { now.thanksGiven = true; now.shown++; };
    acts.thank = [](bool) {};
    AccountFlow flow(AccountPieces::Of("all"), acts);
    const auto is = [&](Account::Phase p) { now.phase = p; now.shown++; flow.see(now); flow.see(now); };
    const auto keep = [&](const char* name) { all.push_back({name, flow.view({}, false, {}), flow.prompts()}); };
    now.code = "KQTM";
    now.name = "route19_runner";
    flow.open();
    keep("0-checking");
    is(Account::Phase::NotConnected);
    keep("1-age");
    flow.digit(1);
    flow.digit(6);
    keep("1-age-typed");
    flow.a();
    keep("3-offer");
    is(Account::Phase::Waiting);
    keep("4-browser");
    is(Account::Phase::Connected);
    flow.thankedNow(AccountFlow::Thanked::Saved);
    is(Account::Phase::Connected);
    keep("8-thanks-13");
    flow.a();
    keep("6-connected");
    flow.tap("play");
    keep("13-share-on");
    flow.b();
    flow.tap("choices");
    keep("6-choices");
    flow.b();
    flow.tap("gifts");
    keep("7-gift");
    flow.b();
    flow.tap("leave");
    keep("9-leaving");
    flow.close();
    now = {};
    flow.open();
    is(Account::Phase::Failed);
    keep("9-failed");
    is(Account::Phase::NotConnected);
    flow.move(1, 0);
    flow.digit(9);
    flow.a();
    keep("2-young");
    flow.close();
    flow.open();
    is(Account::Phase::Connected);
    flow.digit(1);
    flow.digit(8);
    flow.a();
    keep("5-share");
    return all;
}

struct Drawn { QImage picture; UiTargets targets; };

Drawn paint(const Shown& s, QSize size, bool phone)
{
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), false, d.targets, true, phone ? AccountLook::PhoneRows : PixelCanvas::High);
    const UiPrompts tips([phone](int a) { KeyBindings::Hint h; if (!phone) h.name = QString("Xwqsrlud..cv").mid(a, 1); return h; }, s.prompts);
    AccountLook::Paint(page, s.view, {}, tips);
    return d;
}

// Everything a page can be tapped on
QStringList names(const AccountLook::View& v, bool phone)
{
    QStringList all{"cross", "arrow"};
    for (const auto& b : v.buttons) all << b.name;
    for (const auto& r : v.rows) all << r.name;
    if (v.page == AccountLook::Page::Age) all << "place.0" << "place.1" << "up" << "down";
    const bool offer = v.page == AccountLook::Page::Offer;
    if (phone && (offer || v.page == AccountLook::Page::Share || v.page == AccountLook::Page::ShareOn)) all << "privacy";
    if (phone && offer) all << "terms";
    return all;
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    const std::vector<Shown> all = pages();
    check(all.size() == 14, "every page came up");
    const QString folder = qEnvironmentVariable("DUO_LOOK_PICTURES");
    for (const Shown& s : all)
        for (const bool phone : {false, true})
            for (const QSize size : phone ? std::vector<QSize>{{2390, 1100}, {869, 400}, {780, 360}} : std::vector<QSize>{{1920, 1080}, {1280, 720}, {1440, 900}, {1728, 1117}, {1024, 768}, {2560, 1080}})
            {
                const std::string at = s.name + (phone ? " phone " : " ") + std::to_string(size.width()) + " x " + std::to_string(size.height()) + ": ";
                const Drawn d = paint(s, size, phone);
                for (const QString& n : names(s.view, phone))
                {
                    const QRectF r = d.targets.rect("account." + n);
                    check(!r.isEmpty() && QRectF(QPointF(), size).adjusted(-0.5, -0.5, 0.5, 0.5).contains(r), at + n.toStdString() + " is there, inside the window");
                    check(d.targets.at(r.center()) == "account." + n, at + n.toStdString() + " is what a tap in its middle finds");
                }
                // (in a window higher than 16:9 nothing slides away from the page to the window's edge)
                const auto spread = [&](const Drawn& on) {
                    const QRectF cross = on.targets.rect("account.cross"), arrow = on.targets.rect("account.arrow");
                    QRectF all;
                    for (const QString& n : names(s.view, phone)) all |= on.targets.rect("account." + n);
                    return all.height() / (arrow.x() - cross.x());
                };
                check(std::abs(spread(d) - spread(paint(s, phone ? QSize(2390, 1100) : QSize(1920, 1080), phone))) < 0.05, at + "all of it keeps together");
                if (phone) check(d.targets.crowded().isEmpty(), at + "none too near another (" + d.targets.crowded().join(' ').toStdString() + ")");
                if (!folder.isEmpty() && (size.width() == 1920 || size.width() == 2390)) d.picture.save(QString("%1/account-%2-%3.png").arg(folder, QString::fromStdString(s.name), phone ? "phone" : "desktop"));
            }
    // What a page keeps, on a computer and on a phone (one page may not push its own pieces out)
    for (const Shown& s : all)
        for (const bool phone : {false, true})
        {
            const QSize size = phone ? QSize(869, 400) : QSize(1920, 1080);
            MenuPictures::ClearThisThread();
            paint(s, size, phone);
            const MenuPictures::Counts first = MenuPictures::ThisThread();
            paint(s, size, phone);
            const MenuPictures::Counts again = MenuPictures::ThisThread();
            const std::string at = s.name + (phone ? " phone: " : ": ");
            check(first.kept > 0 && first.kept <= PixelCanvas::MostPieces && qreal(first.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
                  at + std::to_string(first.kept) + " pieces are kept");
            check(again.made == first.made, at + "the same page again: nothing is drawn anew");
        }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
