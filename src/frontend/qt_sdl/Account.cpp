/*
    Duotone: the player's account (see Account.h). GPL-3.0, like melonDS.
*/
#include "Account.h"

#include <algorithm>
#include <utility>

#include <QRegularExpression>

namespace
{
// Is what the store gave a session?
bool Session(const QByteArray& s)
{
    static const QRegularExpression form("\\A[0-9a-f]{64}\\z");
    return form.match(QString::fromLatin1(s)).hasMatch();
}

// A name for one line of a page: no line breaks or other signs without a shape, and an end to it
QString OneLine(QString s)
{
    for (QChar& c : s)
        if (!c.isPrint() && !c.isSurrogate()) c = ' ';
    return s.simplified().left(64);
}
}

Account::Account(Parts parts, QObject* parent)
    : QObject(parent), address(std::move(parts.address)), marks(std::move(parts.marks)), browse(std::move(parts.browse)), vault(std::move(parts.keys)),
      service(address.service, parts.limitMs), fetchMs(parts.fetchMs), limitMs(parts.limitMs), quietAgainMs(parts.quietAgainMs)
{
    now.questionsDone = marks->questionsDone();   // (the X menu's button shows it before anyone has asked the store)
    now.thanksGiven = marks->thanksGiven();
    pollTimer.setSingleShot(true);
    pollTimer.setInterval(parts.pollMs);
    connect(&pollTimer, &QTimer::timeout, this, [this] { poll(); });
}

Account::View Account::view() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return now;
}

void Account::here(std::function<void()> action) { QMetaObject::invokeMethod(this, std::move(action), Qt::AutoConnection); }

void Account::show(View next)
{
    next.connectAgain = unreadable && next.phase == Phase::NotConnected;
    next.questionsDone = marks->questionsDone();
    next.thanksGiven = marks->thanksGiven();
    next.shown = now.shown + 1;
    {
        std::lock_guard<std::mutex> lock(mutex);
        now = std::move(next);
    }
    if (changed) changed();
}

void Account::busy(Doing what)
{
    doing = what;
    View v;
    v.phase = Phase::Busy;
    show(v);
}

void Account::failed()
{
    View v;
    v.phase = Phase::Failed;
    show(v);
}

void Account::forget(Ended why)
{
    session.clear();
    unreadable = false;
    vault.forget();
    marks->setQuestionsDone(false);
    marks->setThanksGiven(false);
    marks->setPlayDataDay({});
    marks->setTeamSent({});
    unseen = quiet ? why : Ended::No;
    View v;
    v.ended = why;
    show(v);
}

void Account::connected(const AccountService::Me& me, View next)
{
    next.phase = Phase::Connected;
    next.name = OneLine(me.name);
    next.on = me.on;
    next.kept = kept;
    show(next);
}

// ---- is there an account? --------------------------------------------------------------------------

void Account::visit()
{
    here([this] {
        quiet = false;
        startVisit();
    });
}

void Account::startVisit()
{
    const Phase p = now.phase;
    if (p == Phase::Busy || p == Phase::Waiting || now.changing) return;
    visitedAt.start();
    busy(Doing::Visiting);
    if (session.isEmpty()) readStore();
    else askMe();
}

void Account::readStore()
{
    const int mine = ++reads;
    vault.read(this, [this, mine](const AccountKeys::Stored& stored) {
        if (reads != mine) return;
        reads++;
        unreadable = stored.unreadable;
        if (!Session(stored.session))
        {
            View v;
            v.ended = std::exchange(unseen, Ended::No);
            show(v);
            return;
        }
        session = stored.session;
        kept = true;
        askMe();
    });
    // (a store may wait for the player, or for ever: the page doesn't)
    QTimer::singleShot(limitMs, this, [this, mine] {
        if (reads != mine) return;
        reads++;
        failed();
    });
}

void Account::askMe()
{
    service.me(session, [this](const AccountService::Answer<AccountService::Me>& a) {
        if (a.kind == AccountService::Kind::Ok) connected(a.yes, View());
        else if (a.kind == AccountService::Kind::SignedOut) forget(Ended::SignedOut);
        else failed();
    });
}

