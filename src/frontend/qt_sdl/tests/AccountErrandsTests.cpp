/*
    Duotone: the tests of what the account sends and fetches on its own (AccountErrands.h; Duotone docs/ACCOUNT_CLIENT.md
    "Errands"). GPL-3.0, like melonDS.

      - who never connected, or hasn't answered the questions: the store isn't read and nothing is asked;
      - each errand only with its own switch on, and only when its piece is there;
      - nothing more than was agreed: the play data's fields are counted one by one;
      - no internet, a full or broken service, a session that is over, a switch turned off in the middle.
*/
#include "AccountErrandsTests.h"

#include <algorithm>

#include <QJsonArray>

#include "AccountErrands.h"
#include "AccountServices.h"

namespace
{
const QString Report = "20261228-101500-ab12cd", Message = QString(32, 'c');
constexpr qint64 HalfHour = 30 * 60;
const QByteArray Mine = "POST /v1/reports/" + Report.toLatin1() + "/mine";

const QByteArray& Png()   // the smallest there is
{
    static const QByteArray png = QByteArray::fromBase64("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGNgAAAAAgABSK+kcQAAAABJRU5ErkJggg==");
    return png;
}

AccountTeam TeamOf(int mons, int badges = 2)
{
    AccountTeam t;
    for (int i = 0; i < mons; i++)
    {
        DuoMon m{};
        m.species = uint16_t(504 + i); m.level = 20; m.ability = 50; m.nature = 3; m.item = 234;
        m.moves[0] = 33; m.moves[1] = 45;
        m.evs[1] = 12;
        m.prefix_count = 1; m.prefixes[0] = 7;
        t.mons.push_back(m);
    }
    t.badges = badges;
    t.trainer = "Nate";
    t.save = 1;
    return t;
}

Reply Switches(bool on)
{
    return {200, json({{"name", "route19_runner"}, {"switches", QJsonObject{{"sync_team", on}, {"telemetry", on}, {"report_name", on}, {"may_message", on}}}})};
}

Reply Waiting(const QString& id = Message) { return {200, json({{"messages", QJsonArray{QJsonObject{{"id", id}, {"text", "Hello!"}, {"sent", 1798400000}}}}})}; }

// The game's side of it: an account and its errands, every wait short
struct Errands
{
    Game game;
    std::vector<std::vector<AccountMail::Message>> shown;
    std::atomic<int> drawn{0};
    enum class Draws { Pictures, NotNow, Never };
    std::atomic<Draws> draws{Draws::Pictures};
    QDate today{2026, 12, 28};
    qint64 clock = 1798400000;     // (stands still unless a test moves it)
    int againMs = 50;              // from the next start()
    std::unique_ptr<AccountErrands> run;

