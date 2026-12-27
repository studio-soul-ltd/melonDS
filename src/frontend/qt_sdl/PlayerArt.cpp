#include "PlayerArt.h"

#include "PokeSprite.h"

std::vector<QImage> PlayerArt::Runs(const PokeSprite& rom, int who)
{
    constexpr int Models[2] = {231, 240};            // overworld models: Nate and Rosa walking
    constexpr int Step = 16, Passing = 15, OtherStep = 17;   // ... their pictures of running towards you
    const std::vector<QImage> all = rom.mapSprite(Models[who]);
    if (int(all.size()) <= OtherStep) return {};
    return {all[Step], all[Passing], all[OtherStep], all[Passing]};
}

QImage PlayerArt::Stands(const PokeSprite& rom, Who who)
{
    constexpr int Models[] = {231, 240, 291}, Towards = 3;
    const std::vector<QImage> all = rom.mapSprite(Models[who]);
    return int(all.size()) > Towards ? PokeSprite::Trim(all[Towards]) : QImage();
}

PlayerArt PlayerArt::Read(const PokeSprite& rom)
{
    PlayerArt art;
    for (int who = 0; who < 2; who++)
    {
        art.whole[who] = PokeSprite::Trim(rom.introArt(who));
        art.runs[who] = Runs(rom, who);
    }
    return art;
}
