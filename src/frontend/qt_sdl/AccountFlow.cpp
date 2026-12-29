/*
    Duotone: the account pages' steps (see AccountFlow.h). GPL-3.0, like melonDS.
*/
#include "AccountFlow.h"
#include "AccountWords.h"

#include <algorithm>
#include <utility>

using namespace AccountLook;
using Phase = Account::Phase;

namespace
{
struct SwitchRow { AccountPiece piece; Account::Switch s; const char* name; };   // (its words: AccountWords.h)
constexpr SwitchRow Team = {AccountPiece::SyncTeam, Account::SyncTeam, "team"}, Play = {AccountPiece::PlayData, Account::Telemetry, "play"},
                    Reports = {AccountPiece::ReportName, Account::ReportName, "reports"}, Messages = {AccountPiece::Messages, Account::MayMessage, "messages"};
constexpr const SwitchRow* SwitchRows[] = {&Team, &Play, &Reports, &Messages};
constexpr int Teens = 13, Adults = 18;
QString Number(int n, const char* what) { return QString("%1 %2%3").arg(n).arg(what, n == 1 ? "" : "s"); }
}

// ---- the account as it is -------------------------------------------------------------------------

template <class Act>
void AccountFlow::ask(const Act& act)
{
    waitsFor = account.shown;
    act();
}

void AccountFlow::open(bool canSave)
{
    if (up) return;
    up = true;
    saves = canSave;
    ask(acts.visit);
    settle();
}

void AccountFlow::close()
{
    if (!up) return;
    if (account.phase == Phase::Waiting || account.phase == Phase::Busy) acts.cancel();   // (a visit isn't one: then nothing happens)
    up = false;
    age = Age::Unknown;
    places = {-1, -1};
    place = 0;
    under = Under::Main;
    wanted.reset();
    failed = unchanged = anew = leaving = notNow = pointed = false;   // (a thank-you on its way still gets its marks: thankedNow)
    pick.clear();
    told.clear();
}

void AccountFlow::see(const Account::View& now)
{
    account = now;
    if (!up || waits()) { settle(); return; }
    if (account.phase == Phase::NotConnected)
    {
        under = Under::Main;
        wanted.reset();
        failed = unchanged = thanking = onceSaid = false;
        if (std::exchange(leaving, false) && account.ended == Account::Ended::Deleted) { close(); return; }
    }
    else if (account.phase == Phase::Connected && !account.changing)
    {
        leaving = anew = false;
        if (wanted && !failed) changed();
        questions();
    }
    settle();
}

void AccountFlow::questions()
{
    if (account.questionsDone || failed || waits() || thanking || notNow || wanted || under == Under::Thanks) return;
    const bool gives = pieces.has(AccountPiece::ThankYou) && !account.thanksGiven;
    if (age == Age::Young) ask(acts.disconnect);   // (an account that shouldn't be)
    else if (age == Age::Teen && gives)
    {
        thanking = balls = true;
        acts.thank(true);
    }
    else if (age == Age::Teen || (age == Age::Adult && !asksShare())) answered();
}

bool AccountFlow::asksShare() const { return pieces.has(AccountPiece::PlayData) && !account.on[Account::Telemetry]; }

bool AccountFlow::offersCandies(Page p) const { return p == Page::Share && owesThanks(); }
bool AccountFlow::owesThanks() const { return pieces.has(AccountPiece::ThankYou) && !account.thanksGiven; }

void AccountFlow::answered() { ask(acts.answered); }

void AccountFlow::change(Account::Switch s, bool on, int words)
{
    wanted = {s, on, words};
    failed = unchanged = false;
    ask([&] { acts.change(s, on, words); });
}

// The switch on its way has its answer
void AccountFlow::changed()
{
    if (account.changeFailed)
    {
        // (at the question there is no row to say it under)
        if (account.questionsDone || notNow) { unchanged = true; wanted.reset(); }
        else failed = true;
        return;
    }
    const Wanted was = *std::exchange(wanted, std::nullopt);
    if (was.s != Account::Telemetry || !was.on) return;
    if (owesThanks())
    {
        thanking = true;
        balls = false;
        acts.thank(false);
    }
    else if (!account.questionsDone) answered();
}

