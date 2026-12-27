/*
    Duotone: the two VS questions of a room, ours and the partner's, and how long each lives (Duotone docs/COOP.md "A VS
    question's life"; IronCoop.cpp enginePump asks once a frame; unit tests: tests/CoopVsTests.cpp). GPL-3.0, like melonDS.
*/
#ifndef COOP_VS_H
#define COOP_VS_H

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
    struct Theirs { melonDS::u32 number = 0; bool level50 = true; std::string name; };

    void ask(melonDS::u32 number, bool level50) { ours = Ours{number, level50}; ourAge = 0; }
    bool asked() const { return ours.has_value(); }
    // An answer came: our question, if it is to that one (it is over then)
    std::optional<Ours> answered(melonDS::u32 number)
    {
        if (!ours || ours->number != number) return std::nullopt;
        return std::exchange(ours, std::nullopt);
    }

    void asks(Theirs question) { theirs = std::move(question); theirAge = 0; }
    // The partner's, waiting for our answer; null: none
    const Theirs* waiting() const { return theirs && !alone ? &*theirs : nullptr; }
    // We answer it: it is over
    std::optional<Theirs> answer() { return waiting() ? std::exchange(theirs, std::nullopt) : std::nullopt; }

    // Every frame. somebody: another player is in the room, or their place is kept, or our own connection comes back
    void frame(bool somebody)
    {
        alone = somebody ? 0 : alone + 1;
        if (ours && (++ourAge > Lasts || alone > Alone)) ours.reset();
        if (theirs && (++theirAge > Lasts || alone > Alone)) theirs.reset();
    }

private:
    std::optional<Ours> ours;
    std::optional<Theirs> theirs;
    int ourAge = 0, theirAge = 0, alone = 0;
};

#endif
