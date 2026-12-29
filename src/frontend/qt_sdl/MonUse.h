/*
    Duotone: an item used from our Bag on a party Pokemon by a rule of ours (GPL-3.0, same as
    melonDS). Duotone's docs/MENUS.md "The party", "An item of ours used on a Pokemon".

    The party screen (MenuParty.cpp) in its pick mode PickMonUse asks one of these: what the item
    does to each Pokemon or why it can't, what to send the game, and the result card. There is one
    for each kind of item: the currency items (CurrencyPick.h), the candies (CandyPick.h), the EXP
    candies (ExpPick.h). The rules are the engine's; here are only the words and the pictures. The game
    writes the Pokemon and takes the item (party_screen.h): nothing here touches the game's memory.

    read() is the emulator thread's; use(), used() and the painting come from the party screen's own
    input and paint (all under the shell's lock).
*/
#ifndef MONUSE_H
#define MONUSE_H

#include <QJsonObject>
#include <QString>
#include <optional>
#include <vector>

#include "GameData.h"
#include "MenuScreens.h"
#include "MonPaper.h"

class MonUse
{
public:
    // The game's data at this read
    struct Source
    {
        melonDS::NDS* nds;
        melonDS::u32 gameData, trainerCard;          // their addresses
        int item;
        int levelCap;                                // as the game says it (GameData::LevelCapNow's gameCap)
        bool affixesOn;                              // this save has affixes (the new-game setting)
        const std::vector<DuoMon>& mons;             // the party, decoded
        const std::vector<melonDS::u8>& records;     // ... and its records as they are in RAM (220 bytes each)
    };
    // What to send the game (a PartyCommand and its arguments). `leaves`: the game's own party screen
    // carries it out and comes up now, as for medicine; then used() and the result card aren't asked for
    struct Command { int cmd; melonDS::u32 a = 0, b = 0, c = 0; bool leaves = false; };
    // A paint: where and in which look
    struct Paint
    {
        QPainter& p;
        const MenuStyle::Canvas& c;
        const MenuStyle::Theme& t;
    };

    virtual ~MonUse() = default;
    // The kind's name for the control port (state()'s "mode")
    virtual QString key() const = 0;
    // Every read of the pick
    virtual void read(const Source& s) = 0;
    virtual bool able(int slot) const = 0;
    // What the item does to this Pokemon, or why it can't
    virtual QString says(int slot) const = 0;
    // Use it on this Pokemon (`who`: its name): the command; none = not able or not ready (`why` says
    // it), and then nothing may be sent to the game
    virtual std::optional<Command> use(int slot, const QString& who, QString& why) = 0;
    // The game has done it, and read() has read the Pokemon again: the result card's "now"
    virtual void used(int slot) { (void)slot; }

    // A card's lower part, under its tag
    virtual void paintOnCard(const Paint& on, const QRectF& card, int slot) const = 0;
    // Beside the cards: the picked Pokemon and what will happen to it
    virtual void paintTarget(const Paint& on, const QRectF& r, int slot, const QString& who) const = 0;
    // The result card inside `box`; returns its OK button's place. keep false: a picture of another
    // size, whose places aren't the touches'
    // (its box: `usual`, or another on the party's page when it has more to say)
    virtual QRectF resultBox(const MenuStyle::Canvas& c, const QRectF& usual, const QRectF& page) const { (void)c; (void)page; return usual; }
    virtual QRectF paintResult(const Paint& on, const QRectF& box, bool keep) const { (void)on; (void)box; (void)keep; return {}; }

    // ---- the new look (MenuPartyLook.h): the same as the four above, told and not drawn ----
    // On a card: its rarity, or what it gets ("+12 EVs"); neither: nothing
    struct OnCard { int rarity = -1; QString gain; };
    virtual OnCard onCard(int slot) const = 0;
    virtual MonPaper target(int slot, const QString& who) const = 0;
    // How that paper was painted: all of its words fit, in a window of this size (tests)
    virtual void placeTarget(int slot, bool fits, const QSize& window) { (void)slot; (void)fits; (void)window; }
    virtual QString headline() const { return {}; }   // the result's
    // The result; every: with all its affixes in numbers, whatever is asked for (does it fit even then?)
    virtual MonPaper outcome(bool every = false) const { (void)every; return {}; }
    // Where the result's affixes were drawn, each by its PaperPart::affix; fits: with all of them in numbers too
    virtual void placeAffixes(const std::vector<std::pair<int, QRectF>>& at, bool fits) { (void)at; (void)fits; }

    // The affixes' numbers on the result card (AffixLines.h): the key as it is now, before a paint; a
    // touch on it going down (true = on an affix: it doesn't close the card) and let go (lost: taken away)
    virtual void setAffixKey(const AffixLines::Key& key) { (void)key; }
    virtual bool pressResult(QPointF at) { (void)at; return false; }
    virtual void releaseResult(bool lost) { (void)lost; }

    // The control port: what a Pokemon's card says, and the result card
    virtual QJsonObject monJson(int slot) const = 0;
    virtual QJsonObject resultJson() const { return {}; }
};

#endif
