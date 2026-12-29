/*
    Duotone: the account pages, ACCOUNT SYNC: which page is up, what is on it, and what a tap or a button does (Duotone
    docs/ACCOUNT_CLIENT.md "The pages"). GPL-3.0, like melonDS.

    It draws nothing and asks no service: see() tells it how the account is, once a frame; what it wants done it says
    through Acts; view() is what AccountPageLook paints. So all of it runs in a test without a window.

    The age is only in here, from the moment it is typed until the pages close. Nothing gives it out: view() has the two
    places as they are being typed, for the paint alone, and no state, log or report may take them from there.
*/
#ifndef ACCOUNTFLOW_H
#define ACCOUNTFLOW_H

#include <functional>
#include <optional>
#include <vector>

#include <QString>

#include "Account.h"
#include "AccountMail.h"
#include "AccountPageLook.h"
#include "AccountPieces.h"
#include "UiFreshGuard.h"
#include "UiPrompts.h"

class AccountFlow
{
public:
    // What became of the thank-you: written into the save and saved; this save or account had it before; not now
    enum class Thanked { Saved, Before, NotNow };

    // The gift that is open, once RECEIVE was pressed: on its way; over (nothing more to press); not, and it can be tried again
    struct Receiving { enum class Is { Not, Now, Over } is = Is::Not; QString say, then; };

    enum class Paper { Privacy, Terms };       // a page of ours in the player's browser

    struct Acts
    {
        std::function<void()> visit, connect, openAgain, cancel, disconnect, retry;
        std::function<void(Account::Switch, bool, int words)> change;   // words: the version of those the player saw
        std::function<void()> answered, thanked;   // the two marks (Account::setQuestionsDone, setThanksGiven)
        std::function<void(Paper)> read;           // that page is opened
        std::function<void(bool balls)> thank;     // the thank-you into the save: thankedNow() has its end
        std::function<void(const QString& id, const QString& period)> receive;   // into the save: receivingIs() says how it goes
        std::function<void(const QString& id)> seen;   // a message was read to its end and closed: it can be deleted
    };

    AccountFlow(AccountPieces pieces, Acts acts) : pieces(pieces), acts(std::move(acts)) {}

    void open(bool canSave = true);    // canSave: the game can be saved where the player is (the X menu offers SAVE)
    void close();                      // whatever is up; a sign-in under way is given up
    bool isOpen() const { return up; }
    void see(const Account::View& account);
    void mailIs(const AccountMail& mail);   // what waits now. What is open stays open
    void thankedNow(Thanked how);
    void receivingIs(Receiving how);
    void giftNews(const QString& words) { news = words; }   // why there are none; empty: there are just none

    // A finger or the mouse goes down: before the tap() it becomes. A page that has just come up under it takes only a
    // press that began later, but for the no, the ways back and what does no harm (UiFreshGuard.h); a() the same
    void pressed();
    void standFor(qint64 ms) { fresh.standFor(ms); }   // (tests)
    // A tap on what has this name (AccountPageLook.h, without "account.")
    void tap(const QString& name);
    void move(int dx, int dy);
    void a();
    void b();                          // a step back
    void y();
    void digit(int d);
    void eraseDigit();

    AccountLook::Page page() const;
    // finger: what is pressed now. hands: no cursor is shown until a button is used (a phone)
    AccountLook::View view(const QString& finger, bool hands, const QString& trainer) const;
    std::vector<UiPrompt> prompts() const;

private:
    enum class Age { Unknown, Young, Teen, Adult };
    enum class Under { Main, Choices, Gifts, Gift, Message, Leaving, ShareOn, Thanks };   // a page over Connected's own

    bool waits() const { return account.shown == waitsFor; }
    template <class Act> void ask(const Act& act);   // one that is answered by a new Account::View
    void questions();                  // connected: what is still to be asked or given
    void change(Account::Switch s, bool on, int words);
    bool offersCandies(AccountLook::Page p) const;   // the question names them: other words, another version
    bool owesThanks() const;
    void changed();
    void turn(int by);                 // the age's place: one up, one down
    void typed();                      // OK on the age
    void answered();
    void go(Under to) { under = to; settle(); }
    void settle();                     // the cursor fits the page
    bool ageIn() const;
    bool asksShare() const;
    std::vector<AccountLook::Row> rows() const;
    std::vector<AccountLook::Button> buttons() const;
    std::vector<AccountLook::Button> pressable() const;   // without those that are locked
    void press(const QString& name, UiFreshGuard::Hand by);   // tapped, if the press counts
    void tapped(const QString& name);     // it is tapped, and that counts
    bool atOnce(const QString& name) const;    // it counts also on a page that has just come up
    bool isThere(const QString& name) const;   // to be tapped, on this page
    void openMail(int i);              // the i-th of what waits: the gifts first
    void closeMail();
    int parts() const;                 // of the list or the message that is up: MORE goes on to the next
    bool lastPart() const { return part + 1 >= parts(); }
    QString waiting() const;           // the GIFTS row's words
    QString helpOf(const QString& row) const;

    const AccountPieces pieces;
    const Acts acts;
    Account::View account;
    bool up = false, saves = true;
    int waitsFor = -1;                 // the view an action was asked on: until the next one comes nothing else is asked
    Age age = Age::Unknown;
    std::array<int, 2> places{-1, -1};
    int place = 0;
    Under under = Under::Main;
    struct Wanted { Account::Switch s; bool on; int words; };
    std::optional<Wanted> wanted;      // the switch that is on its way, or failed
    bool failed = false;               // ... it did, at the question: the Failed page
    bool unchanged = false;            // ... it did, in its row: said under the rows until the player does something
    bool anew = false;                 // signed out, and CONNECT: from the start
    bool onceSaid = false;             // that the sign-in isn't stored. Not again while it lasts
    AccountMail mail;
    AccountMail::Gift gift;            // the open one
    Receiving receiving;               // ... how far it is
    QString news;
    AccountMail::Message message;
    int part = 0;
    bool leaving = false;              // Disconnect was pressed: its end closes the pages
    bool thanking = false, balls = false, notNow = false;
    AccountLook::Page shownPage = AccountLook::Page::Checking;
    QString pick, told;                // the cursor; the row tapped last
    bool pointed = false;              // a button was used
    UiFreshGuard fresh;                // the page, or the message's next part
};

#endif
