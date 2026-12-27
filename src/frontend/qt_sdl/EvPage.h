/*
    Duotone: a party Pokemon's Stats page (GPL-3.0, same as melonDS), where the player lowers its
    EVs and raises them again as far as they once were. Duotone's docs/ITEMS.md "Changing EVs",
    docs/MENUS.md "The Stats page".

    A page of the party screen (MenuParty.cpp), which hands it the party, the input and the paint,
    and sends the game what a press asks for. How far a stat may go is the engine's (duo_ev_rows);
    the game writes it (IRONMENU CmdPartyEvs) and the page shows what it reads back.
*/
#ifndef EVPAGE_H
#define EVPAGE_H

#include <array>
#include <optional>

#include "AffixRead.h"
#include "AffixStats.h"
#include "EvFacts.h"
#include "MonUse.h"

class EvPage
{
public:
    void open(int partySlot);
    void close() { slot = -1; }
    bool up() const { return slot >= 0; }

    // Every read of the party. `mayChange`: the game allows it where the player is
    void read(const MonUse::Source& s, bool mayChange);
    // The buttons, a tap (a control's key, from keyAt): what to send the game
    std::optional<MonUse::Command> pad(const MenuPad& p);
    std::optional<MonUse::Command> press(const QString& key);
    QString keyAt(QPointF from, QPointF to) const;   // "" = no control there
    void refused(int why);

    // The page inside `body`; `who`: the Pokemon's name
    void paint(const MonUse::Paint& on, const QRectF& body, const QString& who, bool keepRects);
    QString says() const;    // the focused stat's line (the strip)
    QJsonObject json() const;

private:
    static constexpr int Shown[EvFacts::Stats] = {DUO_EV_HP, DUO_EV_ATK, DUO_EV_DEF, DUO_EV_SPA, DUO_EV_SPD, DUO_EV_SPE};   // the summary's order
    // A row's four controls: their keys ("less:1" = one press less Attack) and labels
    struct Step { const char* key; const char* label; int to; };
    enum { ToNone, ToLess, ToMore, ToMost };
    static constexpr Step Steps[] = {{"none", "0", ToNone}, {"less", "−", ToLess}, {"more", "+", ToMore}, {"most", "Max", ToMost}};
    static int Target(const DuoEvRow& r, int to) { return to == ToNone ? 0 : to == ToLess ? r.less : to == ToMore ? r.more : r.most; }

    struct Control { QString key; QRectF at; bool on; };
    std::optional<MonUse::Command> set(int stat, int evs);
    QStringList affixesOf(int stat) const;   // what they add to it, and the numbers of those its EVs feed
    void paintMon(const MonUse::Paint& on, const QRectF& r, const QString& who) const;
    void paintRow(const MonUse::Paint& on, const QRectF& r, int stat, std::vector<Control>& controls) const;

    int slot = -1, focus = 0;                  // the Pokemon; the row (its place on the page)
    bool allowed = false, readable = false;    // ... here; the record holds a Pokemon that has EVs to change
    int ceiling = 0;
    DuoMon mon{};
    AffixStats with;                           // its stats with its affixes' lasting changes
    std::vector<AffixLines::Line> affixes;     // what its EVs do for them
    std::array<DuoEvRow, EvFacts::Stats> rows{};
    int refusal = 0;                           // the last press's (PartyRefusal), until the next
    std::vector<Control> drawn;                // the controls as last drawn
};

#endif
