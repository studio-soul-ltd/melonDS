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
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "AccountFlow.h"
#include "AccountPageLook.h"
#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "TextAudit.h"
#include "TouchControls.h"
#include "UiText.h"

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

using AccountLook::Page;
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
    acts.seen = [](const QString&) {};
    AccountFlow flow(AccountPieces::Of("all"), acts);
    flow.standFor(UiFreshGuard::StandsMs);
    const auto tap = [&](const char* name) { flow.pressed(); flow.tap(name); };
    const auto is = [&](Account::Phase p) { now.phase = p; now.shown++; flow.see(now); flow.see(now); };
    const auto keep = [&](const char* name, Page page) {
        check(flow.page() == page, std::string("the page that came up is ") + name);
        all.push_back({name, flow.view({}, false, {}), flow.prompts()});
    };
    now.code = "KQTM";
    now.name = "route19_runner";
    flow.open();
    keep("0-checking", Page::Checking);
    is(Account::Phase::NotConnected);
    keep("1-age", Page::Age);
    flow.digit(1);
    flow.digit(6);
    keep("1-age-typed", Page::Age);
    flow.a();
    keep("3-offer", Page::Offer);
    is(Account::Phase::Waiting);
    keep("4-browser", Page::Browser);
    is(Account::Phase::Connected);
    flow.thankedNow(AccountFlow::Thanked::Saved);
    is(Account::Phase::Connected);
    keep("8-thanks-13", Page::Thanks);
    flow.a();
    keep("6-connected", Page::Connected);
    tap("play");
    keep("13-share-on", Page::ShareOn);
    flow.b();
    tap("choices");
    keep("6-choices", Page::Choices);
    flow.b();
    AccountMail mail = AccountMail::From(QJsonDocument::fromJson(R"({"gifts": [
        {"id": "welcome", "title": "Welcome gift", "pokemon": "welcome-eevee", "items": [{"id": 718, "count": 10}, {"id": 700, "count": 5}, {"id": 703, "count": 5}, {"id": 706, "count": 5}, {"id": 709, "count": 5}, {"id": 712, "count": 5}, {"id": 715, "count": 5}]},
        {"id": "1", "title": "New Year gift", "message": "A happy new year to you and your team!", "until": 1801396800, "items": [{"id": 718, "count": 5}, {"id": 1, "count": 1}]},
        {"id": "2", "title": "WWWWWWWWWWWWWWWWWWWWWWWW", "message": "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "until": 1801396800, "items": [{"id": 1, "count": 99}, {"id": 2, "count": 99}, {"id": 3, "count": 99}, {"id": 4, "count": 99}, {"id": 5, "count": 99}, {"id": 6, "count": 99}, {"id": 7, "count": 99}]}],
        "messages": [{"id": "m", "sent": 1798372800, "text": "Hi! I saw your report about the bridge on Route 4. It's fixed in the next update. If you're stuck there now, walk back to Castelia City and in again."}]})").object());
    for (auto& g : mail.gifts)
        for (auto& i : g.items) i.name = i.id == 718 ? "Small Candy" : i.id == 1 ? "Master Ball" : "Metal Coat Two";
    for (auto& m : mail.messages) m.lines = UiText::Wrap(art(), m.text, AccountLook::MessageWide(), UiType::Body);
    tap("gifts");
    keep("15-none", Page::Gifts);
    flow.b();
    flow.mailIs(mail);
    tap("gifts");
    keep("14-list", Page::Gifts);
    tap("mail.2");
    keep("7-gift-of-seven", Page::Gift);
    flow.b();
    flow.move(0, 1);
    flow.move(0, 1);
    keep("14-list-three-lines", Page::Gifts);
    tap("mail.3");
    keep("18-message", Page::Message);
    flow.b();
    using Can = AccountMail::Gift::Can;
    for (const auto& [can, name] : {std::pair(Can::Take, "7-gift-new-year"), std::pair(Can::NeedsUpdate, "16-update"), std::pair(Can::NoRoom, "17-room")})
    {
        mail.gifts[0].can = mail.gifts[1].can = can;
        flow.mailIs(mail);
        tap("mail.1");
        keep(name, Page::Gift);
        flow.b();
    }
    tap("mail.0");
    keep("7-welcome-no-room", Page::Gift);
    flow.b();
    mail.gifts[0].can = mail.gifts[1].can = Can::Take;
    flow.close();
    flow.open(false);
    is(Account::Phase::Connected);
    flow.mailIs(mail);
    for (const auto& [which, name] : {std::pair("mail.0", "7-welcome-no-saving"), std::pair("mail.1", "7-gift-no-saving")})
    {
        tap("gifts");
        tap(which);
        keep(name, Page::Gift);
        flow.b();
        flow.b();
    }
    flow.close();
    flow.open();
    is(Account::Phase::Connected);
    tap("gifts");
    mail.messages[0].lines = QStringList{"1", "2", "3", "4", "5", "6", "7"};
    flow.mailIs(mail);
    tap("mail.3");
    keep("18-message-long", Page::Message);
    flow.b();
    mail.gifts = {mail.gifts[0]};
    mail.gifts[0].can = Can::Take;
    mail.messages.clear();
    flow.mailIs(mail);
    flow.b();
    tap("gifts");
    keep("7-gift", Page::Gift);
    flow.b();
    tap("team");
    now.changeFailed = true;
    is(Account::Phase::Connected);
    now.changeFailed = false;
    keep("20-switch", Page::Connected);
    now.kept = false;
    is(Account::Phase::Connected);
    keep("19-once", Page::Once);
    now.kept = true;
    is(Account::Phase::Connected);
    tap("leave");
    keep("9-leaving", Page::Leaving);
    flow.close();
    now = {};
    flow.open();
    is(Account::Phase::Failed);
    keep("9-failed", Page::Failed);
    is(Account::Phase::NotConnected);
    flow.move(1, 0);
    flow.digit(9);
    flow.a();
    keep("2-young", Page::Young);
    flow.close();
    flow.open();
    is(Account::Phase::Connected);
    flow.digit(1);
    flow.digit(8);
    flow.a();
    keep("5-share", Page::Share);
    now.ended = Account::Ended::SignedOut;
    is(Account::Phase::NotConnected);
    keep("21-signed-out", Page::SignedOut);
    now.connectAgain = true;
    is(Account::Phase::NotConnected);
    keep("22-again", Page::Again);
    return all;
}

