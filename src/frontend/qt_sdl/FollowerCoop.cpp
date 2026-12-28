/*
    Duotone: the follower Pokemon of two co-op players (FollowerCoop.h).
*/
#include "FollowerCoop.h"

#include <cstddef>
#include <cstring>

#include "IronCoop.h"
#include "NDS.h"
#ifdef IRON_COOP
#include "coop.h"
#endif

using melonDS::u32;
namespace Folw = IronMailbox::Folw;

#ifdef IRON_COOP
// (the client's struct is the game's own, byte for byte: src/mailboxes/IRONFOLW.json FollowerNow)
static_assert(sizeof(CoopFollower) == Folw::FollowerNow::Size, "coop.h and the game must agree on a follower");
static_assert(offsetof(CoopFollower, height) == Folw::FollowerNow::OffHeight && offsetof(CoopFollower, acts) == Folw::FollowerNow::OffActs &&
              offsetof(CoopFollower, name) == Folw::FollowerNow::OffName, "coop.h and the game must agree on a follower");
#endif

void FollowerCoop::step(melonDS::NDS* nds, const MovingMailbox& game, CoopSession& coop)
{
#ifdef IRON_COOP
    known = known || game.box;
    // (the game may stand in the middle of writing it: then the next frame's)
    if (game.running() && !Rd8(nds, game.box + Folw::OffMineChanges))
        for (u32 i = 0; i < mine.size(); i++) mine[i] = Rd8(nds, game.box + Folw::OffMine + i);
    CoopFollower ours, theirs;
    std::memcpy(&ours, mine.data(), sizeof(ours));
    coop.followerFrame(known ? &ours : nullptr, theirs);
    coop.setFollowerAnswers(game.running() && Rd8(nds, game.box + Folw::OffAnswers) != Folw::WhoNobody);
    if (!game.running()) return;

    Now now;
    std::memcpy(now.data(), &theirs, sizeof(theirs));
    if (now == given && Rd32(nds, game.box + Folw::OffTheirsSeq) == givenAs) return;
    for (u32 i = 0; i < now.size(); i++) Wr8(nds, game.box + Folw::OffTheirs + i, now[i]);
    given = now;
    givenAs = Rd32(nds, game.box + Folw::OffTheirsSeq) + 1;
    Wr32(nds, game.box + Folw::OffTheirsSeq, givenAs);   // last: the game takes it by this
#endif
}
