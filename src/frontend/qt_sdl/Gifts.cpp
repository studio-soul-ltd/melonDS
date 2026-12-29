/*
    Duotone: gifts from the account service, into the save (Gifts.h).
*/
#include "Gifts.h"

#include <algorithm>
#include <cstring>

#include <QJsonArray>
#include <QRandomGenerator>

#include "IRONGIFT_reader.h"

using melonDS::u8;
using melonDS::u32;
namespace Mb = IronMailbox::Gift;

static_assert(DUO_GIFTS_LEDGER == Mb::GiftLedger::Size && DUO_GIFTS_ORDER == Mb::GiftOrder::Size &&
              DUO_GIFTS_ITEMS == Mb::GiftOrder::ItemsCount && GiftGame::IdBytes == Mb::NewIdCount,
              "the engine and the app use the game's own layouts");

namespace
{
// Frames without an event of the game's after which what it should have begun isn't coming: two seconds, for more than one try at
// its X menu (XMenuCall.h)
constexpr int StillMax = 120;

template <size_t N>
void put(char (&to)[N], const QString& from)
{
    // (cut when too long, always with its 0: then it isn't one the engine knows)
    const QByteArray bytes = from.toUtf8().left(int(N) - 1);
    std::memset(to, 0, N);
    std::memcpy(to, bytes.constData(), size_t(bytes.size()));
}

DuoGift forEngine(const Gifts::Gift& g, bool taken)
{
    DuoGift out{};
    put(out.id, g.id);
    put(out.period, g.period);
    put(out.pokemon, g.pokemon);
    out.item_count = u32(g.items.size());
    for (size_t i = 0; i < std::min<size_t>(g.items.size(), DUO_GIFTS_ITEMS); i++)
    {
        out.items[i][0] = u32(g.items[i].id);
        out.items[i][1] = u32(g.items[i].count);
    }
    out.state = taken ? DUO_GIFT_TAKEN : g.unfinished ? DUO_GIFT_UNFINISHED : DUO_GIFT_NEW;
    return out;
}

int nextFor(const Gifts::Gift& g, bool taken, const GiftGame::Book& book, bool inFile)
{
    const DuoGift gift = forEngine(g, taken);
    return duo_gifts_next(&gift, book.memory.data(), book.saved.data(), inFile);
}

QString idOf(const GiftGame::Book& book)
{
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(book.memory.data()) + Mb::GiftLedger::OffSave, GiftGame::IdBytes).toHex());
}

std::array<u8, GiftGame::IdBytes> newId()
{
    std::array<u32, GiftGame::IdBytes / 4> words{};
    // (all 0 means "no id" to the game)
    while (std::all_of(words.begin(), words.end(), [](u32 w) { return w == 0; }))
        QRandomGenerator::system()->fillRange(words.data(), int(words.size()));
    std::array<u8, GiftGame::IdBytes> id;
    std::memcpy(id.data(), words.data(), id.size());
    return id;
}
}

// --- What the page asks for ----------------------------------------------------------------------------

void Gifts::visit()
{
    wantList = true;
    madeId = false;   // (the game may have been saved since)
    listStill = 0;
    list = List::Asking;
    if (!job) said = Said::Nothing;
}

// Also one the game has and hasn't saved ("Save error."): taking it again only saves
bool Gifts::canTake(const Known& k) const
{
    return k.next == DUO_GIFT_TAKE || (k.next == DUO_GIFT_GIVE && !job);
}

bool Gifts::take(const QString& id, const QString& period)
{
    const Known* k = find(id, period);
    if (job || list != List::Here || !k || !canTake(*k) || k->noRoom) return false;
    job = Job{};
    job->gift = k->gift;
    aboutId = id;
    aboutPeriod = period;
    said = Said::Nothing;
    stage = k->next == DUO_GIFT_TAKE ? Stage::AskingRoom : Stage::Saving;
    return true;
}

bool Gifts::thank(bool balls)
{
    if (job) return false;
    madeId = false;
    job = Job{};
    job->thanks = true;
    job->balls = balls;
    aboutId.clear();
    aboutPeriod.clear();
    said = Said::Nothing;
    stage = Stage::Saving;
    return true;
}

