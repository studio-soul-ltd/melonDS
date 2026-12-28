/*
    Duotone: what the game sends and fetches for a connected player on its own (Duotone docs/ACCOUNT_CLIENT.md "Errands"; the
    requests: docs/ACCOUNT_SYNC.md). GPL-3.0, like melonDS.

      - the player's name on a bug report they just sent (NAME ON MY BUG REPORTS)
      - the messages that wait for them, when they open the account pages (MESSAGES)
      - the play data, when a badge is won and else once a day (SHARE HOW I PLAY)
      - the team's pictures for /team, when the team changed (SYNC MY TEAM; AccountTeamPictures.h)

    Each only while its switch is on. A player who never connected, or hasn't answered the questions, sends nothing and
    isn't looked up either: no key store, no network (Account::line). The game never waits for any of it and the player is
    never told when one fails: it is done later or left.

    Threads: lives on the GUI thread, like the Account it asks. What the game says (reportSent, opened, seen, playing) may
    come from any thread.
*/
#ifndef ACCOUNTERRANDS_H
#define ACCOUNTERRANDS_H

#include <functional>
#include <optional>
#include <vector>

#include <QDate>
#include <QObject>
#include <QString>
#include <QStringList>

#include "Account.h"
#include "AccountMail.h"
#include "AccountPieces.h"
#include "AccountTeam.h"
#include "AccountTeamPictures.h"

class AccountErrands : public QObject
{
public:
    struct Parts
    {
        std::function<void(std::vector<AccountMail::Message>)> messages;   // what waits for the player now
        AccountTeamPictures::Parts pictures;
        std::function<QDate()> today = [] { return QDate::currentDate(); };
        QString version;                 // the app's
        int reportAgainMs = 60 * 1000;   // the bot couldn't write on Discord: once more, so much later
        int limitMs = AccountService::LimitMs;
    };
    // `account` outlives this. This takes Account::onChange for itself
    AccountErrands(Account& account, AccountPieces pieces, Parts parts, QObject* parent = nullptr);
    ~AccountErrands() override;

    void reportSent(const QString& id);     // the report service has it under this number
    void opened();                          // the account pages were opened
    void seen(const QString& id);           // a message was read and closed
    void playing(const AccountTeam& team);  // about once a second on a map

private:
    void here(std::function<void()> what);
    void step();                            // does whatever can be done now
    void sendReports();
    void fetchMessages();
    void tellRead();
    void sendPlayData();
    void take(const std::vector<AccountMail::Message>& waiting);
    void clearMessages();                   // switched off, or the connection ended: they go from the page

    // The answer was that this session is over: the account hears it, and nothing else follows from it
    template <class Yes>
    bool over(const AccountService::Answer<Yes>& a, const QByteArray& session)
    {
        if (a.kind != AccountService::Kind::SignedOut) return false;
        account.over(session);
        return true;
    }

    Account& account;
    const AccountPieces pieces;
    const Parts parts;
    AccountService service;                 // its own: what the account gives up (a sign-in) isn't this one's

    QStringList reports, reportsAgain;      // to be named; ... and already tried
    bool wantsMessages = false, showsMessages = false;
    QStringList read, closed;               // to be told to the service; every one closed in this run

    std::optional<AccountTeam> team;        // the last one seen
    bool badgeWon = false;
    AccountTeamPictures pictures;
};

#endif
