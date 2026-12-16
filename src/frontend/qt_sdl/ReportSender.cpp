/*
    Duotone crash reports: sending one (see ReportSender.h). GPL-3.0, like melonDS.
*/
#include "ReportSender.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSslSocket>
#include <QTimer>
#include <QUrl>

#ifdef __ANDROID__
#include <QCoreApplication>
#include <QJniObject>
#endif

#include "Config.h"

namespace
{
const int TimeoutMs = 30000;   // one try (pick 14)
const int MaxTries = 2;        // a timeout or a 5xx: once more
const qint64 MaxBytes = 8 * 1024 * 1024;   // the service's cap (the Worker's MAX_BYTES)
}

ReportSender::ReportSender(QObject* parent) : QObject(parent) {}

QString ReportSender::ServiceUrl(const QString& dataDir)
{
    QString u;
#ifndef IRON_RELEASE
    u = qEnvironmentVariable("IRON_REPORT_URL");   // (tests: the local stand-in)
#endif
    if (u.isEmpty()) u = Config::GetGlobalTable().GetQString("Duotone.ReportURL");
    if (u.isEmpty())
    {
        QFile f(dataDir + "/report_url.txt");
        if (f.open(QIODevice::ReadOnly)) u = QString::fromUtf8(f.readAll()).trimmed();
    }
    while (u.endsWith('/')) u.chop(1);
    return u.startsWith("https://") || u.startsWith("http://127.0.0.1") || u.startsWith("http://localhost") ? u : QString();
}

void ReportSender::send(const QString& serviceUrl, const QString& path, const QByteArray& summaryJson)
{
    url = serviceUrl;
    file = path;
    summary = summaryJson;
    tries = 0;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
    {
        QTimer::singleShot(0, this, [this] { emit finished(false, "the report file couldn't be read", QString()); });
        return;
    }
    if (f.size() > MaxBytes)
    {
        QTimer::singleShot(0, this, [this] { emit finished(false, "the report is too big to send", QString()); });
        return;
    }
    body = f.readAll();
    if (!net) net = new QNetworkAccessManager(this);
    attempt();
}

void ReportSender::attempt()
{
    tries++;
    QNetworkRequest req(QUrl(url + "/v1/reports"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/zip");
    req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("Duotone/") + DUOTONE_APP_VERSION);
    req.setRawHeader("X-Duotone-Summary", summary.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    req.setTransferTimeout(TimeoutMs);
    QNetworkReply* reply = net->post(req, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply] { answered(reply); });
}

void ReportSender::answered(QNetworkReply* reply)
{
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 201 || status == 200)
    {
        const QString id = QJsonDocument::fromJson(reply->readAll()).object().value("id").toString();
        emit finished(true, "sent", id);
        return;
    }
    const bool again = status >= 500 || reply->error() == QNetworkReply::OperationCanceledError
                       || reply->error() == QNetworkReply::TimeoutError;
    if (again && tries < MaxTries)
    {
        QTimer::singleShot(2000, this, [this] { attempt(); });
        return;
    }
    QString why;
    if (status == 429) why = "too many reports from this network just now: try again later";
    else if (status == 413) why = "the report is too big to send";
    else if (status >= 400 && status < 500) why = QString("the service refused it (%1)").arg(status);
    else if (status >= 500) why = "the service isn't working right now";
    else if (reply->error() == QNetworkReply::TimeoutError || reply->error() == QNetworkReply::OperationCanceledError)
        why = "it took too long (a slow connection?)";
    else why = "no connection to the service";
    fprintf(stderr, "Duotone report: upload failed (%d, %s)\n", status, reply->errorString().toUtf8().constData());
    emit finished(false, why, QString());
}

void ReportSender::NoteTls()
{
    const bool tls = QSslSocket::supportsSsl();
    fprintf(stderr, "Duotone report: https %s (%s)\n", tls ? "works" : "DOESN'T WORK: reports can't be sent",
            QSslSocket::sslLibraryVersionString().toUtf8().constData());
}

bool ReportSender::CanShare()
{
#ifdef __ANDROID__
    return true;
#else
    return false;
#endif
}

bool ReportSender::Share(const QString& path)
{
#ifdef __ANDROID__
    QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticMethod<jboolean>("com/duotone/melonds/DuotoneReports", "share",
                                                  "(Landroid/content/Context;Ljava/lang/String;)Z", ctx.object(),
                                                  QJniObject::fromString(path).object<jstring>());
#else
    (void)path;
    return false;
#endif
}

bool ReportSender::Reveal(const QString& path)
{
#if defined(__APPLE__) && !defined(__ANDROID__)
    return QProcess::startDetached("/usr/bin/open", {"-R", path});
#elif defined(_WIN32)
    return QProcess::startDetached("explorer.exe", {"/select," + QDir::toNativeSeparators(path)});
#elif defined(__ANDROID__)
    (void)path;
    return false;
#else
    return QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}
