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
#include "AccountPageLook.h"
#include "AccountPieces.h"
#include "UiPrompts.h"

class AccountFlow
{
public:
    // What became of the thank-you: written into the save and saved; this save or account had it before; not now
    enum class Thanked { Saved, Before, NotNow };

    enum class Paper { Privacy, Terms };       // a page of ours in the player's browser

    struct Acts
    {
        std::function<void()> visit, connect, openAgain, cancel, disconnect, retry;
        std::function<void(Account::Switch, bool)> change;
        std::function<void()> answered, thanked;   // the two marks (Account::setQuestionsDone, setThanksGiven)
        std::function<void(Paper)> read;           // that page is opened
        std::function<void(bool balls)> thank;     // the thank-you into the save: thankedNow() has its end
    };

    AccountFlow(AccountPieces pieces, Acts acts) : pieces(pieces), acts(std::move(acts)) {}

    void open();
    void close();                      // whatever is up; a sign-in under way is given up
    bool isOpen() const { return up; }
    void see(const Account::View& account);
    void thankedNow(Thanked how);

    // A tap or A on what has this name (AccountPageLook.h, without "account.")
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
    enum class Under { Main, Choices, Gift, Leaving, ShareOn, Thanks };   // a page over Connected's own

    bool waits() const { return account.shown == waitsFor; }
    template <class Act> void ask(const Act& act);   // one that is answered by a new Account::View
    void questions();                  // connected: what is still to be asked or given
    void change(Account::Switch s, bool on);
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
    bool isThere(const QString& name) const;   // to be tapped, on this page
    QString helpOf(const QString& row) const;

    const AccountPieces pieces;
    const Acts acts;
    Account::View account;
    bool up = false;
    int waitsFor = -1;                 // the view an action was asked on: until the next one comes nothing else is asked
    Age age = Age::Unknown;
    std::array<int, 2> places{-1, -1};
    int place = 0;
    Under under = Under::Main;
    struct Wanted { Account::Switch s; bool on; };
    std::optional<Wanted> wanted;      // the switch that is on its way, or failed
    bool failed = false;               // ... it did: the Failed page
    bool leaving = false;              // Disconnect was pressed: its end closes the pages
    bool thanking = false, balls = false, notNow = false;
    AccountLook::Page shownPage = AccountLook::Page::Checking;
    QString pick, told;                // the cursor; the row tapped last
    bool pointed = false;              // a button was used
};

#endif
