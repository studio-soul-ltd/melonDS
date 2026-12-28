/*
    Duotone: the player's account, the unit tests (Account.h; Duotone docs/ACCOUNT_CLIENT.md):
      - the address: all three or none, https only;
      - against the service's own code (DUO_ACCOUNT_STANDIN = Duotone's tools/sync/standin/standin.js, run with node): sign
        in, cancel at Discord, the switches, a start with the session from the store, signed out on another device,
        Disconnect;
      - against one that goes wrong on purpose (a small server in here): no answer, too slow, without an end, 429, 5xx, a
        hotel's login page, answers with something missing or to another request, a page in the browser that isn't the
        service's, an answer after a cancel, a sign-in nobody finishes, two actions at once;
      - gifts: the three requests, against both;
      - what is written to the log holds no session, secret, name or address;
      - the store: one that says no, one that takes its time; with --keys this system's own, under a name of the test's,
        deleted at the end.

        cmake --build <build> --target duotone-account-tests && <build>/duotone-account-tests [--keys]
        (Duotone: make emulator-account-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. No browser opens: the test is the browser.
    GPL-3.0, like melonDS.
*/
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include "Account.h"

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincred.h>
#endif

using Phase = Account::Phase;

namespace
{
int g_checks = 0, g_failed = 0;

bool check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return true;
    g_failed++;
    printf("FAIL: %s\n", what.c_str());
    fflush(stdout);
    return false;
}

