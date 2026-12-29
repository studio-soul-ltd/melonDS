/*
    Duotone: the player's account (Duotone docs/ACCOUNT_CLIENT.md; the service: docs/ACCOUNT_SYNC.md). GPL-3.0, like
    melonDS.

    Who is connected, and what each answer of the service changes. It draws nothing and asks the player nothing: the
    account page shows view() and calls the actions. What the game does for a connected player on its own is the errands'
    (AccountErrands.h), which ask line() first. Nothing in the game ever waits for any of it.

    Threads: lives on the GUI thread. view() and the actions may be called from any; an action asked for elsewhere is
    done on the GUI thread a moment later. An action that doesn't fit the phase does nothing.
*/
#ifndef ACCOUNT_H
#define ACCOUNT_H

#include <array>
#include <functional>
#include <memory>
#include <mutex>

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>

#include "AccountAddress.h"
#include "AccountKeys.h"
#include "AccountMarks.h"
#include "AccountService.h"

class Account : public QObject
{
public:
    enum class Phase
    {
        NotConnected,
        Busy,        // the store or the service is being asked
        Waiting,     // the player signs in in their browser (view().code)
        Connected,
        Failed,      // no answer: retry(), or visit() another time. A session there was is kept
    };
    // What ended the last sign-in or connection
    enum class Ended
    {
        No,
        Cancelled,   // the sign-in, on Discord's page
        RanOut,      // the sign-in took too long
        Deleted,     // Disconnect, and the service said yes: everything is deleted there too
        SignedOut,   // the service doesn't know this session any more, also when Disconnect was asked for. The account may
                     // still be there (an eleventh device signed this one out): never tell the player it is deleted
    };
    using Switch = AccountService::Switch;
    static constexpr Switch SyncTeam = AccountService::SyncTeam, Telemetry = AccountService::Telemetry, ReportName = AccountService::ReportName,
                            MayMessage = AccountService::MayMessage, Switches = AccountService::Switches;

    struct View
    {
        Phase phase = Phase::NotConnected;
        QString code;                          // Waiting: the four letters the browser's page shows too
        Ended ended = Ended::No;               // NotConnected: why, until the next visit()
        bool connectAgain = false;             // NotConnected: a connection is stored but can't be read (a Mac after an
                                               // update). Nothing was disconnected: "please connect again"
        QString name;                          // Connected: the player's name at Discord
        std::array<bool, Switches> on{};       // Connected
        bool changing = false;                 // Connected: a switch is on its way; no other may be touched
        bool changeFailed = false;             // Connected: the last one isn't as it was asked for
        bool kept = true;                      // Connected: false = no key store took the session (or it hasn't said so in
                                               // time: then it may still turn true), it ends with the app
        bool questionsDone = false, thanksGiven = false;   // the two marks (AccountMarks.h)
        int shown = 0;                         // one more with each change of the view: an action that was asked for is under way
    };

    struct Parts
    {
        AccountAddress address;
        std::unique_ptr<AccountKeys> keys;
        std::unique_ptr<AccountMarks> marks;
        std::function<void(const QUrl&)> browse;   // opens the player's browser
        int pollMs = 2500;
        int limitMs = AccountService::LimitMs;     // of a request, and of the store's answer
        int quietAgainMs = 10 * 60 * 1000;         // line(): the service didn't answer: not asked again before
        int fetchMs = 120 * 1000;                  // a sign-in finished at the last moment can still be fetched for so long
                                                   // (docs/ACCOUNT_SYNC.md "Signing in")
    };
    explicit Account(Parts parts, QObject* parent = nullptr);

    View view() const;
    // Told on the GUI thread after each change of view()
    void onChange(std::function<void()> told) { changed = std::move(told); }

