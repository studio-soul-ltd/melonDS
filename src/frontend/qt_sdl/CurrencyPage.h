/*
    Duotone: the currency screen (GPL-3.0, same as melonDS): every currency item the Bag holds, one
    party Pokemon and its affixes, and items used on it one after another. Duotone's
    docs/CURRENCY_ITEMS.md "The currency screen" and docs/MENUS.md "The party".

    A page of the party screen (MenuParty.cpp), which hands it the party, the counts and the input, and
    sends the game what a press asks for. The rules are CurrencyPick's (the engine's), one per item; the
    paint is CurrencyPageLook.h. Only in the new look, on a computer.
*/
#ifndef CURRENCYPAGE_H
#define CURRENCYPAGE_H

#include <array>
#include <optional>
#include <vector>

#include "AffixRead.h"
#include "CurrencyPageLook.h"
#include "CurrencyPick.h"
#include "MenuPad.h"
#include "MonSprite.h"

class CurrencyPage
{
public:
    static constexpr int Jobs = CurrencyPageView::Jobs;
    using Counts = std::array<int, Jobs>;      // how many of each job's item the Bag holds

    // item: the one picked in the Bag (0: the first the Bag holds)
    void open(int partySlot, int item);
    void close() { slot = -1; }
    bool up() const { return slot >= 0; }

    // Every read of the party, before its result is taken
    void read(const MonUse::Source& s, const Counts& counts);
    // The buttons, a tap (a control's key): what to send the game. `calm`: an A may use something
    std::optional<MonUse::Command> pad(const MenuPad& p, bool calm, const QString& name);
    std::optional<MonUse::Command> press(const QString& key, bool calm, const QString& name);
    bool back();                               // true: it only took its question back
    void used();                               // the game wrote it
    void refused(int why);                     // ... or didn't
    QString keyAt(QPointF from, QPointF to) const;   // "" = no control there
    int shows() const { return slot; }

    CurrencyPageView view(const QString& name, bool numbers, const melonDS::u8* rom, melonDS::u32 romLen);
    void drew(const UiTargets& targets);
    void cartGoes() { sprite.clear(); }
    QJsonObject json() const;

private:
    static int ItemOf(int job);                // the item with this DUO_CURRENCY_* job
    void pick(int job);
    void flip(int step);
    std::optional<MonUse::Command> act(bool calm, const QString& name);
    std::optional<MonUse::Command> use(const QString& name);
    void quiet();                              // the last use's or refusal's words go
    QString says() const;
    bool held(int slot) const { return slot >= 0 && slot < int(mons.size()) && mons[slot].species; }

    struct Control { QString key; QRectF at; };
    int slot = -1, job = 1;
    bool asking = false, yes = false;          // "are you sure?" (Whole Skin)
    bool sent = false;                         // the game hasn't answered yet
    QString who;                               // ... as the view last named the Pokemon
    QString message;                           // what the last use did, or why not
    std::vector<AffixLines::Line> before;      // its affixes at the last use: what differs is marked
    bool marked = false;
    std::vector<DuoMon> mons;
    Counts counts{};
    bool noAffixes = false;
    std::array<CurrencyPick, Jobs> rules;      // one an item, so each slot knows whether it works
    MonSprite sprite;
    std::vector<Control> drawn;
};

#endif
