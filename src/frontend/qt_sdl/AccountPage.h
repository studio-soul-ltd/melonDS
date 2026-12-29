/*
    Duotone: the account pages, ACCOUNT SYNC, as an App screen (GPL-3.0, same as melonDS). Duotone docs/ACCOUNT_CLIENT.md.

    It joins five parts and decides nothing itself: Account (who is connected), AccountFlow (which page, and what a tap
    does), AccountPageLook (the paint), AccountErrands (what the game sends and fetches on its own once the player has
    switched it on here), and the shell (taps, keys, buttons). The game never waits for any of it.

    There is no old look: the page opens only in the new one (UiLook "account"), only where the build has the service's
    addresses, and in a player build only once one of the account's pieces exists (AccountPieces).

    What the age page is told stays in AccountFlow: state() says which page is up and nothing of what is typed.

    Threads: like the other App screens, all under the shell's mutex. What is asked of the account is done later on the
    GUI thread, never under that lock (opening a browser may take its time).
*/
#ifndef ACCOUNTPAGE_H
#define ACCOUNTPAGE_H

#include <atomic>
#include <optional>
#include <functional>
#include <memory>

#include <QJsonArray>

#include "Account.h"
#include "AccountDoor.h"
#include "AccountErrands.h"
#include "AccountFlow.h"
#include "AppScreen.h"
#include "Gifts.h"
#include "RomArt.h"

class AccountPage : public AppScreen
{
public:
    explicit AccountPage(AppShellHost& host);
    const char* name() const override { return "account"; }

    // Runs what it is given under the shell's lock (from the GUI thread, never with the lock held)
    using Locked = std::function<void(const std::function<void()>&)>;
    // The account, if this build has one (GUI thread, once, before the game runs)
    void use(std::unique_ptr<Account> theAccount, std::function<void(AccountFlow::Paper)> openPaper, Locked locked);
    // The thank-you, by the game's side (none: the ThankYou piece isn't there, and nobody asks). It answers from any
    // thread, once
    using Giver = std::function<void(bool balls, std::function<void(AccountFlow::Thanked)> done)>;
    Giver giver;

    // The account's gifts, which outlive this (Gifts.h): their list, RECEIVE AND SAVE, the thank-you
    void useGifts(Gifts* theGifts);

    // What waits for the player, by the pieces that ask for it (Gifts, Messages; under the shell's lock)
    void setMail(AccountMail mail);
    // What the game tells the errands (AccountErrands; nothing where the build has no account)
    void reportSent(const QString& id);
    void playing(const AccountTeam& team);
    // Somebody may want the team: only then is the party read for it. It costs nothing, and asks no store and no network
    bool wantsTeam() const;

    bool isOpen() const { return flow.isOpen(); }
    // The X menu's button to these pages. It asks neither the key store nor the service: until the player has opened the
    // pages, all it knows of a connection is the mark that its questions were answered
    AccountDoor door() const;
    // "" or why not. trainer: the save's player, as the menu it is opened from shows them (none: not said). saves: that
    // menu offers SAVE (the game leaves it out where it can't be used): taking a gift saves
    QString open(const QString& trainer, bool saves);
    void close() { flow.close(); }

    // --- the App screen interface (AppScreen.h) ---
    bool visible() const override { return isOpen(); }
    bool takesEveryTap() const override { return true; }
    bool covers() const override { return isOpen(); }   // (the X menu and its Save run behind it while a gift is taken)
    bool privateToPlayer() const override { return true; }   // (the player's name at Discord)
    bool hidesControls(const AppView&) const override { return true; }
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool typing() const override { return isOpen() && flow.page() == AccountLook::Page::Age; }
    bool key(int qtKey, const QString& text) override;
    void paint(QPainter& p, const AppView& v) override;
    QJsonObject state() const override;
    // tests: {"open": true / false, "trainer": "Nate", "saves": false}, {"tap": "connect"} (a tap on what has this name),
    // {"mail": {"gifts": [...], "messages": [...]}} (AccountMail::From), {"stand_for": ms} (UiFreshGuard: as if every page
    // had stood so long at a press; -1: real time)
    QString act(const QJsonObject& args) override;

private:
    AccountFlow::Acts acts();
    void later(std::function<void(Account&)> what);
    const RomArt* look() const;
    QString whyNot() const;            // these pages can't be opened; "" when they can
    void loadPictures(const AppFrame& f);
    void give(bool balls);
    void stepGifts();                  // each frame, open or not
    void receive(const QString& id, const QString& period);

    AppShellHost& host;
    const AccountPieces pieces = AccountPieces::Here();
    std::unique_ptr<Account> account;
    std::unique_ptr<AccountErrands> errands;   // (after the account: it goes first)
    std::function<void(AccountFlow::Paper)> openPaper;
    QString trainer;
    AccountFlow flow;
    UiTargets targets;
    AccountLook::Page shown = AccountLook::Page::Checking;
    std::optional<AccountLook::Page> drawn;   // the page whose places `targets` has
    AccountLook::Pictures pictures;
    AccountMail mail;
    Gifts* gifts = nullptr;
    bool visited = false;              // the list was asked for since the pages opened
    bool receiving = false;            // a gift is on its way into the save, asked for here
    QJsonArray offered;                // what the mail's gifts were made of
    std::function<void(AccountFlow::Thanked)> thanked;   // the thank-you is on its way: who hears its end
    // The giver's answer, brought to the next frame. It may come when the page is long gone
    struct Given { std::atomic<int> how{-1}; };
    std::shared_ptr<Given> given;
};

#endif
