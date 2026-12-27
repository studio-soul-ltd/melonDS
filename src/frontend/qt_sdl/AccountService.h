/*
    Duotone: the requests to the account service (Duotone docs/ACCOUNT_SYNC.md has every field; docs/ACCOUNT_CLIENT.md).
    GPL-3.0, like melonDS.

    One call = one request = one answer on the GUI thread, also when the service says nothing (LimitMs at most). It
    remembers nothing: who is connected and what follows from an answer is Account's.

    Never logged: an address, a header, an answer. They hold the session or the player's name. A failure's line is
    the request's name and the status alone.
*/
#ifndef ACCOUNTSERVICE_H
#define ACCOUNTSERVICE_H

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
        Ok,          // 2xx
        SignedOut,   // the service's own 401: this session is over, whatever ended it
        Refused,     // another 4xx: asking again won't help
        Later,       // no answer, too slow, 429, 5xx, or an answer that isn't the service's
    };
    struct Answer
    {
        Kind kind = Kind::Later;
        int status = 0;     // 0 = none came
        QJsonObject body;   // {} when there is none
    };
    using Done = std::function<void(const Answer&)>;

    static constexpr int LimitMs = 20000;

    explicit AccountService(const QUrl& service, int limitMs = LimitMs, QObject* parent = nullptr);

    void startSignin(Done done);
    void pollSignin(const QByteArray& secret, Done done);
    void me(const QByteArray& session, Done done);
    void change(const QByteArray& session, const QJsonObject& switches, Done done);
    void disconnectAccount(const QByteArray& session, Done done);

    // What is under way is dropped: its `done` never comes
    void drop();

private:
    void ask(const char* what, const QByteArray& method, const QString& path, const QByteArray& session, const QJsonObject& body, Done done);

    QUrl service;
    int limitMs;
    QNetworkAccessManager net;
    QObject* asked;   // the requests under way are its children
};

#endif
