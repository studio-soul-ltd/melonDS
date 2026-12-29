/*
    Duotone: the requests to the account service (see AccountService.h). GPL-3.0, like melonDS.
*/
#include "AccountService.h"
#include "AccountWords.h"

#include <cstdio>
#include <optional>
#include <utility>

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>

namespace
{
constexpr qint64 MostBytes = 256 * 1024;   // no answer of the service's is near this long

constexpr const char* SwitchNames[AccountService::Switches] = {"sync_team", "telemetry", "report_name", "may_message"};
static_assert(AccountWords::Switches.size() == AccountService::Switches);

// 64 hex letters, a session's or a sign-in's; {} for anything else
QByteArray Token(const QJsonValue& v)
{
    static const QRegularExpression form("\\A[0-9a-f]{64}\\z");
    const QString s = v.toString();
    return form.match(s).hasMatch() ? s.toLatin1() : QByteArray();
}

bool FourLetters(const QString& s)
{
    static const QRegularExpression form("\\A[A-Z]{4}\\z");
    return form.match(s).hasMatch();
}

// ---- each request's yes: what it says, or nothing when it isn't one. More fields than these are no fault -----------

std::optional<AccountService::Me> MeOf(int status, const QJsonObject& body)
{
    if (status != 200 || !body["name"].isString()) return {};
    AccountService::Me me;
    me.name = body["name"].toString();
    const QJsonObject switches = body["switches"].toObject();
    for (int i = 0; i < AccountService::Switches; i++)
    {
        const QJsonValue on = switches[SwitchNames[i]];
        if (!on.isBool()) return {};
        me.on[i] = on.toBool();
    }
    return me;
}

std::optional<AccountService::Signin> SigninOf(int status, const QJsonObject& body)
{
    const AccountService::Signin s{Token(body["secret"]), body["code"].toString(), QUrl(body["url"].toString(), QUrl::StrictMode), body["expires_in"].toInt()};
    if (status != 201 || s.secret.isEmpty() || !FourLetters(s.code) || !s.page.isValid()) return {};
    return s;
}

std::optional<AccountService::Polled> PolledOf(int status, const QJsonObject& body)
{
    if (status == 202) return AccountService::Polled{};
    const QByteArray session = Token(body["session"]);
    const auto me = MeOf(status, body);
    if (session.isEmpty() || !me) return {};
    return AccountService::Polled{session, *me};
}

std::optional<AccountService::Deleted> DeletedOf(int status, const QJsonObject&)
{
    if (status != 204) return {};
    return AccountService::Deleted{};
}

std::optional<AccountService::Sent> SentOf(int status, const QJsonObject&)
{
    if (status != 204) return {};
    return AccountService::Sent{};
}

std::optional<AccountService::Messages> MessagesOf(int status, const QJsonObject& body)
{
    if (status != 200 || !body["messages"].isArray()) return {};
    return AccountMail::From(body).messages;
}

// Something of another's that goes into an address: as the service names it, or the request isn't made
bool IsNumber(const QString& s, const char* form) { return QRegularExpression(QStringLiteral("\\A%1\\z").arg(form)).match(s).hasMatch(); }

// A gift of a list or the one just taken. Its id goes into an address, so it has to look like one
std::optional<AccountService::Gift> GiftOf(const QJsonValue& v)
{
    static const QRegularExpression id("\\A[a-z0-9-]{1,23}\\z"), period("\\A([0-9]{4}-[0-9]{2})?\\z");
    const QJsonObject o = v.toObject();
    AccountService::Gift g{o["id"].toString(), o["period"].toString(), o["title"].toString(), o["message"].toString(), {}, o["pokemon"].toString(), {}, false};
    if (!id.match(g.id).hasMatch() || !o["period"].isString() || !period.match(g.period).hasMatch() || !o["items"].isArray()) return {};
    for (const QJsonValue& item : o["items"].toArray())
    {
        const AccountService::Gift::Item i{item["id"].toInt(), item["count"].toInt()};
        if (i.id <= 0 || i.count <= 0) return {};
        g.items.push_back(i);
    }
    if (o["until"].isDouble()) g.until = o["until"].toInteger();
    return g;
}

std::optional<AccountService::Gifts> GiftsOf(int status, const QJsonObject& body)
{
    if (status != 200 || !body["gifts"].isArray() || !body["roles_known"].isBool()) return {};
    AccountService::Gifts all{{}, body["roles_known"].toBool()};
    for (const QJsonValue& v : body["gifts"].toArray())
    {
        auto g = GiftOf(v);
        const QString state = v["state"].toString();
        if (!g || (state != "new" && state != "unfinished")) continue;   // (only that one is left out)
        g->unfinished = state == "unfinished";
        all.gifts.push_back(std::move(*g));
    }
    return all;
}

std::optional<AccountService::Confirmed> ConfirmedOf(int status, const QJsonObject&)
{
    if (status != 204) return {};
    return AccountService::Confirmed{};
}

QString GiftPath(const QString& id, const char* what) { return "/v1/gifts/" + id + "/" + what; }

// A no of the service's is JSON and says why. Another's, of a hotel's sign-in page or a proxy, says nothing about the session
AccountService::Kind NoOf(int status, const QJsonObject& body)
{
    using Kind = AccountService::Kind;
    if (status < 400 || status == AccountService::TooMany || status >= 500 || !body["error"].isString()) return Kind::Later;
    if (status == 401) return body["error"].toString() == "signed out" ? Kind::SignedOut : Kind::Later;
    return Kind::Refused;
}

// `yesOf(status, body)`: one of the above
template <class Yes, class YesOf>
auto Reader(const char* what, YesOf yesOf, AccountService::Done<Yes> done)
{
    return [what, yesOf, done = std::move(done)](int status, const QJsonObject& body) {
        AccountService::Answer<Yes> a;
        a.status = status;
        if (const auto yes = yesOf(status, body))
        {
            a.kind = AccountService::Kind::Ok;
            a.yes = *yes;
        }
        else
        {
            a.kind = NoOf(status, body);
            a.error = body["error"].toString();
            fprintf(stderr, "Duotone account: %s: %d\n", what, status);
        }
        done(a);
    };
}
}

