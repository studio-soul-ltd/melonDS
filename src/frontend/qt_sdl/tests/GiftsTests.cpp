/*
    Duotone: gifts from the account service into the save, the unit tests (Gifts.h; Duotone docs/GIFTS_PLAN.md), with a
    game and a service of the test's and the engine library's own rules (duo_gifts_next):
      - a gift all the way: room, the service's yes, the game, its save, the file, and only then the service told;
      - each place where it can stop, and that it goes on from there and is never given twice;
      - the X menu opened for it, and closed again unless the player's own;
      - the thank-you; a save without an id; another save; answers that come too late.

        cmake --build <build> --target duotone-gifts-tests && <build>/duotone-gifts-tests
        (Duotone: make emulator-gifts-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>

#include <QJsonArray>

#include "Gifts.h"
#include "XMenuCall.h"
#include "IRONGIFT_reader.h"

using melonDS::u8;
using melonDS::u32;
namespace Mb = IronMailbox::Gift;
using Kind = AccountService::Kind;
using List = Gifts::List;
using Said = Gifts::Said;
using Stage = Gifts::Stage;
using Can = Gifts::Can;
using Cmd = GiftGame::Cmd;

namespace
{
int g_checks = 0, g_failed = 0;

void checkAt(bool ok, const char* what, int line)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL (line %d): %s\n", line, what);
}
#define check(ok) checkAt(ok, #ok, __LINE__)

constexpr int LongTime = 200;   // frames: more than Gifts waits for what should have begun

u32 at(const u8* bytes, u32 off) { u32 v; std::memcpy(&v, bytes + off, 4); return v; }
void set(u8* bytes, u32 off, u32 v) { std::memcpy(bytes + off, &v, 4); }

using Ledger = std::array<u8, DUO_GIFTS_LEDGER>;

// The game: two ledgers, one command at a time, a save that takes some frames. Its rules are gift_order.cpp's
struct Game : GiftGame
{
    Ledger memory{}, saved{};
    bool hasId = true, neverSaved = false;
    bool atMenu = true;                 // the X menu waits
    bool canSave = true;                // else GiveAndSave is refused before the gifts are asked
    bool saves = true;                  // false: its Save ends without one
    bool fileHas = true, trouble = false, affixesOn = true;
    u32 room = Mb::GiftFits;            // or GiftBagFull / GiftNoPlace
    int saving = 0;                     // frames left of its Save
    int writing = 0;                    // frames until a new id is in the file
    int given = 0;                      // times something went into the Bag
    std::vector<Cmd> sent;
    std::array<u8, DUO_GIFTS_ORDER> lastOrder{};
    std::optional<std::pair<Cmd, Heard>> out;

    Game() { memory[0] = saved[0] = 7; }

    std::optional<Book> book() const override { return hasId ? std::optional<Book>(Book{memory, saved}) : std::nullopt; }
    bool inFile() const override { return fileHas && !trouble; }
    bool fileTrouble() const override { return trouble; }
    bool affixes() const override { return affixesOn; }
    bool busy() const override { return saving > 0 || atMenu; }   // (the X menu is an event of the game's too)
    bool send(Cmd cmd, const u8* bytes, Heard heard) override
    {
        if (!atMenu || out) return false;
        if (cmd == Cmd::MakeId) std::memcpy(newId.data(), bytes, newId.size());
        else std::memcpy(lastOrder.data(), bytes, lastOrder.size());
        sent.push_back(cmd);
        out = {cmd, std::move(heard)};
        return true;
    }

    static bool has(const Ledger& l, const u8* order)
    {
        if (!at(order, Mb::GiftOrder::OffWhat)) return at(l.data(), Mb::GiftLedger::OffMarks) & at(order, Mb::GiftOrder::OffMarks);
        for (u32 i = 0; i < at(l.data(), Mb::GiftLedger::OffCount); i++)
            if (!std::memcmp(&l[Mb::GiftLedger::OffEntries + 8 * i], order + Mb::GiftOrder::OffEntry, 8)) return true;
        return false;
    }
    static void write(Ledger& l, const u8* order)
    {
        if (!at(order, Mb::GiftOrder::OffWhat)) return set(l.data(), Mb::GiftLedger::OffMarks, at(order, Mb::GiftOrder::OffMarks));
        const u32 n = at(l.data(), Mb::GiftLedger::OffCount);
        std::memcpy(&l[Mb::GiftLedger::OffEntries + 8 * n], order + Mb::GiftOrder::OffEntry, 8);
        set(l.data(), Mb::GiftLedger::OffCount, n + 1);
    }
    u32 verdict() const
    {
        if (has(saved, lastOrder.data())) return Mb::GiftHad;
        if (has(memory, lastOrder.data())) return Mb::GiftNotSaved;
        return room;
    }
    void answer()
    {
        const auto [cmd, heard] = std::move(*out);
        out.reset();
        if (cmd == Cmd::MakeId)
        {
            if (neverSaved) return heard(false, Mb::GiftNeverSaved);
            hasId = true;
            std::memcpy(memory.data(), newId.data(), newId.size());
            saved = memory;
            fileHas = false;
            writing = 5;
            return heard(true, Mb::GiftGiven);
        }
        const u32 says = verdict();
        if (cmd == Cmd::AskRoom) return heard(says == Mb::GiftFits, says);
        if (!canSave) return heard(false, Mb::GiftNone);
        if (says != Mb::GiftFits && says != Mb::GiftNotSaved) return heard(false, says);
        if (says == Mb::GiftFits) { write(memory, lastOrder.data()); given++; }
        atMenu = false;
        saving = 5;
        heard(true, says == Mb::GiftFits ? Mb::GiftGiven : says);
    }
    // The X menu's question ends without an answer (a reset, the menu closed)
    void loseQuestion() { const Heard heard = std::move(out->second); out.reset(); heard(false, Mb::GiftNone); }
    void frame()
    {
        if (out && !mute) return answer();
        if (writing > 0 && --writing == 0) fileHas = fileKeepsUp;
        if (saving > 0 && --saving == 0 && saves) { saved = memory; fileHas = fileKeepsUp; }
    }
    bool fileKeepsUp = true;   // false: the file is written later
    bool mute = false;         // the command isn't answered yet

private:
    std::array<u8, IdBytes> newId{};
};

Gifts::Gift candies(const QString& id, const QString& period = {})
{
    Gifts::Gift g;
    g.id = id;
    g.period = period;
    g.title = "Candies";
    g.items = {{718, 5}};
    return g;
}

// The service: keeps each request until the test answers it
struct Service
{
    bool on = true;
    struct Take { QString save, id, period; AccountService::Done<Gifts::Gift> done; };
    struct Confirm { QString save, id, period; AccountService::Done<AccountService::Confirmed> done; };
    std::deque<std::pair<QString, AccountService::Done<AccountService::Gifts>>> lists;
    std::deque<Take> takes;
    std::deque<Confirm> confirms;

    Gifts::Service asGifts()
    {
        Gifts::Service s;
        s.connected = [this] { return on; };
        s.list = [this](const QString& save, auto done) { lists.emplace_back(save, done); };
        s.take = [this](const QString& save, const QString& id, const QString& period, auto done) { takes.push_back({save, id, period, done}); };
        s.confirm = [this](const QString& save, const QString& id, const QString& period, auto done) { confirms.push_back({save, id, period, done}); };
        return s;
    }
    void list(std::vector<Gifts::Gift> gifts, Kind kind = Kind::Ok) { auto d = lists.front().second; lists.pop_front(); d({kind, {std::move(gifts), true}, {}}); }
    void take(Gifts::Gift gift, Kind kind = Kind::Ok) { auto d = takes.front().done; takes.pop_front(); d({kind, std::move(gift), {}}); }
    void confirm(Kind kind = Kind::Ok) { auto d = confirms.front().done; confirms.pop_front(); d({kind, {}, {}}); }
};

struct World
{
    Game game;
    Service service;
    Gifts gifts;

    World() { gifts.use(service.asGifts()); }
    void frames(int n = 20)
    {
        while (n-- > 0) { game.frame(); gifts.step(&game); }
    }
    void visit(std::vector<Gifts::Gift> with)
    {
        gifts.visit();
        frames();
        service.list(std::move(with));
        frames();
    }
    Said said() const { return gifts.view().said; }
    size_t offers() const { return gifts.view().offers.size(); }
    bool idle() const { return gifts.view().stage == Stage::Idle; }
};

const QString SaveId = "07000000000000000000000000000000";

// --- The whole way ---------------------------------------------------------------------------------------

void allTheWay()
{
    World w;
    w.frames();
    check(w.gifts.view().list == List::None && w.service.lists.empty());   // (nothing is asked unasked)
    w.gifts.visit();
    w.frames();
    check(w.gifts.view().list == List::Asking && w.service.lists.size() == 1 && w.service.lists[0].first == SaveId);
    w.service.list({candies("5")});
    w.frames();
    check(w.gifts.view().list == List::Here && w.offers() == 1 && w.gifts.view().offers[0].can == Can::Take);
    check(w.game.sent.empty() && w.service.takes.empty());   // (nothing before the player says so)

    check(!w.gifts.take("6", ""));
    check(w.gifts.take("5", ""));
    check(!w.gifts.take("5", "") && !w.gifts.thank(false));   // one at a time
    check(w.gifts.view().stage == Stage::AskingRoom && w.gifts.view().id == "5");
    w.frames();
    check(w.game.sent == std::vector<Cmd>{Cmd::AskRoom});
    check(w.service.takes.size() == 1 && w.service.takes[0].save == SaveId && w.service.takes[0].id == "5");
    check(w.gifts.view().stage == Stage::Taking && w.game.given == 0);

    // (what is given is what this answer says, not the list's)
    Gifts::Gift other = candies("5");
    other.items = {{718, 9}};
    w.game.fileKeepsUp = false;
    w.service.take(other);
    w.frames(3);
    check(w.gifts.view().stage == Stage::Saving);
    w.frames();
    check(w.game.given == 1 && at(w.game.lastOrder.data(), Mb::GiftOrder::OffItems) == (718 | 9 << 16));
    check(w.gifts.view().stage == Stage::Saving && w.service.confirms.empty());   // (not in the file yet)
    w.game.fileHas = true;
    w.frames();
    check(w.said() == Said::Received && w.idle() && w.offers() == 0);
    check(w.service.confirms.size() == 1 && w.service.confirms[0].id == "5");
    w.service.confirm();
    w.frames(LongTime);
    check(w.service.confirms.empty() && w.game.given == 1);
    w.gifts.visit();
    check(w.said() == Said::Nothing);
}

// A month's gift: its period goes along
void aMonths()
{
    World w;
    // (its number is the second it was made in: 2027-01-05)
    w.visit({candies("1799107200", "2027-01"), candies("1799107200", "2027-02")});
    check(w.offers() == 2 && w.gifts.take("1799107200", "2027-02"));
    w.frames();
    check(w.service.takes.size() == 1 && w.service.takes[0].period == "2027-02");
    w.service.take(candies("1799107200", "2027-02"));
    w.frames();
    check(w.said() == Said::Received && w.offers() == 1 && w.gifts.view().offers[0].gift.period == "2027-01");
    check(w.service.confirms.size() == 1 && w.service.confirms[0].period == "2027-02");
}

// --- What can't be had -----------------------------------------------------------------------------------

void notThisBuilds()
{
    World w;
    Gifts::Gift mon = candies("8");
    mon.pokemon = "somebody-new";
    w.visit({candies("later"), mon});
    check(w.offers() == 2 && w.gifts.view().offers[0].can == Can::NeedsUpdate && w.gifts.view().offers[1].can == Can::NeedsUpdate);
    check(!w.gifts.take("8", "") && w.game.sent.empty());

    // The service gives something newer than its list said
    World v;
    v.visit({candies("5")});
    v.gifts.take("5", "");
    v.frames();
    v.service.take([] { auto g = candies("5"); g.pokemon = "somebody-new"; return g; }());
    v.frames();
    check(v.said() == Said::NeedsUpdate && v.game.given == 0 && v.gifts.view().offers[0].can == Can::NeedsUpdate);
}

void listFull()
{
    World w;
    for (u32 i = 0; i < Mb::GiftLedger::EntriesCount; i++) set(w.game.memory.data(), Mb::GiftLedger::OffEntries + 8 * i, 1000 + i);
    set(w.game.memory.data(), Mb::GiftLedger::OffCount, Mb::GiftLedger::EntriesCount);
    w.game.saved = w.game.memory;
    w.visit({candies("5"), candies("1000")});
    check(w.offers() == 1 && w.gifts.view().offers[0].can == Can::ListFull && !w.gifts.take("5", ""));
}

void noRoom()
{
    for (const auto& [answer, said] : {std::pair{Mb::GiftBagFull, Said::BagFull}, std::pair{Mb::GiftNoPlace, Said::NoPlace}})
    {
        World w;
        w.game.room = answer;
        w.visit({candies("5"), candies("6")});
        w.gifts.take("5", "");
        w.frames();
        check(w.said() == said && w.idle() && w.service.takes.empty());   // (the service was never asked)
        check(w.gifts.view().offers[0].can == Can::NoRoom && w.gifts.view().offers[1].can == Can::Take);
        check(!w.gifts.take("5", ""));
        w.game.room = Mb::GiftFits;
        w.visit({candies("5")});
        check(w.gifts.view().offers[0].can == Can::Take && w.gifts.take("5", ""));
    }
}

// --- The service --------------------------------------------------------------------------------------------

void theServiceSaysNo()
{
    World w;
    w.gifts.visit();
    w.frames();
    w.service.list({}, Kind::Later);
    w.frames();
    check(w.gifts.view().list == List::NoAnswer && w.service.lists.empty());

    w.visit({candies("5"), candies("6")});
    w.gifts.take("5", "");
    w.frames();
    w.service.take({}, Kind::Later);
    w.frames();
    check(w.said() == Said::NoAnswer && w.offers() == 2 && w.game.given == 0);
    check(w.gifts.take("5", ""));   // (again)
    w.frames();
    w.service.take({}, Kind::Refused);
    w.frames();
    check(w.said() == Said::Gone && w.offers() == 1 && w.gifts.view().offers[0].gift.id == "6");
    w.gifts.take("6", "");
    w.frames();
    w.service.take({}, Kind::SignedOut);
    w.frames();
    check(w.said() == Said::SignedOut && w.game.given == 0);
}

void signedOut()
{
    World w;
    w.service.on = false;
    w.gifts.visit();
    w.frames();
    check(w.gifts.view().list == List::None && w.service.lists.empty() && w.game.sent.empty());

    // While the list is on its way: its answer is nobody's any more
    w.service.on = true;
    w.gifts.visit();
    w.frames();
    w.service.on = false;
    w.frames();
    w.service.list({candies("5")});
    w.service.on = true;
    w.frames();
    check(w.gifts.view().list == List::None && w.offers() == 0);

    // Before the service's yes: over. After it: it goes on
    w.visit({candies("5")});
    w.gifts.take("5", "");
    w.frames();
    w.service.on = false;
    w.frames(1);
    check(w.said() == Said::SignedOut && w.idle());
    w.service.take(candies("5"));
    w.frames();
    check(w.game.given == 0);

    World v;
    v.visit({candies("5")});
    v.gifts.take("5", "");
    v.frames();
    v.service.take(candies("5"));
    v.frames(1);
    v.service.on = false;
    v.frames();
    check(v.said() == Said::Received && v.game.given == 1 && v.service.confirms.empty());
    // (the next time it is told)
    v.service.on = true;
    Gifts::Gift unfinished = candies("5");
    unfinished.unfinished = true;
    v.visit({unfinished});
    check(v.offers() == 0 && v.service.confirms.size() == 1 && v.game.given == 1);
}

void confirming()
{
    World w;
    w.visit({candies("5")});
    w.gifts.take("5", "");
    w.frames();
    w.service.take(candies("5"));
    w.frames();
    w.service.confirm(Kind::Later);
    w.frames(LongTime);
    check(w.said() == Said::Received && w.service.confirms.empty());   // (not again and again)
    Gifts::Gift unfinished = candies("5");
    unfinished.unfinished = true;
    w.visit({unfinished});
    check(w.offers() == 0 && w.service.confirms.size() == 1);
    w.service.confirm(Kind::Refused);   // (nothing left to confirm)
    w.frames(LongTime);
    check(w.service.confirms.empty());
}

// --- The game ----------------------------------------------------------------------------------------------

void itsSave()
{
    // Not where it can be saved: nothing given, and the service's yes is kept for the next time
    World w;
    w.game.canSave = false;
    w.visit({candies("5")});
    w.gifts.take("5", "");
    w.frames();
    w.service.take(candies("5"));
    w.frames();
    check(w.said() == Said::CantSaveHere && w.game.given == 0 && w.offers() == 1);
    w.game.canSave = true;
    check(w.gifts.take("5", ""));
    w.frames();
    w.service.take(candies("5"));
    w.frames();
    check(w.said() == Said::Received && w.game.given == 1);

    // Its Save didn't happen; the player's own later one makes it good
    World v;
    v.game.saves = false;
    v.visit({candies("5")});
    v.gifts.take("5", "");
    v.frames();
    v.service.take(candies("5"));
    v.frames(LongTime);
    check(v.said() == Said::NotSaved && v.idle() && v.game.given == 1 && v.offers() == 1 && v.service.confirms.empty());
    v.game.saved = v.game.memory;
    v.frames();
    check(v.service.confirms.size() == 1 && v.game.given == 1 && v.offers() == 0);

    // ... or it is taken again, which only saves: the service isn't asked, and nothing is given twice
    World again;
    again.game.saves = false;
    again.visit({candies("5")});
    again.gifts.take("5", "");
    again.frames();
    again.service.take(candies("5"));
    again.frames(LongTime);
    again.game.saves = again.game.atMenu = true;
    const size_t asked = again.service.takes.size();
    check(again.gifts.take("5", "") && again.offers() == 0);
    again.frames();
    check(again.said() == Said::Received && again.game.given == 1 && again.service.takes.size() == asked);

    // The power goes before a save: the service has it as unfinished, and it can be had again
    World u;
    Gifts::Gift unfinished = candies("5");
    unfinished.unfinished = true;
    u.visit({unfinished});
    check(u.offers() == 1 && u.gifts.take("5", ""));
    u.frames();
    u.service.take(unfinished);
    u.frames();
    check(u.said() == Said::Received && u.game.given == 1);

    // The file can't be written
    World f;
    f.game.fileKeepsUp = false;
    f.visit({candies("5")});
    f.gifts.take("5", "");
    f.frames();
    f.service.take(candies("5"));
    f.frames();
    check(f.gifts.view().stage == Stage::Saving);
    f.game.trouble = true;
    f.frames();
    check(f.said() == Said::FileTrouble && f.service.confirms.empty() && f.offers() == 0);
    f.game.trouble = false;
    f.game.fileHas = true;
    f.frames();
    check(f.service.confirms.size() == 1 && f.game.given == 1);
}

void theMenuGoes()
{
    // Closed before it was asked
    World w;
    w.visit({candies("5")});
    w.game.atMenu = false;
    w.gifts.take("5", "");
    w.frames(LongTime);
    check(w.said() == Said::CantSaveHere && w.idle() && w.service.takes.empty());

    // While the question for room is with the game
    World v;
    v.visit({candies("5")});
    v.game.mute = true;
    v.gifts.take("5", "");
    v.frames();
    v.game.loseQuestion();
    v.frames();
    check(v.said() == Said::CantSaveHere && v.service.takes.empty() && v.offers() == 1);

    // Between the service's yes and the game
    World u;
    u.visit({candies("5")});
    u.gifts.take("5", "");
    u.frames();
    u.game.atMenu = false;
    u.service.take(candies("5"));
    u.frames(LongTime);
    check(u.said() == Said::CantSaveHere && u.game.given == 0 && u.offers() == 1);
}

// The X menu, Opens frames after an X the game takes (it ignores the button while `deaf`)
struct XMenu
{
    static constexpr int Opens = 10;
    XMenuCall call;
    bool up = false, deaf = false;
    int coming = 0, presses = 0, closes = 0;
    bool held = false;

    void frame(bool wanted, bool asks = true, bool map = true)
    {
        if (call.step({wanted, up && asks, map && !up && !coming})) { up = false; closes++; }
        const bool now = call.pressing();
        if (now && !held)
        {
            presses++;
            if (!deaf && !up && !coming) coming = Opens;
        }
        else if (coming && --coming == 0) up = true;
        held = now;
    }
    void frames(int n, bool wanted, bool asks = true, bool map = true) { while (n-- > 0) frame(wanted, asks, map); }
};

void theMenuCalled()
{
    // Opened once, kept through a question and the wait for the service, closed after
    XMenu m;
    m.frames(20, false);
    check(m.presses == 0);
    m.frames(20, true);
    check(m.up && m.presses == 1);
    m.frames(5, true, false);
    m.frames(100, true);
    check(m.up && m.presses == 1 && m.closes == 0);
    m.frames(100, false);
    check(!m.up && m.closes == 1 && m.presses == 1);

    // The player's own is used and stays; so does one they open after ours went into a Save
    XMenu own;
    own.up = true;
    own.frames(20, true);
    own.frames(20, false);
    check(own.up && own.presses == 0 && own.closes == 0);
    XMenu later;
    later.frames(20, true);
    later.frames(5, false, false);   // (the errand that saves: heard, and the Save runs)
    later.up = false;
    later.frames(3, false);
    later.up = true;
    later.frames(20, false);
    check(later.up && later.closes == 0);

    // Pressed again while the game doesn't listen; never while the player couldn't
    XMenu deaf;
    deaf.deaf = true;
    deaf.frames(30, true);
    check(deaf.presses == 1);
    deaf.deaf = false;
    deaf.frames(30, true);
    check(deaf.up && deaf.presses == 2);
    XMenu battle;
    battle.frames(100, true, true, false);
    check(battle.presses == 0);

    // Not wanted any more while it was on its way
    XMenu late;
    late.frames(3, true);
    late.frames(20, false);
    check(!late.up && late.closes == 1);
}

// When the driver wants it: from the first command to the game's Save, and never after
void wantsTheMenu()
{
    World w;
    w.visit({candies("5")});
    check(!w.gifts.wantsMenu());
    w.game.atMenu = false;
    w.gifts.take("5", "");
    w.frames(3);
    check(w.gifts.wantsMenu() && w.game.sent.empty());
    w.game.atMenu = true;
    w.frames(3);
    check(w.gifts.view().stage == Stage::Taking && w.gifts.wantsMenu());
    w.service.take(candies("5"));
    w.frames(3);
    check(w.game.given == 1 && !w.gifts.wantsMenu());
    w.frames();
    check(w.said() == Said::Received && !w.gifts.wantsMenu());

    // No room: over at once
    World v;
    v.visit({candies("5")});
    v.game.room = Mb::GiftBagFull;
    v.gifts.take("5", "");
    v.frames();
    check(v.idle() && !v.gifts.wantsMenu());

    // Given up when no menu comes
    World u;
    u.visit({candies("5")});
    u.game.atMenu = false;
    u.gifts.take("5", "");
    u.frames(LongTime);
    check(u.said() == Said::CantSaveHere && !u.gifts.wantsMenu());
}

void noGame()
{
    World w;
    w.gifts.visit();
    w.gifts.step(nullptr);
    check(w.gifts.view().list == List::CantUse && w.service.lists.empty());
    w.gifts.thank(false);
    w.gifts.step(nullptr);
    check(w.said() == Said::CantSaveHere && w.idle());
}

// A reset, or a state loaded: what was under way is forgotten, and what comes for it later isn't heard
void forgotten()
{
    World w;
    w.visit({candies("5")});
    w.gifts.take("5", "");
    w.frames();
    w.gifts.forgetGame();
    w.service.take(candies("5"));
    w.frames(LongTime);
    check(w.game.given == 0 && w.idle() && w.said() == Said::Nothing && w.gifts.view().list == List::None);

    // (the game's own answer the same)
    World v;
    v.visit({candies("5")});
    v.game.mute = true;
    v.gifts.take("5", "");
    v.frames();
    v.gifts.forgetGame();
    v.visit({candies("5")});
    v.game.mute = false;
    v.frames();
    check(v.idle() && v.service.takes.empty() && v.offers() == 1);
}

void anotherSave()
{
    World w;
    w.visit({candies("5")});
    w.gifts.take("5", "");
    w.frames();
    w.game.memory[0] = w.game.saved[0] = 9;
    w.frames();
    w.service.take(candies("5"));   // (the first one's)
    w.frames();
    check(w.game.given == 0 && w.offers() == 0 && w.gifts.view().list == List::None);
    w.gifts.visit();
    w.frames();
    check(w.service.lists.size() == 1 && w.service.lists[0].first.startsWith("09"));
}

// --- The save's id --------------------------------------------------------------------------------------------

void itsId()
{
    World w;
    w.game.hasId = false;
    w.gifts.visit();
    w.frames();
    check(w.game.sent == std::vector<Cmd>{Cmd::MakeId} && w.game.hasId);
    check(w.service.lists.size() == 1 && w.service.lists[0].first.size() == 32 && w.service.lists[0].first != QString(32, '0'));

    World v;
    v.game.hasId = false;
    v.game.neverSaved = true;
    v.gifts.visit();
    v.frames(LongTime);
    check(v.gifts.view().list == List::NeverSaved && v.game.sent.size() == 1 && v.service.lists.empty());
    v.game.neverSaved = false;   // (the player saved)
    v.gifts.visit();
    v.frames();
    check(v.service.lists.size() == 1);

    // The X menu isn't there to ask
    World u;
    u.game.hasId = false;
    u.game.atMenu = false;
    u.gifts.visit();
    u.frames(LongTime);
    check(u.gifts.view().list == List::CantUse && u.service.lists.empty());
}

// Nothing is taken for an id that the file hasn't: with the power gone it would be lost, and the gift with it
void itsIdInTheFile()
{
    World w;
    w.game.hasId = w.game.fileKeepsUp = false;
    w.visit({candies("5")});
    check(w.offers() == 1 && w.gifts.take("5", ""));
    w.frames(LongTime);
    check(w.service.takes.empty() && w.game.sent == std::vector<Cmd>{Cmd::MakeId});
    check(w.gifts.view().stage == Stage::AskingRoom && !w.gifts.wantsMenu());
    w.game.fileHas = w.game.fileKeepsUp = true;
    w.frames();
    check(w.service.takes.size() == 1);
    w.service.take(candies("5"));
    w.frames();
    check(w.said() == Said::Received && w.game.given == 1);

    // Saved between the room and the service's yes: that waits too
    World b;
    b.visit({candies("5")});
    b.game.mute = true;
    b.gifts.take("5", "");
    b.frames();
    b.game.fileHas = b.game.mute = false;
    b.frames();
    check(b.game.sent == std::vector<Cmd>{Cmd::AskRoom} && b.service.takes.empty());
    b.game.fileHas = true;
    b.frames();
    check(b.service.takes.size() == 1);

    // The file can't be written
    World f;
    f.game.hasId = f.game.fileKeepsUp = false;
    f.visit({candies("5")});
    f.gifts.take("5", "");
    f.frames();
    f.game.trouble = true;
    f.frames();
    check(f.said() == Said::NoFile && f.idle() && f.service.takes.empty() && f.game.given == 0);
    check(f.offers() == 1 && f.gifts.view().offers[0].can == Can::Take);
    f.game.trouble = false;
    f.game.fileHas = f.game.fileKeepsUp = true;
    check(f.gifts.take("5", ""));
    f.frames();
    f.service.take(candies("5"));
    f.frames();
    check(f.said() == Said::Received && f.game.given == 1);
}

// --- The thank-you -----------------------------------------------------------------------------------------------

void theThankYou()
{
    World w;
    w.service.on = false;   // (it needs no service)
    check(w.gifts.thank(true));
    check(w.gifts.view().stage == Stage::Saving && w.gifts.view().id.isEmpty());
    w.frames();
    check(w.said() == Said::Received && w.game.given == 1 && w.service.lists.empty() && w.service.confirms.empty());
    check(at(w.game.lastOrder.data(), Mb::GiftOrder::OffItems + 4) == (1 | 3 << 16));   // 3 Master Balls
    check(w.gifts.thank(false));
    w.frames();
    check(w.said() == Said::Had && w.game.given == 1);

    // In a save that has no id yet
    World v;
    v.service.on = false;
    v.game.hasId = false;
    v.gifts.thank(false);
    v.frames();
    check(v.game.sent == (std::vector<Cmd>{Cmd::MakeId, Cmd::GiveAndSave}) && v.said() == Said::Received);
    check(at(v.game.lastOrder.data(), Mb::GiftOrder::OffItems + 4) == 0);

    World u;
    u.game.hasId = false;
    u.game.neverSaved = true;
    u.gifts.thank(false);
    u.frames();
    check(u.said() == Said::CantSaveHere && u.gifts.view().list == List::None && u.service.lists.empty());

    // While the list is on its way: after it
    World b;
    b.gifts.visit();
    b.frames();
    b.gifts.thank(false);
    b.frames();
    check(b.game.given == 0);
    b.service.list({candies("5")});
    b.frames();
    check(b.game.given == 1 && b.said() == Said::Received && b.offers() == 1);
}

void theControlPort()
{
    World w;
    check(w.gifts.act({{"action", "visit"}}).isEmpty());
    w.frames();
    w.service.list({candies("5")});
    w.frames();
    const QJsonObject s = w.gifts.state();
    check(s["list"] == "here" && s["stage"] == "idle" && s["said"] == "" && s["offers"].toArray().size() == 1);
    check(!w.gifts.act({{"action", "take"}, {"id", "6"}}).isEmpty() && !w.gifts.act({}).isEmpty());
    check(w.gifts.act({{"action", "take"}, {"id", "5"}}).isEmpty() && !w.gifts.act({{"action", "thank"}}).isEmpty());
}
}

int main()
{
    allTheWay();
    aMonths();
    notThisBuilds();
    listFull();
    noRoom();
    theServiceSaysNo();
    signedOut();
    confirming();
    itsSave();
    theMenuGoes();
    theMenuCalled();
    wantsTheMenu();
    noGame();
    forgotten();
    anotherSave();
    itsId();
    itsIdInTheFile();
    theThankYou();
    theControlPort();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
