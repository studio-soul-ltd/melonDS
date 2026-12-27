/*
    Duotone: a candy used from our Bag on a party Pokemon (GPL-3.0, same as melonDS): EVs in one
    stat. Duotone's docs/ITEMS.md "The candies"; MonUse.h says how the party screen asks.

    Which stat and how many EVs, how many of them fit (the badges' EV ceiling, 252 a stat, 510 in all)
    and the stats that come of it are the engine's (duo_candy_*, duo_ev_*, duo_record_set_evs).
*/
#ifndef CANDYPICK_H
#define CANDYPICK_H

#include <array>

#include "MonUse.h"

class CandyPick : public MonUse
{
public:
    // Is this item a candy?
    static bool Is(int item);

    QString key() const override { return "candy"; }
    void read(const Source& s) override;
    bool able(int slot) const override;
    QString says(int slot) const override;
    std::optional<Command> use(int slot, const QString& who, QString& why) override;
    void used(int slot) override;
    void paintOnCard(const Paint& on, const QRectF& card, int slot) const override;
    void paintTarget(const Paint& on, const QRectF& r, int slot, const QString& who) const override;
    QRectF paintResult(const Paint& on, const QRectF& box, bool keep) const override;
    OnCard onCard(int slot) const override;
    MonPaper target(int slot, const QString& who) const override;
    QString headline() const override;
    MonPaper outcome(bool every = false) const override;
    QJsonObject monJson(int slot) const override;
    QJsonObject resultJson() const override;

private:
    // The numbers a candy changes, of one Pokemon
    struct Numbers
    {
        int evs = 0, total = 0;   // in the candy's stat, in all six
        int stat = 0;             // the stat itself (HP: the maximum)
        int hp = 0;               // the HP it has
        QJsonObject json() const;
    };
    struct Offer
    {
        int gain = 0, why = 0;    // the EVs it would get, or DUO_CANDY_* why none
        Numbers now, then;        // ... as it is, and with them
    };
    struct Result { int item = 0, gain = 0; QString who; Numbers before, after; };

    Numbers numbersOf(const DuoMon& m) const;
    // Three numbers, as they were and as they are: "HP EVs", "Max. HP", "All EVs (of 510)"
    struct Count { QString label; int from, to; };
    std::array<Count, 3> counts(const Numbers& before, const Numbers& after) const;
    static void addCounts(MonPaper& paper, const std::array<Count, 3>& counts);
    // ... the three rows "HP EVs 20 -> 32", "Max. HP 45 -> 46", "All EVs 40 -> 52 of 510"
    void paintNumbers(const Paint& on, const QRectF& r, const Numbers& before, const Numbers& after, qreal size) const;

    int item = 0, stat = 0, amount = 0, ceiling = 0;
    bool affixesOn = true;
    std::vector<melonDS::u8> asked;   // the party's records as the offers were made from them
    std::array<Offer, 6> offers;
    Result result;
};

#endif