void AccountFlow::thankedNow(Thanked how)
{
    if (!thanking) return;
    thanking = false;
    // (not now: nothing is marked, so it is asked for again another time)
    if (how == Thanked::NotNow) notNow = true;
    else
    {
        if (how == Thanked::Saved && up) under = Under::Thanks;
        ask([&] {
            acts.thanked();
            if (!account.questionsDone) acts.answered();
        });
    }
    settle();
}

void AccountFlow::receivingIs(Receiving how)
{
    receiving = std::move(how);
    if (page() == Page::Gift && !isThere(pick)) pick = isThere("receive") ? "receive" : "back";
}

// ---- which page -----------------------------------------------------------------------------------

Page AccountFlow::page() const
{
    if (account.phase == Phase::Connected && !account.kept && !onceSaid && age != Age::Young) return Page::Once;
    if (under == Under::Thanks && account.phase == Phase::Connected) return Page::Thanks;
    if (waits() && !wanted) return Page::Checking;
    if (failed) return Page::Failed;
    switch (account.phase)
    {
    case Phase::Busy: return Page::Checking;
    case Phase::Failed: return Page::Failed;
    case Phase::Waiting: return Page::Browser;
    case Phase::NotConnected:
        if (account.ended == Account::Ended::RanOut) return Page::Failed;
        if (age == Age::Young) return Page::Young;
        // (only the sign-in was lost there: who connected before has said how old they are. A mark alone doesn't say so,
        // it may be another player's: docs/ACCOUNT_CLIENT.md)
        if (account.connectAgain) return Page::Again;
        if (account.ended == Account::Ended::SignedOut && !anew) return Page::SignedOut;
        return age == Age::Unknown ? Page::Age : Page::Offer;
    case Phase::Connected: break;
    }
    if (thanking) return Page::Checking;
    if (!account.questionsDone && !notNow)
    {
        if (age == Age::Unknown) return Page::Age;
        return age == Age::Adult && asksShare() ? Page::Share : Page::Checking;
    }
    switch (under)
    {
    case Under::Choices: return Page::Choices;
    case Under::Gifts: return Page::Gifts;
    case Under::Gift: return Page::Gift;
    case Under::Message: return Page::Message;
    case Under::Leaving: return Page::Leaving;
    case Under::ShareOn: return Page::ShareOn;
    default: return Page::Connected;
    }
}

std::vector<Row> AccountFlow::rows() const
{
    std::vector<Row> all;
    const auto toggle = [&](const SwitchRow& r) {
        if (!pieces.has(r.piece)) return;
        // (on its way it is shown as it was asked for)
        all.push_back({r.name, AccountWords::Switches[r.s].name, true, wanted && wanted->s == r.s ? wanted->on : account.on[r.s], QString()});
    };
    if (const Page p = page(); p == Page::Connected)
    {
        if (pieces.has(AccountPiece::Gifts) || pieces.has(AccountPiece::Messages)) all.push_back({"gifts", pieces.has(AccountPiece::Gifts) ? "GIFTS" : "MESSAGES", false, false, waiting()});
        toggle(Team);
        toggle(Play);
        if (pieces.has(AccountPiece::ReportName) || pieces.has(AccountPiece::Messages)) all.push_back({"choices", "CHOICES", false, false, "Your name and messages"});
    }
    else if (p == Page::Choices)
    {
        toggle(Reports);
        toggle(Messages);
    }
    else if (p == Page::Gifts)
        for (int i = part * RowsOfMail; i < std::min(mail.count(), (part + 1) * RowsOfMail); i++)
        {
            const int gifts = int(mail.gifts.size());
            Row r;
            r.name = QString("mail.%1").arg(i);
            r.words = i < gifts ? mail.gifts[i].title.toUpper() : QString("A MESSAGE FOR YOU");
            r.note = i < gifts ? mail.gifts[i].from() : QString("from Playwright");
            r.message = i >= gifts;
            all.push_back(r);
        }
    return all;
}

