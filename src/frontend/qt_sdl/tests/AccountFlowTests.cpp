/*
    Duotone: the account pages' steps, the unit tests (AccountFlow.h; Duotone docs/ACCOUNT_CLIENT.md "The pages"), with a
    pretend account and a pretend save: no window, no service.
      - the age: the two places, what counts as an age, under 13, 13 to 17, 18 and over; it is gone with the pages;
      - the questions: nothing is picked for the player, B and the cross are the no, each is asked once, asked again only
        when it wasn't finished; the thank-you: how much, once, never lost;
      - each switch, what it needs before it goes on, one at a time, one that fails;
      - Disconnect: KEEP is picked, only a "deleted" closes the pages; signed out, connect again;
      - gifts and messages: one, several, none, more than a page; a message is deleted only when it was read to its end;
      - a second tap on what has just come up: no consent, no sign-in, no message put away; the no and the ways back count;
      - a piece that isn't there: no row, no promise, no question of it.

        cmake --build <build> --target duotone-accountflow-tests && <build>/duotone-accountflow-tests
        (Duotone: make emulator-account-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>
#include <vector>

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>

#include "AccountFlow.h"

using AccountLook::Page;
using Phase = Account::Phase;

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    printf("FAIL: %s\n", what.c_str());
}

const char* const All = "all";

// Presses as a hand makes them, on pages that have stood long enough: twice() has the others
struct Hand : AccountFlow
{
    using AccountFlow::AccountFlow;
    void touch(const QString& name) { pressed(); tap(name); }
};

// A player at the pages: the account answers when the test says so
struct Player
{
    Account::View account;
    std::vector<std::string> asked;
    int words = 0;   // the version the last switch went with
    Hand flow;

    explicit Player(const char* pieces = All) : flow(AccountPieces::Of(pieces), acts()) { flow.standFor(UiFreshGuard::StandsMs); }

    AccountFlow::Acts acts()
    {
        const auto note = [this](const char* what) { return [this, what] { asked.emplace_back(what); }; };
        AccountFlow::Acts a;
        a.visit = note("visit");
        a.connect = note("connect");
        a.openAgain = note("again");
        a.cancel = note("cancel");
        a.disconnect = note("disconnect");
        a.retry = note("retry");
        a.read = [this](AccountFlow::Paper p) { asked.emplace_back(p == AccountFlow::Paper::Terms ? "terms" : "privacy"); };
        a.change = [this](Account::Switch s, bool on, int words) { this->words = words; asked.push_back("change " + std::to_string(int(s)) + (on ? " on" : " off")); };
        a.answered = [this] { asked.emplace_back("answered"); account.questionsDone = true; account.shown++; };
        a.thanked = [this] { asked.emplace_back("thanked"); account.thanksGiven = true; account.shown++; };
        a.seen = [this](const QString& id) { asked.push_back("seen " + id.toStdString()); };
        a.thank = [this](bool balls) { asked.emplace_back(balls ? "thank balls" : "thank"); };
        return a;
    }
    Page page() const { return flow.page(); }
    AccountLook::View view(bool hands = false) const { return flow.view({}, hands, {}); }
    std::string lit() const { return view().lit.toStdString(); }
    int count(const std::string& what) const { int n = 0; for (const auto& a : asked) n += a == what; return n; }

    // The account changes, and the pages see it; a second look changes nothing more
    void now(Phase p, const std::function<void(Account::View&)>& more = {})
    {
        const bool q = account.questionsDone, t = account.thanksGiven;
        const int shown = account.shown;
        account = {};
        account.phase = p;
        account.questionsDone = q;
        account.thanksGiven = t;
        account.shown = shown + 1;
        if (p == Phase::Waiting) account.code = "KQTM";
        if (p == Phase::Connected) account.name = "route19_runner";
        if (more) more(account);
        look();
    }
    void look() { flow.see(account); flow.see(account); }
    void age(int years)
    {
        if (years >= 10) flow.digit(years / 10);
        else flow.move(1, 0);
        flow.digit(years % 10);
        flow.a();
    }
    void opens(Phase p = Phase::NotConnected, const std::function<void(Account::View&)>& more = {})
    {
        flow.open();
        now(p, more);
    }
    // Through the sign-in
    void connects(int years, const std::function<void(Account::View&)>& more = {})
    {
        opens();
        age(years);
        flow.touch("connect");
        now(Phase::Busy);
        now(Phase::Waiting);
        now(Phase::Connected, more);
    }
};

void theAge()
{
    {
        Player p;
        p.flow.open();
        check(p.page() == Page::Checking && p.count("visit") == 1, "it opens: the account is asked for first");
        p.flow.touch("connect");
        check(p.count("connect") == 0, "nothing can be done before it answers");
        p.now(Phase::NotConnected);
        check(p.page() == Page::Age && p.lit().empty() && p.view().age == std::array<int, 2>{-1, -1}, "the age: two empty places, no button picked");
        p.flow.a();
        check(p.page() == Page::Age, "A without an age: nothing");
        p.flow.touch("ok");
        check(p.page() == Page::Age, "a tap on OK without one: nothing");
        p.flow.digit(1);
        check(p.view().place == 1 && p.lit().empty(), "a digit: the next place");
        p.flow.a();
        check(p.page() == Page::Age, "one digit in the first place: not an age yet");
        p.flow.digit(6);
        check(p.lit() == "ok", "both: OK is picked");
        p.flow.eraseDigit();
        p.flow.eraseDigit();
        check(p.view().age == std::array<int, 2>{-1, -1} && p.view().place == 0, "erased, one by one");
        p.flow.move(0, -1);
        check(p.view().age[0] == 0, "up from an empty place: 0");
        p.flow.move(0, -1);
        check(p.view().age[0] == 1, "up: one more");
        p.flow.move(1, 0);
        p.flow.move(0, 1);
        check(p.view().age == std::array<int, 2>{1, 9}, "down from an empty place: 9");
        p.flow.touch("place.0");
        p.flow.touch("down");
        p.flow.touch("down");
        check(p.view().age[0] == 9, "a tap on a place and its arrow; 0 goes round to 9");
        p.flow.touch("up");
        check(p.view().age[0] == 0, "... and back");
        Player hands;
        hands.opens();
        hands.flow.touch("place.1");
        hands.flow.touch("up");
        check(hands.view(true).age[1] == 0 && hands.view(true).lit.isEmpty(), "on a phone the arrows bring no cursor");
    }
    const auto after = [](int years) { Player p; p.opens(); p.age(years); return p.page(); };
    for (int y : {0, 7, 12}) check(after(y) == Page::Young, std::to_string(y) + ": the friendly end");
    for (int y : {13, 17, 18, 99}) check(after(y) == Page::Offer, std::to_string(y) + ": the offer");
    {
        Player p;
        p.opens();
        p.age(12);
        check(p.view().buttons.size() == 1 && p.lit() == "close", "under 13: only back to the game");
        p.flow.touch("connect");
        check(p.count("connect") == 0, "... and no way to connect");
        p.flow.a();
        check(!p.flow.isOpen(), "... A closes");
        p.opens();
        check(p.page() == Page::Age && p.view().age == std::array<int, 2>{-1, -1}, "opened again: the age is forgotten");
        p.age(20);
        check(p.view().age == std::array<int, 2>{-1, -1}, "past the page nothing shows it");
    }
    {
        Player p;
        p.opens();
        p.flow.digit(1);
        p.flow.digit(5);
        p.flow.close();
        p.opens();
        check(p.view().age == std::array<int, 2>{-1, -1}, "half typed and closed: gone too");
    }
}

void theOffer()
{
    Player p;
    p.opens();
    p.age(15);
    check(p.lit().empty() && p.view().promises.size() == 4, "the offer: neither is picked, everything it brings is said");
    p.flow.a();
    check(p.count("connect") == 0, "A with nothing picked: nothing");
    p.flow.touch("privacy");
    check(p.count("privacy") == 1 && !p.count("terms"), "PRIVACY opens the privacy page");
    p.flow.touch("terms");
    check(p.count("privacy") == 1 && p.count("terms") == 1, "TERMS opens the terms");
    p.flow.y();
    check(p.count("privacy") == 2 && p.count("terms") == 2, "Y opens both");
    p.flow.move(1, 0);
    check(p.lit() == "close", "right: NOT NOW");
    p.flow.move(-1, 0);
    p.flow.a();
    check(p.count("connect") == 1, "left, A: CONNECT");
    p.flow.a();
    check(p.count("connect") == 1, "A again before it answers: once is enough");
    p.now(Phase::Busy);
    check(p.page() == Page::Checking, "asked");
    p.now(Phase::Waiting);
    check(p.page() == Page::Browser && p.view().code == "KQTM" && p.lit().empty(), "the browser: the four letters, nothing picked");
    p.flow.touch("again");
    check(p.count("again") == 1 && p.page() == Page::Browser, "OPEN AGAIN");
    p.flow.b();
    check(p.count("cancel") == 1, "B: CANCEL");
    p.now(Phase::NotConnected);
    check(p.page() == Page::Offer, "... and the offer again, the age isn't asked twice");
    p.flow.touch("connect");
    p.now(Phase::Waiting);
    p.now(Phase::NotConnected, [](auto& v) { v.ended = Account::Ended::RanOut; });
    check(p.page() == Page::Failed && p.lit() == "retry", "it ran out: said, and TRY AGAIN");
    p.flow.a();
    check(p.count("connect") == 3 && p.count("retry") == 0, "... is a new sign-in");
    p.now(Phase::Waiting);
    p.flow.touch("cross");
    check(!p.flow.isOpen() && p.count("cancel") == 2, "closed while it waits: given up");
    p.opens(Phase::Failed);
    check(p.page() == Page::Failed, "no answer: said");
    p.flow.touch("retry");
    check(p.count("retry") == 1, "TRY AGAIN");
    p.now(Phase::Failed);
    p.flow.b();
    check(!p.flow.isOpen(), "B closes");
}

void thirteen()
{
    Player p;
    p.connects(13);
    check(p.count("thank balls") == 1 && p.page() == Page::Checking, "13: the thank-you comes at once, with the balls; nothing is asked");
    check(p.count("answered") == 0 && p.count("thanked") == 0, "... and nothing is marked before it is saved");
    p.flow.thankedNow(AccountFlow::Thanked::Saved);
    p.look();
    check(p.page() == Page::Thanks && p.view().balls && p.lit() == "back", "saved: said");
    check(p.count("answered") == 1 && p.count("thanked") == 1, "... and both are marked");
    p.flow.a();
    check(p.page() == Page::Connected, "OK: the account");
    p.flow.touch("play");
    check(p.page() == Page::ShareOn && p.lit().empty(), "the switch looks the same: what it sends is said before, nothing picked");
    p.flow.b();
    check(p.page() == Page::Connected && p.count("change 1 on") == 0, "B: it stays off");
    p.flow.touch("play");
    p.flow.touch("yes");
    p.now(Phase::Connected, [](auto& v) { v.on[Account::Telemetry] = true; });
    check(p.count("change 1 on") == 1 && p.count("thank") == 0 && p.page() == Page::Connected, "switched on: no second thank-you");
}

void eighteen()
{
    const auto on = [](Account::View& v) { v.on[Account::Telemetry] = true; };
    {
        Player p;
        p.connects(18);
        check(p.page() == Page::Share && p.view().candies && p.lit().empty() && p.count("thank") + p.count("thank balls") == 0, "18: the question, the candies said, nothing picked");
        p.flow.a();
        check(p.count("answered") == 0, "A with nothing picked: nothing");
        p.flow.move(-1, 0);
        p.flow.a();
        check(p.count("change 1 on") == 1 && p.words == 2, "YES: the switch, with the words that have the candies");
        p.now(Phase::Connected, on);
        check(p.count("thank") == 1 && p.count("answered") == 0, "... on: the thank-you, without the balls");
        p.flow.thankedNow(AccountFlow::Thanked::Saved);
        p.look();
        check(p.page() == Page::Thanks && !p.view().balls && p.count("answered") == 1 && p.count("thanked") == 1, "... saved: said and marked");
        p.flow.a();
        p.flow.close();
        p.opens(Phase::Connected, on);
        check(p.page() == Page::Connected, "the next time: not asked again, no age");
        p.flow.touch("play");
        p.now(Phase::Connected);
        p.flow.touch("play");
        check(p.page() == Page::ShareOn, "off, and on again: said each time");
        p.flow.touch("yes");
        check(p.words == 1, "... in the words without the candies");
        p.now(Phase::Connected, on);
        check(p.count("thank") == 1, "... and no second thank-you");
    }
    for (const char* no : {"no", "cross", "b"})
    {
        Player p;
        p.connects(40);
        if (std::string(no) == "b") p.flow.b();
        else p.flow.touch(no);
        p.look();
        check(p.count("answered") == 1 && p.count("change 1 on") == 0 && p.count("thank") == 0, std::string(no) + ": the no, and it is marked");
        if (!p.flow.isOpen()) p.opens(Phase::Connected);
        check(p.page() == Page::Connected, std::string(no) + ": not asked again");
        p.flow.touch("play");
        p.flow.touch("yes");
        p.now(Phase::Connected, on);
        check(p.count("thank") == 1, std::string(no) + ": switched on later: the thank-you after all");
    }
    {
        Player p;
        p.connects(18);
        p.flow.close();   // (the game ends in the middle)
        p.opens(Phase::Connected);
        check(p.page() == Page::Age, "closed before an answer: the age again");
        p.age(18);
        check(p.page() == Page::Share, "... and the question");
        p.flow.touch("yes");
        p.now(Phase::Connected, [](auto& v) { v.changeFailed = true; });
        check(p.page() == Page::Failed && p.count("answered") == 0, "YES, and no answer: said, not marked");
        p.flow.touch("retry");
        p.now(Phase::Connected, on);
        check(p.count("change 1 on") == 2 && p.words == 2 && p.count("thank") == 1, "TRY AGAIN: the same switch, the same words");
        p.flow.thankedNow(AccountFlow::Thanked::NotNow);
        p.look();
        check(p.page() == Page::Connected && p.count("answered") == 0 && p.count("thanked") == 0, "the save can't take it now: nothing is marked");
        p.flow.close();
        p.opens(Phase::Connected, on);
        check(p.page() == Page::Age, "... so it is taken up again the next time");
    }
    {
        Player p;
        p.connects(16);
        p.flow.close();   // (while the save is written)
        p.flow.thankedNow(AccountFlow::Thanked::Saved);
        check(p.count("thanked") == 1 && p.count("answered") == 1 && !p.flow.isOpen(), "saved after the pages closed: marked all the same");
    }
    {
        Player p;
        p.connects(16);
        p.flow.thankedNow(AccountFlow::Thanked::Before);
        p.look();
        check(p.page() == Page::Connected && p.count("thanked") == 1, "this save had it before (lost settings): nothing is given, nothing is said");
    }
    {
        Player p;
        p.opens(Phase::Connected);
        p.age(9);
        check(p.count("disconnect") == 1, "connected, and it turns out to be a child: the account is deleted");
        p.now(Phase::Busy);
        p.now(Phase::NotConnected, [](auto& v) { v.ended = Account::Ended::Deleted; });
        check(p.page() == Page::Young && p.flow.isOpen(), "... and the friendly end");
    }
}

// A player who is connected, with every question behind them
void settled(Player& p, const std::function<void(Account::View&)>& more = {})
{
    p.account.questionsDone = p.account.thanksGiven = true;
    p.opens(Phase::Connected, more);
}

// Gifts g0, g1, ... until 31 January, and messages m0, m1, ... of 27 December
AccountMail mail(int gifts, int messages)
{
    AccountMail all;
    for (int i = 0; i < gifts; i++)
    {
        AccountMail::Gift g;
        g.id = QString("g%1").arg(i);
        g.title = "New Year gift";
        g.items = {{718, 5, "Small Candy"}, {1, 1, "Master Ball"}};
        g.until = QDateTime(QDate(2027, 1, 31), QTime(12, 0)).toSecsSinceEpoch();
        all.gifts.push_back(g);
    }
    for (int i = 0; i < messages; i++) all.messages.push_back({QString("m%1").arg(i), "Hi!", QDateTime(QDate(2026, 12, 27), QTime(12, 0)).toSecsSinceEpoch(), {"Hi!"}});
    return all;
}

// What has just come up takes no second tap
void twice()
{
    constexpr int Most = UiFreshGuard::StandsMs;
    {
        Player p;
        p.opens();
        p.age(16);
        p.flow.standFor(Most - 1);
        p.flow.touch("connect");
        p.flow.touch("privacy");
        check(p.page() == Page::Offer && p.count("connect") + p.count("privacy") == 0, "OK on the age tapped twice: CONNECT isn't pressed");
        p.flow.pressed();
        p.flow.standFor(Most);
        p.flow.AccountFlow::tap("connect");
        check(p.count("connect") == 0, "... nor by a finger that stays down from then");
        p.flow.touch("connect");
        check(p.count("connect") == 1, "a tap that begins later does");
    }
    {
        Player p;
        p.opens(Phase::Connected);
        p.age(18);
        p.flow.standFor(0);
        p.flow.touch("yes");
        check(p.page() == Page::Share && p.count("change 1 on") == 0, "connected, OK on the age tapped twice: nobody has agreed to share how they play");
        p.flow.move(-1, 0);
        p.flow.a();
        check(p.lit() == "yes" && p.count("change 1 on") == 0, "... nor by A");
        p.flow.touch("no");
        check(p.count("answered") == 1, "NO counts at once");
    }
    {
        Player p;
        p.opens(Phase::Connected);
        p.age(18);
        p.flow.standFor(0);
        p.flow.pressed();
        p.flow.standFor(Most);
        p.flow.a();   // (nothing is picked)
        p.flow.AccountFlow::tap("yes");
        check(p.page() == Page::Share && p.count("change 1 on") == 0, "a finger that came too soon on YES and rests there, then A: lifting it agrees to nothing");
        p.flow.touch("yes");
        check(p.count("change 1 on") == 1, "... and a new tap does");
    }
    for (const bool b : {false, true})
    {
        Player p;
        p.opens(Phase::Connected);
        p.age(18);
        p.flow.standFor(0);
        if (b) p.flow.b();
        else p.flow.touch("cross");
        check(p.count("answered") == 1, b ? "B counts at once" : "the cross counts at once");
    }
    {
        Player p;
        settled(p);
        AccountMail one;
        one.messages.push_back({"m0", "", 0, {}});
        for (int i = 0; i < 14; i++) one.messages[0].lines << QString("line %1").arg(i);   // (three parts)
        p.flow.mailIs(one);
        p.flow.touch("gifts");
        const QString first = p.view().lines.value(0);
        p.flow.touch("more");
        const QString second = p.view().lines.value(0);
        p.flow.standFor(0);
        p.flow.touch("more");
        p.flow.a();
        check(second != first && p.view().lines.value(0) == second, "MORE twice: the part between isn't passed over");
        p.flow.standFor(Most);
        p.flow.touch("more");
        p.flow.standFor(0);
        p.flow.touch("seen");
        p.flow.a();
        check(p.page() == Page::Message && p.count("seen m0") == 0, "MORE and at once CLOSE, by a tap or A: the last part stays to be read");
        p.flow.b();
        check(p.count("seen m0") == 1, "B closes it at once");
    }
    {
        Player p;
        settled(p);
        p.flow.standFor(0);
        p.flow.touch("play");
        check(p.page() == Page::Connected, "a switch on a page that has just come up: nothing");
        p.flow.mailIs(mail(6, 0));
        p.flow.touch("gifts");
        check(p.page() == Page::Gifts, "what only leads on counts at once");
        p.flow.touch("more");
        check(p.lit() == "mail.4", "... and the list's MORE");
    }
    // by the clock: at once doesn't count, and it does when the page has stood
    Player p;
    p.opens();
    p.age(16);
    p.flow.standFor(-1);
    p.flow.touch("connect");
    check(p.count("connect") == 0, "real time: at once, nothing");
    for (QElapsedTimer t = [] { QElapsedTimer c; c.start(); return c; }(); p.count("connect") == 0 && t.elapsed() < 20 * Most;) p.flow.touch("connect");
    check(p.count("connect") == 1, "real time: in a moment it counts");
}

// "A OK" stands at the foot only where A does something
void aIsOk()
{
    const auto shown = [](const Player& p) {
        for (const UiPrompt& one : p.flow.prompts())
            if (one.actions == std::vector<int>{UiButton::A} && one.words == "OK") return true;
        return false;
    };
    const auto picks = [&](Player& p, Page page, const std::string& name) {
        check(p.page() == page && !shown(p), name + ": nothing picked, no A OK");
        p.flow.move(1, 0);
        check(!p.lit().empty() && shown(p), name + ": something picked, A OK");
    };
    Player p;
    p.opens();
    check(p.page() == Page::Age && !shown(p), "the age: no number yet, no A OK");
    p.flow.digit(1);
    p.flow.digit(8);
    check(shown(p), "the age: a number, A OK");
    p.flow.a();
    picks(p, Page::Offer, "the offer");
    p.flow.touch("connect");
    p.now(Phase::Waiting);
    picks(p, Page::Browser, "the browser");
    p.now(Phase::Connected);
    picks(p, Page::Share, "the question");
    p.flow.touch("no");
    p.now(Phase::Connected);
    p.flow.touch("play");
    picks(p, Page::ShareOn, "what is sent");
}

void theSwitches()
{
    Player p;
    settled(p);
    check(p.page() == Page::Connected && p.view().rows.size() == 4 && p.lit() == "gifts", "connected: four rows, the first picked");
    p.flow.move(0, 1);
    check(p.lit() == "team" && !p.view().help.isEmpty(), "down: the next, and what it does");
    p.flow.a();
    check(p.count("change 0 on") == 1 && p.view().rows[1].on, "A: on its way, shown as asked for");
    p.now(Phase::Connected, [](auto& v) { v.changing = true; });
    p.flow.touch("team");
    p.flow.touch("play");
    p.flow.touch("leave");
    check(p.asked.back() == "change 0 on" && p.page() == Page::Connected, "one at a time");
    p.now(Phase::Connected, [](auto& v) { v.changeFailed = true; });
    check(p.page() == Page::Connected && p.view().unchanged && p.view().help.startsWith("Couldn't change that") && !p.view().rows[1].on, "no answer: said under the rows, the switch as it was");
    p.flow.move(0, 1);
    check(!p.view().unchanged && !p.view().help.isEmpty(), "... until the player goes on");
    p.flow.touch("team");
    p.now(Phase::Connected, [](auto& v) { v.on[Account::SyncTeam] = true; });
    check(p.count("change 0 on") == 2 && p.view().rows[1].on && !p.view().unchanged, "tapped again: on");
    p.flow.touch("choices");
    check(p.page() == Page::Choices && p.view().rows.size() == 2 && p.lit() == "reports", "CHOICES: the two that work");
    p.flow.touch("messages");
    check(p.count("change 3 on") == 1, "DUOTONE CAN MESSAGE ME");
    p.now(Phase::Connected, [](auto& v) { v.on[Account::MayMessage] = true; });
    p.flow.touch("messages");
    check(p.count("change 3 off") == 1, "... and off");
    p.now(Phase::Connected);
    p.flow.touch("reports");
    check(p.count("change 2 on") == 1, "NAME ON MY BUG REPORTS");
    p.now(Phase::Connected);
    p.flow.b();
    check(p.page() == Page::Connected, "B: back");
    p.flow.touch("gifts");
    check(p.page() == Page::Gifts && p.view().rows.empty() && p.lit() == "back", "GIFTS, and nothing there: said");
    p.flow.touch("arrow");
    check(p.page() == Page::Connected, "the arrow: back");
    p.flow.move(0, -1);
    check(p.lit() == "close", "up from the first row: the buttons");
    p.flow.move(1, 0);
    check(p.lit() == "leave", "right: DISCONNECT");
    p.flow.move(0, -1);
    check(p.lit() == "choices", "up: the last row");
    check(p.view(true).lit == "choices", "a phone with a controller has a cursor");
    Player phone;
    settled(phone);
    check(phone.view(true).lit.isEmpty(), "a finger needs none");
    phone.flow.touch("team");
    check(!phone.view(true).help.isEmpty(), "... and reads what the switch it tapped does");
}

void leavingIt()
{
    const auto ended = [](Account::Ended e) { return [e](Account::View& v) { v.ended = e; }; };
    {
        Player p;
        settled(p);
        p.flow.touch("leave");
        check(p.page() == Page::Leaving && p.lit() == "back", "DISCONNECT asks first: KEEP is picked");
        p.flow.a();
        check(p.page() == Page::Connected && p.count("disconnect") == 0, "KEEP");
        p.flow.touch("leave");
        p.flow.touch("disconnect");
        check(p.count("disconnect") == 1, "DISCONNECT");
        p.now(Phase::Busy);
        p.now(Phase::Failed);
        check(p.page() == Page::Failed && p.flow.isOpen(), "no answer: said, still there");
        p.flow.touch("retry");
        p.now(Phase::NotConnected, ended(Account::Ended::Deleted));
        check(!p.flow.isOpen(), "deleted: the pages close");
    }
    {
        Player p;
        settled(p);
        p.flow.touch("leave");
        p.flow.touch("disconnect");
        p.now(Phase::NotConnected, ended(Account::Ended::SignedOut));
        check(p.page() == Page::SignedOut && p.lit() == "close", "signed out instead: it says so, and doesn't close as if all were deleted");
        p.flow.touch("connect");
        check(p.page() == Page::Age && p.count("connect") == 0, "... CONNECT: from the start, with the age");
        p.age(20);
        p.flow.touch("connect");
        p.now(Phase::Waiting);
        p.now(Phase::NotConnected, ended(Account::Ended::Cancelled));
        check(p.count("connect") == 1 && p.page() == Page::Offer, "... and the offer as ever");
        p.flow.close();
        p.opens(Phase::NotConnected, ended(Account::Ended::SignedOut));
        check(p.page() == Page::SignedOut, "signed out from elsewhere: said when the pages open");
        p.flow.a();
        check(!p.flow.isOpen(), "... A closes");
    }
    {
        Player p;
        p.opens(Phase::NotConnected, [](auto& v) { v.connectAgain = true; });
        check(p.page() == Page::Again && p.lit() == "connect", "a sign-in that can't be read: connect again, no age");
        p.flow.a();
        check(p.count("connect") == 1, "... A: the browser at once");
        p.now(Phase::Waiting);
        p.now(Phase::NotConnected, [](auto& v) { v.connectAgain = true; v.ended = Account::Ended::Cancelled; });
        check(p.page() == Page::Again, "... cancelled: said again");
        Player other;
        other.account.questionsDone = true;
        other.opens();
        check(other.page() == Page::Age, "a mark alone: the age is asked, it may be another player");
    }
}

void notStored()
{
    const auto lost = [](Account::View& v) { v.kept = false; };
    {
        Player p;
        p.connects(18, lost);
        check(p.page() == Page::Once && p.lit() == "ok", "nothing stores the sign-in: said first");
        p.flow.a();
        check(p.page() == Page::Share, "... OK: then the question");
        p.flow.touch("no");
        p.now(Phase::Connected, lost);
        check(p.page() == Page::Connected, "... NO: connected");
        p.flow.close();
        p.opens(Phase::Connected, lost);
        check(p.page() == Page::Connected, "the pages opened again: not said again");
        p.flow.close();
        p.opens();
        p.age(18);
        p.flow.touch("connect");
        p.now(Phase::Connected, lost);
        check(p.page() == Page::Once, "a new sign-in: said again");
        p.flow.touch("cross");
        check(!p.flow.isOpen(), "the cross closes it");
        p.opens(Phase::Connected, lost);
        check(p.page() != Page::Once, "... and it counts as read");
    }
    {
        Player p;
        p.connects(15);
        p.flow.thankedNow(AccountFlow::Thanked::Saved);
        p.now(Phase::Connected, lost);
        check(p.page() == Page::Once, "the store's no comes later than the connection: said then");
        p.flow.b();
        check(p.page() == Page::Thanks, "... B, and the thank-you isn't lost");
    }
}

void theMail()
{
    {
        Player p;
        settled(p);
        check(p.view().rows[0].note == "Nothing here right now", "nothing waits: the row says so");
        p.flow.mailIs(mail(1, 0));
        check(p.view().rows[0].note == "1 gift is waiting for you", "one gift");
        p.flow.touch("gifts");
        check(p.page() == Page::Gift && p.view().gift.id == "g0" && p.lit() == "receive", "one gift: it opens by itself, RECEIVE AND SAVE picked");
        check(p.view().buttons[0].words == "RECEIVE AND SAVE" && !p.view().buttons[0].locked, "... which says that it saves");
        p.flow.b();
        check(p.page() == Page::Connected, "B: back to the account");
        p.flow.mailIs(mail(2, 0));
        check(p.view().rows[0].note == "2 gifts are waiting for you", "two");
        p.flow.mailIs(mail(2, 1));
        check(p.view().rows[0].note == "2 gifts and 1 message for you", "two and a message");
        p.flow.touch("gifts");
        check(p.page() == Page::Gifts && p.view().rows.size() == 3 && p.lit() == "mail.0" && p.view().help == "Small Candy x5, Master Ball x1", "several: the list, and what is in the first");
        check(p.view().rows[0].note == "until 31 January" && p.view().rows[2].message && p.view().rows[2].note == "from Playwright", "... until when, and from whom");
        p.flow.move(0, 1);
        p.flow.a();
        check(p.page() == Page::Gift && p.view().gift.id == "g1", "down, A: the second");
        p.flow.touch("back");
        check(p.page() == Page::Gifts, "BACK: the list");
        p.flow.touch("mail.2");
        check(p.page() == Page::Message && p.lit() == "seen" && p.view().last && p.view().sent == "27 December", "the message, all on one page");
        p.flow.a();
        check(p.count("seen m0") == 1 && p.page() == Page::Gifts && p.view().rows.size() == 2, "CLOSE: it can be deleted, and it is gone from the list");
    }
    {
        Player p;
        settled(p);
        p.flow.close();
        p.flow.open(false);
        p.now(Phase::Connected);
        p.flow.mailIs(mail(1, 0));
        p.flow.touch("gifts");
        check(p.view().buttons.size() == 2 && p.view().buttons[0].locked && !p.view().saves, "where the game can't be saved: RECEIVE AND SAVE is there, and locked");
        check(p.lit() == "back", "... BACK is picked");
        p.flow.move(-1, 0);
        check(p.lit() == "back", "... and the D-pad doesn't get to the other");
        const size_t before = p.asked.size();
        p.flow.touch("receive");
        check(p.page() == Page::Gift && p.asked.size() == before, "... a tap on it does nothing");
        p.flow.a();
        check(p.page() == Page::Connected && p.view().rows[0].note == "1 gift is waiting for you", "... A: back, and the gift waits");
        p.flow.close();
        p.flow.open();
        p.now(Phase::Connected);
        p.flow.touch("gifts");
        check(!p.view().buttons[0].locked && p.lit() == "receive", "opened again where it can: not locked");
    }
    {
        Player p;
        settled(p);
        AccountMail m = mail(0, 1);
        m.messages[0].lines.clear();
        p.flow.mailIs(m);
        p.flow.touch("gifts");
        check(p.page() == Page::Message && p.view().buttons[0].name == "back", "a message nothing of which can be shown: only BACK");
        p.flow.b();
        check(p.count("seen m0") == 0 && p.view().rows[0].note == "1 message is waiting for you", "... B: it isn't read, and stays");
    }
    for (const auto& [no, can] : {std::pair("update", AccountMail::Gift::Can::NeedsUpdate), std::pair("room", AccountMail::Gift::Can::NoRoom), std::pair("full", AccountMail::Gift::Can::ListFull)})
    {
        Player p;
        settled(p);
        AccountMail m = mail(1, 0);
        m.gifts[0].can = can;
        p.flow.mailIs(m);
        p.flow.touch("gifts");
        check(p.view().buttons.size() == 1 && p.lit() == "back", std::string(no) + ": no RECEIVE");
    }
    {
        Player p;
        settled(p);
        AccountMail m = mail(0, 1);
        for (int i = 0; i < 13; i++) m.messages[0].lines << QString::number(i);
        p.flow.mailIs(m);
        p.flow.touch("gifts");
        check(p.page() == Page::Message && !p.view().last && p.view().lines.size() == 6 && p.lit() == "more", "a long message: its first part");
        p.flow.b();
        check(p.page() == Page::Connected && p.count("seen m0") == 0 && p.view().rows[0].note.startsWith("1 message"), "B before its end: it stays");
        p.flow.touch("gifts");
        p.flow.touch("cross");
        check(p.count("seen m0") == 0, "the cross before its end: it stays too");
        p.opens(Phase::Connected);
        p.flow.touch("gifts");
        p.flow.a();
        p.flow.a();
        check(p.view().last && p.view().lines == QStringList{"11", "12"} && p.lit() == "seen", "MORE, MORE: its end");
        p.flow.touch("cross");
        check(p.count("seen m0") == 1 && !p.flow.isOpen(), "closed at its end, by the cross too: it can be deleted");
    }
    {
        Player p;
        settled(p);
        p.flow.mailIs(mail(6, 0));
        p.flow.touch("gifts");
        check(p.view().rows.size() == 4 && p.view().buttons.size() == 2, "six: four, and MORE");
        p.flow.touch("more");
        check(p.view().rows.size() == 2 && p.lit() == "mail.4", "MORE: the other two");
        p.flow.touch("mail.5");
        check(p.view().gift.id == "g5", "... the last one");
        p.flow.b();
        p.flow.touch("more");
        p.flow.touch("more");
        check(p.lit() == "mail.0", "MORE goes round");
        p.flow.touch("more");
        p.flow.mailIs(mail(2, 0));
        check(p.view().rows.size() == 2 && p.lit() == "mail.0", "fewer now: the list is there all the same");
    }
    {
        const AccountMail m = AccountMail::From(QJsonDocument::fromJson(R"({"gifts": [
            {"id": "welcome", "title": "Welcome gift", "message": "Thank you", "items": [{"id": 718, "count": 10}], "pokemon": "welcome-eevee", "until": null, "period": "", "state": "new"},
            {"id": "17", "title": "New Year gift", "message": "", "items": [{"id": 1, "count": 1}, {"id": 0, "count": 3}, "?"], "pokemon": null, "until": 1801396800, "period": "2027-01", "state": "new", "can": "room"},
            {"title": "without an id"}, 7],
            "messages": [{"id": "a", "text": "Hi!", "sent": 1798372800}, {"id": "b"}]})").object());
        check(m.gifts.size() == 2 && m.messages.size() == 1, "the service's answer: what isn't as it should be is left out");
        check(m.gifts[0].welcome() && !m.gifts[0].until && m.gifts[1].until && m.gifts[1].period == "2027-01" && m.gifts[1].items.size() == 1 && m.gifts[1].can == AccountMail::Gift::Can::NoRoom, "... each with its own");
        check(AccountMail::From({}).count() == 0, "no answer: nothing");
        check(AccountMail::From(QJsonDocument::fromJson(R"({"gifts": [{"id": "1", "title": "A", "can": "full"}]})").object()).gifts[0].can == AccountMail::Gift::Can::ListFull, "... the save's list of gifts is full");
    }
    {
        const QString snow = QString::fromUtf8("\xF0\x9F\x8E\x81");   // (one letter to the eye, two QChars)
        const QString wide = QString(23, 'x') + snow;
        check(AccountMail::Cut(wide, 24) == QString(23, 'x') && AccountMail::Cut(wide, 25) == wide && AccountMail::Cut(wide + "y", 25) == wide, "cut before an emoji, never through it");
        check(AccountMail::Cut("short", 24) == "short" && AccountMail::Cut(QString(30, 'x'), 24).size() == 24 && AccountMail::Cut({}, 24).isEmpty(), "... other words as long as they may be");
        const AccountMail m = AccountMail::From({{"gifts", QJsonArray{QJsonObject{{"id", "1"}, {"title", wide}, {"message", QString(79, 'x') + snow}}}},
                                                 {"messages", QJsonArray{QJsonObject{{"id", "a"}, {"text", QString(499, 'x') + snow}, {"sent", 1}}}}});
        check(m.gifts[0].title == QString(23, 'x') && m.gifts[0].message == QString(79, 'x') && m.messages[0].text == QString(499, 'x'), "... a gift's title and message, and a message");
    }
}

void missingPieces()
{
    const AccountPieces none = AccountPieces::Of("");
    check(!none.any() && AccountPieces::Of("play_data").any(), "players are asked to connect once there is something to connect for");
    check(!AccountPieces::Of("play").has(AccountPiece::PlayData), "a name it doesn't know is none");
    {
        Player p("");
        p.opens();
        p.age(20);
        check(p.view().promises.empty(), "no piece: nothing is promised");
        p.flow.touch("connect");
        p.now(Phase::Waiting);
        p.now(Phase::Connected);
        check(p.page() == Page::Connected && p.view().rows.empty() && p.count("answered") == 1 && p.count("thank") == 0, "... nothing asked, no row, nothing given");
        check(p.lit() == "close", "... and CLOSE is picked");
        for (const char* row : {"team", "play", "reports", "messages"}) p.flow.touch(row);
        check(p.page() == Page::Connected && p.asked.back() == "answered", "... a switch that isn't there can't be turned");
    }
    {
        Player p;
        p.connects(18);
        p.flow.touch("no");
        p.opens(Phase::Connected, [](auto& v) { v.questionsDone = true; });
        p.flow.touch("play");
        check(p.page() == Page::ShareOn && !p.view().candies, "NO, and the switch later: the candies aren't promised there");
        p.flow.touch("yes");
        check(p.words == 1, "... so those words");
        p.now(Phase::Connected, [](auto& v) { v.on[Account::Telemetry] = true; });
        check(p.count("thank") == 1, "... and they come all the same");
    }
    {
        Player p("play_data");
        p.connects(18);
        check(p.page() == Page::Share && !p.view().candies, "no thank-you yet: the question doesn't promise it");
        p.flow.touch("yes");
        p.now(Phase::Connected, [](auto& v) { v.on[Account::Telemetry] = true; });
        check(p.words == 1 && p.count("thank") == 0 && p.count("answered") == 1 && p.page() == Page::Connected && p.view().rows.size() == 1, "... YES: on, marked, and its row alone");
    }
    {
        Player p("gifts");
        settled(p);
        p.flow.mailIs(mail(1, 1));
        check(p.view().rows[0].note == "1 gift is waiting for you", "no messages yet: only the gift counts");
        p.flow.touch("gifts");
        check(p.page() == Page::Gift && p.view().buttons.size() == 1, "a gift that can't be taken yet has no RECEIVE");
    }
    {
        Player p("messages");
        settled(p);
        p.flow.mailIs(mail(1, 1));
        check(p.view().rows[0].note == "1 message is waiting for you", "no gifts yet: only the message");
        check(p.view().rows[0].words == "MESSAGES" && !p.view().gifts, "... and the row is called after it");
    }
    {
        Player p("sync_team,play_data,report_name,messages");
        p.connects(16);
        check(p.count("thank") == 0 && p.count("answered") == 1 && p.page() == Page::Connected && p.view().rows.size() == 4, "everything but gifts, 13 to 17: connected at once, nothing asked, nothing given");
    }
}
}

int main()
{
    theAge();
    theOffer();
    thirteen();
    eighteen();
    twice();
    aIsOk();
    theSwitches();
    leavingIt();
    notStored();
    theMail();
    missingPieces();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
