/*
    Duotone: a currency item used from our Bag on a party Pokemon (GPL-3.0, same as melonDS).
    Duotone's docs/CURRENCY_ITEMS.md "Built: Use from our Bag" and docs/MENUS.md "The party".

    The party screen (MenuParty.cpp) in its pick mode PickCurrency asks this: what the item does to
    each Pokemon or why it can't, the roll, and the result card with the affixes before and after.
    The rules are the engine's (duo_currency_*); here are only the words and the pictures. The game
    writes the bytes and takes the item (party_screen.h command CmdPartyCurrency): nothing here
    touches the game's memory.

    read() is the emulator thread's; roll() and the painting come from the party screen's own input
    and paint (all under the shell's lock).
*/
#ifndef CURRENCYPICK_H
#define CURRENCYPICK_H

#include <QJsonObject>
#include <QStringList>
#include <optional>
#include <vector>

#include "GameData.h"
#include "MenuScreens.h"

class CurrencyPick
{
public:
    // A Pokemon's rarity and affixes, in words
    struct Affixed
    {
        int rarity = 0;            // 0 plain ... 4 Legendary
        QStringList names, texts;  // its affixes (prefixes first) and what each does
        QJsonObject json() const;
    };
    static Affixed Of(const DuoMon& m);

    // The save's luck for the next use of the item's job (duo_currency_use): its IDs, its uses so far
    struct Luck { melonDS::u32 trainer = 0; melonDS::u16 uses = 0; };
    // The nine new record bytes as CmdPartyCurrency's args take them, and the job (the game counts its use)
    struct Change { melonDS::u32 job = 0, rarity = 0, prefixes = 0, suffixes = 0; };
    // What a use did, for the result card
    struct Result { int item = 0; QString who; Affixed before, after; };

    // Every read of the pick: the item's job and whether each of the party may take it (the engine
    // is asked again only when the party, the item or the setting changed), and the save's luck
    void read(melonDS::NDS* nds, melonDS::u32 party, melonDS::u32 gameData, int item);
    bool able(int slot) const;
    // What the item does to this Pokemon, or why it can't
    QString says(int slot, const Affixed& mon) const;
    // The new bytes for this Pokemon, rolled now; none = not able or not ready (`why` says it), and
    // then nothing may be sent to the game
    std::optional<Change> roll(int slot, const Affixed& mon, QString& why) const;

    // A card's lower part: its rarity, its affixes in a line or two, or why it can't
    void paintOnCard(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& card, int slot, const Affixed& mon) const;
    // Beside the cards: the picked Pokemon, what will happen, its affixes now
    void paintTarget(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& r, int slot, const QString& who,
                     const Affixed& mon) const;
    // The result card inside `box`; returns its OK button's place
    QRectF paintResult(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& box, const Result& result) const;

private:
    QString whyNot(int code, const Affixed& mon) const;

    int job = 0;                          // DUO_CURRENCY_* (0 = not a currency item)
    bool affixesOff = false;
    std::optional<Luck> luck;             // none: the save block isn't found (yet)
    std::vector<melonDS::u8> asked;       // the party's records as the verdicts were made from them
    int askedItem = 0;
    melonDS::u8 verdicts[6] = {};         // DUO_CURRENCY_ABLE or why not, a slot each
};

#endif
