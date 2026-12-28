/*
    Duotone: the lines for the gates' electric boards, from our service (BoardsFeed.h).
*/
#include "BoardsFeed.h"

#include <atomic>
#include <cstdio>
#include <utility>

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>

#include "Config.h"
#include "ServiceAddress.h"
#include "duo_engine.h"

namespace
{
constexpr int LookEveryMs = 60 * 1000;
constexpr int SilentMs = 15 * 1000, WholeMs = 45 * 1000;   // one request: nothing moving, and in all
constexpr qint64 MostBytes = 64 * 1024;                    // (docs/BOARDS_FEED.md)

std::atomic<BoardsFeed*> TheShared{nullptr};

bool Takes(const QByteArray& feed)
{
    return duo_boards_takes(reinterpret_cast<const uint8_t*>(feed.constData()), size_t(feed.size())) == 1;
}
}

BoardsFeed::Setup BoardsFeed::ForPlayers(const QString& dataDir)
{
    QString developers;
#ifndef IRON_RELEASE
    developers = qEnvironmentVariable("IRON_BOARDS_URL");   // (tests: a service on this computer)
#endif
    return {ServiceAddress(developers, dataDir + "/boards_url.txt"), dataDir + "/boards_feed.json",
            [] { return Config::GetGlobalTable().GetBool("Duotone.LiveBoards"); },
            [] { return QDateTime::currentSecsSinceEpoch(); }};
}

BoardsFeed* BoardsFeed::Shared() { return TheShared; }

BoardsFeed::BoardsFeed(Setup given) : setup(std::move(given))
{
    if (possible())
    {
        read();
        QObject::connect(&timer, &QTimer::timeout, &timer, [this] { look(); });
        timer.start(LookEveryMs);
        QTimer::singleShot(0, &timer, [this] { look(); });
    }
    TheShared = this;   // (last: other threads use it from here on)
}

BoardsFeed::~BoardsFeed()
{
    if (asking)
    {
        asking->disconnect();
        asking->abort();
    }
    if (TheShared == this) TheShared = nullptr;
}

QByteArray BoardsFeed::forGame()
{
    played = true;
    if (!setup.on()) return {};
    std::lock_guard<std::mutex> guard(lock);
    const qint64 age = setup.now() - last.confirmed;
    // (a clock put back a little since: not older than the answer; put back further, it is asked for again)
    return age >= -AskEvery && age <= KeptFor ? last.feed : QByteArray();
}

void BoardsFeed::look()
{
    if (!possible() || asking || !setup.on()) return;
    const qint64 now = setup.now();
    // (a clock put back counts as time gone by)
    if (askedAt && (!played || qAbs(now - askedAt) < AskEvery)) return;
    askedAt = now;
    played = false;
    asked++;

    QNetworkRequest request(QUrl(setup.address + "/v1/boards"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("Duotone/") + DUOTONE_APP_VERSION);
    request.setRawHeader("Accept-Language", "en");   // (Qt would send the player's)
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(SilentMs);
    {
        std::lock_guard<std::mutex> guard(lock);
        if (!last.etag.isEmpty()) request.setRawHeader("If-None-Match", last.etag);
    }
    QNetworkReply* reply = asking = net.get(request);
    QObject::connect(reply, &QNetworkReply::readyRead, reply, [reply] { if (reply->bytesAvailable() > MostBytes) reply->abort(); });
    QObject::connect(reply, &QNetworkReply::finished, &net, [this, reply] { answered(reply); });
    QTimer::singleShot(WholeMs, reply, [reply] { reply->abort(); });
}

void BoardsFeed::answered(QNetworkReply* reply)
{
    asking = nullptr;
    reply->deleteLater();
    status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    Answer next;
    {
        std::lock_guard<std::mutex> guard(lock);
        next = last;
    }
    if (status == 200 && reply->error() == QNetworkReply::NoError)
    {
        const QByteArray feed = reply->readAll();
        if (!Takes(feed))
        {
            fprintf(stderr, "Duotone boards: the service's answer isn't a feed this app can take\n");
            return;
        }
        next = {feed, reply->rawHeader("ETag"), setup.now()};
    }
    else if (status == 304 && !next.feed.isEmpty()) next.confirmed = setup.now();
    else if (status == 404) next = {};   // (nothing was ever published)
    else return;
    keep(next);
}

void BoardsFeed::keep(const Answer& answer)
{
    {
        std::lock_guard<std::mutex> guard(lock);
        last = answer;
    }
    if (answer.feed.isEmpty())
    {
        QFile::remove(setup.file);
        return;
    }
    QSaveFile file(setup.file);
    const QJsonObject kept{{"address", setup.address}, {"etag", QString::fromLatin1(answer.etag)},
                           {"confirmed", answer.confirmed}, {"feed", QString::fromUtf8(answer.feed)}};
    if (file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(kept).toJson()) >= 0 && file.commit()) return;
    fprintf(stderr, "Duotone boards: the feed can't be kept for the next start\n");
}

// The answer kept by an earlier run, if it is this service's.
void BoardsFeed::read()
{
    QFile file(setup.file);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonObject kept = QJsonDocument::fromJson(file.readAll()).object();
    const QByteArray feed = kept["feed"].toString().toUtf8();
    if (kept["address"].toString() != setup.address || !Takes(feed)) return;
    std::lock_guard<std::mutex> guard(lock);
    last = {feed, kept["etag"].toString().toLatin1(), kept["confirmed"].toInteger()};
}

QJsonObject BoardsFeed::state() const
{
    std::lock_guard<std::mutex> guard(lock);
    return {{"on", setup.on()}, {"address", possible()}, {"asked", asked.load()}, {"status", status.load()},
            {"bytes", last.feed.size()}, {"confirmed", last.confirmed}};
}