    explicit Errands(const QString& service, const QString& pieces = "all") : game(service, 500), pieces(pieces) { start(); }
    void start()
    {
        run.reset();
        game.start();
        AccountErrands::Parts p;
        p.messages = [this](std::vector<AccountMail::Message> m) { shown.push_back(std::move(m)); };
        p.pictures.draw = [this](const AccountTeam& team, const QString&) -> AccountTeamPictures::Drawn {
            drawn++;
            if (draws == Draws::NotNow) return {};
            return std::vector<QByteArray>(draws == Draws::Never ? 0 : team.mons.size() + 1, Png());
        };
        p.today = [this] { return today; };
        p.version = "0.3.0";
        p.pictures.now = [this] { return clock; };
        p.reportAgainMs = p.pictures.stillMs = 50;
        p.pictures.againMs = againMs;
        p.limitMs = 500;
        run = std::make_unique<AccountErrands>(*game.account, AccountPieces::Of(pieces), std::move(p));
    }
    void connectedBefore(bool answered = true)
    {
        game.shelf->set(TokenA.toLatin1());
        game.marks->questions = game.marks->thanks = answered;
        start();   // (the account looks at the settings once, when the app starts)
    }
    // What waits on the page now
    std::vector<AccountMail::Message> last() const { return shown.empty() ? std::vector<AccountMail::Message>{} : shown.back(); }
    // Everything a game says, for a while
    void play(const AccountTeam& team, int ms = 400)
    {
        for (int i = 0; i < ms / 20; i++) { run->playing(team); pass(20); }
    }
    bool playUntil(const AccountTeam& team, const std::function<bool()>& ready)
    {
        for (int i = 0; i < 300 && !ready(); i++) { run->playing(team); pass(20); }
        return ready();
    }
    void everything()
    {
        run->reportSent(Report);
        run->opened();
        run->seen(Message);
        play(TeamOf(3));
    }

private:
    QString pieces;
};

void allGood(Broken& b)
{
    b.says["GET /v1/me"] = {Switches(true)};
    b.says["GET /v1/messages"] = {Waiting()};
    b.says["POST /v1/messages/" + Message.toLatin1() + "/read"] = {{204}};
    b.says["POST /v1/telemetry"] = {{204}};
    b.says[Mine] = {{204}};
    for (int i = 0; i < 7; i++) b.says["PUT /v1/team/" + QByteArray::number(i)] = b.says["DELETE /v1/team/" + QByteArray::number(i)] = {{204}};
}

int pictures(const Broken& b)
{
    return int(std::count_if(b.heard.begin(), b.heard.end(), [](const QByteArray& h) { return h.startsWith("PUT /v1/team/") || h.startsWith("DELETE /v1/team/"); }));
}

// ---- who sends nothing ------------------------------------------------------------------------------

void silence()
{
    {
        Broken b;
        allGood(b);
        Errands e(b.url());
        e.game.shelf->stuck = true;   // (a store that is read would show: the account would wait for it)
        e.everything();
        check(b.heard.empty() && e.game.view().phase == Phase::NotConnected && e.shown.empty() && !e.drawn, "errands: never connected: nothing is asked, read, shown or drawn");
        e.game.shelf->stuck = false;
    }
    {
        Broken b;
        allGood(b);
        Errands e(b.url());
        e.connectedBefore(false);
        e.everything();
        check(b.heard.empty() && !e.drawn, "errands: the questions aren't answered: nothing is asked");
    }
    {
        Broken b;
        allGood(b);
        b.says["GET /v1/me"] = {Switches(false)};
        Errands e(b.url());
        e.connectedBefore();
        e.everything();
        check(b.count("GET /v1/me") == 1 && b.heard.size() == 1 && !e.drawn, "errands: every switch off: only the switches are asked for, once");
    }
    {
        Broken b;
        allGood(b);
        Errands e(b.url(), "");
        e.connectedBefore();
        e.everything();
        check(b.heard.empty() && !e.drawn, "errands: no piece is there: nothing is asked");
    }
    struct Only { const char* piece; const char* asks; };
    for (const Only& o : {Only{"report_name", "POST /v1/reports/"}, Only{"messages", "/v1/messages"}, Only{"play_data", "POST /v1/telemetry"}, Only{"sync_team", "/v1/team/"}})
    {
        Broken b;
        allGood(b);
        Errands e(b.url(), o.piece);
        e.connectedBefore();
        e.everything();
        bool own = b.heard.size() > 1;
        for (const QByteArray& h : b.heard) own = own && (h.startsWith("GET /v1/me ") || h.left(h.indexOf('\r')).contains(o.asks));
        check(own, std::string("errands: only the piece ") + o.piece + ": only its own requests");
    }
}

// ---- each one ---------------------------------------------------------------------------------------

void aReport()
{
    Broken b;
    allGood(b);
    b.says[Mine] = {{503, "{\"error\": \"later\"}"}, {204}};
    Errands e(b.url(), "report_name");
    e.connectedBefore();
    e.run->reportSent(Report);
    check(until([&] { return b.count(Mine) == 2; }), "a report's name: the bot couldn't write it: asked once more");
    pass(200);
    check(b.count(Mine) == 2, "a report's name: ... and then no more");

    b.says[Mine] = {{503, "{\"error\": \"later\"}"}};
    e.run->reportSent(Report);
    pass(400);
    check(b.count(Mine) == 4, "a report's name: never written: twice in all");
    e.run->reportSent("../me");
    pass(100);
    check(b.heard.size() == 5, "a report's name: something that is no number isn't asked");
    b.says[Mine] = {{429, "{\"error\": \"too many tries\"}"}};
    e.run->reportSent(Report);
    pass(400);
    check(b.count(Mine) == 5, "a report's name: enough for today: left");
}

void messages()
{
    Broken b;
    allGood(b);
    Errands e(b.url(), "messages");
    e.connectedBefore();
    pass(50);
    check(b.heard.empty(), "messages: not before the pages are opened");
    e.run->opened();
    check(until([&] { return !e.shown.empty(); }) && e.last().size() == 1 && e.last()[0].text == "Hello!", "messages: opened: it is there");
    const QByteArray told = "POST /v1/messages/" + Message.toLatin1() + "/read";
    b.says[told] = {{503, {}}, {204}};
    e.run->seen(Message);
    check(until([&] { return b.count(told) == 1; }), "messages: closed: the service hears it");
    pass(50);
    e.run->opened();
    check(until([&] { return b.count(told) == 2; }) && e.last().empty(), "messages: ... it didn't: a closed one isn't shown again, and it is told again");

    b.says["GET /v1/messages"] = {Waiting(QString(32, 'd'))};
    e.run->opened();
    check(until([&] { return e.last().size() == 1; }), "messages: another one");
    b.says["DELETE /v1/me"] = {{204}};
    e.game->disconnectAccount();
    e.game.comesTo(Phase::NotConnected);
    check(until([&] { return e.last().empty(); }), "messages: disconnected: it goes");
}

void playData()
{
    Broken b;
    allGood(b);
    Errands e(b.url(), "play_data");
    e.connectedBefore();
    const QByteArray to = "POST /v1/telemetry";
    e.play(TeamOf(3));
    check(b.count(to) == 1, "play data: once a day");
    const auto sent = std::find_if(b.heard.begin(), b.heard.end(), [&](const QByteArray& h) { return h.startsWith(to); });
    if (sent != b.heard.end())
    {
        const QJsonObject o = QJsonDocument::fromJson(sent->mid(sent->indexOf("\r\n\r\n") + 4)).object();
        check(o.keys() == QStringList({"badges", "team", "version"}), "play data: these fields and no other");
        check(o["team"].toArray().size() == 3 && o["team"][0].toObject().keys() == QStringList({"ability", "affixes", "evs", "form", "item", "level", "moves", "nature", "species"}), "play data: a Pokemon's, these and no other");
        check(!sent->contains("Nate"), "play data: no name");
    }
    e.start();
    e.play(TeamOf(3));
    check(b.count(to) == 1, "play data: the app starts again the same day: not again");
    e.play(TeamOf(3, 3));
    check(b.count(to) == 2, "play data: a badge won: at once");
    e.play(TeamOf(3, 8));
    e.play(TeamOf(3, 0));
    AccountTeam other = TeamOf(3, 1);
    other.save = 2;
    e.play(other);
    check(b.count(to) == 2, "play data: another save's badges aren't won ones, also just one more");
    e.today = e.today.addDays(1);
    e.play(TeamOf(3, 0));
    check(b.count(to) == 3, "play data: the next day");
}

void theTeam()
{
    Broken b;
    allGood(b);
    Errands e(b.url(), "sync_team");
    e.connectedBefore();
    e.play(TeamOf(3), 600);
    QStringList order;
    for (const QByteArray& h : b.heard) if (h.contains("/v1/team/")) order << QString::fromLatin1(h.left(h.indexOf(" HTTP")));
    check(order == QStringList({"PUT /v1/team/1", "PUT /v1/team/2", "PUT /v1/team/3", "PUT /v1/team/0", "DELETE /v1/team/4"}), "team: each one's, the whole team's, the places behind them: " + order.join(", ").toStdString());
    check(e.drawn == 1 && !e.game.marks->team.key.isEmpty(), "team: drawn once, and remembered");
    e.start();
    e.play(TeamOf(3));
    check(pictures(b) == 5, "team: the app starts again: the same team isn't sent again");
    e.clock += HalfHour;
    check(e.playUntil(TeamOf(6), [&] { return pictures(b) == 12; }), "team: another one: seven pictures");
    e.play(TeamOf(6), 200);
    check(pictures(b) == 12 && b.count("DELETE /v1/team/4") == 1, "team: ... six: nothing behind them");

    e.clock += HalfHour;
    b.says["PUT /v1/team/2"] = {{400, "{\"error\": \"no\"}"}};
    check(e.playUntil(TeamOf(2), [&] { return pictures(b) == 14; }), "team: the service doesn't take one");
    e.play(TeamOf(2));
    check(pictures(b) == 14, "team: ... it isn't sent over and over");
    b.says["PUT /v1/team/2"] = {{503, {}}, {204}};
    check(e.playUntil(TeamOf(5), [&] { return b.count("DELETE /v1/team/6") == 1; }), "team: the service is away for a moment: later, all of it, without waiting another half hour");

    e.play(TeamOf(5), 200);   // (its last answer is in)
    e.clock += HalfHour;
    b.says["PUT /v1/team/2"] = {{400, "{\"error\": \"no\"}"}, {204}};
    const int before = pictures(b);
    check(e.playUntil(TeamOf(3), [&] { return pictures(b) == before + 2; }), "team: (another one breaks off half-way)");
    check(e.playUntil(TeamOf(5), [&] { return pictures(b) == before + 9; }), "team: ... and the one before is back: all of it again, not a mix of both");
}

// At most one team in half an hour. What changed meanwhile isn't lost, and what the player does with the switch isn't held up
void theTeamsHalfHour()
{
    Broken b;
    allGood(b);
    b.says["PATCH /v1/me"] = {Switches(false), Switches(true)};
    Errands e(b.url(), "sync_team");
    e.connectedBefore();
    int sent = 0;
    const auto comes = [&](int mons, const std::string& what) {
        sent += mons + 1 + (mons < 6);
        check(e.playUntil(TeamOf(mons), [&] { return pictures(b) == sent && !e.game.marks->team.key.isEmpty(); }), what);
        e.play(TeamOf(mons), 200);
        check(pictures(b) == sent, what + ", once");
    };
    const auto waits = [&](int mons, const std::string& what) {
        e.play(TeamOf(mons));
        check(pictures(b) == sent, what);
    };
    comes(3, "half an hour: the first team: at once");
    e.clock += HalfHour - 1;
    waits(4, "half an hour: another team, a second too early: not yet");
    e.start();
    waits(4, "half an hour: ... the app starts again: not yet either");
    waits(5, "half an hour: ... and one more change");
    e.clock += 1;
    comes(5, "half an hour: it is over: the team as it is now");

    waits(4, "half an hour: changed, and the game is closed");
    e.run.reset();
    e.clock += 24 * HalfHour;
    e.start();
    comes(4, "half an hour: ... the next time it is played: at once");

    waits(2, "half an hour: changed ...");
    e.clock += HalfHour;
    waits(4, "half an hour: ... and back again: there is nothing to send");

    e.againMs = 60 * 1000;   // (longer than the test: a try before doesn't hold it up either)
    e.start();
    comes(3, "half an hour: (another one)");
    for (const bool on : {false, true})
    {
        e.game->change(Account::SyncTeam, on, 1);
        check(until([&] { return e.game.view().on[Account::SyncTeam] == on && !e.game.view().changing; }), "(the switch)");
    }
    comes(3, "half an hour: switched off and on: at once");

    b.says["DELETE /v1/me"] = {{204}};
    e.game->disconnectAccount();
    check(e.game.comesTo(Phase::NotConnected) && e.game.isGone(), "(disconnected)");
    e.connectedBefore();
    comes(3, "half an hour: connected again: at once");

    e.start();
    e.clock -= 100 * HalfHour;
    comes(5, "half an hour: the clock was set back: it doesn't wait for the old time");
}

// Raise a grade changes neither the affixes' ids nor the stats in the record, but the card's words
void theTeamsKey()
{
    const AccountTeam before = TeamOf(2);
    AccountTeam raised = before, typed = before;
    raised.mons[1].prefix_grades[0] = 2;
    typed.mons[1].veteran_type = 4;
    check(before.pictureKey("Nate") == TeamOf(2).pictureKey("Nate"), "team: the same team has the same key");
    check(raised.pictureKey("Nate") != before.pictureKey("Nate"), "team: an affix's grade raised: drawn again");
    check(typed.pictureKey("Nate") != before.pictureKey("Nate"), "team: another type of the Veteran's: drawn again");
    AccountTeam plain = before;
    plain.affixes = raised.affixes = false;
    check(raised.pictureKey("Nate") == plain.pictureKey("Nate"), "team: a save without affixes: their grades aren't on the card");
}

// SYNC MY TEAM is touched while a picture is on its way
void theTeamSwitched()
{
    const auto set = [](Broken& b, Errands& e, bool on) {
        b.says["PATCH /v1/me"] = {Switches(on)};
        e.game->change(Account::SyncTeam, on, 1);
        check(until([&] { return e.game.view().on[Account::SyncTeam] == on && !e.game.view().changing; }), "(the switch)");
    };
    const auto all = [](Broken& b, Errands& e, int before, const std::string& what) {
        check(e.playUntil(TeamOf(3), [&] { return pictures(b) == before + 5 && !e.game.marks->team.key.isEmpty(); }), what);
        e.play(TeamOf(3), 200);
        check(pictures(b) == before + 5, what + ", once");
    };
    for (const auto& [name, late] : std::vector<std::pair<std::string, Reply>>{{"taken", {204}}, {"refused", {409, "{\"error\": \"the team isn't synced\"}"}}})
    {
        Broken b;
        allGood(b);
        Reply held = late;
        held.held = true;
        b.says["PUT /v1/team/2"] = {held, {204}};
        Errands e(b.url(), "sync_team");
        e.connectedBefore();
        check(e.playUntil(TeamOf(3), [&] { return pictures(b) == 2; }), "team: (the second picture is on its way)");
        set(b, e, false);
        set(b, e, true);
        b.release();
        all(b, e, 2, "team: off and on before a picture's answer (" + name + "): all of them again");
    }
    {
        Broken b;
        allGood(b);
        b.says["PUT /v1/team/2"] = {{409, "{\"error\": \"the team isn't synced\"}"}, {204}};
        b.says["GET /v1/me"] = {Switches(true), Switches(false)};
        Errands e(b.url(), "sync_team");
        e.connectedBefore();
        check(e.playUntil(TeamOf(3), [&] { return b.count("GET /v1/me") == 2 && e.game.view().phase == Phase::Connected; }) && !e.game.view().on[Account::SyncTeam],
              "team: switched off on another device: this one looks, and sees it");
        e.play(TeamOf(3), 200);
        check(pictures(b) == 2 && b.count("GET /v1/me") == 2, "team: ... and sends nothing more");
        set(b, e, true);
        all(b, e, 2, "team: ... on again: all of them");
    }
}

void theTeamCannotBeDrawn()
{
    Broken b;
    allGood(b);
    Errands e(b.url(), "sync_team");
    e.connectedBefore();
    e.draws = Errands::Draws::NotNow;
    check(e.playUntil(TeamOf(3), [&] { return e.drawn == 3; }), "team: it can't be drawn now: tried again");
    e.draws = Errands::Draws::Never;
    const int before = e.drawn;
    e.playUntil(TeamOf(3), [&] { return e.drawn > before; });
    e.play(TeamOf(3), 100);   // (one under way when it was switched may have been the old kind)
    const int tried = e.drawn;
    e.play(TeamOf(3));
    check(e.drawn == tried && pictures(b) == 0, "team: it can't be drawn at all: left");
    e.draws = Errands::Draws::Pictures;
    check(e.playUntil(TeamOf(4), [&] { return b.count("DELETE /v1/team/5") == 1; }), "team: ... until it is another one");
}

void signedOutMeanwhile()
{
    for (const char* piece : {"report_name", "messages", "play_data", "sync_team"})
    {
        Broken b;
        allGood(b);
        for (const char* what : {"GET /v1/messages", "POST /v1/telemetry", "PUT /v1/team/1"}) b.says[what] = {{401, SignedOut}};
        b.says[Mine] = {{401, SignedOut}};
        Errands e(b.url(), piece);
        e.connectedBefore();
        e.run->reportSent(Report);
        e.run->opened();
        check(e.playUntil(TeamOf(3), [&] { return b.heard.size() > 1 && e.game.view().phase == Phase::NotConnected; }) && e.game.isGone(), std::string("signed out elsewhere, heard by ") + piece + ": this device forgets it");
        const size_t asked = b.heard.size();
        e.everything();
        check(b.heard.size() == asked, std::string("signed out elsewhere, heard by ") + piece + ": nothing more is asked");
    }
}

// No internet, or a service that is down: the game goes on, and it isn't asked all the time
void away()
{
    for (const auto& [name, reply] : std::vector<std::pair<std::string, Reply>>{{"down", {503, {}}}, {"silent", {200, {}, true}}, {"a hotel's page", {200, Html}}, {"a hotel's 401", {401, Html}}})
    {
        Broken b;
        b.says["GET /v1/me"] = {reply};
        Errands e(b.url());
        e.connectedBefore();
        e.everything();
        e.play(TeamOf(3), 1200);
        check(b.count("GET /v1/me") == 1 && b.heard.size() == 1, "service " + name + ": asked once, and nothing is sent");
        check(e.game.shelf->get() == TokenA.toLatin1() && e.game.marks->questions, "service " + name + ": the connection is kept");
    }
    QString nobody;
    { Broken gone; nobody = gone.url(); }
    Errands e(nobody);
    e.connectedBefore();
    e.everything();
    check(e.shown.empty() && !e.drawn && e.game.shelf->get() == TokenA.toLatin1(), "no internet: nothing is shown or drawn, the connection is kept");
}
}