Gifts::View Gifts::view() const
{
    View v{list, rolesKnown, {}, stage, aboutId, aboutPeriod, said};
    for (const Known& k : known)
    {
        if (canTake(k)) v.offers.push_back({k.gift, k.noRoom ? Can::NoRoom : Can::Take});
        else if (k.next == DUO_GIFT_NEEDS_UPDATE) v.offers.push_back({k.gift, Can::NeedsUpdate});
        else if (k.next == DUO_GIFT_LIST_FULL) v.offers.push_back({k.gift, Can::ListFull});
    }
    return v;
}

// --- Letting go ------------------------------------------------------------------------------------------

void Gifts::hearNoMore()
{
    waiting = Waiting::No;
    turn++;
}

void Gifts::dropList()
{
    known.clear();
    list = List::None;
    wantList = false;
    rolesKnown = true;
}

void Gifts::forgetGame()
{
    dropList();
    job.reset();
    stage = Stage::Idle;
    said = Said::Nothing;
    aboutId.clear();
    aboutPeriod.clear();
    save.clear();
    hearNoMore();
}

void Gifts::end(Said how)
{
    hearNoMore();   // (it may end with the game's answer still to come)
    job.reset();
    stage = Stage::Idle;
    said = how;
}

Gifts::Known* Gifts::find(const QString& id, const QString& period)
{
    const auto it = std::find_if(known.begin(), known.end(), [&](const Known& k) { return k.gift.id == id && k.gift.period == period; });
    return it == known.end() ? nullptr : &*it;
}

void Gifts::lose(const QString& id, const QString& period)
{
    known.erase(std::remove_if(known.begin(), known.end(), [&](const Known& k) { return k.gift.id == id && k.gift.period == period; }), known.end());
}

// --- What is heard ---------------------------------------------------------------------------------------

template <class Yes>
AccountService::Done<Yes> Gifts::later(std::function<void(const AccountService::Answer<Yes>&)> then)
{
    waiting = Waiting::Service;
    return [box = inbox, mine = ++turn, then = std::move(then)](const AccountService::Answer<Yes>& a) {
        std::lock_guard<std::mutex> lock(box->mutex);
        box->news.emplace_back(mine, [then, a] { then(a); });
    };
}

void Gifts::readInbox()
{
    std::vector<std::pair<int, std::function<void()>>> news;
    {
        std::lock_guard<std::mutex> lock(inbox->mutex);
        news.swap(inbox->news);
    }
    for (const auto& [mine, act] : news)
    {
        if (mine != turn) continue;   // (dropped meanwhile)
        waiting = Waiting::No;
        act();
    }
}

bool Gifts::send(GiftGame& game, GiftGame::Cmd cmd, const u8* bytes, GiftGame::Heard then)
{
    const int mine = turn + 1;
    if (!game.send(cmd, bytes, [this, mine, then = std::move(then)](bool done, u32 answer) {
            if (mine != turn) return;
            waiting = Waiting::No;
            then(done, answer);
        }))
    {
        unsent = true;
        return false;
    }
    turn = mine;
    waiting = Waiting::Game;
    return true;
}

// --- Each frame ------------------------------------------------------------------------------------------

void Gifts::step(GiftGame* game)
{
    unsent = false;
    readInbox();
    const bool connected = service.connected && service.connected();
    if (!connected)
    {
        // (a job the service has said yes to goes on: the gift is this save's, and the save says so once it is in it)
        if (waiting == Waiting::Service) hearNoMore();
        dropList();
        if (job && !job->thanks && !job->taken) end(Said::SignedOut);
    }
    if (!game)
    {
        if (job) end(Said::CantSaveHere);
        if (list == List::Asking) { hearNoMore(); wantList = false; list = List::CantUse; }
        return;
    }
    if (!wantList && !job && known.empty()) return;

    const std::optional<GiftGame::Book> book = game->book();
    const QString id = book ? idOf(*book) : QString();
    if (!save.isEmpty() && id != save)   // (another save)
    {
        const bool visited = wantList;
        forgetGame();
        if (visited) visit();
    }
    if (book)
    {
        save = id;
        const bool inFile = game->inFile();
        for (Known& k : known) k.next = nextFor(k.gift, false, *book, inFile);
    }
    if (waiting != Waiting::No) return;
    // (the thank-you may be the first thing a save hears of gifts: it needs its id as the list does)
    if (job && book) advance(*game, *book);
    else if (wantList || job) askList(*game, book);
    else confirmOne();
}