// Until `ready`, the events going on; false after ten seconds
bool until(const std::function<bool()>& ready, int ms = 10000)
{
    QElapsedTimer t;
    t.start();
    while (!ready())
    {
        if (t.elapsed() > ms) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

void pass(int ms) { until([] { return false; }, ms); }

const QString TokenA(64, 'a'), TokenB(64, 'b');

// ---- parts of the test's own -----------------------------------------------------------------------

struct Shelf   // what the pretend store holds, for the test to look at (another thread writes it)
{
    std::mutex mutex;
    QByteArray session;
    std::atomic<bool> refuses{false}, unreadable{false};
    std::atomic<bool> stuck{false};   // it waits (for the player's password, say) until this is off
    QByteArray refused;               // it says no to this one session. Set before the store is used
    int slowMs = 0;
    std::atomic<int> saves{0}, forgets{0};   // how many are through
    QByteArray get() { std::lock_guard<std::mutex> lock(mutex); return session; }
    void set(const QByteArray& s) { std::lock_guard<std::mutex> lock(mutex); session = s; }
};

class TestKeys : public AccountKeys
{
public:
    explicit TestKeys(std::shared_ptr<Shelf> shelf) : shelf(std::move(shelf)) {}
    bool save(const QByteArray& s) override { wait(); if (shelf->refuses || s == shelf->refused) return false; shelf->set(s); shelf->unreadable = false; shelf->saves++; return true; }
    Stored read() override { wait(); return shelf->unreadable ? Stored{{}, true} : Stored{shelf->get()}; }
    void forget() override { wait(); shelf->set({}); shelf->forgets++; }

private:
    void wait() const
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(shelf->slowMs));
        while (shelf->stuck) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::shared_ptr<Shelf> shelf;
};

struct Marks { bool questions = false, thanks = false; };

class TestMarks : public AccountMarks
{
public:
    explicit TestMarks(std::shared_ptr<Marks> m) : m(std::move(m)) {}
    bool questionsDone() const override { return m->questions; }
    void setQuestionsDone(bool done) override { m->questions = done; }
    bool thanksGiven() const override { return m->thanks; }
    void setThanksGiven(bool given) override { m->thanks = given; }

private:
    std::shared_ptr<Marks> m;
};

AccountAddress AddressOf(const QString& service)
{
    return *AccountAddress::Parse(("service = " + service + "\nprivacy = https://example.test/privacy\nterms = https://example.test/terms\n").toUtf8());
}

// A game: the account with the test's store, settings and browser
struct Game
{
    std::shared_ptr<Shelf> shelf = std::make_shared<Shelf>();
    std::shared_ptr<Marks> marks = std::make_shared<Marks>();
    std::vector<QUrl> opened;
    std::unique_ptr<Account> account;
    int fetchMs = 120 * 1000;   // from the next start()

    explicit Game(const QString& service, int limitMs = 3000) : service(service), limitMs(limitMs) { start(); }

    // The app starts (again): only the store and the settings are left
    void start()
    {
        account.reset();
        account = std::make_unique<Account>(Account::Parts{AddressOf(service), std::make_unique<TestKeys>(shelf), std::make_unique<TestMarks>(marks),
                                                           [this](const QUrl& u) { opened.push_back(u); }, 30, limitMs, fetchMs});
    }
    Account* operator->() const { return account.get(); }
    Account::View view() const { return account->view(); }
    bool comesTo(Phase p) const { return until([&] { return view().phase == p; }); }
    bool isGone() const { return until([&] { return shelf->get().isEmpty(); }) && !marks->questions && !marks->thanks; }

private:
    QString service;
    int limitMs;
};

// ---- the address -----------------------------------------------------------------------------------

void address()
{
    const auto parse = [](const char* s) { return AccountAddress::Parse(s); };
    const char* good = "service = https://account.example\r\nprivacy=https://example.test/privacy\nterms = https://example.test/terms";
    check(parse(good) && parse(good)->service == QUrl("https://account.example"), "address: three lines are read");
    check(!parse(""), "address: an empty file: no account");
    check(!parse("service = https://a.example\nprivacy = https://a.example/p"), "address: without the terms: no account");
    check(!parse("service = https://a.example\nterms = https://a.example/t"), "address: without the privacy page: no account");
    check(!parse("privacy = https://a.example/p\nterms = https://a.example/t"), "address: without the service: no account");
    check(!parse("service = http://a.example\nprivacy = https://a.example/p\nterms = https://a.example/t"), "address: http: no account");
    check(!parse("service = https://me:pw@a.example\nprivacy = https://a.example/p\nterms = https://a.example/t"), "address: a name in it: no account");
    check(!parse("service = https://a.example\nprivacy = file:///etc/passwd\nterms = https://a.example/t"), "address: a file as a page: no account");
    const AccountAddress a = *parse(good);
    check(a.ownPage(QUrl("https://account.example/connect/1")), "address: a page of the service's own");
    check(a.ownPage(QUrl("https://account.example:443/connect/1")), "address: ... also with https' own port written out");
    for (const char* other : {"https://account.example.evil.test/", "http://account.example/", "https://account.example:8443/", "https://x@account.example/", "file:///account.example", ""})
        check(!a.ownPage(QUrl(other)), std::string("address: not a page of the service's own: ") + other);
    QTemporaryDir dir;
    check(!AccountAddress::Find(dir.path()), "address: no file: no account");
    QFile f(dir.filePath("account_service.txt"));
    if (f.open(QIODevice::WriteOnly)) f.write(good);
    f.close();
    check(AccountAddress::Find(dir.path()).has_value(), "address: the bundle's file is found");
}

// ---- a service that goes wrong on purpose ----------------------------------------------------------

struct Reply
{
    int status = 200;
    QByteArray body;
    bool silent = false;          // takes the request and says nothing
    QByteArray head = {};         // more header lines
    bool cut = false;             // the line breaks in the middle
    bool held = false;            // comes when the test says release()
    int dripMs = 0;               // a byte at a time, so long apart
    bool endless = false;         // the body, then more and more
};

class Broken : public QTcpServer
{
public:
    std::map<QByteArray, std::vector<Reply>> says;   // "GET /v1/me" -> its answers in turn, the last for good
    std::vector<QByteArray> heard;                   // the whole requests
    std::vector<std::function<void()>> held;
    void release() { for (const auto& say : held) say(); held.clear(); }

    Broken()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = nextPendingConnection())
            {
                connect(s, &QTcpSocket::readyRead, s, [this, s, all = QByteArray()]() mutable { all += s->readAll(); if (whole(all)) { answer(s, all); all.clear(); } });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
    QString url() const { return QString("http://127.0.0.1:%1").arg(serverPort()); }
    int count(const QByteArray& what) const { int n = 0; for (const QByteArray& h : heard) n += h.startsWith(what + " "); return n; }

private:
    static bool whole(const QByteArray& all)
    {
        const qsizetype end = all.indexOf("\r\n\r\n");
        if (end < 0) return false;
        const auto m = QRegularExpression("content-length: (\\d+)", QRegularExpression::CaseInsensitiveOption).match(QString::fromLatin1(all.left(end)));
        return all.size() >= end + 4 + (m.hasMatch() ? m.captured(1).toInt() : 0);
    }
    void answer(QTcpSocket* s, const QByteArray& all)
    {
        heard.push_back(all);
        const QList<QByteArray> first = all.left(all.indexOf("\r\n")).split(' ');
        std::vector<Reply>& left = says[first.value(0) + " " + first.value(1)];
        const Reply r = left.empty() ? Reply{404, "{\"error\": \"not found\"}"} : left.front();
        if (left.size() > 1) left.erase(left.begin());
        if (r.silent) return;
        // (the game may have hung up by then)
        if (r.held) held.push_back([this, s = QPointer<QTcpSocket>(s), r] { if (s) say(s, r); });
        else say(s, r);
    }
    void say(QTcpSocket* s, const Reply& r)
    {
        s->write("HTTP/1.1 " + QByteArray::number(r.status) + " X\r\nConnection: close\r\n" + r.head
                 + (r.status == 204 || r.endless ? QByteArray() : "Content-Length: " + QByteArray::number(r.body.size()) + "\r\n") + "\r\n");
        if (r.endless)
        {
            s->write(r.body);
            const auto more = [s] { if (s->bytesToWrite() < 1 << 20) s->write(QByteArray(1 << 20, ' ')); };
            connect(s, &QTcpSocket::bytesWritten, s, more);
            more();
        }
        else if (r.dripMs)
        {
            auto* t = new QTimer(s);
            connect(t, &QTimer::timeout, s, [s, left = r.body]() mutable {
                s->write(left.left(1));
                left.remove(0, 1);
                if (left.isEmpty()) s->disconnectFromHost();
            });
            t->start(r.dripMs);
        }
        else
        {
            s->write(r.cut ? r.body.left(r.body.size() / 2) : r.body);
            s->disconnectFromHost();
        }
    }
};

QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

const QByteArray SignedOut = "{\"error\": \"signed out\"}", Html = "<!doctype html><title>Welcome to the hotel</title>";

Reply Me(bool team = false, const QString& name = "route19_runner")
{
    return {200, json({{"name", name}, {"switches", QJsonObject{{"sync_team", team}, {"telemetry", false}, {"report_name", false}, {"may_message", false}}}})};
}

Reply Signin(const Broken& b, QJsonObject other = {})
{
    QJsonObject o{{"url", b.url() + "/connect/1"}, {"secret", TokenB}, {"code", "KQTM"}, {"expires_in", 600}};
    for (auto it = other.begin(); it != other.end(); ++it) o[it.key()] = it.value();
    return {201, json(o)};
}

Reply Session(const QString& session = TokenA)
{
    QJsonObject o = QJsonDocument::fromJson(Me().body).object();
    o["session"] = session;
    return {200, json(o)};
}

const Reply Waits{202, "{\"state\": \"waiting\"}"};

struct Trouble { const char* name; Reply reply; };

// An account's answer with one switch missing
Reply HalfMe()
{
    QJsonObject o = QJsonDocument::fromJson(Me().body).object(), switches = o["switches"].toObject();
    switches.remove("may_message");
    o["switches"] = switches;
    return {200, json(o)};
}

// Answers that are no request's yes, and say nothing about the session
std::vector<Trouble> troubles()
{
    return {{"no answer in time", {200, {}, true}},
            {"429", {429, "{\"error\": \"too often\"}"}},
            {"500", {500, "{\"error\": \"something went wrong\"}"}},
            {"503 without a body", {503, {}}},
            {"a hotel's page, 200", {200, Html}},
            {"a hotel's page, 401", {401, Html}},
            {"a proxy's own 401", {401, "{\"error\": \"proxy login\"}"}},
            {"a hotel's page, 403", {403, Html}},
            {"sent elsewhere", {302, "{\"error\": \"x\"}", false, "Location: http://127.0.0.1:1/login\r\n"}},
            {"the line breaks", {200, Me().body, false, {}, true}},
            {"200 with something else", {200, "{\"x\": 1}"}},
            {"200 with an error", {200, "{\"error\": \"x\"}"}},
            {"an account with a switch missing", HalfMe()},
            {"an account without a name", {200, "{\"switches\": {\"sync_team\": true, \"telemetry\": true, \"report_name\": true, \"may_message\": true}}"}}};
}

// A game that was connected before, against `b`
std::unique_ptr<Game> connectedTo(Broken& b)
{
    auto g = std::make_unique<Game>(b.url(), 300);
    g->shelf->set(TokenA.toLatin1());
    g->marks->questions = g->marks->thanks = true;
    b.says["GET /v1/me"] = {Me()};
    (*g)->visit();
    check(g->comesTo(Phase::Connected), "(connected)");
    return g;
}

bool keepsAll(const Game& g) { pass(20); return g.shelf->get() == TokenA.toLatin1() && g.marks->questions && g.marks->thanks; }

void unreachable()
{
    for (const Trouble& t : troubles())
    {
        const std::string name = t.name;
        {
            Broken b;
            Game g(b.url(), 300);
            g.shelf->set(TokenA.toLatin1());
            g.marks->questions = g.marks->thanks = true;
            b.says["GET /v1/me"] = {t.reply, Me()};
            g->visit();
            check(g.comesTo(Phase::Failed) && keepsAll(g), name + " at a visit: says so, keeps everything");
            g->connectAccount();
            pass(50);
            check(g.view().phase == Phase::Failed && b.count("POST /v1/signin") == 0, name + ": there is a session, so no second sign-in");
            g->retry();
            check(g.comesTo(Phase::Connected), name + ": the next try connects");
            check(b.heard.back().contains("Bearer " + TokenA.toLatin1()), name + ": ... with the same session");
        }
        {
            Broken b;
            auto g = connectedTo(b);
            b.says["PATCH /v1/me"] = {t.reply, Me(true)};
            (*g)->change(Account::SyncTeam, true);
            check(g->view().changing, name + ": a switch on its way");
            check(until([&] { return !g->view().changing; }), name + ": ... ends");
            const Account::View v = g->view();
            check(v.phase == Phase::Connected && v.changeFailed && !v.on[Account::SyncTeam] && keepsAll(*g), name + " at a switch: it stays as it was, and says so");
            (*g)->change(Account::SyncTeam, true);
            check(until([&] { return g->view().on[Account::SyncTeam]; }) && !g->view().changeFailed, name + ": the switch again: on");
        }
        {
            Broken b;
            auto g = connectedTo(b);
            b.says["DELETE /v1/me"] = {t.reply, {204, {}}};
            (*g)->disconnectAccount();
            check(g->comesTo(Phase::Failed) && keepsAll(*g), name + " at Disconnect: says so, still connected");
            (*g)->retry();
            check(g->comesTo(Phase::NotConnected) && g->isGone() && g->view().ended == Account::Ended::Deleted, name + ": Disconnect again: deleted");
            check(b.count("DELETE /v1/me") == 2, name + ": ... it was asked twice");
        }
        {
            Broken b;
            Game g(b.url(), 300);
            b.says["POST /v1/signin"] = {t.reply, Signin(b)};
            b.says["POST /v1/signin/poll"] = {t.reply, Waits, t.reply, Session()};
            g->connectAccount();
            check(g.comesTo(Phase::Failed) && g.opened.empty(), name + " at Connect: says so, opens nothing");
            g->retry();
            check(g.comesTo(Phase::Connected), name + " while waiting: it asks on, and connects");
            check(until([&] { return g.shelf->get() == TokenA.toLatin1(); }), name + ": ... and the store has the session");
        }
    }
    // A yes, but another request's
    for (const Trouble& t : {Trouble{"200 with the account", Me(true)}, Trouble{"202", Waits}, Trouble{"201", {201, "{\"x\": 1}"}}})
    {
        Broken b;
        auto g = connectedTo(b);
        b.says["DELETE /v1/me"] = {t.reply};
        (*g)->disconnectAccount();
        check(g->comesTo(Phase::Failed) && keepsAll(*g), std::string(t.name) + " at Disconnect: not deleted, keeps everything");
    }
    for (const Trouble& t : {Trouble{"204", {204, {}}}, Trouble{"202", Waits}, Trouble{"201", {201, Me().body}}})
    {
        Broken b;
        auto g = connectedTo(b);
        b.says["GET /v1/me"] = {Me(true)};
        (*g)->visit();
        check(until([&] { return g->view().on[Account::SyncTeam]; }), "(a switch is on)");
        b.says["GET /v1/me"] = {t.reply};
        b.says["PATCH /v1/me"] = {t.reply};
        (*g)->change(Account::Telemetry, true);
        check(until([&] { return !g->view().changing; }) && g->view().changeFailed && g->view().on[Account::SyncTeam] && !g->view().name.isEmpty(), std::string(t.name) + " at a switch: the others stay as they were");
        (*g)->visit();
        check(g->comesTo(Phase::Failed) && keepsAll(*g), std::string(t.name) + " at a visit: says so, keeps everything");
    }
    Broken gone;
    Game g(gone.url(), 300);
    g.shelf->set(TokenA.toLatin1());
    gone.close();
    g->visit();
    check(g.comesTo(Phase::Failed) && g.shelf->get() == TokenA.toLatin1(), "nobody there: says so, keeps the session");
}

// A switch whose answer got lost: the service is asked how things are
void lostAnswer()
{
    Broken b;
    auto g = connectedTo(b);
    b.says["PATCH /v1/me"] = {{200, {}, true}};
    b.says["GET /v1/me"] = {Me(true)};
    (*g)->change(Account::SyncTeam, true);
    check(until([&] { return g->view().on[Account::SyncTeam]; }) && !g->view().changing && !g->view().changeFailed, "a switch's answer lost, but it is on: shown on");
    b.says["GET /v1/me"] = {{401, SignedOut}};
    (*g)->change(Account::SyncTeam, false);
    check(g->comesTo(Phase::NotConnected) && g->isGone() && g->view().ended == Account::Ended::SignedOut, "... and signed out meanwhile: that");
}

// What the requests promise, whatever the service does
void requests()
{
    {
        Broken b, elsewhere;
        elsewhere.says["GET /v1/me"] = {Me()};
        Game g(b.url(), 1000);
        g.shelf->set(TokenA.toLatin1());
        for (int status : {301, 302, 303, 307, 308})
        {
            b.says["GET /v1/me"] = {{status, "{}", false, "Location: " + elsewhere.url().toLatin1() + "/v1/me\r\n"}};
            g->visit();
            check(g.comesTo(Phase::Failed) && elsewhere.heard.empty(), "sent elsewhere, " + std::to_string(status) + ": nobody there hears of the session");
        }
    }
    {
        Broken b;
        Game g(b.url(), 300);
        g.shelf->set(TokenA.toLatin1());
        Reply slow = Me();
        slow.dripMs = 20;   // (some three seconds, never still for long)
        b.says["GET /v1/me"] = {slow};
        g->visit();
        check(g.comesTo(Phase::Failed), "an answer a byte at a time: given up when the time is over");
    }
    {
        Broken b;
        Game g(b.url(), 8000);
        g.shelf->set(TokenA.toLatin1());
        Reply more = Me();
        more.endless = true;
        b.says["GET /v1/me"] = {more};
        g->visit();
        check(until([&] { return g.view().phase == Phase::Failed; }, 4000), "an answer without an end: given up long before the time is over");
    }
    {
        Broken b;
        auto g = connectedTo(b);
        Reply sweet = Me();
        sweet.head = "Set-Cookie: who=me; Path=/\r\n";
        b.says["GET /v1/me"] = {sweet};
        (*g)->visit();
        check(until([&] { return b.count("GET /v1/me") == 2; }) && g->comesTo(Phase::Connected), "(a cookie came)");
        (*g)->visit();
        check(until([&] { return b.count("GET /v1/me") == 3; }) && g->comesTo(Phase::Connected), "(once more)");
        check(!b.heard.back().toLower().contains("\r\ncookie:"), "a cookie isn't kept");
    }
    {
        Broken b;
        auto g = connectedTo(b);
        b.says["PATCH /v1/me"] = {{200, Me(true).body, false, {}, false, true}};
        (*g)->change(Account::SyncTeam, true);
        check(until([&] { return b.held.size() == 1; }), "(a switch is on its way)");
        (*g)->change(Account::Telemetry, true);
        (*g)->visit();
        (*g)->disconnectAccount();
        pass(100);
        check(b.count("PATCH /v1/me") == 1 && b.count("GET /v1/me") == 1 && b.count("DELETE /v1/me") == 0 && g->view().changing, "while a switch is on its way nothing else is asked");
        b.release();
        check(until([&] { return g->view().on[Account::SyncTeam]; }) && !g->view().on[Account::Telemetry], "... and it alone is changed");
    }
    {
        Broken b;
        auto g = connectedTo(b);
        b.says["GET /v1/me"] = {{200, {}, true}};
        (*g)->visit();
        check(until([&] { return b.count("GET /v1/me") == 2; }), "(asked)");
        g->account.reset();   // (the app ends during a request: a crash here fails the whole run)
        pass(50);
    }
}

void signedOut()
{
    const Reply over{401, SignedOut};
    {
        Broken b;
        auto g = connectedTo(b);
        b.says["GET /v1/me"] = {over};
        (*g)->visit();
        check(g->comesTo(Phase::NotConnected) && g->isGone() && g->view().ended == Account::Ended::SignedOut, "signed out, at a visit: the session and both marks are gone, and why");
        (*g)->visit();
        check(g->comesTo(Phase::NotConnected) && b.count("GET /v1/me") == 2 && g->view().ended == Account::Ended::No, "signed out: the next visit asks nothing, and has nothing to tell");
    }
    {
        Broken b;
        auto g = connectedTo(b);
        b.says["PATCH /v1/me"] = {over};
        (*g)->change(Account::Telemetry, true);
        check(g->comesTo(Phase::NotConnected) && g->isGone() && g->view().ended == Account::Ended::SignedOut, "signed out, at a switch: the same");
    }
    {
        Broken b;
        auto g = connectedTo(b);
        b.says["DELETE /v1/me"] = {over};
        (*g)->disconnectAccount();
        check(g->comesTo(Phase::NotConnected) && g->isGone() && g->view().ended == Account::Ended::SignedOut, "signed out, at Disconnect: the same, and never \"deleted\"");
    }
}

// ---- gifts -----------------------------------------------------------------------------------------

using Kind = AccountService::Kind;
const QString SaveA = QString(31, '0') + "a", SaveB = QString(31, '0') + "b";

// The answer to one of the account's gift requests; {} when none came
template <class Yes, class Ask>
std::optional<AccountService::Answer<Yes>> answerTo(const Ask& ask)
{
    const auto a = std::make_shared<std::optional<AccountService::Answer<Yes>>>();
    ask([a](const AccountService::Answer<Yes>& said) { check(!*a, "gifts: one answer to a request"); *a = said; });
    until([&] { return a->has_value(); }, 3000);
    return *a;
}
auto listFor(const Game& g, const QString& save)
{
    return answerTo<AccountService::Gifts>([&](const auto& done) { g->gifts(save, done); });
}
auto take(const Game& g, const QString& save, const QString& id, const QString& period = "")
{
    return answerTo<AccountService::Gift>([&](const auto& done) { g->takeGift(save, id, period, done); });
}
auto confirm(const Game& g, const QString& save, const QString& id, const QString& period = "")
{
    return answerTo<AccountService::Confirmed>([&](const auto& done) { g->confirmGift(save, id, period, done); });
}

QJsonObject GiftJson(const QJsonObject& other = {})
{
    QJsonObject o{{"id", "7"}, {"title", "Snow"}, {"message", "Merry Christmas"}, {"items", QJsonArray{QJsonObject{{"id", 1}, {"count", 2}}}},
                  {"pokemon", QJsonValue::Null}, {"monthly", true}, {"until", 1800000000}, {"period", "2027-01"}, {"state", "new"}};
    for (auto it = other.begin(); it != other.end(); ++it) o[it.key()] = it.value();
    return o;
}
Reply List(const QJsonArray& gifts) { return {200, json({{"gifts", gifts}, {"roles_known", false}})}; }

void giftRequests()
{
    const QByteArray list = "GET /v1/gifts?save=" + SaveA.toLatin1(), takes = "POST /v1/gifts/7/take", confirms = "POST /v1/gifts/7/confirm";
    for (const Trouble& t : troubles())
    {
        const std::string name = t.name;
        Broken b;
        auto g = connectedTo(b);
        b.says[list] = b.says[takes] = b.says[confirms] = {t.reply};
        const auto l = listFor(*g, SaveA);
        const auto k = take(*g, SaveA, "7", "2027-01");
        const auto c = confirm(*g, SaveA, "7", "2027-01");
        check(l && l->kind == Kind::Later && k && k->kind == Kind::Later && c && c->kind == Kind::Later, name + " at a gift's three requests: no answer yet");
        check(g->view().phase == Phase::Connected && keepsAll(*g), name + ": ... still connected");
    }
    {
        Broken b;
        auto g = connectedTo(b);
        b.says[list] = {List({GiftJson(), GiftJson({{"id", "welcome"}, {"period", ""}, {"pokemon", "welcome-eevee"}, {"until", QJsonValue::Null}, {"state", "unfinished"}, {"more", 1}})})};
        const auto l = listFor(*g, SaveA);
        if (check(l && l->kind == Kind::Ok && l->yes.gifts.size() == 2 && !l->yes.rolesKnown, "gifts: the list"))
        {
            const AccountService::Gift &a = l->yes.gifts[0], &w = l->yes.gifts[1];
            check(a.id == "7" && a.period == "2027-01" && a.title == "Snow" && a.message == "Merry Christmas" && a.items.size() == 1 && a.items[0].id == 1
                      && a.items[0].count == 2 && a.pokemon.isEmpty() && a.until == 1800000000 && !a.unfinished, "gifts: all of a gift");
            check(w.id == "welcome" && w.period.isEmpty() && w.pokemon == "welcome-eevee" && !w.until && w.unfinished, "gifts: ... of the welcome gift");
        }
        check(b.heard.back().contains("Bearer " + TokenA.toLatin1()), "gifts: asked with the session");
        // One that can't be is no gift, and a list with it isn't one of the service's
        for (const QJsonObject& wrong : {QJsonObject{{"id", "../me"}}, QJsonObject{{"id", ""}}, QJsonObject{{"id", QString(24, '1')}}, QJsonObject{{"period", "January"}},
                                         QJsonObject{{"period", QJsonValue::Null}}, QJsonObject{{"items", "x"}}, QJsonObject{{"items", QJsonArray{1}}}, QJsonObject{{"state", "gone"}}})
        {
            b.says[list] = {List({GiftJson(), GiftJson(wrong)})};
            const auto bad = listFor(*g, SaveA);
            check(bad && bad->kind == Kind::Later, "gifts: a list with " + json(wrong).toStdString() + " is none");
        }
        b.says[takes] = {{200, json(GiftJson({{"items", QJsonArray{QJsonObject{{"id", 1}, {"count", 3}}}}}))}};
        const auto k = take(*g, SaveA, "7", "2027-01");
        check(k && k->kind == Kind::Ok && k->yes.items.size() == 1 && k->yes.items[0].count == 3, "gifts: taken, as the service gives it");
        const QByteArray sent = b.heard.back();
        check(QJsonDocument::fromJson(sent.mid(sent.indexOf("\r\n\r\n") + 4)).object() == QJsonObject{{"save", SaveA}, {"period", "2027-01"}}, "gifts: ... asked for this save and month");
        for (const QJsonObject& other : {QJsonObject{{"id", "8"}}, QJsonObject{{"period", "2027-02"}}})
        {
            b.says[takes] = {{200, json(GiftJson(other))}};
            const auto bad = take(*g, SaveA, "7", "2027-01");
            check(bad && bad->kind == Kind::Later, "gifts: another gift than the one asked for isn't taken");
        }
        b.says[confirms] = {{200, "{}"}};
        const auto c = confirm(*g, SaveA, "7", "2027-01");
        check(c && c->kind == Kind::Later, "gifts: only 204 confirms");
        // The session is over: said here, and forgotten
        b.says[takes] = {{401, SignedOut}};
        const auto over = take(*g, SaveA, "7", "2027-01");
        check(over && over->kind == Kind::SignedOut && g->view().ended == Account::Ended::SignedOut && g->isGone(), "gifts: a session that is over is forgotten");
        const auto none = listFor(*g, SaveA);
        check(none && none->kind == Kind::SignedOut && b.count(list) == 9, "gifts: without an account nothing is asked");
    }
}

void signinOddities()
{
    const std::vector<std::pair<const char*, QJsonObject>> wrong = {{"a page that isn't the service's", {{"url", "https://evil.test/connect/1"}}},
                                                                   {"a file as the page", {{"url", "file:///etc/hosts"}}},
                                                                   {"no page", {{"url", QJsonValue()}}},
                                                                   {"a code that isn't four letters", {{"code", "KQT<b>"}}},
                                                                   {"no secret", {{"secret", ""}}}};
    for (const auto& [name, other] : wrong)
    {
        Broken b;
        Game g(b.url());
        b.says["POST /v1/signin"] = {Signin(b, other)};
        g->connectAccount();
        check(g.comesTo(Phase::Failed) && g.opened.empty(), std::string("Connect, ") + name + ": nothing opens");
    }
    {
        Broken b;
        Game g(b.url());
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {Waits, {410, "{\"error\": \"over\"}"}};
        g->connectAccount();
        check(g.comesTo(Phase::Waiting) && g.view().code == "KQTM", "the four letters are the service's");
        check(g.comesTo(Phase::NotConnected) && g.view().ended == Account::Ended::RanOut, "it ran out: not connected, and why");
    }
    {
        Broken b;
        Game g(b.url());
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {{200, {}, true}};   // (the answer is on its way when the player cancels)
        g->connectAccount();
        check(g.comesTo(Phase::Waiting), "(waiting)");
        until([&] { return b.count("POST /v1/signin/poll") > 0; });
        g->openAgain();
        check(g.opened.size() == 2 && g.opened[0] == g.opened[1], "Open again: the same page once more");
        g->cancel();
        check(g.view().phase == Phase::NotConnected, "Cancel: not connected at once");
        const int asked = b.count("POST /v1/signin/poll");
        pass(150);
        check(b.count("POST /v1/signin/poll") == asked && g.view().phase == Phase::NotConnected && g.shelf->get().isEmpty(), "Cancel: nobody asks any more");
        g->openAgain();
        check(g.opened.size() == 2, "Cancel: Open again does nothing");
    }
    {
        Broken b;
        Game g(b.url());
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {{200, json({{"session", "short"}, {"name", "x"}})}, {200, json({{"session", TokenA}})}, {410, "{\"error\": \"over\"}"}};
        g->connectAccount();
        check(g.comesTo(Phase::NotConnected) && b.count("POST /v1/signin/poll") == 3 && g.shelf->get().isEmpty(), "a session that is none, or without its account, isn't kept");
    }
    {
        Broken b;
        Game g(b.url());
        Reply late = Session();
        late.held = true;
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {late};
        g->connectAccount();
        check(until([&] { return b.held.size() == 1; }), "(the answer is on its way)");
        g->cancel();
        check(g.view().phase == Phase::NotConnected, "(cancelled)");
        b.release();
        pass(150);
        check(g.view().phase == Phase::NotConnected && g.shelf->get().isEmpty() && g.shelf->saves == 0, "Cancel, and then the session comes: not connected, and nothing is stored");
    }
    {
        Broken b;
        Game g(b.url());
        g.fetchMs = 200;
        g.start();
        b.says["POST /v1/signin"] = {Signin(b, {{"expires_in", 0}})};
        b.says["POST /v1/signin/poll"] = {Waits};
        g->connectAccount();
        check(g.comesTo(Phase::Waiting) && g.comesTo(Phase::Failed), "a sign-in nobody finishes: the waiting ends");
        const int asked = b.count("POST /v1/signin/poll");
        pass(150);
        check(asked > 1 && b.count("POST /v1/signin/poll") == asked, "... and nobody asks any more");
    }
    {
        Broken b;
        auto g = connectedTo(b);
        b.says["GET /v1/me"] = {Me(false, "two\nlines\t" + QString(200, 'x'))};
        (*g)->visit();
        check(until([&] { return g->view().name.startsWith("two lines x"); }) && g->view().name.size() == 64, "a name is one line, and ends");
    }
}

void stores()
{
    {
        Broken b;
        Game g(b.url());
        g.shelf->refuses = true;
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {Session()};
        b.says["GET /v1/me"] = {Me()};
        g->connectAccount();
        check(g.comesTo(Phase::Connected) && until([&] { return !g.view().kept; }), "a store that says no: connected, and it says it won't last");
        g->visit();
        check(g.comesTo(Phase::Connected) && !g.view().kept, "... still at the next visit");
        b.says["PATCH /v1/me"] = {Me(true)};
        g->change(Account::SyncTeam, true);
        check(until([&] { return g.view().on[Account::SyncTeam]; }) && !g.view().kept, "... a switch works as ever");
        g.start();
        g->visit();
        check(g.comesTo(Phase::NotConnected), "... and the next start isn't connected");
    }
    {
        Broken b;
        Game g(b.url());
        g.shelf->slowMs = 300;
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {Session()};
        b.says["DELETE /v1/me"] = {{204, {}}};
        g->connectAccount();
        check(g.comesTo(Phase::Connected) && g.shelf->get().isEmpty(), "a slow store: connected before it has the session");
        g->disconnectAccount();
        check(g.comesTo(Phase::NotConnected), "(disconnected)");
        check(until([&] { return g.shelf->saves == 1 && g.shelf->forgets == 1; }), "(both are through)");
        check(g.shelf->get().isEmpty() && g.view().phase == Phase::NotConnected, "saved late, then forgotten: in that order");
    }
    {
        Broken b;
        auto g = std::make_unique<Game>(b.url());
        g->shelf->slowMs = 300;
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {Session()};
        (*g)->connectAccount();
        check(g->comesTo(Phase::Connected), "(connected)");
        g->account.reset();
        check(g->shelf->get() == TokenA.toLatin1(), "the app ends right after: the session is saved first");
    }
    {
        // The first session's save fails late, when the second is connected already
        Broken b;
        Game g(b.url());
        g.shelf->refused = TokenA.toLatin1();
        g.shelf->stuck = true;
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {Session(TokenA), Session(TokenB)};
        b.says["DELETE /v1/me"] = {{204, {}}};
        g->connectAccount();
        check(g.comesTo(Phase::Connected), "(connected)");
        g->disconnectAccount();
        check(g.comesTo(Phase::NotConnected), "(disconnected)");
        g->connectAccount();
        check(g.comesTo(Phase::Connected), "(connected again)");
        bool saidNo = false;
        g->onChange([&] { saidNo |= !g.view().kept; });
        g.shelf->stuck = false;
        check(until([&] { return g.shelf->saves == 1; }), "(the second is saved)");
        pass(50);
        check(!saidNo && g.view().kept && g.shelf->get() == TokenB.toLatin1(), "the store's no to an earlier session says nothing about this one");
    }
    {
        Broken b;
        Game g(b.url());
        g.shelf->set("not a session\r\nX: y");
        g->visit();
        check(g.comesTo(Phase::NotConnected) && b.heard.empty(), "something else in the store: not connected, and it isn't sent");
    }
    {
        Broken b;
        Game g(b.url(), 200);
        g.shelf->set(TokenA.toLatin1());
        g.shelf->stuck = true;
        b.says["GET /v1/me"] = {Me()};
        g->visit();
        check(g.comesTo(Phase::Failed), "a store that waits for ever: the page doesn't");
        g.shelf->stuck = false;
        pass(50);
        check(g.view().phase == Phase::Failed && b.heard.empty(), "... its late answer changes nothing");
        g->retry();
        check(g.comesTo(Phase::Connected), "... and the next try connects");
    }
    {
        Broken b;
        Game g(b.url(), 200);
        g->visit();
        check(g.comesTo(Phase::NotConnected), "(nothing stored)");
        pass(100);
        g.shelf->stuck = true;
        QElapsedTimer t;
        t.start();
        g->visit();
        check(g.comesTo(Phase::Failed) && t.elapsed() >= 190, "each visit gives the store its whole time");
        g.shelf->stuck = false;
    }
    {
        // Connect after the store didn't answer: there may be a session in it
        Broken b;
        Game g(b.url(), 200);
        g.shelf->set(TokenA.toLatin1());
        g.shelf->stuck = true;
        b.says["GET /v1/me"] = {Me()};
        g->visit();
        check(g.comesTo(Phase::Failed), "(the store doesn't answer)");
        g->connectAccount();
        check(g.comesTo(Phase::Failed) && b.heard.empty(), "Connect then: the store is asked first, and no sign-in starts");
        g.shelf->stuck = false;
        g->connectAccount();
        check(g.comesTo(Phase::Connected) && b.count("POST /v1/signin") == 0 && g.view().kept, "... it answers: connected with the session it had");
    }
    {
        // The store stops answering when the new session is to be saved
        Broken b;
        Game g(b.url(), 200);
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {Session()};
        g->visit();
        check(g.comesTo(Phase::NotConnected), "(nothing stored)");
        g.shelf->stuck = true;
        g->connectAccount();
        check(g.comesTo(Phase::Connected) && until([&] { return !g.view().kept; }, 2000), "a save without an answer: connected, and it says it may not last");
        g.shelf->stuck = false;
        check(until([&] { return g.view().kept; }, 2000) && g.shelf->get() == TokenA.toLatin1(), "... saved after all: it lasts");
        pass(250);
        check(g.view().kept, "... and that stays so");
    }
    {
        // A Mac after an update: the entry is there, and the new version can't read it
        Broken b;
        auto g = connectedTo(b);
        g->shelf->unreadable = true;
        g->start();
        const auto asksAgain = [&] {
            const Account::View v = g->view();
            return v.phase == Phase::NotConnected && v.connectAgain && v.ended == Account::Ended::No;
        };
        (*g)->visit();
        check(until(asksAgain) && keepsAll(*g), "a session that can't be read: \"connect again\", the entry and both marks stay");
        b.says["POST /v1/signin"] = {Signin(b)};
        b.says["POST /v1/signin/poll"] = {Waits};
        (*g)->connectAccount();
        check(g->comesTo(Phase::Waiting), "(waiting)");
        (*g)->cancel();
        check(asksAgain() && keepsAll(*g), "... after a Cancel too");
        b.says["POST /v1/signin/poll"] = {Session()};
        (*g)->connectAccount();
        check(g->comesTo(Phase::Connected) && until([&] { return g->shelf->saves == 1; }) && g->marks->questions && g->marks->thanks, "... connected again: no question and no thank-you comes twice");
        g->start();
        (*g)->visit();
        check(g->comesTo(Phase::Connected), "... and the next start is connected");
        b.says["DELETE /v1/me"] = {{204, {}}};
        (*g)->disconnectAccount();
        check(g->comesTo(Phase::NotConnected) && !g->view().connectAgain && g->isGone(), "... a Disconnect after it: gone as ever");
    }
    {
        Broken b;
        Game g(b.url());
        g.shelf->slowMs = 200;
        g->visit();
        g.account.reset();   // (the store's answer finds nobody: a crash here fails the whole run)
        pass(300);
    }
    {
        Broken b;
        auto g = connectedTo(b);
        std::thread([&] { (*g)->visit(); }).join();   // (the emulator thread: a controller's button)
        check(until([&] { return b.count("GET /v1/me") == 2; }) && g->comesTo(Phase::Connected), "an action from another thread is done");
    }
}

// Has this Windows session a Credential Manager at all? One signed in to with an ssh key has none (error 1312). Asked with an
// entry of its own, so the store under test isn't what says so
bool noLogonSession()
{
#ifdef Q_OS_WIN
    std::wstring name = L"Duotone account test: is there a store?", who = L"nobody";
    BYTE blob[] = {'x'};
    CREDENTIALW c{};
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = name.data();
    c.UserName = who.data();
    c.CredentialBlob = blob;
    c.CredentialBlobSize = sizeof(blob);
    c.Persist = CRED_PERSIST_SESSION;
    if (!CredWriteW(&c, 0)) return GetLastError() == ERROR_NO_SUCH_LOGON_SESSION;
    CredDeleteW(name.c_str(), CRED_TYPE_GENERIC, 0);
#endif
    return false;
}

void realKeys()
{
    if (noLogonSession())
    {
        printf("skipped: --keys: no logon session here (ssh)\n");
        return;
    }
    const QString entry = QString("Duotone account test %1").arg(QCoreApplication::applicationPid());
    const auto keys = AccountKeys::System(entry);
    const auto nothing = [&] { const AccountKeys::Stored s = keys->read(); return s.session.isEmpty() && !s.unreadable; };
    check(nothing(), "this system's store: nothing under a new name");
    check(keys->save(TokenA.toLatin1()), "... it takes the session");
    check(AccountKeys::System(entry)->read().session == TokenA.toLatin1(), "... and gives it back");
    check(keys->save(TokenB.toLatin1()) && keys->read().session == TokenB.toLatin1(), "... another in its place");
    keys->forget();
    check(nothing(), "... and forgets it");
}

// ---- the service's own code ------------------------------------------------------------------------

// The player's browser: follows the pages as a player would click them
struct Browser
{
    QNetworkAccessManager net;

    QByteArray get(const QUrl& url, const QByteArray* form = nullptr)
    {
        QNetworkRequest r(url);
        r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        r.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
        QNetworkReply* reply = form ? net.post(r, *form) : net.get(r);
        until([&] { return reply->isFinished(); });
        reply->deleteLater();
        return reply->readAll();
    }
    // The service's page, Continue, then Authorize or Cancel at the pretend Discord -> the first page's text
    QString signin(const QUrl& url, const char* choice)
    {
        const QString page = QString::fromUtf8(get(url));
        const QString nonce = QRegularExpression("name=\"nonce\" value=\"([0-9a-f]+)\"").match(page).captured(1);
        const QByteArray form = "nonce=" + nonce.toLatin1();
        const QString discord = QString::fromUtf8(get(url, &form));
        const QString href = QRegularExpression(QString("href=\"([^\"]+)\">%1<").arg(choice)).match(discord).captured(1).replace("&amp;", "&");
        check(!nonce.isEmpty() && !href.isEmpty(), std::string("(the browser's way to ") + choice + ")");
        get(QUrl(href));
        return page;
    }
};

int freePort()
{
    QTcpServer s;
    s.listen(QHostAddress::LocalHost);
    return s.serverPort();
}

void realService(const QString& script)
{
    const int port = freePort();
    QProcess node;
    node.setProcessChannelMode(QProcess::MergedChannels);
    node.start("node", {script, "--port", QString::number(port)});
    QByteArray said;
    if (!check(until([&] { said += node.readAll(); return said.contains("stand-in:") || node.state() == QProcess::NotRunning; }, 20000) && said.contains("stand-in:"),
               "the service's stand-in starts (node 24 or later): " + said.toStdString()))
        return;
    const QString url = QString("http://127.0.0.1:%1").arg(port);
    Browser browser;
    Game g(url);

    g->visit();
    check(g.comesTo(Phase::NotConnected), "service: a first visit: not connected");
    g->connectAccount();
    check(g.comesTo(Phase::Waiting) && g.opened.size() == 1, "service: Connect: the browser opens, the game waits");
    browser.signin(g.opened.back(), "Cancel");
    check(g.comesTo(Phase::NotConnected) && g.view().ended == Account::Ended::Cancelled, "service: Cancel at Discord: not connected, and why");

    const auto signIn = [&](Game& game) {
        game->connectAccount();
        check(game.comesTo(Phase::Waiting), "(waiting)");
        const QString code = game.view().code;
        const QString page = browser.signin(game.opened.back(), "Authorize");
        QString letters = page;
        letters.remove(QRegularExpression("<[^>]*>|\\s"));
        check(code.size() == 4 && letters.contains(code), "service: the browser's page shows the same four letters");
        return game.comesTo(Phase::Connected);
    };
    check(signIn(g), "service: Authorize: connected");
    Account::View v = g.view();
    check(v.name == "route19_runner" && v.kept, "service: with the player's name");
    check(v.on == std::array<bool, Account::Switches>{}, "service: every switch is off");
    check(until([&] { return g.shelf->get().size() == 64; }), "service: the store has the session");

    for (int i = 0; i < Account::Switches; i++)
    {
        g->change(Account::Switch(i), true);
        check(until([&] { return g.view().on[i]; }), "service: switch " + std::to_string(i) + ": on");
    }
    g->change(Account::Telemetry, false);
    check(until([&] { return !g.view().changing; }) && g.view().on == std::array<bool, Account::Switches>{true, false, true, true}, "service: one off again, the others stay");

    g.start();
    g->visit();
    check(g.comesTo(Phase::Connected) && g.view().on == std::array<bool, Account::Switches>{true, false, true, true}, "service: the next start: still connected, the switches as they were");

    Game other(url);
    check(signIn(other), "service: a second device connects");
    other->disconnectAccount();
    check(other.comesTo(Phase::NotConnected) && other.view().ended == Account::Ended::Deleted, "service: Disconnect there: deleted");
    check(until([&] { return other.shelf->get().isEmpty(); }), "service: ... its store is empty");
    g.marks->questions = g.marks->thanks = true;
    g->visit();
    check(g.comesTo(Phase::NotConnected) && g.isGone() && g.view().ended == Account::Ended::SignedOut, "service: ... and this one is signed out");

    check(signIn(g) && g.view().on == std::array<bool, Account::Switches>{}, "service: connected again: every switch is off again");
    g->disconnectAccount();
    check(g.comesTo(Phase::NotConnected) && g.isGone() && g.view().ended == Account::Ended::Deleted, "service: Disconnect");

    // The welcome gift: two saves, one gets it
    check(signIn(g), "service: connected once more");
    const auto offered = listFor(g, SaveA);
    if (check(offered && offered->kind == Kind::Ok && offered->yes.gifts.size() == 1, "service: a new account's one gift"))
    {
        const AccountService::Gift& w = offered->yes.gifts[0];
        check(w.id == "welcome" && w.period.isEmpty() && w.pokemon == "welcome-eevee" && !w.items.empty() && !w.unfinished, "service: ... the welcome gift");
    }
    const auto early = confirm(g, SaveA, "welcome");
    check(early && early->kind == Kind::Refused, "service: not taken, so nothing to confirm");
    for (int i = 0; i < 2; i++)
    {
        const auto t = take(g, SaveA, "welcome");
        check(t && t->kind == Kind::Ok && t->yes.pokemon == "welcome-eevee" && t->yes.items.size() == offered->yes.gifts[0].items.size(), "service: taken; asked again (its answer was lost), the same");
    }
    const auto second = take(g, SaveB, "welcome");
    check(second && second->kind == Kind::Refused, "service: another save doesn't get it");
    const auto half = listFor(g, SaveA), theirs = listFor(g, SaveB);
    check(half && half->yes.gifts.size() == 1 && half->yes.gifts[0].unfinished && theirs && theirs->kind == Kind::Ok && theirs->yes.gifts.empty(), "service: unfinished for the one save, not there for the other");
    for (int i = 0; i < 2; i++)
    {
        const auto c = confirm(g, SaveA, "welcome");
        check(c && c->kind == Kind::Ok, "service: confirmed; once more does no harm");
    }
    const auto after = listFor(g, SaveA);
    check(after && after->kind == Kind::Ok && after->yes.gifts.empty(), "service: ... and it is gone from the list");
    g->disconnectAccount();
    check(g.comesTo(Phase::NotConnected), "service: Disconnect once more");

    // Ten devices at most: the eleventh signs the first one out, and the account stays
    std::vector<std::unique_ptr<Game>> devices;
    for (int i = 0; i < 11; i++)
    {
        devices.push_back(std::make_unique<Game>(url));
        check(signIn(*devices.back()), "service: device " + std::to_string(i + 1) + " connects");
    }
    Game& first = *devices.front();
    first->disconnectAccount();
    check(first.comesTo(Phase::NotConnected) && first.isGone() && first.view().ended == Account::Ended::SignedOut, "service: the first of eleven presses Disconnect: signed out, not \"deleted\"");
    Game& last = *devices.back();
    last->visit();
    check(last.comesTo(Phase::Connected), "service: ... and the account is still there");

    node.kill();
    node.waitForFinished(5000);
}

// Everything above wrote to stderr, which goes into this file: a bug report takes such lines along
void logIsClean(const QString& path)
{
    fflush(stderr);
    QFile f(path);
    const QString log = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    check(log.contains("Duotone account: me: 503"), "the log has the failures' lines");
    for (const QString& never : {TokenA, TokenB, QString("route19"), QString("127.0.0.1"), QString("http"), QString("KQTM"), QString("Bearer")})
        check(!log.contains(never), "the log holds none of: " + never.left(12).toStdString());
    check(!log.contains(QRegularExpression("[0-9a-f]{32}")), "the log holds no long number");
}
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    const QString log = dir.filePath("stderr.txt");
    if (!freopen(log.toLocal8Bit().constData(), "w", stderr)) return 2;

    address();
    unreachable();
    lostAnswer();
    requests();
    signedOut();
    giftRequests();
    signinOddities();
    stores();
    const QString standin = qEnvironmentVariable("DUO_ACCOUNT_STANDIN");
    if (standin.isEmpty()) check(false, "DUO_ACCOUNT_STANDIN names the service's stand-in (Duotone's make emulator-account-test)");
    else realService(standin);
    if (app.arguments().contains("--keys")) realKeys();
    logIsClean(log);
    printf("%d checks, %d failed\n", g_checks, g_failed);
    fflush(stdout);
    fclose(stderr);   // (or Windows can't delete the folder)
    return g_failed ? 1 : 0;
}