std::vector<Button> AccountFlow::buttons() const
{
    switch (page())
    {
    case Page::Checking: return {};
    case Page::Age: return {{"ok", "OK"}, {"close", "NOT NOW"}};
    case Page::Young: return {{"close", "BACK TO THE GAME"}};
    case Page::Offer: return {{"connect", "CONNECT"}, {"close", "NOT NOW"}};
    case Page::Browser: return {{"again", "OPEN AGAIN"}, {"cancel", "CANCEL"}};
    case Page::Share: return {{"yes", "YES"}, {"no", "NO"}};
    case Page::ShareOn: return {{"yes", "OK"}, {"back", "CANCEL"}};
    case Page::Connected: return {{"close", "CLOSE"}, {"leave", "DISCONNECT"}};
    case Page::Choices: return {{"back", "BACK"}};
    case Page::Gifts:
        if (parts() > 1) return {{"more", "MORE"}, {"back", "BACK"}};
        return {{"back", "BACK"}};
    case Page::Gift:
        if (receiving.is == Receiving::Is::Now) return {{"receive", "RECEIVE AND SAVE", true}, {"back", "BACK", true}};
        if (receiving.is == Receiving::Is::Over) return {{"back", "BACK"}};
        if (pieces.has(AccountPiece::Receive) && gift.can == AccountMail::Gift::Can::Take) return {{"receive", "RECEIVE AND SAVE", !saves}, {"back", "BACK"}};
        return {{"back", "BACK"}};
    case Page::Message:
        if (message.lines.isEmpty()) return {{"back", "BACK"}};   // (nothing of it could be shown: it isn't read)
        if (!lastPart()) return {{"more", "MORE"}, {"back", "BACK"}};
        return {{"seen", "CLOSE"}};
    case Page::Thanks: return {{"back", "OK"}};
    case Page::Once: return {{"ok", "OK"}};
    case Page::SignedOut: return {{"connect", "CONNECT"}, {"close", "CLOSE"}};
    case Page::Again: return {{"connect", "CONNECT"}, {"close", "NOT NOW"}};
    case Page::Leaving: return {{"disconnect", "DISCONNECT"}, {"back", "KEEP"}};
    case Page::Failed: return {{"retry", "TRY AGAIN"}, {"close", "CLOSE"}};
    }
    return {};
}

std::vector<Button> AccountFlow::pressable() const
{
    std::vector<Button> all = buttons();
    all.erase(std::remove_if(all.begin(), all.end(), [](const Button& b) { return b.locked; }), all.end());
    return all;
}

bool AccountFlow::isThere(const QString& name) const
{
    const Page p = page();
    if (name == "privacy") return p == Page::Offer || p == Page::Share || p == Page::ShareOn;
    if (name == "terms") return p == Page::Offer;
    if (p == Page::Age && (name.startsWith("place.") || name == "up" || name == "down")) return true;
    const auto in = [&](const auto& all) { return std::any_of(all.begin(), all.end(), [&](const auto& i) { return i.name == name; }); };
    return in(rows()) || in(pressable());
}

QString AccountFlow::helpOf(const QString& row) const
{
    if (row == "gifts") return pieces.has(AccountPiece::Gifts) ? "Your welcome gift, and mail from the Duotone server." : "What Playwright wrote to you.";
    if (row.startsWith("mail."))
    {
        const int i = row.mid(5).toInt(), gifts = int(mail.gifts.size());
        return i < gifts ? mail.gifts[i].contents() : "Sent on " + AccountMail::Day(mail.messages[i - gifts].sent) + ".";
    }
    for (const SwitchRow* r : SwitchRows)
        if (row == r->name) return AccountWords::Switches[r->s].help;
    return {};
}

void AccountFlow::settle()
{
    const Page now = page();
    if (now == shownPage) return;
    shownPage = now;
    fresh.opened();
    part = 0;
    told.clear();
    const std::vector<Row> r = rows();
    const std::vector<Button> b = pressable();
    // A question that is the player's to answer starts with nothing picked
    if (now == Page::Offer || now == Page::Share || now == Page::ShareOn || now == Page::Browser || now == Page::Checking || now == Page::Age) pick.clear();
    else if (now == Page::Leaving) pick = "back";
    else if (now == Page::SignedOut) pick = "close";
    else pick = !r.empty() ? r.front().name : b.empty() ? QString() : b.front().name;
}