// So long without anything of the game's running
bool Gifts::stoodStill(const GiftGame& game)
{
    int& still = job ? job->still : listStill;
    still = game.busy() ? 0 : still + 1;
    return still > StillMax;
}

// The list, after an id for a save that has none. (A thank-you in a save without one comes this way too)
void Gifts::askList(GiftGame& game, const std::optional<GiftGame::Book>& book)
{
    const auto cant = [this](List why) {
        if (wantList) list = why;
        wantList = false;
        if (job) end(Said::CantSaveHere);
    };
    if (book)
    {
        wantList = false;
        list = List::Asking;
        service.list(save, later<AccountService::Gifts>([this](const auto& a) { listed(a); }));
        return;
    }
    if (madeId) return cant(List::CantUse);
    const auto made = newId();
    const bool sent = send(game, GiftGame::Cmd::MakeId, made.data(), [this, cant](bool done, u32 answer) {
        madeId = true;
        if (!done && answer != Mb::GiftHad) cant(answer == Mb::GiftNeverSaved ? List::NeverSaved : List::CantUse);
    });
    if (!sent && stoodStill(game)) cant(List::CantUse);
}

void Gifts::listed(const AccountService::Answer<AccountService::Gifts>& a)
{
    known.clear();
    if (a.kind != AccountService::Kind::Ok)
    {
        list = List::NoAnswer;
        return;
    }
    list = List::Here;
    rolesKnown = a.yes.rolesKnown;
    for (const Gift& g : a.yes.gifts) known.push_back({g});   // (what each may do: step(), next)
}

void Gifts::advance(GiftGame& game, const GiftGame::Book& book)
{
    const bool inFile = game.inFile();
    const int next = job->thanks ? duo_gifts_next_thanks(book.memory.data(), book.saved.data(), inFile)
                                 : nextFor(job->gift, job->taken, book, inFile);
    if (next == DUO_GIFT_TAKE)
    {
        // The save's id in the file first: lost with the power, it would take the gift with it (docs/ACCOUNT_SYNC.md, step 0)
        if (game.fileTrouble()) return end(Said::NoFile);
        if (!inFile) return;
        return job->fits ? takeFromService() : askRoom(game);
    }
    if (next == DUO_GIFT_GIVE) return give(game);
    if (next == DUO_GIFT_WAIT)
    {
        if (game.fileTrouble()) end(Said::FileTrouble);
        return;
    }
    if (next == DUO_GIFT_CONFIRM) return end(Said::Received);   // (confirmOne tells the service)
    if (next == DUO_GIFT_LEAVE) return end(job->given ? Said::Received : Said::Had);
    if (next == DUO_GIFT_LIST_FULL) return end(Said::ListFull);
    end(Said::NeedsUpdate);
}

bool Gifts::order(const GiftGame& game, u8* out) const
{
    if (job->thanks) return duo_gifts_thanks(job->balls, out);
    const DuoGift gift = forEngine(job->gift, job->taken);
    return duo_gifts_order(&gift, game.affixes(), out);
}

void Gifts::askRoom(GiftGame& game)
{
    stage = Stage::AskingRoom;
    std::array<u8, DUO_GIFTS_ORDER> bytes{};
    if (!order(game, bytes.data())) return end(Said::NeedsUpdate);
    const bool sent = send(game, GiftGame::Cmd::AskRoom, bytes.data(), [this](bool done, u32 answer) {
        if (!done) return refused(answer);
        job->fits = true;
        job->still = 0;
    });
    if (!sent && stoodStill(game)) end(Said::CantSaveHere);
}

void Gifts::takeFromService()
{
    stage = Stage::Taking;
    service.take(save, job->gift.id, job->gift.period, later<Gift>([this](const auto& a) { took(a); }));
}

