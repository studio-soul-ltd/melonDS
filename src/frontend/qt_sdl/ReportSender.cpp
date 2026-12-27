/*
    Duotone crash reports: sending one (see ReportSender.h). GPL-3.0, like melonDS.
*/
#include "ReportSender.h"

#include <QDateTime>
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
const int TimeoutMs = 30000;   // one try with nothing moving (pick 14)
// One try's whole time, however slowly the bytes still move: the transfer timeout above only
// counts a silent connection, and a crawling one once sat on "Sending..." for minutes (card
// 0jvmiu0o F1). Two tries and the pause between them: about 1.5 minutes at most.
const int AttemptMs = 45000;
const int MaxTries = 2;        // a timeout or a 5xx: once more
const char* const SendsFile = "report_sends.txt";   // (in the data folder: one send's time a line, ms since the epoch)
const qint64 MaxBytes = 8 * 1024 * 1024;   // the service's cap (the Worker's MAX_BYTES)
}

ReportSender::ReportSender(const QString& dataDir, QObject* parent) : QObject(parent), dataDir(dataDir) {}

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
    if (!MaySend(dataDir))
    {
        QTimer::singleShot(0, this, [this] {
            emit finished(false, QString("%1 reports have been sent from here in the last hour: try again later").arg(PerHour), QString());
        });
        return;
    }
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
    int deadline = AttemptMs;
#ifndef IRON_RELEASE
    if (qEnvironmentVariableIsSet("IRON_REPORT_ATTEMPT_MS")) deadline = qEnvironmentVariableIntValue("IRON_REPORT_ATTEMPT_MS");   // (tests: a stalled service)
#endif
    // (the reply's own child: gone with it when the answer came first; abort() answers as a timeout)
    QTimer::singleShot(deadline, reply, [reply] { if (reply->isRunning()) reply->abort(); });
}

void ReportSender::answered(QNetworkReply* reply)
{
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 201 || status == 200)
    {
        const QString id = QJsonDocument::fromJson(reply->readAll()).object().value("id").toString();
        noteSent();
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

namespace
{
// the sends in the data folder's list newer than an hour ago, oldest first
QList<qint64> recentSends(const QString& dataDir, qint64 now)
{
    QList<qint64> out;
    QFile f(dataDir + "/" + SendsFile);
    if (!f.open(QIODevice::ReadOnly)) return out;
    for (const QByteArray& line : f.readAll().split('\n'))
    {
        bool ok = false;
        const qint64 t = line.trimmed().toLongLong(&ok);
        if (ok && t > now - 3600 * 1000 && t <= now) out.append(t);
    }
    return out;
}
}

bool ReportSender::MaySend(const QString& dataDir)
{
    return recentSends(dataDir, QDateTime::currentMSecsSinceEpoch()).size() < PerHour;
}

void ReportSender::noteSent()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QList<qint64> sends = recentSends(dataDir, now);   // (older ones drop out: the file stays a few lines)
    sends.append(now);
    QFile f(dataDir + "/" + SendsFile);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    for (qint64 t : sends) f.write(QByteArray::number(t) + "\n");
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
#ifndef IRON_RELEASE
    // (tests: no window of the computer's opens; the path goes into this file, a line each)
    if (qEnvironmentVariableIsSet("IRON_REPORT_REVEAL"))
    {
        QFile f(qEnvironmentVariable("IRON_REPORT_REVEAL"));
        return f.open(QIODevice::Append) && f.write(path.toUtf8() + "\n") > 0;
    }
#endif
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
