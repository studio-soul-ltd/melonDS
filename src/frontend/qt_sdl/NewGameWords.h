/*
    Duotone: the new-game setup page's words and choices (GPL-3.0, same as melonDS).
    Moved out of NewGameSetup.cpp: its input, its state and its painting (NewGameSetupPaint.cpp) all
    go by these lists.
*/
#ifndef NEWGAMEWORDS_H
#define NEWGAMEWORDS_H

#include <QColor>

#include "NewGameSetup.h"

namespace NewGameWords
{
// What a thing on the page is called where it is tapped, in both looks: "newgame.black2"
inline QString Named(const char* key) { return QString("newgame.") + key; }

struct Feature { const char* key; const char* name; const char* shortName; const char* on; const char* off; };
// The words for each feature: its name in the list, and the explanation box's sentence for it
// on / off (the user: "a short line per feature saying what turning it off does")
const Feature Features[NewGameSetup::Features] = {
    {"affixes", "Affixes and rarity", "Affixes",
     "Wild Pokémon can be Trained, Gifted, Champion or Legendary, each with its own affixes.",
     "Every Pokémon is plain: no rarity, no affixes."},
    {"level_cap", "Level cap", "Level cap",
     "Your Pokémon stop at the next Gym Leader's highest level.",
     "No level cap: EXP and Rare Candies work at any level."},
    {"numbers", "Battle panel numbers", "Numbers",
     "The battle panel shows damage ranges, effectiveness and the field.",
     "The battle panel keeps its buttons and HP boxes, no numbers."},
    {"pick_four", "Pick four", "Pick four",
     "Leaders pick four of their six after seeing your team.",
     "Leaders battle with their whole team, no team preview."},
};
struct PresetWords { const char* key; const char* name; const char* line; };
// How the story starts (2026-12-02, src/events/new_game_start.py) and the Veteran's picks
const PresetWords ModeText[3] = {
    {"story", "The story", "Everything from the start: your mum's call from Professor Juniper, Aspertia and Bianca."},
    {"house", "Skip the intro", "No opening and no phone call: you start at home, free to go and find Bianca."},
    {"veteran", "Veteran", "Pick your first Pokémon and Bianca's partner here. You start on Route 19 after Bianca's "
                "Poké Ball lesson, with the Pokédex, Running Shoes, Poké Balls and the Town Map."},
};
struct Pick { const char* key; const char* name; QColor colour; };
const Pick Starters[3] = {{"snivy", "Snivy", QColor(120, 200, 80)}, {"tepig", "Tepig", QColor(240, 128, 48)},
                          {"oshawott", "Oshawott", QColor(104, 144, 240)}};
const Pick Partners[3] = {{"scraggy", "Scraggy", QColor(192, 48, 40)}, {"mienfoo", "Mienfoo", QColor(220, 170, 70)},
                          {"cleffa", "Cleffa", QColor(238, 153, 172)}};

const PresetWords PresetText[3] = {
    {"duotone", "Duotone", "All four on. The way the game is meant to be played."},
    {"black2", "Closer to Black 2", "All four off. Duotone's world, the original game's rules."},
    {"custom", "Custom", "Pick each one yourself."},
};

// The new look's words where they are its own: a preset's line, the starts' short names, the box that tells of
// one (its lines as they fit; the Veteran has the picks there), and a feature's line where today's is too long
const char* const LookPresetLines[3] = {"All rules on, as it’s meant to be played.", "All rules off, in Duotone’s world.", "Pick each one yourself."};
const char* const LookModeNames[3] = {"The story", "Skip intro", "Veteran"};
const char* const LookModeLines[3] = {
    "Everything from the start: your mum’s\ncall from Professor Juniper, Aspertia\nand Bianca.",
    "No opening and no phone call: you start at\nhome, free to go and find Bianca.",
    "On Route 19, with the Pokédex and the Town Map."};
const char* const LookAffixesOn = "Wild Pokémon can be Trained, Gifted, Champion or Legendary, with affixes.";
// ... the Pokemon to pick: their dex numbers, for the icons (as Starters, Partners)
const int StarterSpecies[3] = {495, 498, 501}, PartnerSpecies[3] = {559, 619, 173};

// The Pocket Dimension's row, and the explanation box's sentence for it when on
const char* const PocketName = "Pocket Dimension";
const char* const PocketNote = "Unfinished. You can't change it later.";
const char* const PocketNoteUpright = "Unfinished. Locked at Start.";
const char* const PocketLine = "Caught Pokémon live on an island, not in PC boxes.";
}

#endif
