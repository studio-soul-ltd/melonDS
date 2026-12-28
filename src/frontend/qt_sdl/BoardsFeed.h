/*
    Duotone: the lines for the gates' electric boards, from our service (GPL-3.0, same as melonDS). Duotone's
    docs/BOARDS_FEED.md (the file and the HTTP answers), docs/GATE_BOARDS.md "Live lines". LiveBoards.h puts
    them into the game.

    One per program, made on the GUI thread. While the setting is on it asks GET <address>/v1/boards at start, and
    again every half an hour as long as a game runs. The request says the app's version, and which answer is here
    already (If-None-Match); nothing about the player, the save or this device, no cookie, no language of theirs.
    No address (ServiceAddress.h) = it never asks, and the boards keep the game's own lines.

    The last good answer is kept in one file and counts for three days after the service last confirmed it, so a
    short time offline changes nothing and an old line doesn't stay for ever.
*/
#ifndef BOARDSFEED_H
#define BOARDSFEED_H

#include <atomic>
#include <functional>
#include <mutex>

#include <QByteArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QString>
#include <QTimer>

class BoardsFeed
{
public:
    struct Setup
    {
        QString address;                // the service's, "" = none
        QString file;                   // where the last good answer is kept
        std::function<bool()> on;       // the setting; any thread
        std::function<qint64()> now;    // Unix seconds; any thread
    };
    explicit BoardsFeed(Setup setup);
    ~BoardsFeed();
    BoardsFeed(const BoardsFeed&) = delete;
    BoardsFeed& operator=(const BoardsFeed&) = delete;

    static Setup ForPlayers(const QString& dataDir);
    // The program's own, any thread. Main makes it before a game runs and it outlives them all; nullptr before that.
    static BoardsFeed* Shared();

    bool possible() const { return !setup.address.isEmpty(); }   // there is a service to ask; any thread
    // Any thread, by a game that runs: the feed it may show now, "" = none.
    QByteArray forGame();
    // GUI thread: asks if it is time to. A timer does this every minute.
    void look();
    bool busy() const { return asking != nullptr; }   // GUI thread: a request is on its way

    QJsonObject state() const;   // {on, address (there is one), asked, status (the last answer's, 0 = none came), bytes, confirmed}

    static constexpr qint64 AskEvery = 30 * 60, KeptFor = 3 * 24 * 3600;   // seconds

private:
    struct Answer
    {
        QByteArray feed, etag;
        qint64 confirmed = 0;   // when the service last said this is it
    };
    void read();
    void keep(const Answer& answer);
    void answered(QNetworkReply* reply);

    const Setup setup;
    QNetworkAccessManager net;
    QTimer timer;
    QNetworkReply* asking = nullptr;
    qint64 askedAt = 0;   // 0 = not yet

    std::atomic<bool> played{true};   // a game wanted the feed since it was last asked for (at start: ask in any case)
    std::atomic<int> asked{0}, status{0};
    mutable std::mutex lock;   // for `last`
    Answer last;
};

#endif
