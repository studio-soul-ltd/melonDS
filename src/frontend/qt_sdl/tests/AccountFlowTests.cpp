/*
    Duotone: the account pages' steps, the unit tests (AccountFlow.h; Duotone docs/ACCOUNT_CLIENT.md "The pages"), with a
    pretend account and a pretend save: no window, no service.
      - the age: the two places, what counts as an age, under 13, 13 to 17, 18 and over; it is gone with the pages;
      - the questions: nothing is picked for the player, B and the cross are the no, each is asked once, asked again only
        when it wasn't finished; the thank-you: how much, once, never lost;
      - each switch, what it needs before it goes on, one at a time, one that fails;
      - Disconnect: KEEP is picked, only a "deleted" closes the pages; signed out, connect again;
      - a piece that isn't there: no row, no promise, no question of it.

        cmake --build <build> --target duotone-accountflow-tests && <build>/duotone-accountflow-tests
        (Duotone: make emulator-account-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>
#include <vector>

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

// A player at the pages: the account answers when the test says so
struct Player
{
    Account::View account;
    std::vector<std::string> asked;
    AccountFlow flow;

    explicit Player(const char* pieces = All) : flow(AccountPieces::Of(pieces), acts()) {}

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
        a.change = [this](Account::Switch s, bool on) { asked.push_back("change " + std::to_string(int(s)) + (on ? " on" : " off")); };
        a.answered = [this] { asked.emplace_back("answered"); account.questionsDone = true; account.shown++; };
        a.thanked = [this] { asked.emplace_back("thanked"); account.thanksGiven = true; account.shown++; };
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
        flow.tap("connect");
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
        p.flow.tap("connect");
        check(p.count("connect") == 0, "nothing can be done before it answers");
        p.now(Phase::NotConnected);
        check(p.page() == Page::Age && p.lit().empty() && p.view().age == std::array<int, 2>{-1, -1}, "the age: two empty places, no button picked");
        p.flow.a();
        check(p.page() == Page::Age, "A without an age: nothing");
        p.flow.tap("ok");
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
        p.flow.tap("place.0");
        p.flow.tap("down");
        p.flow.tap("down");
        check(p.view().age[0] == 9, "a tap on a place and its arrow; 0 goes round to 9");
        p.flow.tap("up");
        check(p.view().age[0] == 0, "... and back");
        Player hands;
        hands.opens();
        hands.flow.tap("place.1");
        hands.flow.tap("up");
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
        p.flow.tap("connect");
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
    p.flow.tap("privacy");
    check(p.count("privacy") == 1 && !p.count("terms"), "PRIVACY opens the privacy page");
    p.flow.tap("terms");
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
    p.flow.tap("again");
    check(p.count("again") == 1 && p.page() == Page::Browser, "OPEN AGAIN");
    p.flow.b();
    check(p.count("cancel") == 1, "B: CANCEL");
    p.now(Phase::NotConnected);
    check(p.page() == Page::Offer, "... and the offer again, the age isn't asked twice");
    p.flow.tap("connect");
    p.now(Phase::Waiting);
    p.now(Phase::NotConnected, [](auto& v) { v.ended = Account::Ended::RanOut; });
    check(p.page() == Page::Failed && p.lit() == "retry", "it ran out: said, and TRY AGAIN");
    p.flow.a();
    check(p.count("connect") == 3 && p.count("retry") == 0, "... is a new sign-in");
    p.now(Phase::Waiting);
    p.flow.tap("cross");
    check(!p.flow.isOpen() && p.count("cancel") == 2, "closed while it waits: given up");
    p.opens(Phase::Failed);
    check(p.page() == Page::Failed, "no answer: said");
    p.flow.tap("retry");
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
    p.flow.tap("play");
    check(p.page() == Page::ShareOn && p.lit().empty(), "the switch looks the same: what it sends is said before, nothing picked");
    p.flow.b();
    check(p.page() == Page::Connected && p.count("change 1 on") == 0, "B: it stays off");
    p.flow.tap("play");
    p.flow.tap("yes");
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
        check(p.count("change 1 on") == 1, "YES: the switch");
        p.now(Phase::Connected, on);
        check(p.count("thank") == 1 && p.count("answered") == 0, "... on: the thank-you, without the balls");
        p.flow.thankedNow(AccountFlow::Thanked::Saved);
        p.look();
        check(p.page() == Page::Thanks && !p.view().balls && p.count("answered") == 1 && p.count("thanked") == 1, "... saved: said and marked");
        p.flow.a();
        p.flow.close();
        p.opens(Phase::Connected, on);
        check(p.page() == Page::Connected, "the next time: not asked again, no age");
        p.flow.tap("play");
        p.now(Phase::Connected);
        p.flow.tap("play");
        check(p.page() == Page::ShareOn, "off, and on again: said each time");
        p.flow.tap("yes");
        p.now(Phase::Connected, on);
        check(p.count("thank") == 1, "... and no second thank-you");
    }
    for (const char* no : {"no", "cross", "b"})
    {
        Player p;
        p.connects(40);
        if (std::string(no) == "b") p.flow.b();
        else p.flow.tap(no);
        p.look();
        check(p.count("answered") == 1 && p.count("change 1 on") == 0 && p.count("thank") == 0, std::string(no) + ": the no, and it is marked");
        if (!p.flow.isOpen()) p.opens(Phase::Connected);
        check(p.page() == Page::Connected, std::string(no) + ": not asked again");
        p.flow.tap("play");
        p.flow.tap("yes");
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
        p.flow.tap("yes");
        p.now(Phase::Connected, [](auto& v) { v.changeFailed = true; });
        check(p.page() == Page::Failed && p.count("answered") == 0, "YES, and no answer: said, not marked");
        p.flow.tap("retry");
        p.now(Phase::Connected, on);
        check(p.count("change 1 on") == 2 && p.count("thank") == 1, "TRY AGAIN: the same switch");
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
    p.flow.tap("team");
    p.flow.tap("play");
    p.flow.tap("leave");
    check(p.asked.back() == "change 0 on" && p.page() == Page::Connected, "one at a time");
    p.now(Phase::Connected, [](auto& v) { v.changeFailed = true; });
    check(p.page() == Page::Failed, "no answer: said");
    p.flow.tap("retry");
    p.now(Phase::Connected, [](auto& v) { v.on[Account::SyncTeam] = true; });
    check(p.page() == Page::Connected && p.view().rows[1].on, "TRY AGAIN: on");
    p.flow.tap("choices");
    check(p.page() == Page::Choices && p.view().rows.size() == 2 && p.lit() == "reports", "CHOICES: the two that work");
    p.flow.tap("messages");
    check(p.count("change 3 on") == 1, "DUOTONE CAN MESSAGE ME");
    p.now(Phase::Connected, [](auto& v) { v.on[Account::MayMessage] = true; });
    p.flow.tap("messages");
    check(p.count("change 3 off") == 1, "... and off");
    p.now(Phase::Connected);
    p.flow.tap("reports");
    check(p.count("change 2 on") == 1, "NAME ON MY BUG REPORTS");
    p.now(Phase::Connected);
    p.flow.b();
    check(p.page() == Page::Connected, "B: back");
    p.flow.tap("gifts");
    check(p.page() == Page::Gift && p.lit() == "receive", "GIFTS");
    p.flow.tap("arrow");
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
    phone.flow.tap("team");
    check(!phone.view(true).help.isEmpty(), "... and reads what the switch it tapped does");
}

void leavingIt()
{
    const auto ended = [](Account::Ended e) { return [e](Account::View& v) { v.ended = e; }; };
    {
        Player p;
        settled(p);
        p.flow.tap("leave");
        check(p.page() == Page::Leaving && p.lit() == "back", "DISCONNECT asks first: KEEP is picked");
        p.flow.a();
        check(p.page() == Page::Connected && p.count("disconnect") == 0, "KEEP");
        p.flow.tap("leave");
        p.flow.tap("disconnect");
        check(p.count("disconnect") == 1, "DISCONNECT");
        p.now(Phase::Busy);
        p.now(Phase::Failed);
        check(p.page() == Page::Failed && p.flow.isOpen(), "no answer: said, still there");
        p.flow.tap("retry");
        p.now(Phase::NotConnected, ended(Account::Ended::Deleted));
        check(!p.flow.isOpen(), "deleted: the pages close");
    }
    {
        Player p;
        settled(p);
        p.flow.tap("leave");
        p.flow.tap("disconnect");
        p.now(Phase::NotConnected, ended(Account::Ended::SignedOut));
        check(p.flow.isOpen(), "signed out instead: it doesn't close as if all were deleted");
    }
    {
        Player p;
        p.opens(Phase::NotConnected, [](auto& v) { v.connectAgain = true; });
        check(p.page() == Page::Offer, "connect again: no age");
        Player other;
        other.account.questionsDone = true;
        other.opens();
        check(other.page() == Page::Age, "a mark alone: the age is asked, it may be another player");
    }
}

void missingPieces()
{
    const AccountPieces none = AccountPieces::Of("");
    check(!none.enough() && !AccountPieces::Of("play_data").enough() && AccountPieces::Of("gifts,receive,play_data").enough(), "players are asked once play data and gifts are in");
    check(!AccountPieces::Of("play").has(AccountPiece::PlayData), "a name it doesn't know is none");
    {
        Player p("");
        p.opens();
        p.age(20);
        check(p.view().promises.empty(), "no piece: nothing is promised");
        p.flow.tap("connect");
        p.now(Phase::Waiting);
        p.now(Phase::Connected);
        check(p.page() == Page::Connected && p.view().rows.empty() && p.count("answered") == 1 && p.count("thank") == 0, "... nothing asked, no row, nothing given");
        check(p.lit() == "close", "... and CLOSE is picked");
        for (const char* row : {"team", "play", "reports", "messages"}) p.flow.tap(row);
        check(p.page() == Page::Connected && p.asked.back() == "answered", "... a switch that isn't there can't be turned");
    }
    {
        Player p("play_data");
        p.connects(18);
        check(p.page() == Page::Share && !p.view().candies, "no thank-you yet: the question doesn't promise it");
        p.flow.tap("yes");
        p.now(Phase::Connected, [](auto& v) { v.on[Account::Telemetry] = true; });
        check(p.count("thank") == 0 && p.count("answered") == 1 && p.page() == Page::Connected && p.view().rows.size() == 1, "... YES: on, marked, and its row alone");
    }
    {
        Player p("gifts");
        settled(p);
        p.flow.tap("gifts");
        check(p.view().buttons.size() == 1, "a gift that can't be taken yet has no RECEIVE");
    }
}
}

int main()
{
    theAge();
    theOffer();
    thirteen();
    eighteen();
    theSwitches();
    leavingIt();
    missingPieces();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