void Gifts::took(const AccountService::Answer<Gift>& a)
{
    using Kind = AccountService::Kind;
    if (a.kind == Kind::SignedOut) return end(Said::SignedOut);
    if (a.kind == Kind::Refused)
    {
        lose(aboutId, aboutPeriod);
        return end(Said::Gone);
    }
    if (a.kind != Kind::Ok) return end(Said::NoAnswer);
    // What it holds is what this answer says; it is this save's now, also if we get no further
    job->gift.items = a.yes.items;
    job->gift.pokemon = a.yes.pokemon;
    job->gift.unfinished = true;
    job->taken = true;
    if (Known* k = find(aboutId, aboutPeriod)) k->gift = job->gift;
}

void Gifts::give(GiftGame& game)
{
    stage = Stage::Saving;
    if (job->given)   // (its Save runs, or ended without saving)
    {
        if (stoodStill(game)) end(Said::NotSaved);
        return;
    }
    std::array<u8, DUO_GIFTS_ORDER> bytes{};
    if (!order(game, bytes.data())) return end(Said::NeedsUpdate);
    const bool sent = send(game, GiftGame::Cmd::GiveAndSave, bytes.data(), [this](bool done, u32 answer) {
        if (!done) return refused(answer);
        job->given = true;
        job->still = 0;
    });
    if (!sent && stoodStill(game)) end(Said::CantSaveHere);
}

void Gifts::refused(u32 answer)
{
    const bool full = answer == Mb::GiftBagFull || answer == Mb::GiftNoPlace;
    if (Known* k = full ? find(aboutId, aboutPeriod) : nullptr) k->noRoom = true;
    end(answer == Mb::GiftBagFull    ? Said::BagFull
        : answer == Mb::GiftNoPlace  ? Said::NoPlace
        : answer == Mb::GiftListFull ? Said::ListFull
        : answer == Mb::GiftHad      ? Said::Had
        : answer == Mb::GiftBad      ? Said::NeedsUpdate   // (an order this game doesn't know)
                                     : Said::CantSaveHere);
}

// One gift that is in the file and that the service doesn't know of yet
void Gifts::confirmOne()
{
    const auto it = std::find_if(known.begin(), known.end(), [](const Known& k) { return k.next == DUO_GIFT_CONFIRM && !k.confirmLater; });
    if (it == known.end()) return;
    service.confirm(save, it->gift.id, it->gift.period,
                    later<AccountService::Confirmed>([this, id = it->gift.id, period = it->gift.period](const auto& a) {
                        // (Refused: nothing is left to confirm)
                        if (a.kind == AccountService::Kind::Ok || a.kind == AccountService::Kind::Refused) lose(id, period);
                        else if (Known* k = find(id, period)) k->confirmLater = true;
                    }));
}

// --- The control port ------------------------------------------------------------------------------------

QJsonObject Gifts::state() const
{
    static const char* const Lists[] = {"none", "asking", "here", "never_saved", "no_answer", "cant_use"};
    static const char* const Cans[] = {"take", "needs_update", "list_full", "no_room"};
    static const char* const Stages[] = {"idle", "asking_room", "taking", "saving"};
    static const char* const Saids[] = {"", "received", "had", "bag_full", "no_place", "list_full", "needs_update", "gone",
                                        "no_answer", "signed_out", "cant_save_here", "not_saved", "file_trouble", "no_file"};
    const View v = view();
    QJsonArray offers;
    for (const Offer& o : v.offers) offers.append(QJsonObject{{"id", o.gift.id}, {"period", o.gift.period}, {"can", Cans[int(o.can)]}});
    return {{"list", Lists[int(v.list)]}, {"offers", offers}, {"stage", Stages[int(v.stage)]}, {"said", Saids[int(v.said)]},
            {"id", v.id}, {"unconfirmed", int(std::count_if(known.begin(), known.end(), [](const Known& k) { return k.next == DUO_GIFT_CONFIRM; }))}};
}

QString Gifts::act(const QJsonObject& args)
{
    const QString a = args["action"].toString();
    if (a == "visit") { visit(); return {}; }
    if (a == "take") return take(args["id"].toString(), args["period"].toString()) ? QString() : QString("that gift can't be had now");
    if (a == "thank") return thank(args["balls"].toBool()) ? QString() : QString("another gift is on its way");
    return "no such action";
}
