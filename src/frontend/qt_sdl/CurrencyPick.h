/*
    Duotone: a currency item used from our Bag on a party Pokemon (GPL-3.0, same as melonDS).
    Duotone's docs/CURRENCY_ITEMS.md "Built: Use from our Bag" and docs/MENUS.md "The party".

    What the item does to each Pokemon's rarity and affixes, or why it can't, the roll, and the result
    card with the affixes before and after. The rules are the engine's (duo_currency_*); MonUse.h says
    how the party screen asks.
*/
#ifndef CURRENCYPICK_H
#define CURRENCYPICK_H

#include <QStringList>
#include <array>

#include "AffixLines.h"
#include "MonUse.h"

class CurrencyPick : public MonUse
{
public:
    // The save's luck for the next use of the item's job (duo_currency_use): its IDs, its uses so far
    struct Luck { melonDS::u32 trainer = 0; melonDS::u16 uses = 0; };

    QString key() const override { return "currency"; }
    // (the engine is asked again only when the party, the item or the affix setting changed; the
    // save's luck is read every time)
    void read(const Source& s) override;
    bool able(int slot) const override;
    QString says(int slot) const override;
    std::optional<Command> use(int slot, const QString& who, QString& why) override;
    void used(int slot) override;
    const QString& moved() const { return result.moves; }   // what became of its moves ("": nothing)
    // the last use made this affix, or changed its grade
    bool made(const AffixLines::Line& line) const { return Changed(line, result.before) != Change::None; }
    // its rarity, its affixes in a line or two, or why it can't
    void paintOnCard(const Paint& on, const QRectF& card, int slot) const override;
    void paintTarget(const Paint& on, const QRectF& r, int slot, const QString& who) const override;
    QRectF resultBox(const MenuStyle::Canvas& c, const QRectF& usual, const QRectF& page) const override;
    QRectF paintResult(const Paint& on, const QRectF& box, bool keep) const override;
    OnCard onCard(int slot) const override { return {mon(slot).rarity, {}}; }
    MonPaper target(int slot, const QString& who) const override;
    // (the new look lays its words and its affixes on one paper: one answer for both)
    void placeTarget(int slot, bool fits, const QSize& window) override { seen = {slot, says(slot), fits, fits, window}; }
    QString headline() const override;
    MonPaper outcome(bool every = false) const override;
    void placeAffixes(const std::vector<std::pair<int, QRectF>>& at, bool fits) override;
    void setAffixKey(const AffixLines::Key& k) override { affixKey = k; asked.setHeld(k.held); }
    bool pressResult(QPointF at) override { return asked.press(at, AffixLines::NowMs()); }
    void releaseResult(bool lost) override { asked.release(lost, AffixLines::NowMs()); }
    QJsonObject monJson(int slot) const override;
    QJsonObject resultJson() const override;

private:
    // A Pokemon's rarity and affixes, in words
    struct Affixed
    {
        int rarity = 0;            // 0 plain ... 4 Legendary
        std::vector<AffixLines::Line> affixes;   // prefixes first
        QString taught;                          // the move Mew taught it
        bool knows = false;                      // ... and it's one of its four (else it waits on the Moves page)
        QStringList names() const;               // ... without their grades
        QJsonObject json() const;
    };
    // What a use did, for the result card
    struct Result { int item = 0; QString who, moves; Affixed before, after; };   // moves: what became of its moves ("": nothing)
    // What became of an affix, from one side of the result card to the other
    enum class Change { None, Grade, Whole };   // Grade: the same one, stronger or weaker
    static Change Changed(const AffixLines::Line& line, const Affixed& other);

    static Affixed Of(const DuoMon& m);
    const Affixed& mon(int slot) const;
    QString whyNot(int code, const Affixed& mon) const;

    int job = 0;                          // DUO_CURRENCY_* (0 = not a currency item)
    bool affixesOff = false;
    std::optional<Luck> luck;             // none: the save block isn't found (yet)
    std::vector<melonDS::u8> askedFor;    // the party's records as the verdicts were made from them
    int askedItem = 0;
    melonDS::u8 verdicts[6] = {};         // DUO_CURRENCY_ABLE or why not, a slot each
    std::array<Affixed, 6> affixed;
    Result result;
    AffixLines::Key affixKey;
    mutable AffixLines::Asked asked;      // an affix of the result card's NOW side
    mutable std::vector<bool> cut;        // ... whose words, plain or in numbers, don't fit its row (tests)
    struct TargetSeen { int slot = -1; QString said; bool words = false, affixes = false; QSize window; };
    mutable TargetSeen seen;              // the pick's card as it was last painted: what it said, all of its words fit, all of the affixes' names; the window's size (tests)
};

#endif
