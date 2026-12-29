/*
    Duotone: what the account's unit tests stand on (AccountTests.cpp): the checks, waiting with the events going on, and a
    game whose store, settings and browser are the test's own. GPL-3.0, like melonDS.
*/
#ifndef ACCOUNTGAME_H
#define ACCOUNTGAME_H

#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>

#include "Account.h"

using Phase = Account::Phase;

inline int g_checks = 0, g_failed = 0;

inline bool check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return true;
    g_failed++;
    printf("FAIL: %s\n", what.c_str());
    fflush(stdout);
    return false;
}

// Until `ready`, the events going on; false after ten seconds
inline bool until(const std::function<bool()>& ready, int ms = 10000)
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

inline void pass(int ms) { until([] { return false; }, ms); }

inline const QString TokenA(64, 'a'), TokenB(64, 'b');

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

struct Marks { bool questions = false, thanks = false; QString day; AccountMarks::Team team; };

class TestMarks : public AccountMarks
{
public:
    explicit TestMarks(std::shared_ptr<Marks> m) : m(std::move(m)) {}
    bool questionsDone() const override { return m->questions; }
    void setQuestionsDone(bool done) override { m->questions = done; }
    bool thanksGiven() const override { return m->thanks; }
    void setThanksGiven(bool given) override { m->thanks = given; }
    QString playDataDay() const override { return m->day; }
    void setPlayDataDay(const QString& day) override { m->day = day; }
    Team teamSent() const override { return m->team; }
    void setTeamSent(const Team& team) override { m->team = team; }

private:
    std::shared_ptr<Marks> m;
};

inline AccountAddress AddressOf(const QString& service)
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
    int fetchMs = 120 * 1000, quietAgainMs = 10 * 60 * 1000;   // from the next start()

    explicit Game(const QString& service, int limitMs = 3000) : service(service), limitMs(limitMs) { start(); }

    // The app starts (again): only the store and the settings are left
    void start()
    {
        account.reset();
        account = std::make_unique<Account>(Account::Parts{AddressOf(service), std::make_unique<TestKeys>(shelf), std::make_unique<TestMarks>(marks),
                                                           [this](const QUrl& u) { opened.push_back(u); }, 30, limitMs, quietAgainMs, fetchMs});
    }
    Account* operator->() const { return account.get(); }
    Account::View view() const { return account->view(); }
    bool comesTo(Phase p) const { return until([&] { return view().phase == p; }); }
    bool isGone() const { return until([&] { return shelf->get().isEmpty(); }) && !marks->questions && !marks->thanks && marks->day.isEmpty() && marks->team.key.isEmpty(); }

private:
    QString service;
    int limitMs;
};

#endif
