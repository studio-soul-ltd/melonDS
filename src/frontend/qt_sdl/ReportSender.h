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

    At most PerHour reports an hour leave this device (the data folder's report_sends.txt, one send's
    time a line): send() refuses past it (finished with the reason: the page's fallbacks stay) and
    counts a send itself when the service has it. The Debug corner asks MaySend first, so it makes
    no report the sender would refuse. The file is read and written on the GUI thread (send,
    answered) and read on the emulator thread (MaySend from the shell): a read racing a write sees
    the old count or the new, never more harm than one send early or late. The service has its own limit by network address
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
    // dataDir: the data folder (the send count)
    explicit ReportSender(const QString& dataDir, QObject* parent = nullptr);

    // Where reports go ("" = nowhere set up). dataDir: the data folder (report_url.txt).
    static QString ServiceUrl(const QString& dataDir);

    // Uploads `file` with its summary (the JSON): finished() comes once, on the GUI thread.
    void send(const QString& url, const QString& file, const QByteArray& summaryJson);

    // Reports this device may send an hour; whether another may go now (dataDir: the data folder)
    static constexpr int PerHour = 3;
    static bool MaySend(const QString& dataDir);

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
    void noteSent();   // one more send, now (in the data folder's list)

    QNetworkAccessManager* net = nullptr;
    QString dataDir, url, file;
    QByteArray body, summary;
    int tries = 0;
};

#endif