AccountService::AccountService(const QUrl& service, int limitMs, QObject* parent) : QObject(parent), service(service), limitMs(limitMs), asked(new QObject(this)) {}

AccountService::~AccountService() { delete asked; }   // (the replies before `net`, which they belong to)

void AccountService::drop()
{
    delete asked;
    asked = new QObject(this);
}

void AccountService::startSignin(Done<Signin> done) { ask("POST", "/v1/signin", {}, {}, Reader("signin", SigninOf, std::move(done))); }
void AccountService::pollSignin(const QByteArray& secret, Done<Polled> done) { ask("POST", "/v1/signin/poll", {}, Json({{"secret", QString::fromLatin1(secret)}}), Reader("poll", PolledOf, std::move(done))); }
void AccountService::me(const QByteArray& session, Done<Me> done) { ask("GET", "/v1/me", session, {}, Reader("me", MeOf, std::move(done))); }

// (with the version of the words the player saw: the service keeps who said yes or no to what)
void AccountService::change(const QByteArray& session, Switch s, bool on, int words, Done<Me> done)
{
    ask("PATCH", "/v1/me", session, Json({{SwitchNames[s], QJsonObject{{"on", on}, {"words", words}}}}), Reader("change", MeOf, std::move(done)));
}

void AccountService::disconnectAccount(const QByteArray& session, Done<Deleted> done) { ask("DELETE", "/v1/me", session, {}, Reader("disconnect", DeletedOf, std::move(done))); }

void AccountService::reportIsMine(const QByteArray& session, const QString& report, Done<Sent> done)
{
    if (!IsNumber(report, "\\d{8}-\\d{6}-[0-9a-z]{6}")) { refuse(std::move(done)); return; }
    ask("POST", "/v1/reports/" + report + "/mine", session, {}, Reader("report", SentOf, std::move(done)));
}