void errandsWithTrouble()
{
    silence();
    aReport();
    messages();
    playData();
    theTeam();
    theTeamsHalfHour();
    theTeamsKey();
    theTeamSwitched();
    theTeamCannotBeDrawn();
    signedOutMeanwhile();
    away();
}

void errandsAtTheService(const QString& script)
{
    StandIn service(script);
    if (!service.runs()) return;
    Browser browser;
    Errands e(service.url());
    e.game->connectAccount();
    check(e.game.comesTo(Phase::Waiting) && !e.game.opened.empty(), "(waiting)");
    browser.signin(e.game.opened.back(), "Authorize");
    check(e.game.comesTo(Phase::Connected), "errands, service: connected");
    e.game.marks->questions = e.game.marks->thanks = true;
    e.start();
    e.everything();
    QJsonObject kept = service.kept();
    check(kept["pictures"].toArray().isEmpty() && kept["teams"].toArray().isEmpty() && kept["wrote"].toArray().isEmpty(), "errands, service: every switch off: it gets nothing");

    for (int i = 0; i < Account::Switches; i++)
    {
        e.game->change(Account::Switch(i), true, 1);
        check(until([&] { return e.game.view().on[i]; }), "(switch " + std::to_string(i) + ")");
    }
    service.leaveMessage("Hello from Playwright!");
    e.run->reportSent(Report);
    e.run->opened();
    check(e.playUntil(TeamOf(3), [&] { return !e.game.marks->team.key.isEmpty() && !e.shown.empty(); }), "errands, service: the team is there, a message too");
    kept = service.kept();
    check(kept["pictures"].toArray().size() == 4, "errands, service: it took four pictures");
    check(kept["teams"].toArray().size() == 1 && kept["teams"][0]["team"].toArray().size() == 3, "errands, service: it took the play data");
    const QJsonArray wrote = kept["wrote"].toArray();
    check(wrote.size() == 1 && wrote[0]["content"].toString().contains(Report) && wrote[0]["content"].toString().contains("190000000000000019"), "errands, service: the bot wrote whose report it is");
    if (check(e.last().size() == 1 && e.last()[0].text == "Hello from Playwright!", "errands, service: the message's words"))
    {
        e.run->seen(e.last()[0].id);
        check(until([&] { return service.kept()["messages"].toArray().isEmpty(); }), "errands, service: read: it is gone there");
    }
    e.game->change(Account::SyncTeam, false, 1);
    check(until([&] { return !e.game.view().on[Account::SyncTeam] && !e.game.view().changing; }) && service.kept()["pictures"].toArray().isEmpty(), "errands, service: SYNC MY TEAM off: the pictures are deleted there");
    e.game->change(Account::SyncTeam, true, 1);
    check(until([&] { return e.game.view().on[Account::SyncTeam]; }) && e.playUntil(TeamOf(3), [&] { return service.kept()["pictures"].toArray().size() == 4; }), "errands, service: on again: sent again");
}
