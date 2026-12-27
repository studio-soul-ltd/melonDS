/*
    Duotone: the dressing room, without its picture (GPL-3.0, same as melonDS; Duotone's
    docs/DRESS_UP.md "For the dressing room's screen"). A screen that shows the room keeps one of
    these: it says what there is to show and takes what the player does. The rules are the engine's
    (duo_dressing_*, engine/reader/src/dressing.rs), the bytes are the save's (Wardrobe.h), and what
    fits a sprite comes from the ROM (OutfitDraw.h).

        DressingRoom room;
        if (room.open(nds, mon, place) == Answer::Done) ...   // Busy: ask again next frame
        room.view(nds)                                         // each time something may have changed
        room.putOn(nds, prop); room.move(nds, slot, back, x, y); room.letGo(); room.undo(nds) ...
        room.close();                                          // also when the game changes: a boot, a reset, a save state

    A change is made at once in the game's memory, and kept when the player saves. Emulator thread.
*/
#ifndef DRESSINGROOM_H
#define DRESSINGROOM_H

#include <QImage>
#include <QJsonObject>
#include <QString>
#include <memory>
#include <vector>

#include "OutfitDraw.h"
#include "Wardrobe.h"
#include "duo_engine.h"
#include "types.h"

namespace melonDS { class NDS; }
class PocketKeeper;

class DressingRoom
{
public:
    // How a change went, and why something can't be done.
    enum class Answer
    {
        Done,
        Busy,          // the game is at its save's block: nothing changed, ask again next frame
        NoWardrobe,    // outfits off in this ROM, or no save loaded: no room to show
        Egg,           // an Egg can't be dressed
        NoPlace,       // the prop has no place on this Pokemon (or not in that slot)
        NotOwned,
        AllWorn,       // every one the player owns is worn
        NothingThere,  // no prop in that slot; nothing to undo; no look of its own to give up
        Full,          // 64 looks are kept: another Pokemon has to be undressed first
        Refused,       // not something that can be asked (a slot or a form there isn't; the room is closed)
    };
    // Where the player's Pokemon are, for giving back the props of those that are gone.
    struct Whereabouts
    {
        melonDS::u32 playerState = 0;            // RouteDex::playerState
        const PocketKeeper* pocket = nullptr;    // the Pocket's store
        // Each of them is in the save or in the store: not in a trade, nor in a dungeon shared with a
        // partner. False: nobody's props are given back this time.
        bool settled = false;
    };
    // One prop of the collection, for this Pokemon in this form.
    struct Prop
    {
        int id = 0, owned = 0;
        QString name;                        // as the game calls it; its picture: DressingRoom::picture
        int spare = 0;                       // how many more could go on
        melonDS::u8 places = 0, worn = 0;    // the slots it fits, those it is in: bit n = slot n (DUO_OUTFIT_*)
        Answer putOn = Answer::Done;         // whether it can be put on (once more): Done, NoPlace, AllWorn
    };
    struct View
    {
        // Done: the player can dress it. Else what to show instead, or beside it: NoWardrobe (nothing below
        // is filled), Egg, Full (what is on can be looked at).
        Answer open = Answer::NoWardrobe;
        bool busy = false;           // changes wait for the game's save: the next frames
        bool ownsNothing = false;    // the collection is empty: say where props are found
        bool canUndo = false;
        bool ownLook = false;        // this form (a Mega, another Rotom) has a look of its own
        int form = 0;                // the form being dressed (choose)
        DuoOutfit outfit{};          // what it wears in it, for OutfitDraw
        melonDS::u8 places = 0;      // the slots this body has
        melonDS::u8 unseen = 0;      // the slots whose prop has no place on this body: on, and not drawn
        std::vector<Prop> props;     // those the player owns, by id
    };

    // The room for one Pokemon, wherever it is kept. First what happened since the last visit is
    // settled: evolved ones have their props on the new body, and those of Pokemon that are gone are the player's
    // again. Outside battle only. Done, Busy or NoWardrobe (an Egg opens it: `view` says so).
    Answer open(melonDS::NDS* nds, const DuoMon& mon, const Whereabouts& where);
    void close();   // also before the cart goes: nothing of its ROM is kept
    bool isOpen() const { return visit != nullptr; }

    // The forms it can be dressed as: its own first, then its Megas. The one chosen is dressed.
    const std::vector<int>& forms() const { return choices; }
    Answer choose(int form);
    // What to show now. Read it when something changed, not in every frame: it goes through the collection.
    View view(melonDS::NDS* nds);
    // A prop's picture for the list (OutfitDraw::picture).
    QImage picture(int prop) { return outfits.picture(prop); }

    // What the player does. slot -1: the first free one the prop fits, else the first it fits.
    Answer putOn(melonDS::NDS* nds, int prop, int slot = -1);
    Answer takeOff(melonDS::NDS* nds, int slot);
    // The prop goes to the other ear or hand, what is there comes to this one: one change for Undo.
    Answer moveOver(melonDS::NDS* nds, int slot, int to);
    // To this place from its point (OutfitDraw::alongAxes turns a drag into it), as far as it goes. A drag or a
    // held stick is one change for Undo, until letGo.
    Answer move(melonDS::NDS* nds, int slot, bool back, int x, int y);
    void letGo();
    Answer tilt(melonDS::NDS* nds, int slot, bool back, int steps);   // steps of 15 degrees, clockwise, -3 to 3
    Answer hide(melonDS::NDS* nds, int slot, bool back, bool hidden);
    // A form with a look of its own wears the everyday one again (NothingThere: it has none).
    Answer likeEveryday(melonDS::NDS* nds);
    // The newest change taken back, one after the other as far as the room was opened. The form it was made on
    // is chosen: what comes back is what is seen.
    Answer undo(melonDS::NDS* nds);

#ifndef IRON_RELEASE
    // The control port's `dressing` {act, ...}: tools/debug/dressing_room.py. The answer: {answer, view}.
    QJsonObject test(melonDS::NDS* nds, const QJsonObject& command, const Whereabouts& where);
#endif

private:
    struct Free { void operator()(DuoDressing* d) const { duo_dressing_free(d); } };
    DuoDressBody body() const;
    Answer change(melonDS::NDS* nds, const DuoDressChange& what);

    std::unique_ptr<DuoDressing, Free> visit;
    OutfitDraw outfits;
    std::vector<QString> names;   // by prop id
    DuoOutfitWho who{};
    bool egg = false;
    int form = 0;
    std::vector<int> choices;
    std::vector<melonDS::u8> fits;   // on `form` (OutfitDraw::fitsOn)
};

// Outside battle, about once a second: a Pokemon of the party that evolved has its props on the new body, and the
// player has back those with no place there (duo_dressing_evolved). The shell keeps one. A ROM without outfits:
// nothing is read.
class EvolvedOutfits
{
public:
    // Every frame. playerState: RouteDex::playerState.
    void frame(melonDS::NDS* nds, bool battleLoaded, melonDS::u32 playerState);

private:
    OutfitDraw outfits;
    int wait = 0;
};

#endif