void AccountService::messages(const QByteArray& session, Done<Messages> done) { ask("GET", "/v1/messages", session, {}, Reader("messages", MessagesOf, std::move(done))); }

void AccountService::messageRead(const QByteArray& session, const QString& message, Done<Sent> done)
{
    if (!IsNumber(message, "[0-9a-f]{32}")) { refuse(std::move(done)); return; }
    ask("POST", "/v1/messages/" + message + "/read", session, {}, Reader("message read", SentOf, std::move(done)));
}

void AccountService::playData(const QByteArray& session, const QJsonObject& entry, Done<Sent> done) { ask("POST", "/v1/telemetry", session, Json(entry), Reader("play data", SentOf, std::move(done))); }
void AccountService::putPicture(const QByteArray& session, int number, const QByteArray& png, Done<Sent> done) { ask("PUT", "/v1/team/" + QString::number(number), session, {"image/png", png}, Reader("team picture", SentOf, std::move(done))); }
void AccountService::dropPictures(const QByteArray& session, int from, Done<Sent> done) { ask("DELETE", "/v1/team/" + QString::number(from), session, {}, Reader("team pictures", SentOf, std::move(done))); }

// (its answer comes later too, like any other's)
void AccountService::refuse(Done<Sent> done)
{
    QTimer::singleShot(0, asked, [done = std::move(done)] { done({Kind::Refused}); });
}

AccountService::Body AccountService::Json(const QJsonObject& body) { return {"application/json", QJsonDocument(body).toJson(QJsonDocument::Compact)}; }

void AccountService::gifts(const QByteArray& session, const QString& save, Done<Gifts> done) { ask("GET", "/v1/gifts?save=" + save, session, {}, Reader("gifts", GiftsOf, std::move(done))); }

void AccountService::takeGift(const QByteArray& session, const QString& save, const QString& id, const QString& period, Done<Gift> done)
{
    // (only the one that was asked for is a yes)
    const auto asked = [id, period](int status, const QJsonObject& body) {
        auto g = status == 200 ? GiftOf(body) : std::nullopt;
        if (g && (g->id != id || g->period != period)) g.reset();
        return g;
    };
    ask("POST", GiftPath(id, "take"), session, Json({{"save", save}, {"period", period}}), Reader("take", asked, std::move(done)));
}

void AccountService::confirmGift(const QByteArray& session, const QString& save, const QString& id, const QString& period, Done<Confirmed> done)
{
    ask("POST", GiftPath(id, "confirm"), session, Json({{"save", save}, {"period", period}}), Reader("confirm", ConfirmedOf, std::move(done)));
}

void AccountService::ask(const QByteArray& method, const QString& path, const QByteArray& session, const Body& body, Heard heard)
{
    QNetworkRequest request(service.resolved(QUrl(path)));
    request.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("Duotone/") + DUOTONE_APP_VERSION);
    if (!session.isEmpty()) request.setRawHeader("Authorization", "Bearer " + session);
    // (the session goes to the service and nowhere else; nothing is kept on this side)
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);

    if (!body.type.isEmpty()) request.setHeader(QNetworkRequest::ContentTypeHeader, body.type);
    QNetworkReply* reply = net.sendCustomRequest(request, method, body.bytes);
    reply->setParent(asked);
    connect(reply, &QNetworkReply::finished, this, [reply, heard = std::move(heard)] {
        reply->setParent(nullptr);   // (`heard` may drop() everything: not this one, which is still speaking)
        reply->deleteLater();
        // (given up below: whatever came of it is no answer)
        if (reply->error() == QNetworkReply::OperationCanceledError) { heard(0, {}); return; }
        // (a line that broke in the middle of an answer has a status too: then what there is of it isn't JSON)
        heard(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), QJsonDocument::fromJson(reply->readAll()).object());
    });
    // Too long: given up at once. (The buffer holds up a sender that is faster than this thread)
    reply->setReadBufferSize(2 * MostBytes);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] { if (reply->bytesAvailable() > MostBytes) reply->abort(); });
    // Its whole time, however slowly the bytes still come
    QTimer::singleShot(limitMs, reply, [reply] { reply->abort(); });
}
