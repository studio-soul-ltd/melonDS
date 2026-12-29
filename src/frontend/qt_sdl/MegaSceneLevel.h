/*
    Duotone: how much of Mega Evolution's scene the player wants (GPL-3.0, same as melonDS): Options, Battle, "Mega
    Evolution scene" (Duotone.MegaSceneLevel). Duotone's docs/MEGA_SCENE.md.
*/
#ifndef MEGASCENELEVEL_H
#define MEGASCENELEVEL_H

namespace MegaSceneLevel
{
// Off: the game's own change of form. Lighter: the scene with dark rims, coloured light and the camera's moves. Full: and
// a lens that blurs what is far, shafts of light, dust and rocks that go by.
enum Level : unsigned char { Off, Lighter, Full, Levels };

// What a device has until its player chooses.
constexpr Level DeviceDefault = Full;
// Reading a setting saves its default (Config.cpp Table::GetInt), so the config's is this: who never chose follows
// DeviceDefault when it changes.
constexpr int NotChosen = -1;
constexpr Level OfSetting(int saved) { return saved < Off || saved > Full ? DeviceDefault : Level(saved); }
}

#endif