// ---- signing in ------------------------------------------------------------------------------------

void Account::connectAccount()
{
    here([this] {
        if (!session.isEmpty() || (now.phase != Phase::NotConnected && now.phase != Phase::Failed)) return;
        // (the store didn't answer: there may be a session in it, whose place a new one would take)
        if (now.phase == Phase::Failed && doing == Doing::Visiting) { visit(); return; }
        quiet = false;
        unseen = Ended::No;
        busy(Doing::SigningIn);
        service.startSignin([this](const auto& a) { signinStarted(a); });
    });
}

void Account::signinStarted(const AccountService::Answer<AccountService::Signin>& a)
{
    if (a.kind != AccountService::Kind::Ok || !address.ownPage(a.yes.page)) { failed(); return; }
    secret = a.yes.secret;
    signinPage = a.yes.page;
    signinMs = std::clamp(a.yes.seconds, 0, 3600) * qint64(1000) + fetchMs;
    signinFor.start();
    View v;
    v.phase = Phase::Waiting;
    v.code = a.yes.code;
    show(v);
    browse(signinPage);
    pollTimer.start();
}

void Account::openAgain()
{
    here([this] { if (now.phase == Phase::Waiting) browse(signinPage); });
}

void Account::cancel()
{
    here([this] {
        if (now.phase != Phase::Waiting && !(now.phase == Phase::Busy && doing == Doing::SigningIn)) return;
        pollTimer.stop();
        service.drop();
        secret.clear();
        show(View());
    });
}

void Account::poll()
{
    service.pollSignin(secret, [this](const auto& a) { polled(a); });
}

void Account::polled(const AccountService::Answer<AccountService::Polled>& a)
{
    using Kind = AccountService::Kind;
    const bool waits = a.kind == Kind::Ok && a.yes.session.isEmpty();
    if (waits || a.kind == Kind::Later)   // (no answer: a train's tunnel, or a phone whose browser is in front)
    {
        if (signinFor.elapsed() < signinMs) pollTimer.start();
        else { secret.clear(); failed(); }
        return;
    }
    secret.clear();
    if (a.kind != Kind::Ok)
    {
        View v;
        v.ended = a.error == "refused" ? Ended::Cancelled : Ended::RanOut;
        show(v);
        return;
    }
    // (given once: if the app ends before the store has it, the player connects again)
    session = a.yes.session;
    kept = true;
    unreadable = false;
    saveSession();
    connected(a.yes.me, View());
}

void Account::saveSession()
{
    const auto answered = std::make_shared<bool>(false);
    vault.save(session, this, [this, answered, saved = session](bool ok) {
        *answered = true;
        isKept(saved, ok);
    });
    QTimer::singleShot(limitMs, this, [this, answered, saved = session] { if (!*answered) isKept(saved, false); });
}

void Account::isKept(const QByteArray& saved, bool yes)
{
    if (session != saved) return;   // (disconnected again already)
    kept = yes;
    if (now.phase != Phase::Connected) return;
    View v = now;
    v.kept = yes;
    show(v);
}

// ---- connected ------------------------------------------------------------------------------------

void Account::change(Switch s, bool on, int words)
{
    here([this, s, on, words] {
        if (now.phase != Phase::Connected || now.changing) return;
        View v = now;
        v.changing = true;
        v.changeFailed = false;
        show(v);
        service.change(session, s, on, words, [this, s, on](const AccountService::Answer<AccountService::Me>& a) {
            // (no answer: the service may have changed it all the same, so it is asked how things are)
            if (a.kind == AccountService::Kind::Later) service.me(session, [this, s, on](const auto& asked) { switched(s, on, asked); });
            else switched(s, on, a);
        });
    });
}

