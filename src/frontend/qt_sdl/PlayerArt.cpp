#include "PlayerArt.h"

#include "PokeSprite.h"

PlayerArt PlayerArt::Read(const PokeSprite& rom)
{
    PlayerArt art;
    constexpr int Models[2] = {231, 240};            // overworld models: Nate and Rosa walking
    constexpr int Step = 16, Passing = 15, OtherStep = 17;   // ... their pictures of running towards you
    for (int who = 0; who < 2; who++)
    {
        art.whole[who] = PokeSprite::Trim(rom.introArt(who));
        const std::vector<QImage> all = rom.mapSprite(Models[who]);
        if (int(all.size()) > OtherStep) art.runs[who] = {all[Step], all[Passing], all[OtherStep], all[Passing]};
    }
    return art;
}
