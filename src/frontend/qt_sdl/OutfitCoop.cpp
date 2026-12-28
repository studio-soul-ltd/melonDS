/*
    Duotone: what the Pokemon of two co-op players wear (OutfitCoop.h).
*/
#include "OutfitCoop.h"

#include <algorithm>
#include <set>
#include <vector>

#include "DsRam.h"
#include "IronCoop.h"
#include "NDS.h"
#include "Wardrobe.h"
#ifdef IRON_COOP
#include "coop.h"
#endif

using namespace melonDS;
namespace Save = IronMailbox::Save;

#ifdef IRON_COOP
static_assert(COOP_OUTFIT_BYTES == Save::OutfitEntry::Size && COOP_OUTFITS == Save::WardrobeRecord::OutfitsCount,
              "coop.h and the save must agree on a wardrobe's entries");

namespace
{
const int FramesBetween = 30;

std::set<u32> PartyPids(NDS* nds, u32 party)
{
    // (a record's PID, its first word, is never encrypted: it can be read at any moment)
    std::set<u32> pids;
    const u32 count = std::min<u32>(Rd32(nds, party + GameRam::PartyCount), 6);
    for (u32 i = 0; i < count; i++) pids.insert(Rd32(nds, party + GameRam::PartyRecords + GameRam::RecordBytes * i));
    return pids;
}
}  // namespace
#endif

void OutfitCoop::step(NDS* nds, bool hasOutfits, u32 playerState, CoopSession& coop)
{
#ifdef IRON_COOP
    if (wait-- > 0) return;
    const u32 party = GameRam::Party(nds, playerState);
    if (hasOutfits && (!party || Wardrobe::Busy(nds))) return;   // (no save loaded, or being written: what we said stays)
    wait = FramesBetween;

    std::vector<u8> ours;
    if (hasOutfits)
        if (const auto wardrobe = Wardrobe::Read(nds)) ours = Wardrobe::EntriesOf(*wardrobe, PartyPids(nds, party));

    // (the friend's as a wardrobe of its own, the rest of it free: what the engine's duo_outfit_find reads)
    auto now = std::make_shared<Wardrobe::Bytes>();
    now->fill(0);
    const int count = coop.outfitsFrame(ours.data(), hasOutfits ? int(ours.size() / COOP_OUTFIT_BYTES) : -1,
                                        now->data() + Save::WardrobeRecord::OffOutfits);
    if (count <= 0) theirs = nullptr;
    else if (!theirs || *theirs != *now) theirs = std::move(now);
#endif
}