View AccountFlow::view(const QString& finger, bool hands, const QString& trainer) const
{
    View v;
    v.page = page();
    v.buttons = buttons();
    v.rows = rows();
    const QString cursor = v.page == Page::Age ? (ageIn() ? QString("ok") : QString()) : pick;
    v.lit = !finger.isEmpty() ? finger : hands && !pointed ? QString() : cursor;
    if (v.page == Page::Age)
    {
        v.age = places;
        v.place = place;
    }
    if (v.page == Page::Offer)
    {
        const auto promise = [&](AccountPiece p, const char* words) { if (pieces.has(p)) v.promises << words; };
        promise(AccountPiece::Receive, "A welcome gift, and sometimes more in the mail");
        promise(AccountPiece::SyncTeam, "Show your team on Discord, if you want");
        promise(AccountPiece::ReportName, "Your name on bug reports, if you want");
        promise(AccountPiece::Messages, "Stuck? We can message you, if you want");
    }
    v.gifts = pieces.has(AccountPiece::Gifts);
    v.code = account.code;
    v.name = account.name;
    v.trainer = trainer;
    v.help = unchanged ? QString("Couldn't change that. Check your internet connection and try again.") : helpOf(hands && !pointed ? told : pick);
    v.unchanged = unchanged;
    if (v.page == Page::Gift)
    {
        v.gift = gift;
        v.say = receiving.say;
        v.then = receiving.then;
    }
    if (v.page == Page::Gifts && v.rows.empty()) v.help = news;
    v.saves = saves;
    if (v.page == Page::Message)
    {
        v.lines = message.lines.mid(part * LinesOfMessage, LinesOfMessage);
        v.sent = AccountMail::Day(message.sent);
        v.last = lastPart();
    }
    v.candies = offersCandies(v.page);
    v.balls = balls;
    return v;
}

std::vector<UiPrompt> AccountFlow::prompts() const
{
    const std::vector<int> sides{UiButton::Left, UiButton::Right}, down{UiButton::Up, UiButton::Down};
    const auto withOk = [&](std::vector<UiPrompt> all, const std::vector<UiPrompt>& after) {   // (A does nothing until something is picked)
        if (page() == Page::Age ? ageIn() : !pick.isEmpty()) all.push_back({{UiButton::A}, "OK"});
        all.insert(all.end(), after.begin(), after.end());
        return all;
    };
    const auto choose = [&](const char* b) { return withOk({{sides, "CHOOSE"}}, {{{UiButton::B}, b}}); };
    const auto privacy = [&](const char* y, const char* b) { return withOk({{sides, "CHOOSE"}}, {{{UiButton::Y}, y}, {{UiButton::B}, b}}); };
    switch (const Page p = page())
    {
    case Page::Checking: return {{{UiButton::B}, "CLOSE"}};
    case Page::Age: return withOk({{down, "NUMBER"}, {sides, "PLACE"}}, {{{UiButton::B}, "CLOSE"}});
    case Page::Young: return {{{UiButton::A, UiButton::B}, "CLOSE"}};
    case Page::Offer: return privacy("PRIVACY, TERMS", "CLOSE");
    case Page::Share: return privacy("PRIVACY", "NO");
    case Page::ShareOn: return privacy("PRIVACY", "CANCEL");
    case Page::Browser: return choose("CANCEL");
    case Page::Failed: return choose("CLOSE");
    case Page::Leaving: return choose("BACK");
    case Page::Gift:
        if (pressable().size() > 1) return choose("BACK");
        return {{{UiButton::A}, "OK"}, {{UiButton::B}, "BACK"}};
    case Page::Gifts:
        if (rows().empty()) return {{{UiButton::A}, "OK"}, {{UiButton::B}, "BACK"}};
        return {{down, "CHOOSE"}, {{UiButton::A}, pick.startsWith("mail.") ? "OPEN" : "OK"}, {{UiButton::B}, "BACK"}};
    case Page::Message:
        if (message.lines.isEmpty()) return {{{UiButton::A, UiButton::B}, "BACK"}};
        if (!lastPart()) return choose("BACK");
        return {{{UiButton::A, UiButton::B}, "CLOSE"}};
    case Page::Thanks:
    case Page::Once: return {{{UiButton::A}, "OK"}};
    case Page::SignedOut:
    case Page::Again: return choose("CLOSE");
    case Page::Connected:
    case Page::Choices:
    {
        const std::vector<Row> all = rows();
        const auto on = std::find_if(all.begin(), all.end(), [&](const Row& r) { return r.name == pick; });
        return {{down, "CHOOSE"}, {{UiButton::A}, on == all.end() ? "OK" : on->toggle ? "ON, OFF" : "OPEN"}, {{UiButton::B}, p == Page::Choices ? "BACK" : "CLOSE"}};
    }
    }
    return {};
}

// ---- what the player does -------------------------------------------------------------------------

