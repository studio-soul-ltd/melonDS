/*
    Duotone: the account pages as an App screen (see AccountPage.h). GPL-3.0, like melonDS.
*/
#include "AccountPage.h"

#include <algorithm>
#include <utility>

#include <QJsonArray>

#include "AccountCards.h"
#include "GameData.h"
#include "MenuGadgets.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "UiPage.h"
#include "UiText.h"

using namespace melonDS;

namespace
{
constexpr int Eevee = 133;
constexpr const char* PageNames[] = {"checking", "age", "young", "offer", "browser", "share", "share_on", "connected", "choices", "gifts", "gift", "message", "thanks", "leaving", "failed", "once", "signed_out", "again"};
}

AccountPage::AccountPage(AppShellHost& host) : host(host), flow(pieces, acts()) {}

void AccountPage::use(std::unique_ptr<Account> theAccount, std::function<void(AccountFlow::Paper)> paper, Locked locked)
{
    account = std::move(theAccount);
    openPaper = std::move(paper);
    AccountErrands::Parts parts;
    parts.version = DUOTONE_APP_VERSION;
    parts.pictures.draw = AccountCards::Draw;
    parts.messages = [this, locked = std::move(locked)](std::vector<AccountMail::Message> waiting) {
        locked([&] {
            AccountMail now = mail;
            now.messages = std::move(waiting);
            setMail(std::move(now));
        });
    };
    errands = std::make_unique<AccountErrands>(*account, pieces, std::move(parts));
}

void AccountPage::reportSent(const QString& id)
{
    if (errands) errands->reportSent(id);
}

void AccountPage::playing(const AccountTeam& team)
{
    if (errands) errands->playing(team);
}

bool AccountPage::wantsTeam() const
{
    if (!errands || !(pieces.has(AccountPiece::PlayData) || pieces.has(AccountPiece::SyncTeam))) return false;
    return account->view().questionsDone;
}

const RomArt* AccountPage::look() const { return UiLook::For(UiLook::Screen::Account, TouchControls::PhoneLayout()); }

QString AccountPage::whyNot() const
{
    if (!account) return "this build has no account service";
#ifdef IRON_RELEASE
    if (!pieces.any()) return "the account isn't ready yet";
#endif
    if (!look()) return "the account page is only there in the new look";
    return {};
}

AccountDoor AccountPage::door() const
{
    if (!whyNot().isEmpty()) return {};
    const Account::View v = account->view();
    if (v.connectAgain) return {true, false, "Please connect again", {}};
    if (v.phase == Account::Phase::Connected) return {true, true, "Connected: ", v.name};
    if (v.questionsDone) return {true, true, "Connected", {}};
    return {true, false, pieces.has(AccountPiece::Receive) ? "Connect for free gifts (optional)" : "Connect your Discord (optional)", {}};
}

QString AccountPage::open(const QString& who, bool saves)
{
    if (const QString why = whyNot(); !why.isEmpty()) return why;
    for (int id : {AccountLook::SmallCandy, AccountLook::MasterBall}) pictures.items[id] = GameData::ItemIcon(id);
    trainer = who;
    flow.open(saves);
    errands->opened();
    setMail(mail);   // (its words need the look's letters, which weren't there before)
    host.redraw();
    return {};
}

void AccountPage::setMail(AccountMail now)
{
    mail = std::move(now);
    for (AccountMail::Gift& g : mail.gifts)
        for (AccountMail::Item& i : g.items)
        {
            i.name = GameData::ItemName(i.id);
            pictures.items[i.id] = GameData::ItemIcon(i.id);
        }
    if (const RomArt* art = look())
        for (AccountMail::Message& m : mail.messages) m.lines = UiText::Wrap(*art, m.text, AccountLook::MessageWide(), UiType::Body);
    flow.mailIs(mail);
    host.redraw();
}

// The welcome gift's Pokemon, from the player's own game
void AccountPage::loadPictures(const AppFrame& f)
{
    if (flow.page() != AccountLook::Page::Gift || !pictures.eevee.isNull()) return;
    const melonDS::NDSCart::CartCommon* cart = f.nds ? f.nds->GetNDSCart() : nullptr;
    if (!cart || !cart->GetROM()) return;
    PokeSprite sprites;
    sprites.setRom(cart->GetROM(), cart->GetROMLength());
    PokeSprite::Anim front, back;
    if (sprites.render(Eevee, 0, false, true, false, front, back)) pictures.eevee = PokeSprite::Picture(front, 1);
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
    a.seen = [this](const QString& id) {
        mail.messages.erase(std::remove_if(mail.messages.begin(), mail.messages.end(), [&](const auto& m) { return m.id == id; }), mail.messages.end());
        errands->seen(id);
    };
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

bool AccountPage::buttons(const AppFrame& f, u32&, const AppButtons& b)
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
    loadPictures(f);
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
    flow.pressed();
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
    const QRectF area = TouchControls::PageArea(v.winW, v.winH);
    UiPage page(p, v.phone ? UiRoom::Phone(area, AccountLook::PhoneRows) : UiRoom(area), *art, host.game().rosa, targets, v.keeps());
    AccountLook::Paint(page, flow.view(finger.startsWith("account.") ? finger.mid(8) : QString(), v.phone, trainer), pictures,
                       UiPrompts([&](int a) { return host.controlHint(a); }, flow.prompts()));
}

// ---- tests ------------------------------------------------------------------------------------------

QJsonObject AccountPage::state() const
{
    if (!isOpen()) return QJsonObject{{"open", false}};
    const AccountLook::View v = flow.view({}, TouchControls::PhoneLayout(), trainer);
    QJsonArray rows, buttons, locked;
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
        if (b.locked) locked.append(b.name);
        place(b.name);
    }
    for (const char* other : {"place.0", "place.1", "up", "down", "privacy", "terms", "cross", "arrow"})
        if (!targets.rect(QString("account.") + other).isEmpty()) place(other);
    return QJsonObject{{"open", true}, {"page", PageNames[int(v.page)]}, {"rows", rows}, {"buttons", buttons}, {"locked", locked}, {"lit", v.lit}, {"targets", at},
                       {"promises", v.promises.size()}, {"code", v.code}, {"trainer", v.trainer}, {"help", v.help}, {"said", v.lines.join(' ')}, {"eevee", !pictures.eevee.isNull()}, {"candies", v.candies}, {"changing", account->view().changing}, {"crowded", targets.crowded().join(' ')}};
}

QString AccountPage::act(const QJsonObject& args)
{
    if (args.contains("open"))
    {
        if (args["open"].toBool()) return open(args["trainer"].toString(), args["saves"].toBool(true));
        close();
    }
    if (args.contains("mail")) setMail(AccountMail::From(args["mail"].toObject()));
    if (args.contains("stand_for")) flow.standFor(args["stand_for"].toInt());
    if (args.contains("tap")) { flow.pressed(); flow.tap(args["tap"].toString()); }
    host.redraw();
    return {};
}
