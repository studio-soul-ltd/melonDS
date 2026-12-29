/*
    Duotone: gifts from the account service, into the save (GPL-3.0, same as melonDS). Duotone's docs/GIFTS_PLAN.md
    section 4; the pages that show them are the account's (AccountPage.h), which read view().

    A gift goes from the service's list into the game's memory, into its save, into the file, and only then is the service
    told. What comes next for a gift is the engine's to say (duo_gifts_next: from the two ledgers the game keeps), so
    whatever stops half-way goes on from where it stood; this class only does what it says, one thing at a time.

    It meets the game through GiftGame (GiftMailbox.h is the real one) and the service through Service, so the unit tests
    (tests/GiftsTests.cpp) run it without either.

    Threads: everything with the shell's lock held; step() on the emulator thread. The service's answers may come on any
    thread: they wait in the inbox for the next step().
*/
#ifndef GIFTS_H
#define GIFTS_H

#include <array>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include <QJsonObject>
#include <QString>

#include "AccountService.h"
#include "duo_engine.h"
#include "types.h"

// The running game, as the gifts need it.
class GiftGame
{
public:
    enum class Cmd
    {
        MakeId,        // `bytes`: the save's id to be, IdBytes
        AskRoom,       // `bytes`: an order, DUO_GIFTS_ORDER. Nothing changes
        GiveAndSave    // the same
    };
    static constexpr int IdBytes = 16;
    // The two ledgers: as the game has it now, and as its last finished save has it
    struct Book { std::array<melonDS::u8, DUO_GIFTS_LEDGER> memory{}, saved{}; };
    // `answer`: IronMailbox::Gift's GiftAnswer; GiftNone when the command never got as far as the gifts
    using Heard = std::function<void(bool done, melonDS::u32 answer)>;

    virtual ~GiftGame() = default;
    virtual std::optional<Book> book() const = 0;   // nullopt: the save has no id yet
    virtual bool inFile() const = 0;                // the file holds all the game wrote to its card
    virtual bool fileTrouble() const = 0;           // it can't be written
    virtual bool affixes() const = 0;               // this save's game has them
    virtual bool busy() const = 0;                  // an event of the game's runs (its Save is one)
    // False: the X menu isn't waiting; nothing was sent. Else `heard` comes once, later
    virtual bool send(Cmd cmd, const melonDS::u8* bytes, Heard heard) = 0;
};

class Gifts
{
public:
    using Gift = AccountService::Gift;

    // The account's three requests (GiftAccount.h). Called with the shell's lock held: they must not wait for the GUI thread
    struct Service
    {
        std::function<bool()> connected;
        std::function<void(const QString& save, AccountService::Done<AccountService::Gifts> done)> list;
        std::function<void(const QString& save, const QString& id, const QString& period, AccountService::Done<Gift> done)> take;
        std::function<void(const QString& save, const QString& id, const QString& period, AccountService::Done<AccountService::Confirmed> done)> confirm;
    };

    enum class List
    {
        None,         // not asked for, or not connected
        Asking,
        Here,
        NeverSaved,   // the game must be saved once before it can have gifts
        NoAnswer,     // the service's
        CantUse       // the game's side can't: the card, or a ledger of a newer Duotone
    };
    enum class Can { Take, NeedsUpdate, ListFull, NoRoom };   // NoRoom: it was tried; until the next visit()
    enum class Stage { Idle, AskingRoom, Taking, Saving };
    // How the last take() or thank() ended
    enum class Said
    {
        Nothing,
        Received,      // it is in the file
        Had,           // the save had it already
        BagFull,
        NoPlace,       // the party and every box are full
        ListFull,
        NeedsUpdate,
        Gone,          // the service doesn't give it (any more)
        NoAnswer,      // the service's: nothing was given, it can be tried again
        SignedOut,
        CantSaveHere,  // nothing was given
        NotSaved,      // the game has it, but its save didn't happen: gone at the next start unless it is taken again or the player saves
        FileTrouble    // saved in the game, and the file can't be written yet (SaveNews tells the player)
    };