void AccountFlow::pressed()
{
    settle();   // (a page that has come since the last look at the account)
    fresh.pressed(UiFreshGuard::Hand::Pointer);
}

bool AccountFlow::atOnce(const QString& name) const
{
    // the no and the ways back; the age's own numbers; what only leads on to something to read
    static const QStringList always{"cross", "arrow", "close", "back", "no", "cancel", "up", "down", "place.0", "place.1", "gifts", "choices"};
    return always.contains(name) || name.startsWith("mail.") || (name == "more" && page() == Page::Gifts);
}

void AccountFlow::tap(const QString& name) { press(name, UiFreshGuard::Hand::Pointer); }

void AccountFlow::press(const QString& name, UiFreshGuard::Hand by)
{
    if (fresh.counts(by) || atOnce(name)) tapped(name);
}

void AccountFlow::tapped(const QString& name)
{
    if (!up) return;
    const Page now = page();
    if (name == "cross")   // (on a question it is the no)
    {
        if (now == Page::Share) acts.answered();
        if (now == Page::Once) onceSaid = true;
        if (now == Page::Message && lastPart()) closeMail();
        close();
        return;
    }
    if (name == "arrow") { b(); return; }
    if (now == Page::Checking || account.changing || waits()) return;
    if (!isThere(name)) return;   // (a finger that went down on the page before)
    unchanged = false;
    if (name == "privacy" || name == "terms") { acts.read(name == "terms" ? Paper::Terms : Paper::Privacy); return; }

    if (name.startsWith("place.")) place = name.endsWith('1') ? 1 : 0;
    else if (name == "up" || name == "down") turn(name == "up" ? 1 : -1);
    else if (name == "ok" && now == Page::Once) onceSaid = true;
    else if (name == "ok") typed();
    else if (name == "close") close();
    else if (name == "connect" && now == Page::SignedOut) anew = true;
    else if (name == "connect") ask(acts.connect);
    else if (name == "again") acts.openAgain();
    else if (name == "cancel") ask(acts.cancel);
    else if (name == "yes")
    {
        const int words = AccountWords::Share(offersCandies(now)).version;
        under = Under::Main;
        change(Account::Telemetry, true, words);
    }
    else if (name == "no") answered();
    else if (name == "leave") go(Under::Leaving);
    else if (name == "disconnect")
    {
        leaving = true;
        ask(acts.disconnect);
    }
    else if (name == "back") go((under == Under::Gift || under == Under::Message) && mail.count() > 1 ? Under::Gifts : Under::Main);
    else if (name == "gifts")
    {
        if (mail.count() == 1) openMail(0);   // (a list of one says nothing more)
        else go(Under::Gifts);
    }
    else if (name.startsWith("mail.")) openMail(name.mid(5).toInt());
    else if (name == "seen") closeMail();
    else if (name == "receive") acts.receive(gift.id, gift.period);
    else if (name == "more")
    {
        part = (part + 1) % parts();
        if (now == Page::Message) fresh.opened();
        pick = now == Page::Gifts ? rows().front().name : buttons().front().name;
    }
    else if (name == "choices") go(Under::Choices);
    else if (name == "retry")
    {
        if (failed) change(wanted->s, wanted->on, wanted->words);
        else if (account.phase == Phase::NotConnected) ask(acts.connect);   // (it ran out)
        else ask(acts.retry);
    }
    for (const SwitchRow* r : SwitchRows)
        if (name == r->name)
        {
            told = pick = name;
            const bool on = !account.on[r->s];
            if (r->s == Account::Telemetry && on) go(Under::ShareOn);   // (each time: what it sends is said before)
            else change(r->s, on, AccountWords::Switches[r->s].version);
        }
    settle();
}

// Y: all there is to read about this page
void AccountFlow::y()
{
    tapped("privacy");
    tapped("terms");
}

void AccountFlow::a()
{
    settle();   // (as pressed)
    fresh.pressed(UiFreshGuard::Hand::Button);
    pointed = true;
    if (page() == Page::Age) press("ok", UiFreshGuard::Hand::Button);
    else if (!pick.isEmpty()) press(pick, UiFreshGuard::Hand::Button);
}