void Account::switched(Switch s, bool on, const AccountService::Answer<AccountService::Me>& a)
{
    if (a.kind == AccountService::Kind::SignedOut) { forget(Ended::SignedOut); return; }
    View v = now;   // (as it was: only the service's word moves a switch)
    v.changing = false;
    v.changeFailed = a.kind != AccountService::Kind::Ok || a.yes.on[s] != on;
    if (a.kind == AccountService::Kind::Ok) connected(a.yes, v);
    else show(v);
}

void Account::disconnectAccount()
{
    here([this] { if (now.phase == Phase::Connected && !now.changing) leave(); });
}

void Account::leave()
{
    busy(Doing::Leaving);
    service.disconnectAccount(session, [this](const AccountService::Answer<AccountService::Deleted>& a) {
        if (a.kind == AccountService::Kind::Ok) forget(Ended::Deleted);
        else if (a.kind == AccountService::Kind::SignedOut) forget(Ended::SignedOut);
        else failed();
    });
}

// ---- for the errands ------------------------------------------------------------------------------

Account::Line Account::line(Switch needs)
{
    using Way = Line::Way;
    if (!now.questionsDone) return {};
    const auto ask = [this] {
        quiet = true;
        startVisit();
        return Line{Way::Later, {}};
    };
    switch (now.phase)
    {
    case Phase::Busy: case Phase::Waiting: return {Way::Later, {}};
    case Phase::Connected:
        if (now.changing) return {Way::Later, {}};
        if (now.on[needs]) return {Way::Open, session};
        return {};
    case Phase::NotConnected: return visitedAt.isValid() ? Line{} : ask();
    case Phase::Failed: break;
    }
    if (doing != Doing::Visiting) return {};
    return visitedAt.elapsed() >= quietAgainMs ? ask() : Line{Way::Later, {}};
}

void Account::over(const QByteArray& which)
{
    // (a request of the account's own is under way: it finds out itself)
    if (now.phase != Phase::Connected || now.changing || which != session) return;
    forget(Ended::SignedOut);
    unseen = Ended::SignedOut;
}

void Account::lookAgain(const QByteArray& which)
{
    if (now.phase != Phase::Connected || now.changing || which != session) return;
    quiet = true;
    startVisit();
}

void Account::setQuestionsDone()
{
    here([this] {
        marks->setQuestionsDone(true);
        show(now);
    });
}

void Account::setThanksGiven()
{
    here([this] {
        marks->setThanksGiven(true);
        show(now);
    });
}

void Account::retry()
{
    here([this] {
        if (now.phase != Phase::Failed) return;
        switch (doing)
        {
        case Doing::Visiting: visit(); break;
        case Doing::SigningIn: connectAccount(); break;
        case Doing::Leaving: leave(); break;
        }
    });
}

// ---- gifts ----------------------------------------------------------------------------------------

template <class Yes>
AccountService::Done<Yes> Account::withSession(AccountService::Done<Yes> done)
{
    return [this, asked = session, done = std::move(done)](const AccountService::Answer<Yes>& a) {
        // (another one may be connected by now: that one is still good)
        if (a.kind == AccountService::Kind::SignedOut && session == asked) forget(Ended::SignedOut);
        done(a);
    };
}

void Account::gifts(const QString& save, AccountService::Done<AccountService::Gifts> done)
{
    if (now.phase != Phase::Connected) { done({AccountService::Kind::SignedOut, {}, {}}); return; }
    service.gifts(session, save, withSession(std::move(done)));
}

void Account::takeGift(const QString& save, const QString& id, const QString& period, AccountService::Done<AccountService::Gift> done)
{
    if (now.phase != Phase::Connected) { done({AccountService::Kind::SignedOut, {}, {}}); return; }
    service.takeGift(session, save, id, period, withSession(std::move(done)));
}

void Account::confirmGift(const QString& save, const QString& id, const QString& period, AccountService::Done<AccountService::Confirmed> done)
{
    if (now.phase != Phase::Connected) { done({AccountService::Kind::SignedOut, {}, {}}); return; }
    service.confirmGift(session, save, id, period, withSession(std::move(done)));
}
