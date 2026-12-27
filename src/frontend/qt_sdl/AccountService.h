/*
    Duotone: the requests to the account service (Duotone docs/ACCOUNT_SYNC.md has every field; docs/ACCOUNT_CLIENT.md).
    GPL-3.0, like melonDS.

    One call = one request = one answer on the GUI thread, also when the service says nothing (LimitMs at most). It
    remembers nothing: who is connected and what follows from an answer is Account's.

    Each request knows what its own yes looks like, and nothing else is one: a 200 to Disconnect isn't "deleted", an answer
    with a switch missing isn't an account.

    Never logged: an address, a header, an answer. They hold the session or the player's name. A failure's line is
    the request's name and the status alone.
*/
#ifndef ACCOUNTSERVICE_H
#define ACCOUNTSERVICE_H

#include <array>
#include <functional>

#include <QByteArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>

class AccountService : public QObject
{
public:
    enum class Kind
    {
        Ok,          // this request's own yes, whole
        SignedOut,   // the service's own 401: this session is over, whatever ended it
        Refused,     // another 4xx: asking again won't help
        Later,       // no answer, too slow, 429, 5xx, or an answer that isn't one of the service's to this request
    };
    enum Switch { SyncTeam, Telemetry, ReportName, MayMessage, Switches };

    struct Me
    {
        QString name;                       // as the service has it: any text
        std::array<bool, Switches> on{};
    };
    struct Signin
    {
        QByteArray secret;
        QString code;                       // four letters
        QUrl page;                          // where the answer says: it may be anywhere
        int seconds = 0;                    // how long it lasts
    };
    struct Polled
    {
        QByteArray session;                 // {}: the player isn't through yet
        Me me;
    };
    struct Deleted {};

    template <class Yes>
    struct Answer
    {
        Kind kind = Kind::Later;
        Yes yes{};       // Ok
        QString error;   // Refused: the service's word for why
    };
    template <class Yes>
    using Done = std::function<void(const Answer<Yes>&)>;

    static constexpr int LimitMs = 20000;

    explicit AccountService(const QUrl& service, int limitMs = LimitMs, QObject* parent = nullptr);
    ~AccountService() override;

    void startSignin(Done<Signin> done);
    void pollSignin(const QByteArray& secret, Done<Polled> done);
    void me(const QByteArray& session, Done<Me> done);
    void change(const QByteArray& session, Switch s, bool on, Done<Me> done);
    void disconnectAccount(const QByteArray& session, Done<Deleted> done);

    // What is under way is dropped: its `done` never comes
    void drop();

private:
    // status 0 = no whole answer came; body {} when it has none
    using Heard = std::function<void(int status, const QJsonObject& body)>;
    void ask(const QByteArray& method, const QString& path, const QByteArray& session, const QJsonObject& body, Heard heard);

    QUrl service;
    int limitMs;
    QNetworkAccessManager net;
    QObject* asked;   // the requests under way are its children
};

#endif
