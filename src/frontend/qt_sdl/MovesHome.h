/*
    Duotone: where the Moves page's Pokemon lives (GPL-3.0, same as melonDS). Duotone's
    docs/MOVES_SCREEN.md "Pocket Dimension's badge".

    The one place that knows where a record is read from and written to, so the page (MovesPage)
    has no "which kind" branches of its own:
      - PartyHome: a party record in main RAM (`record`, 0 = the `slot` of the party in play when
        first read). The game may have it half open (HalfOpen: read again the next frame).
        Written into every copy in main RAM (GameData::RewriteRecord, as the summary card's
        swaps); the same Pokemon only (its PID).
      - StoredHome: a Pokemon in the Pocket Dimension's store (`member`, its member id). Read and
        written through the window's PocketKeeper (memberRecord / setMemberRecord: the store's
        own "set", which refuses another PID); its level-ups from work marked seen once the page
        opened (memberSeen: the island's "!" goes).
    A new home (a Daycare, a co-op partner's Pokemon) is one more struct with the same four calls.

    Threads: read / write / opened on the emulator thread (MovesPage::step), the words from any
    thread holding the shell's lock.
*/
#ifndef MOVESHOME_H
#define MOVESHOME_H

#include <QJsonValue>
#include <QString>
#include <utility>
#include <variant>
#include <vector>

#include "MovesRom.h"
#include "types.h"

namespace melonDS { class NDS; }
class PocketKeeper;

// What a home reads and writes with (MovesPage's, each step)
struct MovesWhere
{
    melonDS::NDS* nds = nullptr;
    const MovesRom* rom = nullptr;
    PocketKeeper* keeper = nullptr;   // the window's store (null: none)
    melonDS::u32 party = 0;           // the party the game plays with (GameRam::Party; 0: unknown)
};

// How a read went. HalfOpen: the game is reading a value of the record where it lies, decrypted for that
// moment (on a map the follower's code does it on every frame); a frame or two later it reads.
enum class MovesRead { Ok, HalfOpen, Gone };

struct PartyHome
{
    melonDS::u32 record = 0;   // (0: the `slot` of the party in play, pinned on the first read)
    int slot = 0;              // its place in the party
    MovesRead read(const MovesWhere& w, MovesMon& m);
    int write(const MovesWhere& w, const MovesMon& who, int moveSlot, int move, int pp) const;
    void opened(const MovesWhere&) const {}
    QString crumb() const { return QStringLiteral("Party"); }
    QString where() const { return QString("Slot %1 of your party").arg(slot + 1); }
    QJsonValue stored() const { return QJsonValue(); }
};

struct StoredHome
{
    melonDS::u32 member = 0;
    // the record as last read, and the store's revision then: read again only when the store
    // may have changed (the page follows its Pokemon every frame; the view is the whole store)
    std::vector<melonDS::u8> record;
    double revision = -1;
    MovesRead read(const MovesWhere& w, MovesMon& m);
    int write(const MovesWhere& w, const MovesMon& who, int moveSlot, int move, int pp) const;
    void opened(const MovesWhere& w) const;
    QString crumb() const { return QStringLiteral("Pocket Dimension"); }
    QString where() const { return QStringLiteral("In the Pocket Dimension"); }
    QJsonValue stored() const { return QJsonValue(double(member)); }
};

// The page's home: a std::variant holds exactly one of the homes; std::visit calls the one it
// holds, so each call below is one line and no kind is branched on outside its own struct.
class MovesHome
{
public:
    MovesHome() = default;
    MovesHome(PartyHome h) : home(h) {}   // (two numbers: a copy is as cheap as a move)
    MovesHome(StoredHome h) : home(std::move(h)) {}   // (it holds the record's bytes)

    // the Pokemon as its home holds it now
    MovesRead read(const MovesWhere& w, MovesMon& m) { return std::visit([&](auto& h) { return h.read(w, m); }, home); }
    // `move` with `pp` into move slot `moveSlot` of `who`'s record: the old move (0 none), -1 not written
    int write(const MovesWhere& w, const MovesMon& who, int moveSlot, int move, int pp) const
    {
        return std::visit([&](const auto& h) { return h.write(w, who, moveSlot, move, pp); }, home);
    }
    // the page opened on it (a stored Pokemon: its level-ups from work seen)
    void opened(const MovesWhere& w) const { std::visit([&](const auto& h) { h.opened(w); }, home); }
    QString crumb() const { return std::visit([](const auto& h) { return h.crumb(); }, home); }   // the title's first part
    QString where() const { return std::visit([](const auto& h) { return h.where(); }, home); }   // the line under the name
    // state.moves_screen.stored: a stored Pokemon's member id (null: the party's)
    QJsonValue stored() const { return std::visit([](const auto& h) { return h.stored(); }, home); }

private:
    std::variant<PartyHome, StoredHome> home;
};

#endif
