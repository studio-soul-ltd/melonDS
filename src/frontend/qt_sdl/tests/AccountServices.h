/*
    Duotone: the two services the account's tests ask: one that goes wrong on purpose (Broken), and the service's own code
    on this machine (StandIn: Duotone's tools/sync/standin/standin.js, run with node), with the browser a player would use
    there. GPL-3.0, like melonDS.
*/
#ifndef ACCOUNTSERVICES_H
#define ACCOUNTSERVICES_H

#include <map>
#include <string>
#include <vector>

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include "AccountGame.h"

// ---- a service that goes wrong on purpose ----------------------------------------------------------

struct Reply
{
    int status = 200;
    QByteArray body;
    bool silent = false;          // takes the request and says nothing
    QByteArray head = {};         // more header lines
    bool cut = false;             // the line breaks in the middle
    bool held = false;            // comes when the test says release()
    int dripMs = 0;               // a byte at a time, so long apart
    bool endless = false;         // the body, then more and more
};

class Broken : public QTcpServer
{
public:
    std::map<QByteArray, std::vector<Reply>> says;   // "GET /v1/me" -> its answers in turn, the last for good
    std::vector<QByteArray> heard;                   // the whole requests
    std::vector<std::function<void()>> held;
    void release() { for (const auto& say : held) say(); held.clear(); }

    Broken()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = nextPendingConnection())
            {
                connect(s, &QTcpSocket::readyRead, s, [this, s, all = QByteArray()]() mutable { all += s->readAll(); if (whole(all)) { answer(s, all); all.clear(); } });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
    QString url() const { return QString("http://127.0.0.1:%1").arg(serverPort()); }
    int count(const QByteArray& what) const { int n = 0; for (const QByteArray& h : heard) n += h.startsWith(what + " "); return n; }

private:
    static bool whole(const QByteArray& all)
    {
        const qsizetype end = all.indexOf("\r\n\r\n");
        if (end < 0) return false;
        const auto m = QRegularExpression("content-length: (\\d+)", QRegularExpression::CaseInsensitiveOption).match(QString::fromLatin1(all.left(end)));
        return all.size() >= end + 4 + (m.hasMatch() ? m.captured(1).toInt() : 0);
    }
    void answer(QTcpSocket* s, const QByteArray& all)
    {
        heard.push_back(all);
        const QList<QByteArray> first = all.left(all.indexOf("\r\n")).split(' ');
        std::vector<Reply>& left = says[first.value(0) + " " + first.value(1)];
        const Reply r = left.empty() ? Reply{404, "{\"error\": \"not found\"}"} : left.front();
        if (left.size() > 1) left.erase(left.begin());
        if (r.silent) return;
        // (the game may have hung up by then)
        if (r.held) held.push_back([this, s = QPointer<QTcpSocket>(s), r] { if (s) say(s, r); });
        else say(s, r);
    }
    void say(QTcpSocket* s, const Reply& r)
    {
        s->write("HTTP/1.1 " + QByteArray::number(r.status) + " X\r\nConnection: close\r\n" + r.head
                 + (r.status == 204 || r.endless ? QByteArray() : "Content-Length: " + QByteArray::number(r.body.size()) + "\r\n") + "\r\n");
        if (r.endless)
        {
            s->write(r.body);
            const auto more = [s] { if (s->bytesToWrite() < 1 << 20) s->write(QByteArray(1 << 20, ' ')); };
            connect(s, &QTcpSocket::bytesWritten, s, more);
            more();
        }
        else if (r.dripMs)
        {
            auto* t = new QTimer(s);
            connect(t, &QTimer::timeout, s, [s, left = r.body]() mutable {
                s->write(left.left(1));
                left.remove(0, 1);
                if (left.isEmpty()) s->disconnectFromHost();
            });
            t->start(r.dripMs);
        }
        else
        {
            s->write(r.cut ? r.body.left(r.body.size() / 2) : r.body);
            s->disconnectFromHost();
        }
    }
};

inline QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

inline const QByteArray SignedOut = "{\"error\": \"signed out\"}", Html = "<!doctype html><title>Welcome to the hotel</title>";

inline Reply Me(bool team = false, const QString& name = "route19_runner")
{
    return {200, json({{"name", name}, {"switches", QJsonObject{{"sync_team", team}, {"telemetry", false}, {"report_name", false}, {"may_message", false}}}})};
}

inline Reply Signin(const Broken& b, QJsonObject other = {})
{
    QJsonObject o{{"url", b.url() + "/connect/1"}, {"secret", TokenB}, {"code", "KQTM"}, {"expires_in", 600}};
    for (auto it = other.begin(); it != other.end(); ++it) o[it.key()] = it.value();
    return {201, json(o)};
}

inline Reply Session(const QString& session = TokenA)
{
    QJsonObject o = QJsonDocument::fromJson(Me().body).object();
    o["session"] = session;
    return {200, json(o)};
}

// ---- the service's own code ------------------------------------------------------------------------

// The player's browser: follows the pages as a player would click them
struct Browser
{
    QNetworkAccessManager net;

    QByteArray get(const QUrl& url, const QByteArray* form = nullptr)
    {
        QNetworkRequest r(url);
        r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        r.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
        QNetworkReply* reply = form ? net.post(r, *form) : net.get(r);
        until([&] { return reply->isFinished(); });
        reply->deleteLater();
        return reply->readAll();
    }
    // The service's page, Continue, then Authorize or Cancel at the pretend Discord -> the first page's text
    QString signin(const QUrl& url, const char* choice)
    {
        const QString page = QString::fromUtf8(get(url));
        QByteArray form;
        for (const auto& hidden : QRegularExpression("type=\"hidden\" name=\"(\\w+)\" value=\"(\\w+)\"").globalMatch(page))
            form += (form.isEmpty() ? "" : "&") + hidden.captured(1).toLatin1() + "=" + hidden.captured(2).toLatin1();
        const QString discord = QString::fromUtf8(get(url, &form));
        const QString href = QRegularExpression(QString("href=\"([^\"]+)\">%1<").arg(choice)).match(discord).captured(1).replace("&amp;", "&");
        check(!form.isEmpty() && !href.isEmpty(), std::string("(the browser's way to ") + choice + ")");
        get(QUrl(href));
        return page;
    }
};

inline int freePort()
{
    QTcpServer s;
    s.listen(QHostAddress::LocalHost);
    return s.serverPort();
}

class StandIn
{
public:
    explicit StandIn(const QString& script)
    {
        node.setProcessChannelMode(QProcess::MergedChannels);
        node.start("node", {script, "--port", QString::number(port)});
        QByteArray said;
        ok = until([&] { said += node.readAll(); return said.contains("stand-in:") || node.state() == QProcess::NotRunning; }, 20000) && said.contains("stand-in:");
        check(ok, "the service's stand-in starts (node 24 or later): " + said.toStdString());
    }
    ~StandIn() { node.kill(); node.waitForFinished(5000); }
    bool runs() const { return ok; }
    QString url() const { return QString("http://127.0.0.1:%1").arg(port); }
    QJsonObject kept() { return QJsonDocument::fromJson(browser.get(QUrl(url() + "/stand-in/kept"))).object(); }
    void leaveMessage(const QByteArray& words) { browser.get(QUrl(url() + "/stand-in/message"), &words); }

private:
    const int port = freePort();
    QProcess node;
    Browser browser;
    bool ok = false;
};

#endif
