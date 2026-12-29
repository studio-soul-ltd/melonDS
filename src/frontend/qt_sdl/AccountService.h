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
#include <optional>
#include <vector>

#include <QByteArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>

#include "AccountMail.h"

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
    struct Sent {};                         // the service has it
    using Messages = std::vector<AccountMail::Message>;
    // A gift (Duotone docs/ACCOUNT_SYNC.md "Gifts"). What it is worth in the game is the engine's to say
    // (duo_gifts_next), also when it has something in it this version doesn't know
    struct Gift
    {
        struct Item { int id = 0, count = 0; };
        QString id, period;                 // together one gift; period: "2027-01" for a monthly one, else empty
        QString title, message;             // any text
        std::vector<Item> items;
        QString pokemon;                    // a prepared one's name; empty: none
        std::optional<qint64> until;        // Unix seconds
        bool unfinished = false;            // this save took it and hasn't confirmed it
    };
    struct Gifts
    {
        std::vector<Gift> gifts;
        bool rolesKnown = true;             // false: Discord didn't answer, a role's gifts are missing
    };
    struct Confirmed {};

    template <class Yes>
    struct Answer
    {
        Kind kind = Kind::Later;
        Yes yes{};       // Ok
        QString error;   // Refused: the service's word for why
        int status = 0;  // the answer's number. 0: none came
    };
    template <class Yes>
    using Done = std::function<void(const Answer<Yes>&)>;

    static constexpr int SwitchedOff = 409, TooMany = 429;   // Answer::status, to the errands' requests

    static constexpr int LimitMs = 20000;

    explicit AccountService(const QUrl& service, int limitMs = LimitMs, QObject* parent = nullptr);
    ~AccountService() override;

    void startSignin(Done<Signin> done);
    void pollSignin(const QByteArray& secret, Done<Polled> done);
    void me(const QByteArray& session, Done<Me> done);
    void change(const QByteArray& session, Switch s, bool on, int words, Done<Me> done);
    void disconnectAccount(const QByteArray& session, Done<Deleted> done);
    // What the errands ask (AccountErrands.h). Each while its switch is on: the service refuses it otherwise
    void reportIsMine(const QByteArray& session, const QString& report, Done<Sent> done);   // the report service's number
    void messages(const QByteArray& session, Done<Messages> done);
    void messageRead(const QByteArray& session, const QString& message, Done<Sent> done);
    void playData(const QByteArray& session, const QJsonObject& entry, Done<Sent> done);
    void putPicture(const QByteArray& session, int number, const QByteArray& png, Done<Sent> done);
    void dropPictures(const QByteArray& session, int from, Done<Sent> done);                // that one and those after it
    // `save`: the save's own id, 32 hex letters
    void gifts(const QByteArray& session, const QString& save, Done<Gifts> done);
    // From here on it is this save's. The yes is the gift as it is to be given, which may differ from the list's
    void takeGift(const QByteArray& session, const QString& save, const QString& id, const QString& period, Done<Gift> done);
    void confirmGift(const QByteArray& session, const QString& save, const QString& id, const QString& period, Done<Confirmed> done);

    // What is under way is dropped: its `done` never comes
    void drop();

private:
    // status 0 = no whole answer came; body {} when it has none
    using Heard = std::function<void(int status, const QJsonObject& body)>;
    struct Body { QByteArray type, bytes; };   // {}: none
    void refuse(Done<Sent> done);              // not asked at all: this can't be
    static Body Json(const QJsonObject& body);
    // `path`: may end in a "?query"
    void ask(const QByteArray& method, const QString& path, const QByteArray& session, const Body& body, Heard heard);

    QUrl service;
    int limitMs;
    QNetworkAccessManager net;
    QObject* asked;   // the requests under way are its children
};

#endif
