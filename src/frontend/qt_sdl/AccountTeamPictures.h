/*
    Duotone: the team's pictures for /team, drawn and sent when the team changed (GPL-3.0, same as melonDS). One of
    AccountErrands' errands, which says when; Duotone docs/ACCOUNT_CLIENT.md "Errands".

    One team at a time: nothing under way, being drawn, or being sent (Job). Switched off means nothing is under way any
    more: whatever a drawing or a request started before still brings is dropped.

    GUI thread. The drawing has a thread of its own, which the destructor waits for.
*/
#ifndef ACCOUNTTEAMPICTURES_H
#define ACCOUNTTEAMPICTURES_H

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <QByteArray>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QString>

#include "Account.h"
#include "AccountTeam.h"

class QThread;

class AccountTeamPictures : public QObject
{
public:
    // The whole team's, then one of each Pokemon. {}: not now. An empty list: this team's can't be made
    using Drawn = std::optional<std::vector<QByteArray>>;
    struct Parts
    {
        std::function<Drawn(const AccountTeam& team, const QString& player)> draw;   // any thread
        int stillMs = 60 * 1000;       // a team that is being changed isn't drawn yet
        int everyS = 30 * 60;          // from one team sent to the next, also when the app was closed in between. The
                                       // service reckons with it: ROWS_PER_PLAYER in Duotone's tools/sync/worker/src/plan.js
        int againMs = 5 * 60 * 1000;   // ... from one that didn't get through to the next try
        std::function<qint64()> now = [] { return QDateTime::currentSecsSinceEpoch(); };
    };
    // Both outlive this
    AccountTeamPictures(Account& account, AccountService& service, Parts parts);
    ~AccountTeamPictures() override;

    void step(const AccountTeam& team);          // does whatever can be done now
    void accountChanged(const Account::View& v);   // at once, so that an "off" is never missed between two steps

private:
    struct Job
    {
        QByteArray session, key;
        std::vector<QByteArray> pictures;   // none yet: being drawn
        size_t done = 0;                    // requests answered
        bool asking = false;
    };
    bool tooSoon() const;
    void draw(const AccountTeam& team, const QString& player, const QByteArray& session);
    void drawn(const std::shared_ptr<Job>& of, Drawn pictures);
    void send();                            // the next one
    void answered(const std::shared_ptr<Job>& of, const AccountService::Answer<AccountService::Sent>& a);

    Account& account;
    AccountService& service;
    const Parts parts;

    std::shared_ptr<Job> job;               // {}: nothing under way. What comes for another one is too late
    QThread* drawing = nullptr;             // (it may outlast its job)
    QByteArray key;                         // the team's, as it was last seen
    QElapsedTimer still, tried;             // (tried: the last drawing)
    QByteArray givenUp;                     // can't be made, or the service doesn't take it: not until the team changes
};

#endif
