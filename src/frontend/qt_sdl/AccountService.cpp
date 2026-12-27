/*
    Duotone: the requests to the account service (see AccountService.h). GPL-3.0, like melonDS.
*/
#include "AccountService.h"

#include <cstdio>

#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

namespace
{
constexpr qint64 MostBytes = 256 * 1024;   // no answer of the service's is near this long

// Is it the service that answers? Every answer of its own is JSON (but for a 204), a no says why. Another's, of a hotel's
// sign-in page or a proxy, says nothing about the session
AccountService::Kind KindOf(int status, const QJsonObject& body)
{
    using Kind = AccountService::Kind;
    if (status == 204) return Kind::Ok;
    if (body.isEmpty() || status < 200 || (status >= 300 && status < 400) || status == 429 || status >= 500) return Kind::Later;
    if (status < 300) return Kind::Ok;
    if (status == 401) return body["error"].toString() == "signed out" ? Kind::SignedOut : Kind::Later;
    return body["error"].isString() ? Kind::Refused : Kind::Later;
}
}

AccountService::AccountService(const QUrl& service, int limitMs, QObject* parent) : QObject(parent), service(service), limitMs(limitMs), asked(new QObject(this)) {}

void AccountService::drop()
{
    delete asked;
    asked = new QObject(this);
}

void AccountService::startSignin(Done done) { ask("signin", "POST", "/v1/signin", {}, {}, std::move(done)); }
void AccountService::pollSignin(const QByteArray& secret, Done done) { ask("poll", "POST", "/v1/signin/poll", {}, {{"secret", QString::fromLatin1(secret)}}, std::move(done)); }
void AccountService::me(const QByteArray& session, Done done) { ask("me", "GET", "/v1/me", session, {}, std::move(done)); }
void AccountService::change(const QByteArray& session, const QJsonObject& switches, Done done) { ask("change", "PATCH", "/v1/me", session, switches, std::move(done)); }
void AccountService::disconnectAccount(const QByteArray& session, Done done) { ask("disconnect", "DELETE", "/v1/me", session, {}, std::move(done)); }

void AccountService::ask(const char* what, const QByteArray& method, const QString& path, const QByteArray& session, const QJsonObject& body, Done done)
{
    QUrl url = service;
    url.setPath(path);
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("Duotone/") + DUOTONE_APP_VERSION);
    if (!session.isEmpty()) request.setRawHeader("Authorization", "Bearer " + session);
    // (the session goes to the service and nowhere else; nothing is kept on this side)
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);

    QByteArray bytes;
    if (!body.isEmpty())
    {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        bytes = QJsonDocument(body).toJson(QJsonDocument::Compact);
    }
    QNetworkReply* reply = net.sendCustomRequest(request, method, bytes);
    reply->setParent(asked);
    connect(reply, &QNetworkReply::finished, this, [reply, what, done = std::move(done)] {
        reply->setParent(nullptr);   // (`done` may drop() everything: not this one, which is still speaking)
        reply->deleteLater();
        Answer a;
        a.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        // (a line that broke in the middle of an answer has a status too: then what there is of it isn't JSON)
        a.body = QJsonDocument::fromJson(reply->read(MostBytes)).object();
        a.kind = KindOf(a.status, a.body);
        if (a.kind != Kind::Ok) fprintf(stderr, "Duotone account: %s: %d\n", what, a.status);
        done(a);
    });
    // (its whole time, however slowly the bytes still come: abort() answers with no status)
    QTimer::singleShot(limitMs, reply, [reply] { reply->abort(); });
}
