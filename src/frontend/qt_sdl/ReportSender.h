/*
    Duotone crash reports: sending one (Duotone docs/CRASH_REPORTS.md "The upload").

    Send uploads the .duoreport to the report service: POST <url>/v1/reports, the zip as the body
    (application/zip), X-Duotone-Summary = report.json's short fields as base64url JSON
    (DuoReport::SummaryJson), User-Agent Duotone/<version>. Nothing else goes: no id, no cookie.
    The service (a Cloudflare Worker + R2, Duotone's tools/reports/) answers 201 {"id"}, 400, 413,
    429 or 5xx; a timeout or a 5xx is tried once more, a 4xx never.

    The service's address (ServiceUrl): a developer's IRON_REPORT_URL (not in the player build),
    else the config's Duotone.ReportURL, else <data folder>/report_url.txt (copied from the player's
    bundle: tools/release/bundle.sh writes it when DUOTONE_REPORT_URL is set). None: nothing can
    be sent and the screen offers the fallbacks.

    At most PerHour reports an hour leave this device (SentLastHour / NoteSent: the data folder's
    report_sends.txt): the Debug corner doesn't open its page past it, and the report page says so
    instead of sending (its fallbacks stay). The service has its own limit by network address
    (Duotone's tools/reports/), the one a sender who isn't this app meets.

    One try ends after 45 s however slowly it moves (card 0jvmiu0o F1); two tries at most.

    The fallbacks, so a report is never lost: Share (Android's share sheet: DuotoneReports.share,
    our own FileProvider) and Reveal (a PC's file manager on the file).

    GPL-3.0, like melonDS.
*/
#ifndef REPORTSENDER_H
#define REPORTSENDER_H

#include <QByteArray>
#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

class ReportSender : public QObject
{
    Q_OBJECT

public:
    explicit ReportSender(QObject* parent = nullptr);

    // Where reports go ("" = nowhere set up). dataDir: the data folder (report_url.txt).
    static QString ServiceUrl(const QString& dataDir);

    // Uploads `file` with its summary (the JSON): finished() comes once, on the GUI thread.
    void send(const QString& url, const QString& file, const QByteArray& summaryJson);

    // Reports this device may send an hour, and how many it sent in the last hour (dataDir: the data
    // folder); NoteSent: one more, now (when the service has it)
    static constexpr int PerHour = 3;
    static int SentLastHour(const QString& dataDir);
    static bool MaySend(const QString& dataDir) { return SentLastHour(dataDir) < PerHour; }
    static void NoteSent(const QString& dataDir);

    // At start, to stderr (and so the flight recorder): whether this build can speak https
    // (QSslSocket::supportsSsl; Android: the APK's own OpenSSL, emulator/android/build.sh).
    static void NoteTls();

    // The fallbacks: Android's share sheet (CanShare: only there), a PC's file manager.
    static bool CanShare();
    static bool Share(const QString& file);
    static bool Reveal(const QString& file);

signals:
    // ok: the service has it (id: its name there). Else `message` says why, for the player.
    void finished(bool ok, const QString& message, const QString& id);

private:
    void attempt();
    void answered(QNetworkReply* reply);

    QNetworkAccessManager* net = nullptr;
    QString url, file;
    QByteArray body, summary;
    int tries = 0;
};

#endif
