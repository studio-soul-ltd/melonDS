/*
    Duotone: a real place round a battle, in 3D (GPL-3.0, same as melonDS): a piece of a town from the cart's ROM, read and
    drawn by the engine library (duo_battle_place_*), in the battle's own camera, under the Pokemon. The game's own flat
    surroundings aren't shown meanwhile (GPU3D.h PlacePainter). Duotone's docs/BATTLE_PLACES.md.

    A battle on such a place's tiles is fought in it when the player's switch is on (Options, "3D battle backgrounds":
    Duotone.BattlePlaces). Tests ask for one anywhere (control "world": {"battle_place": "overlook"}).
    Emulator thread only, which is the renderer's too.
*/
#ifndef BATTLEPLACE_H
#define BATTLEPLACE_H

#include <QString>
#include <array>
#include <memory>
#include <optional>
#include <string>

#include "GlFunctions.h"

#include "types.h"

namespace melonDS { class NDS; class PlacePainter; }
class BattlePass;
class CartLease;

class BattlePlace
{
public:
    // The switch isn't in a player's build yet (planned for 0.4).
#ifdef IRON_RELEASE
    static constexpr bool Offered = false;
#else
    static constexpr bool Offered = true;
#endif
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
    void switchOn(bool on) { switchedOn = Offered && on; }  // the player's switch
    void ask(const QString& place) { asked = place; }       // tests: this one wherever the battle is; "" as for a player
    // Every frame, before wanted(): finds the place this battle is fought on (playerState: RouteDex::playerState).
    void lookRound(melonDS::NDS* nds, melonDS::u32 playerState);
    void forgetGame() { here.reset(); }                     // another game is in memory (a save state): looked for again
    bool wanted() const { return inBattle && !name().isEmpty(); }
    // One emulated frame; `moment` is when the battle is fought, empty until that is known. True: the pass is the place's.
    bool frame(melonDS::NDS* nds, BattlePass& pass, const std::string& shaderDir, CartLease* cart, const std::optional<Moment>& moment);
    // The battle's place as it is now (none: nullptr), for a scene that takes the pass meanwhile (WorldLook::PainterWaits).
    std::shared_ptr<melonDS::PlacePainter> held() const;
    // "" the game's own, "loading", "ready", or what went wrong.
    QString state() const;
    const Moment& moment() const { return then; }           // the shown place's

private:
    class Painter;
    std::shared_ptr<Painter> painter;       // the pass holds it too, until it has freed its share of the card
    QString name() const { return !asked.isEmpty() ? asked : switchedOn ? here.value_or(QString()) : QString(); }

    QString asked, shown;                   // the tests' place, and the painter's
    std::optional<QString> here;            // the one this battle is fought on ("" none); empty: not looked yet
    Moment then;                            // ... and its moment
    GlFunctions gl;
    bool inBattle = false, switchedOn = false;
};

#endif
