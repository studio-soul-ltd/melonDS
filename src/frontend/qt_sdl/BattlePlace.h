/*
    Duotone: a real place round a battle, in 3D (GPL-3.0, same as melonDS): a piece of a town from the cart's ROM, read and
    drawn by the engine library (duo_battle_place_*), in the battle's own camera, under the Pokemon. The game's own flat
    surroundings aren't shown meanwhile (GPU3D.h PlacePainter). Duotone's docs/BATTLE_PLACES.md.

    Developers' switch for now, off by default (control "world": {"battle_place": "overlook"}).
    Emulator thread only, which is the renderer's too.
*/
#ifndef BATTLEPLACE_H
#define BATTLEPLACE_H

#include <QString>
#include <array>
#include <memory>
#include <string>

#include "GlFunctions.h"

namespace melonDS { class NDS; }
class BattlePass;
class CartLease;

class BattlePlace
{
public:
    // As the engine numbers them (duo_engine.h DuoBattlePlaceMoment).
    struct Moment
    {
        enum { Fair, Rain, Snow, Sand, Mist };
        int season = 0, hour = 12, weather = Fair;
        std::array<int, 3> trainers {-1, -1, -1};           // the pictures of those who fight, who don't watch
        bool operator!=(const Moment& o) const { return season != o.season || hour != o.hour || weather != o.weather || trainers != o.trainers; }
    };
    // Whether a battle is loaded, and the renderer's OpenGL functions.
    void tell(bool battle, const GlFunctions& functions) { inBattle = battle; gl = functions; }
    void ask(const QString& place) { name = place; }        // "" the game's own surroundings
    bool wanted() const { return inBattle && !name.isEmpty(); }
    // One emulated frame; `moment` is when the battle is fought. True: the pass is the place's.
    bool frame(melonDS::NDS* nds, BattlePass& pass, const std::string& shaderDir, CartLease* cart, const Moment& moment);
    // "" the game's own, "loading", "ready", or what went wrong.
    QString state() const;
    const Moment& moment() const { return then; }           // the shown place's

private:
    class Painter;
    std::shared_ptr<Painter> painter;       // the pass holds it too, until it has freed its share of the card
    QString name, shown;                    // the place asked for, and the painter's
    Moment then;                            // ... and its moment
    GlFunctions gl;
    bool inBattle = false;
};

#endif
