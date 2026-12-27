/*
    Duotone: the account pages as an App screen (see AccountPage.h). GPL-3.0, like melonDS.
*/
#include "AccountPage.h"

#include <utility>

#include <QJsonArray>

#include "GameData.h"
#include "MenuGadgets.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "UiPage.h"

using namespace melonDS;

namespace
{
constexpr int SmallCandy = 718, MasterBall = 1;
constexpr int StatCandies[] = {700, 703, 706, 709, 712, 715};
constexpr const char* PageNames[] = {"checking", "age", "young", "offer", "browser", "share", "share_on", "connected", "choices", "gift", "thanks", "leaving", "failed"};
}

AccountPage::AccountPage(AppShellHost& host) : host(host), flow(pieces, acts()) {}

void AccountPage::use(std::unique_ptr<Account> theAccount, std::function<void(AccountFlow::Paper)> paper)
{
    account = std::move(theAccount);
    openPaper = std::move(paper);
}

const RomArt* AccountPage::look() const { return UiLook::For(UiLook::Screen::Account, TouchControls::PhoneLayout()); }

QString AccountPage::open(const QString& who)
{
    if (!account) return "this build has no account service";
#ifdef IRON_RELEASE
    if (!pieces.enough()) return "the account isn't ready yet";
#endif
    if (!look()) return "the account page is only there in the new look";
    pictures.smallCandy = GameData::ItemIcon(SmallCandy);
    pictures.masterBall = GameData::ItemIcon(MasterBall);
    for (size_t i = 0; i < pictures.candies.size(); i++) pictures.candies[i] = GameData::ItemIcon(StatCandies[i]);
    trainer = who;
    flow.open();
    host.redraw();
    return {};
}

// ---- what is asked of the account -------------------------------------------------------------------

void AccountPage::later(std::function<void(Account&)> what)
{
    Account* a = account.get();
    QMetaObject::invokeMethod(a, [a, what = std::move(what)] { what(*a); }, Qt::QueuedConnection);
}

AccountFlow::Acts AccountPage::acts()
{
    const auto plain = [this](void (Account::*action)()) { return [this, action] { later([action](Account& a) { (a.*action)(); }); }; };
    AccountFlow::Acts a;
    a.visit = plain(&Account::visit);
    a.connect = plain(&Account::connectAccount);
    a.openAgain = plain(&Account::openAgain);
    a.cancel = plain(&Account::cancel);
    a.disconnect = plain(&Account::disconnectAccount);
    a.retry = plain(&Account::retry);
    a.answered = plain(&Account::setQuestionsDone);
    a.thanked = plain(&Account::setThanksGiven);
    a.change = [this](Account::Switch s, bool on) { later([s, on](Account& to) { to.change(s, on); }); };
    a.read = [this](AccountFlow::Paper which) { later([open = openPaper, which](Account&) { open(which); }); };
    a.thank = [this](bool balls) { give(balls); };
    return a;
}

void AccountPage::give(bool balls)
{
    given = std::make_shared<Given>();
    const auto done = [to = given](AccountFlow::Thanked how) { to->how = int(how); };
    if (giver) giver(balls, done);
#ifndef IRON_RELEASE
    else done(AccountFlow::Thanked::Saved);   // (a developer's build with IRON_ACCOUNT_PIECES: said, and nothing is given)
#else
    else done(AccountFlow::Thanked::NotNow);
#endif
}

// ---- the shell --------------------------------------------------------------------------------------

bool AccountPage::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    if (given && given->how >= 0)   // (also when the page is closed: the marks are set all the same)
    {
        const auto how = AccountFlow::Thanked(given->how.load());
        given.reset();
        flow.thankedNow(how);
        host.redraw();
    }
    if (!isOpen()) return false;
    if (!look()) { close(); host.redraw(); return false; }
    flow.see(account->view());
    const auto down = [&](u32 button) { return (b.pressed & button) != 0; };
    const int dx = int(down(DsButton::Right)) - int(down(DsButton::Left)), dy = int(down(DsButton::Down)) - int(down(DsButton::Up));
    if (dx || dy) flow.move(dx, dy);
    if (down(DsButton::A)) flow.a();
    else if (down(DsButton::B)) flow.b();
    else if (down(DsButton::Y)) flow.y();
    if (const AccountLook::Page now = flow.page(); now != shown)
    {
        shown = now;
        targets.lost();   // (a finger that is down was meant for the page before)
    }
    host.redraw();
    return true;
}

bool AccountPage::press(QPoint at)
{
    targets.press(at);
    host.redraw();
    return true;
}

void AccountPage::drag(QPoint at)
{
    targets.drag(at);
    host.redraw();
}

void AccountPage::release(QPoint at, bool lost)
{
    const QString name = lost ? QString() : targets.lift(at);
    targets.lost();
    if (name.startsWith("account.")) flow.tap(name.mid(8));
    host.redraw();
}

bool AccountPage::key(int qtKey, const QString& text)
{
    if (!isOpen()) return false;
    const bool digit = text.size() == 1 && text[0] >= '0' && text[0] <= '9';
    if (qtKey == Qt::Key_Escape) flow.b();
    else if (!typing()) return false;
    else if (digit) flow.digit(text[0].unicode() - '0');
    else if (qtKey == Qt::Key_Backspace) flow.eraseDigit();
    else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) flow.a();
    else return false;
    host.redraw();
    return true;
}

void AccountPage::paint(QPainter& p, const AppView& v)
{
    const RomArt* art = look();
    if (!art) return;
    const QString finger = targets.pressed();
    UiPage page(p, TouchControls::PageArea(v.winW, v.winH), *art, host.game().rosa, targets, v.keeps(), v.phone ? AccountLook::PhoneRows : PixelCanvas::High);
    AccountLook::Paint(page, flow.view(finger.startsWith("account.") ? finger.mid(8) : QString(), v.phone, trainer), pictures,
                       UiPrompts([&](int a) { return host.controlHint(a); }, flow.prompts()));
}

// ---- tests ------------------------------------------------------------------------------------------

QJsonObject AccountPage::state() const
{
    if (!isOpen()) return QJsonObject{{"open", false}};
    const AccountLook::View v = flow.view({}, TouchControls::PhoneLayout(), trainer);
    QJsonArray rows, buttons;
    QJsonObject at;
    const auto place = [&](const QString& name) { at[name] = MenuGadgets::RectJson(targets.rect("account." + name)); };
    for (const AccountLook::Row& r : v.rows)
    {
        rows.append(QJsonObject{{"name", r.name}, {"on", r.on}});
        place(r.name);
    }
    for (const AccountLook::Button& b : v.buttons)
    {
        buttons.append(b.name);
        place(b.name);
    }
    for (const char* other : {"place.0", "place.1", "up", "down", "privacy", "terms", "cross", "arrow"})
        if (!targets.rect(QString("account.") + other).isEmpty()) place(other);
    return QJsonObject{{"open", true}, {"page", PageNames[int(v.page)]}, {"rows", rows}, {"buttons", buttons}, {"lit", v.lit}, {"targets", at},
                       {"promises", v.promises.size()}, {"code", v.code}, {"trainer", v.trainer}, {"candies", v.candies}, {"changing", account->view().changing}, {"crowded", targets.crowded().join(' ')}};
}

QString AccountPage::act(const QJsonObject& args)
{
    if (args.contains("open"))
    {
        if (args["open"].toBool()) return open(args["trainer"].toString());
        close();
    }
    if (args.contains("tap")) flow.tap(args["tap"].toString());
    host.redraw();
    return {};
}