// A build without gifts: the pages that would speak of them
std::vector<Shown> withoutGifts()
{
    std::vector<Shown> all;
    Account::View now;
    now.name = "route19_runner";
    AccountFlow::Acts acts;
    const auto none = [] {};
    acts.visit = acts.connect = acts.openAgain = acts.cancel = acts.disconnect = acts.retry = acts.thanked = none;
    acts.change = [](Account::Switch, bool) {};
    acts.answered = [&] { now.questionsDone = true; now.shown++; };
    AccountFlow flow(AccountPieces::Of("sync_team,play_data,report_name,messages"), acts);
    flow.standFor(UiFreshGuard::StandsMs);
    const auto tap = [&](const char* name) { flow.pressed(); flow.tap(name); };
    const auto is = [&](Account::Phase p) { now.phase = p; now.shown++; flow.see(now); flow.see(now); };
    const auto keep = [&](const char* name, Page page) {
        check(flow.page() == page, std::string("without gifts, the page that came up is ") + name);
        all.push_back({std::string("nogifts-") + name, flow.view({}, false, "Nate"), flow.prompts()});
    };
    flow.open();
    is(Account::Phase::NotConnected);
    keep("age", Page::Age);
    flow.digit(1);
    flow.digit(8);
    flow.a();
    keep("offer", Page::Offer);
    is(Account::Phase::Connected);
    keep("share", Page::Share);
    tap("no");
    is(Account::Phase::Connected);
    keep("connected", Page::Connected);
    tap("gifts");
    keep("messages", Page::Gifts);
    flow.b();
    tap("play");
    keep("share-on", Page::ShareOn);
    flow.b();
    tap("leave");
    keep("leaving", Page::Leaving);
    now.connectAgain = true;
    is(Account::Phase::NotConnected);
    keep("again", Page::Again);
    return all;
}

struct Drawn { QImage picture; UiTargets targets; };