    struct Offer { Gift gift; Can can = Can::Take; };
    struct View
    {
        List list = List::None;
        bool rolesKnown = true;        // false: a role's gifts may be missing from it
        std::vector<Offer> offers;     // only those the player still has to do something about
        Stage stage = Stage::Idle;
        QString id, period;            // the gift `stage` or `said` is about; empty: the thank-you, or none
        Said said = Said::Nothing;
    };

    void use(Service s) { service = std::move(s); }

    void visit();                                          // the page opens: the list, anew
    bool take(const QString& id, const QString& period);   // the player says so. False: not one that can be had now
    bool thank(bool balls);                                // the thank-you; needs no service. `balls`: with the Master Balls

    // `game`: null while none runs that knows gifts
    void step(GiftGame* game);
    // Something waits for the game's X menu, or is about to: who runs the game opens it (XMenuCall.h)
    bool wantsMenu() const { return unsent || waiting == Waiting::Game || stage == Stage::Taking; }
    void forgetGame();   // another game, a reset, a save state: what was under way is dropped, the ledgers know how far it got

    View view() const;
    QJsonObject state() const;                 // control port: state.gifts
    QString act(const QJsonObject& args);      // ... `gifts`, developer builds: {"action": "visit" | "take" | "thank"}; "" = done

private:
    // A gift of the service's list
    struct Known
    {
        Gift gift;
        int next = DUO_GIFT_LEAVE;     // duo_gifts_next, as of the last step()
        bool noRoom = false;
        bool confirmLater = false;     // the service didn't answer: at the next visit()
    };
    // What the player asked for
    struct Job
    {
        bool thanks = false, balls = false;
        Gift gift;
        bool taken = false;    // the service said yes just now
        bool fits = false;     // the game said there is room
        bool given = false;    // the game has it, and went on to save
        int still = 0;         // frames nothing has moved
    };
    // The service's answers, from any thread. Shared: one may come after this is gone
    struct Inbox
    {
        std::mutex mutex;
        std::vector<std::pair<int, std::function<void()>>> news;   // the request's number, and what to do
    };

    void hearNoMore();
    void drop();                      // the list and the job, and whatever is still to be heard
    void dropList();
    void readInbox();
    void askList(GiftGame& game, const std::optional<GiftGame::Book>& book);
    void listed(const AccountService::Answer<AccountService::Gifts>& a);
    void advance(GiftGame& game, const GiftGame::Book& book);
    void askRoom(GiftGame& game);
    void takeFromService();
    void took(const AccountService::Answer<Gift>& a);
    void give(GiftGame& game);
    void refused(melonDS::u32 answer);
    void confirmOne();
    void end(Said how);
    bool order(const GiftGame& game, melonDS::u8* out) const;
    bool stoodStill(const GiftGame& game);
    bool send(GiftGame& game, GiftGame::Cmd cmd, const melonDS::u8* bytes, GiftGame::Heard then);
    bool canTake(const Known& k) const;
    Known* find(const QString& id, const QString& period);
    void lose(const QString& id, const QString& period);
    // A `done` for the service: `then` runs in a later step(), unless this was dropped meanwhile
    template <class Yes>
    AccountService::Done<Yes> later(std::function<void(const AccountService::Answer<Yes>&)> then);

    Service service;
    std::shared_ptr<Inbox> inbox = std::make_shared<Inbox>();
    enum class Waiting { No, Game, Service } waiting = Waiting::No;   // whose answer is still to be heard: one at a time
    bool unsent = false;        // the last step() had a command for the game, whose X menu isn't up
    int turn = 0;               // that question's number: an answer to an older one no longer counts

    QString save;               // the save's id the list and the job are for
    List list = List::None;
    bool wantList = false, madeId = false, rolesKnown = true;
    int listStill = 0;
    std::vector<Known> known;
    std::optional<Job> job;
    Stage stage = Stage::Idle;
    QString aboutId, aboutPeriod;
    Said said = Said::Nothing;
};

#endif
