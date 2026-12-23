/*
    Duotone: which of the game's pictures are water, and whatever kind comes later (GPL-3.0, same as
    melonDS): from Duotone's shaders/surfaces.json, the names a kind's textures have in the ROM, and the ROM
    itself, how each of them looks. The renderer knows a polygon's kind by its picture (the core's SurfaceKinds.h).
    Duotone's docs/WORLD_EFFECTS.md "Surfaces". Pure: a file's text and a set's bytes in.
*/
#ifndef SURFACES_H
#define SURFACES_H

#include <string>
#include <unordered_map>
#include <vector>

#include "SurfaceKinds.h"

class Surfaces
{
public:
    // The file's text. "" = fine; else what is wrong with it (nothing is changed then).
    std::string load(const std::string& json);
    // The pictures one of the ROM's texture sets (an NSBTX file) has under the file's names, added to `to`.
    void read(const melonDS::u8* set, melonDS::u32 len, melonDS::SurfaceKinds& to) const;
    // `#define DUO_SURFACE_WATER 1` ... for the shader.
    std::string defines() const;

private:
    std::vector<std::string> kinds;                     // the kinds' names, the first is 1
    std::unordered_map<std::string, melonDS::u8> named; // a texture's name -> its kind
};

#endif
