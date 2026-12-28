/*
    Duotone: asking for the gates' live lines (BoardsFeed.h; Duotone docs/BOARDS_FEED.md "HTTP"), against a small
    service in this program, with a clock and a setting of the test's:
      - when it asks, and what the request says;
      - what each answer does to the lines a game may show, and to the kept file;
      - no address, or the setting off: it never asks.

        cmake --build <build> --target duotone-boardsfeed-tests && <build>/duotone-boardsfeed-tests
        (Duotone: make emulator-boards-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <memory>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include "BoardsFeed.h"
#include "ServiceAddress.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what);
}

const QByteArray OneLine = R"({"format": 1, "serial": 1, "off": false, "lines": []})";
const QByteArray Another = R"({"format": 1, "serial": 2, "off": true, "lines": []})";

// Answers every request with `reply` and keeps the last request.
struct Service
{
    QTcpServer server;
    QByteArray reply, request;
    int requests = 0;

    Service()
    {
        server.listen(QHostAddress::LocalHost);
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            QTcpSocket* socket = server.nextPendingConnection();
            auto got = std::make_shared<QByteArray>();
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket, got] {
                *got += socket->readAll();
                if (!got->endsWith("\r\n\r\n")) return;
                request = *got;
                requests++;
                socket->write(reply);
                socket->disconnectFromHost();
            });
        });
    }
    QString address() const { return QString("http://127.0.0.1:%1").arg(server.serverPort()); }
    void says(const QByteArray& status, const QByteArray& body = "", const QByteArray& headers = "")
    {
        reply = "HTTP/1.1 " + status + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n" + headers + "\r\n" + body;
    }
};

struct World
{
    Service service;
    QTemporaryDir folder;
    qint64 now = 1'800'000'000;
    bool on = true;

    BoardsFeed::Setup setup(const QString& address) { return {address, file(), [this] { return on; }, [this] { return now; }}; }
    BoardsFeed::Setup setup() { return setup(service.address()); }
    QString file() const { return folder.filePath("boards_feed.json"); }

    // Lets the program run until `done`; false after five seconds
    template <typename Done> static bool until(Done done)
    {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
        return done();
    }
    static bool answered(const BoardsFeed& feed, int status) { return until([&] { return feed.state()["status"].toInt() == status; }); }
    // A game runs, half an hour goes by, it asks again; its answer has come
    bool askAgain(BoardsFeed& feed)
    {
        const int before = service.requests;
        feed.forGame();
        now += BoardsFeed::AskEvery;
        feed.look();
        return until([&] { return service.requests > before && !feed.busy(); });
    }
};

void asking()
{
    World w;
    w.service.says("200 OK", OneLine, "ETag: W/\"17\"\r\nSet-Cookie: who=me\r\n");
    BoardsFeed feed(w.setup());
    check(BoardsFeed::Shared() == &feed, "the program's own");
    check(feed.forGame().isEmpty(), "nothing before the first answer");
    check(World::answered(feed, 200) && feed.forGame() == OneLine, "it asks at start and takes the answer");
    const QByteArray first = w.service.request.toLower();
    check(first.startsWith("get /v1/boards http/1.1\r\n"), "the address");
    check(first.contains("\r\nuser-agent: duotone/"), "it says the app's version");
    check(first.contains("\r\naccept-language: en\r\n"), "not the player's language");
    check(!first.contains("if-none-match"), "no earlier answer to name");

    feed.look();
    w.now += BoardsFeed::AskEvery - 1;
    feed.look();
    check(feed.state()["asked"].toInt() == 1, "not again within the half hour");

    w.service.says("304 Not Modified");
    check(w.askAgain(feed) && w.service.requests == 2, "again after it");
    const QByteArray second = w.service.request.toLower();
    check(second.contains("\r\nif-none-match: w/\"17\"\r\n"), "naming the answer it has");
    check(!second.contains("cookie"), "without the cookie");

    w.now += BoardsFeed::AskEvery;
    feed.look();
    check(feed.state()["asked"].toInt() == 2, "not while no game runs");
}

void answers()
{
    World w;
    w.service.says("200 OK", OneLine, "ETag: \"1\"\r\n");
    BoardsFeed feed(w.setup());
    World::answered(feed, 200);

    for (const char* status : {"500 Internal Server Error", "302 Found", "429 Too Many Requests"})
    {
        w.service.says(status, "", "Location: /elsewhere\r\n");
        const int before = w.service.requests;
        check(w.askAgain(feed) && feed.forGame() == OneLine, "an answer that says nothing about the lines keeps them");
        check(w.service.requests == before + 1, "one request: a redirect isn't followed");
    }
    for (const QByteArray& body : {QByteArray("<html>Sign in to this network</html>"), QByteArray(R"({"format": 2})"), QByteArray(70'000, ' ') + OneLine})
    {
        w.service.says("200 OK", body);
        check(w.askAgain(feed) && feed.forGame() == OneLine, "a page that isn't a feed, or not for this app, keeps them");
    }

    w.service.says("304 Not Modified");
    w.askAgain(feed);
    w.now -= 300;
    check(feed.forGame() == OneLine, "a clock put back a little changes nothing");
    w.now += 300 + BoardsFeed::KeptFor;
    check(feed.forGame() == OneLine, "three days after it was confirmed: still");
    w.now += 1;
    check(feed.forGame().isEmpty(), "and then no longer");
    check(w.askAgain(feed) && feed.forGame() == OneLine, "until the service confirms it again");

    w.service.says("200 OK", Another, "ETag: \"2\"\r\n");
    check(w.askAgain(feed) && feed.forGame() == Another, "a new one replaces it");
    w.service.says("404 Not Found");
    check(w.askAgain(feed) && feed.forGame().isEmpty() && !QFile::exists(w.file()), "nothing published: the copy goes");
}

void theNextStart()
{
    World w;
    w.service.says("200 OK", OneLine, "ETag: \"1\"\r\n");
    {
        BoardsFeed feed(w.setup());
        World::answered(feed, 200);
    }
    check(BoardsFeed::Shared() == nullptr, "gone with its owner");
    w.service.says("304 Not Modified");
    {
        BoardsFeed feed(w.setup());
        check(feed.forGame() == OneLine, "the copy is there before it has asked");
        check(World::answered(feed, 304) && w.service.request.toLower().contains("if-none-match: \"1\""), "and named in the request");
    }
    {
        const BoardsFeed::Setup other = w.setup("http://localhost:" + QString::number(w.service.server.serverPort()));
        BoardsFeed feed(other);
        check(feed.forGame().isEmpty(), "another service's copy isn't used");
    }
    QFile kept(w.file());
    check(kept.open(QIODevice::WriteOnly) && kept.write("{\"feed\":") > 0, "a damaged copy");
    kept.close();
    BoardsFeed feed(w.setup());
    check(feed.forGame().isEmpty(), "isn't used");
}

void neverAsks()
{
    World w;
    w.service.says("200 OK", OneLine);
    {
        BoardsFeed feed(w.setup(QString()));
        feed.look();
        check(feed.forGame().isEmpty() && feed.state()["asked"].toInt() == 0, "no address: it never asks");
    }
    w.on = false;
    BoardsFeed feed(w.setup());
    feed.look();
    check(feed.state()["asked"].toInt() == 0, "switched off: it never asks");
    w.on = true;
    feed.look();
    check(World::answered(feed, 200) && feed.forGame() == OneLine, "switched on: it asks without a new start");
    w.on = false;
    check(feed.forGame().isEmpty(), "switched off again: the lines go at once");
}

void addresses()
{
    const QTemporaryDir folder;
    const auto from = [&](const QString& text) { return ServiceAddress(text, folder.filePath("url.txt")); };
    check(from("https://a.example//") == "https://a.example", "https, without the last /");
    check(from("http://127.0.0.1:7932") == "http://127.0.0.1:7932" && from("http://localhost:1") == "http://localhost:1", "this computer");
    for (const char* bad : {"http://a.example", "http://127.0.0.1.a.example", "http://localhost@a.example", "ftp://a.example", "https://", "words"})
        check(from(bad).isEmpty(), bad);
    check(from("").isEmpty(), "nowhere set up");
    QFile file(folder.filePath("url.txt"));
    check(file.open(QIODevice::WriteOnly) && file.write("https://b.example/\nmore\n") > 0, "the bundle's file");
    file.close();
    check(from("") == "https://b.example", "its first line");
    check(from("https://a.example") == "https://a.example", "a chosen one goes first");
}
}

int main(int argc, char** argv)
{
    const QCoreApplication app(argc, argv);
    asking();
    answers();
    theNextStart();
    neverAsks();
    addresses();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
