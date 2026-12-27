/*
    Duotone: the player's account (see Account.h). GPL-3.0, like melonDS.
*/
#include "Account.h"

#include <algorithm>
#include <utility>

#include <QRegularExpression>

namespace
{
constexpr const char* SwitchNames[Account::Switches] = {"sync_team", "telemetry", "report_name", "may_message"};   // the service's
// A sign-in finished at the last moment can still be fetched for so long (docs/ACCOUNT_SYNC.md "Signing in")
constexpr qint64 FetchMs = 120 * 1000;

bool Token(const QString& s)
{
    static const QRegularExpression form("\\A[0-9a-f]{64}\\z");
    return form.match(s).hasMatch();
}

bool FourLetters(const QString& s)
{
    static const QRegularExpression form("\\A[A-Z]{4}\\z");
    return form.match(s).hasMatch();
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
      service(address.service, parts.limitMs)
{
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
    View v;
    v.ended = why;
    show(v);
}

void Account::connected(const QJsonObject& account, View next)
{
    next.phase = Phase::Connected;
    next.name = OneLine(account["name"].toString());
    const QJsonObject switches = account["switches"].toObject();
    for (int i = 0; i < Switches; i++) next.on[i] = switches[SwitchNames[i]].toBool();
    next.kept = kept;
    show(next);
}

// ---- is there an account? --------------------------------------------------------------------------

void Account::visit()
{
    here([this] {
        const Phase p = now.phase;
        if (p == Phase::Busy || p == Phase::Waiting || now.changing) return;
        busy(Doing::Visiting);
        if (!session.isEmpty()) { askMe(); return; }
        vault.read(this, [this](const AccountKeys::Stored& stored) {
            unreadable = stored.unreadable;
            if (!Token(QString::fromLatin1(stored.session))) { show(View()); return; }
            session = stored.session;
            kept = true;
            askMe();
        });
    });
}

void Account::askMe()
{
    service.me(session, [this](const AccountService::Answer& a) {
        if (a.kind == AccountService::Kind::Ok) connected(a.body, View());
        else if (a.kind == AccountService::Kind::SignedOut) forget(Ended::SignedOut);
        else failed();
    });
}

// ---- signing in ------------------------------------------------------------------------------------

void Account::connectAccount()
{
    here([this] {
        if (!session.isEmpty() || (now.phase != Phase::NotConnected && now.phase != Phase::Failed)) return;
        busy(Doing::SigningIn);
        service.startSignin([this](const AccountService::Answer& a) { signinStarted(a); });
    });
}

void Account::signinStarted(const AccountService::Answer& a)
{
    const QString token = a.body["secret"].toString(), code = a.body["code"].toString();
    const QUrl page(a.body["url"].toString(), QUrl::StrictMode);
    if (a.kind != AccountService::Kind::Ok || !Token(token) || !FourLetters(code) || !address.ownPage(page)) { failed(); return; }
    secret = token.toLatin1();
    signinPage = page;
    signinMs = std::clamp(a.body["expires_in"].toInt(), 0, 3600) * qint64(1000) + FetchMs;
    signinFor.start();
    View v;
    v.phase = Phase::Waiting;
    v.code = code;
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
    service.pollSignin(secret, [this](const AccountService::Answer& a) { polled(a); });
}

void Account::polled(const AccountService::Answer& a)
{
    using Kind = AccountService::Kind;
    const bool waits = a.kind == Kind::Ok && a.status == 202;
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
        v.ended = a.body["error"].toString() == "refused" ? Ended::Cancelled : Ended::RanOut;
        show(v);
        return;
    }
    const QString token = a.body["session"].toString();
    if (!Token(token)) { failed(); return; }
    // (given once: if the app ends before the store has it, the player connects again)
    session = token.toLatin1();
    kept = true;
    unreadable = false;
    vault.save(session, this, [this, saved = session](bool ok) {
        if (session != saved) return;   // (disconnected again already)
        kept = ok;
        if (now.phase != Phase::Connected) return;
        View v = now;
        v.kept = ok;
        show(v);
    });
    connected(a.body, View());
}

// ---- connected ------------------------------------------------------------------------------------

void Account::change(Switch s, bool on)
{
    here([this, s, on] {
        if (now.phase != Phase::Connected || now.changing) return;
        View v = now;
        v.changing = true;
        v.changeFailed = false;
        show(v);
        service.change(session, {{SwitchNames[s], on}}, [this](const AccountService::Answer& a) {
            if (a.kind == AccountService::Kind::Ok) { connected(a.body, View()); return; }
            if (a.kind == AccountService::Kind::SignedOut) { forget(Ended::SignedOut); return; }
            View v = now;   // (as it was: only the service's yes moves a switch)
            v.changing = false;
            v.changeFailed = true;
            show(v);
        });
    });
}

void Account::disconnectAccount()
{
    here([this] { if (now.phase == Phase::Connected && !now.changing) leave(); });
}

void Account::leave()
{
    busy(Doing::Leaving);
    service.disconnectAccount(session, [this](const AccountService::Answer& a) {
        if (a.kind == AccountService::Kind::Ok) forget(Ended::Deleted);
        else if (a.kind == AccountService::Kind::SignedOut) forget(Ended::SignedOut);
        else failed();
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
