/*
    Duotone: the two VS questions of a room, ours and the partner's, how long each lives, and the battle agreed on (Duotone docs/COOP.md "A VS
    question's life"; IronCoop.cpp enginePump asks once a frame; unit tests: tests/CoopVsTests.cpp). GPL-3.0, like melonDS.
*/
#ifndef COOP_VS_H
#define COOP_VS_H

#include <chrono>
#include <optional>
#include <string>
#include <utility>

#include "types.h"

// A question ends with its answer, after a minute, or when nobody else is in the room any more: a partner who left, or
// whose place wasn't kept. One who is only reconnecting is still somebody, and while our own connection comes back
// nobody has left. Theirs doesn't show from the first frame nobody is there; both are forgotten after a second of it
// (as our connection comes back the partner is missing for a moment).
class CoopVs
{
public:
    static constexpr int Lasts = 60 * 60, Alone = 60;   // frames

    struct Ours { melonDS::u32 number; bool level50; };
    struct Theirs { melonDS::u32 number = 0; bool level50 = true; std::string name; bool quiet = false; };

    // For so long after a DECLINE, that partner's next questions are quiet: they show, but don't hold the player still
    // (AppShell::frame). Real time: how often somebody asks has nothing to do with the game's speed
    static constexpr long long QuietMs = 60 * 1000;

    void ask(melonDS::u32 number, bool level50) { ours = Ours{number, level50}; ourAge = 0; }
    bool asked() const { return ours.has_value(); }
    // An answer came: our question, if it is to that one (it is over then)
    std::optional<Ours> answered(melonDS::u32 number)
    {
        if (!ours || ours->number != number) return std::nullopt;
        return std::exchange(ours, std::nullopt);
    }

    void asks(Theirs question, long long now = Now())
    {
        theirs = std::move(question);
        theirs->quiet = theirs->name == declined && now - declinedAt < QuietMs;
        theirAge = 0;
    }
    // The partner's, waiting for our answer; null: none
    const Theirs* waiting() const { return theirs && !alone ? &*theirs : nullptr; }
    // We answer it: it is over
    std::optional<Theirs> answer(bool accept, long long now = Now())
    {
        if (!waiting()) return std::nullopt;
        if (!accept) { declined = theirs->name; declinedAt = now; }
        return std::exchange(theirs, std::nullopt);
    }

    // Both said yes and our game hosts it: it starts as soon as our console can take it (IronCoop.cpp startVs)
    void agree(Ours battle) { agreed = battle; }
    bool isAgreed() const { return agreed.has_value(); }
    // It starts now: which. hears: the partner can hear us. Null: they can't any more, so it is called off, and they are
    // told once they can (owesWord)
    std::optional<Ours> start(bool hears)
    {
        const auto battle = std::exchange(agreed, std::nullopt);
        owed |= battle && !hears;
        return hears ? battle : std::nullopt;
    }
    // Once, when the partner can hear us again: the battle they said yes to was called off
    bool owesWord(bool hears) { return hears && std::exchange(owed, false); }

    void endQuiet() { declined.reset(); }   // tests: as if that minute were over

    // Every frame. somebody: another player is in the room, or their place is kept, or our own connection comes back
    void frame(bool somebody)
    {
        alone = somebody ? 0 : alone + 1;
        if (ours && (++ourAge > Lasts || alone > Alone)) ours.reset();
        if (theirs && (++theirAge > Lasts || alone > Alone)) theirs.reset();
        if (alone > Alone) owed = false;   // (whoever comes next wasn't asked)
    }

private:
    static long long Now() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    std::optional<Ours> ours;
    std::optional<Theirs> theirs;
    std::optional<Ours> agreed;
    bool owed = false;
    int ourAge = 0, theirAge = 0, alone = 0;
    std::optional<std::string> declined;   // whose question was declined last, and when
    long long declinedAt = 0;
};

#endif