    void visit();                       // the page opens: is there a session, and does it still hold? Always the first:
                                        // before it nobody knows, and a new sign-in would take a stored session's place
    void connectAccount();              // NotConnected, Failed: a new sign-in. Not before the store was read: then that again
    void openAgain();                   // Waiting: the browser's page once more
    void cancel();                      // Waiting, or a sign-in just starting
    void change(Switch s, bool on, int words);   // Connected. words: the version of those the player saw
    void disconnectAccount();           // Connected: delete everything. Did it? NotConnected with ended = Deleted
    void retry();                       // Failed: what failed, again
    void setQuestionsDone();            // the two marks. Both go when the connection is forgotten
    void setThanksGiven();

    // ---- for the errands. On the GUI thread
    // May something be sent for the player that needs switch `needs`? Later: nobody knows yet (onChange tells when), or
    // the service can't be reached. Shut: not connected, not asked yet, or switched off. The first time after the app's
    // start the store and the service are asked, but never for somebody who didn't answer the questions after connecting
    struct Line
    {
        enum class Way { Open, Later, Shut } way = Way::Shut;
        QByteArray session;                // Open
    };
    Line line(Switch needs);
    void over(const QByteArray& session);  // the service said to another request that this session is over
    void lookAgain(const QByteArray& session);   // the service said that a switch is off which is on here: another device's doing
    QUrl serviceAddress() const { return address.service; }
    AccountMarks& remembered() { return *marks; }

    // Gifts (Gifts.h): on the GUI thread, for the account that is connected now. `done` comes there too, with SignedOut when
    // none is (any more), and never when a later sign-in was cancelled first: an answer counts only while view() is Connected
    void gifts(const QString& save, AccountService::Done<AccountService::Gifts> done);
    void takeGift(const QString& save, const QString& id, const QString& period, AccountService::Done<AccountService::Gift> done);
    void confirmGift(const QString& save, const QString& id, const QString& period, AccountService::Done<AccountService::Confirmed> done);

private:
    enum class Doing { Visiting, SigningIn, Leaving };

    void here(std::function<void()> action);   // on the GUI thread
    void show(View next);
    void busy(Doing what);
    void failed();
    // Everything of the connection is forgotten here; `why`, Deleted or SignedOut, is what the player may be told
    void forget(Ended why);
    void connected(const AccountService::Me& me, View next);
    void startVisit();
    void readStore();
    void saveSession();
    void isKept(const QByteArray& saved, bool yes);   // the store's word about this session
    void askMe();
    void signinStarted(const AccountService::Answer<AccountService::Signin>& a);
    void poll();
    void polled(const AccountService::Answer<AccountService::Polled>& a);
    // What the service says about the switches after `s` was asked to be `on`
    void switched(Switch s, bool on, const AccountService::Answer<AccountService::Me>& a);
    void leave();
    // `done`, after the session it was asked with is forgotten if the service doesn't know it any more
    template <class Yes>
    AccountService::Done<Yes> withSession(AccountService::Done<Yes> done);

    const AccountAddress address;
    const std::unique_ptr<AccountMarks> marks;
    const std::function<void(const QUrl&)> browse;
    AccountVault vault;
    AccountService service;
    std::function<void()> changed;

    QByteArray session;        // empty: none, or not read from the store yet
    bool kept = true;
    bool unreadable = false;   // the store has a session it doesn't give out
    int reads = 0;             // of the store: one more at each start and each end, so what comes late sees that it is
    Doing doing = Doing::Visiting;
    bool quiet = false;        // the visit under way, or the last one, was line()'s and not the player's
    Ended unseen = Ended::No;  // how a connection ended while nobody looked: the player's next visit says it
    QElapsedTimer visitedAt;   // not valid: nobody asked the store since the app's start
    QByteArray secret;         // the sign-in under way
    QUrl signinPage;
    QElapsedTimer signinFor;
    const int fetchMs, limitMs, quietAgainMs;
    qint64 signinMs = 0;       // how long it is worth asking
    QTimer pollTimer;

    mutable std::mutex mutex;  // `now`, which any thread may read; only the GUI thread writes it
    View now;
};

#endif