Drawn paint(const Shown& s, const Glass& on)
{
    const bool phone = on.room.phone;
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), false, d.targets, true);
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
    if (v.page == Page::Age) all << "place.0" << "place.1" << "up" << "down";
    const bool offer = v.page == Page::Offer;
    if (phone && (offer || v.page == Page::Share || v.page == Page::ShareOn)) all << "privacy";
    if (phone && offer) all << "terms";
    return all;
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    std::vector<Shown> all = pages();
    check(all.size() == 30, "every page came up (" + std::to_string(all.size()) + ")");
    for (Shown& s : withoutGifts()) all.push_back(std::move(s));
    const QString folder = qEnvironmentVariable("DUO_LOOK_PICTURES");
    const Glass desktop = WindowGlass({1920, 1080}), hand = PhoneGlasses(AccountLook::PhoneRows).front();
    std::vector<Glass> glasses = AllGlasses(AccountLook::PhoneRows);
    for (const QSize size : {QSize(1440, 900), QSize(1728, 1117)}) glasses.push_back(WindowGlass(size));
    for (const Shown& s : all)
        for (const Glass& glass : glasses)
        {
            const bool phone = glass.room.phone;
            const std::string at = s.name + ", " + glass.name + ": ";
            const Drawn d = paint(s, glass);
            for (const QString& n : names(s.view, phone))
            {
                const QRectF r = d.targets.rect("account." + n);
                check(!r.isEmpty() && glass.room.at.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r), at + n.toStdString() + " is there, inside the window");
                check(d.targets.at(r.center()) == "account." + n, at + n.toStdString() + " is what a tap in its middle finds");
            }
            // (in a window higher than 16:9 nothing slides away from the page to the window's edge; the arrows' room is a
            // finger's, on every glass another number of rows)
            const auto spread = [&](const Drawn& on) {
                const QRectF cross = on.targets.rect("account.cross"), arrow = on.targets.rect("account.arrow");
                QRectF all;
                for (const QString& n : names(s.view, phone))
                    if (n != "up" && n != "down") all |= on.targets.rect("account." + n);
                return all.height() / (arrow.x() - cross.x());
            };
            check(std::abs(spread(d) - spread(paint(s, phone ? hand : desktop))) < 0.05, at + "all of it keeps together");
            if (phone) check(d.targets.crowded().isEmpty(), at + "none too near another (" + d.targets.crowded().join(' ').toStdString() + ")");
            {
                QJsonArray texts, targets;
                TextAudit audit(texts, targets);
                paint(s, glass);
                bool whole = !texts.isEmpty();
                std::string cut;
                for (const QJsonValue& t : texts)
                    if (t["t"].toString().contains(QChar(0x2026))) { whole = false; cut += " " + t["t"].toString().toStdString(); }
                check(whole, at + "every word fits its line" + cut);
                if (!s.view.gifts)
                    for (const QJsonValue& t : texts)
                        for (const char* word : {"gift", "candies", "candy"}) check(!t["t"].toString().contains(word, Qt::CaseInsensitive), at + "no gifts here, and not a word about them: " + t["t"].toString().toStdString());
                if (s.view.page == Page::SignedOut)
                    for (const QJsonValue& t : texts) check(!t["t"].toString().contains("deleted"), at + "it never says that anything is deleted");
            }
            if (!folder.isEmpty() && (glass.name == desktop.name || glass.name == hand.name)) d.picture.save(QString("%1/account-%2-%3.png").arg(folder, QString::fromStdString(s.name), phone ? "phone" : "desktop"));
        }
    // What a page keeps, on a computer and on a phone (one page may not push its own pieces out)
    for (const Shown& s : all)
        for (const Glass& glass : {desktop, hand})
        {
            MenuPictures::ClearThisThread();
            paint(s, glass);
            const MenuPictures::Counts first = MenuPictures::ThisThread();
            paint(s, glass);
            const MenuPictures::Counts again = MenuPictures::ThisThread();
            const std::string at = s.name + ", " + glass.name + ": ";
            check(first.kept > 0 && first.kept <= PixelCanvas::MostPieces && qreal(first.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
                  at + std::to_string(first.kept) + " pieces are kept");
            check(again.made == first.made, at + "the same page again: nothing is drawn anew");
        }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
