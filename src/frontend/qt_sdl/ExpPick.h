/*
    Duotone: an EXP candy used from our Bag on a party Pokemon (GPL-3.0, same as melonDS): a flat
    amount of EXP. Duotone's docs/ITEMS.md "The EXP candies"; MonUse.h says how the party screen asks.

    How much EXP, how much of it fits under the level cap and the level that comes of it are the
    engine's (duo_exp_candy*). The game's own party screen carries it out, as a Rare Candy: its
    messages, the moves offered and the evolution are the game's, so there is no result card here.
*/
#ifndef EXPPICK_H
#define EXPPICK_H

#include <array>

#include "MonUse.h"
#include "duo_engine.h"

class ExpPick : public MonUse
{
public:
    // Is this item an EXP candy?
    static bool Is(int item) { return duo_exp_candy(melonDS::u16(item)) != 0; }

    QString key() const override { return "exp_candy"; }
    void read(const Source& s) override;
    bool able(int slot) const override { return offer(slot).exp > 0; }
    QString says(int slot) const override;
    std::optional<Command> use(int slot, const QString& who, QString& why) override;
    void paintOnCard(const Paint& on, const QRectF& card, int slot) const override;
    void paintTarget(const Paint& on, const QRectF& r, int slot, const QString& who) const override;
    OnCard onCard(int slot) const override;
    MonPaper target(int slot, const QString& who) const override;
    QJsonObject monJson(int slot) const override;

private:
    DuoExpGain offer(int slot) const;

    int amount = 0, cap = 100;
    std::array<DuoExpGain, 6> offers{};
};

#endif