void AccountFlow::b()
{
    if (!up) return;
    switch (page())
    {
    case Page::Share: tapped("no"); break;
    case Page::Browser: tapped("cancel"); break;
    case Page::Once: tapped("ok"); break;
    case Page::Message: tapped(isThere("seen") ? "seen" : "back"); break;
    case Page::ShareOn:
    case Page::Choices:
    case Page::Gifts:
    case Page::Gift:
    case Page::Thanks:
    case Page::Leaving: tapped("back"); break;
    default: close(); break;
    }
}

void AccountFlow::move(int dx, int dy)
{
    pointed = true;
    unchanged = false;
    if (page() == Page::Age)
    {
        if (dx) place = dx > 0 ? 1 : 0;
        else if (dy) turn(-dy);
        return;
    }
    const std::vector<Row> r = rows();
    const std::vector<Button> b = pressable();
    if (b.empty()) return;
    const auto indexOf = [&](const auto& all) { return int(std::find_if(all.begin(), all.end(), [&](const auto& i) { return i.name == pick; }) - all.begin()); };
    const int row = indexOf(r), button = indexOf(b), nr = int(r.size()), nb = int(b.size());
    if (row < nr)
    {
        if (dy < 0) pick = row > 0 ? r[row - 1].name : b.front().name;
        else if (dy > 0) pick = row + 1 < nr ? r[row + 1].name : b.front().name;
    }
    else if (button == nb) pick = dx > 0 ? b.back().name : b.front().name;   // (nothing was picked yet)
    else if (dx) pick = b[std::clamp(button + dx, 0, nb - 1)].name;
    else if (dy && nr) pick = dy < 0 ? r.back().name : r.front().name;
}

// ---- gifts and messages ---------------------------------------------------------------------------

void AccountFlow::mailIs(const AccountMail& now)
{
    mail = now;
    if (!pieces.has(AccountPiece::Gifts)) mail.gifts.clear();
    if (!pieces.has(AccountPiece::Messages)) mail.messages.clear();
    if (part >= parts()) part = 0;
    if (page() == Page::Gifts && !isThere(pick)) pick = mail.count() ? rows().front().name : QString("back");
}

int AccountFlow::parts() const
{
    const auto of = [](int all, int one) { return std::max(1, (all + one - 1) / one); };
    return under == Under::Gifts ? of(mail.count(), RowsOfMail) : under == Under::Message ? of(int(message.lines.size()), LinesOfMessage) : 1;
}

QString AccountFlow::waiting() const
{
    const int gifts = int(mail.gifts.size()), messages = int(mail.messages.size());
    if (gifts && messages) return Number(gifts, "gift") + " and " + Number(messages, "message") + " for you";
    if (gifts || messages) return (gifts ? Number(gifts, "gift") : Number(messages, "message")) + (gifts + messages == 1 ? " is" : " are") + " waiting for you";
    return news.isEmpty() ? QString("Nothing here right now") : news;
}

void AccountFlow::openMail(int i)
{
    const int gifts = int(mail.gifts.size());
    receiving = {};
    if (i < gifts) gift = mail.gifts[i];
    else message = mail.messages[i - gifts];
    go(i < gifts ? Under::Gift : Under::Message);
}

void AccountFlow::closeMail()
{
    acts.seen(message.id);
    mail.messages.erase(std::remove_if(mail.messages.begin(), mail.messages.end(), [&](const auto& m) { return m.id == message.id; }), mail.messages.end());
    go(mail.count() ? Under::Gifts : Under::Main);
}

// ---- the age --------------------------------------------------------------------------------------

bool AccountFlow::ageIn() const { return places[1] >= 0; }   // (a 7 is "- 7")

void AccountFlow::turn(int by)
{
    int& now = places[place];
    now = now < 0 ? (by > 0 ? 0 : 9) : (now + by + 10) % 10;
}

void AccountFlow::digit(int d)
{
    if (page() != Page::Age || d < 0 || d > 9) return;
    pointed = true;
    places[place] = d;
    place = 1;
}

void AccountFlow::eraseDigit()
{
    if (page() != Page::Age) return;
    if (places[place] < 0) place = 0;
    places[place] = -1;
}

void AccountFlow::typed()
{
    if (page() != Page::Age || !ageIn()) return;
    const int years = std::max(places[0], 0) * 10 + places[1];
    age = years < Teens ? Age::Young : years < Adults ? Age::Teen : Age::Adult;
    places = {-1, -1};
    place = 0;
    if (account.phase == Phase::Connected) questions();
}
