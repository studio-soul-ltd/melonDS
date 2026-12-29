/*
    Duotone: the move offer's card (GPL-3.0, same as melonDS). Duotone's docs/MOVES_SCREEN.md "The
    app"; GLOSSARY.md "Moves screen", "Move offer"; mock-ups: the Moves screen canvas (battle
    artboards 1, 2, 5; around it 4), agreed with Playwright 2026-12-09.

    What the offer that MoveOfferLink.h has open looks like, and the player's answer to it:
      - Where it shows has one owner, the battle panel: while it paints the wide battle the offer is
        its side panel (BattleSide.h: BattlePanel::showsSide; the Bag / Pokemon panels' place, slide
        and dim, our HP boxes on top; it asks the side* methods below). Whenever it doesn't (the
        field, an upright window, the game's own screen up in battle: never the game's hidden touch
        screen) it is this App screen: the same panel as a card in the middle of the window over the
        dimmed game. So an offer is always drawn by one of the two.
      - Controls: the D-pad walks the four known moves (2 x 2), A picks the one to forget and goes
        to Learn, A there learns; B goes back from Learn to the moves, B on them = Skip. It
        opens with nothing picked: the first press picks the first move, a tap picks one, and only
        then does Learn answer. So no single press, key or tap forgets a move (Playwright 2026-12-28).
      - The first Skip per save shows a line for a moment: "<move> skipped. You can learn it any
        time: Party > Moves." Story variable 0x4080 (src/events_vars.json) = 1 once shown.

    Threads: step() / buttons() on the emulator thread, paint and taps on the GUI thread, all with
    the shell's mutex held.
*/
#ifndef MOVEOFFERSCREEN_H
#define MOVEOFFERSCREEN_H

#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <functional>
#include <utility>
#include <vector>

#include "AppScreen.h"
#include "BattleSide.h"
#include "MenuPad.h"
#include "MoveOfferLink.h"
#include "UiLook.h"
#include "UiPage.h"
#include "types.h"

class MoveOfferScreen : public AppScreen, public BattleSide
{
public:
    // battleShows: the battle panel shows the battle's offer itself (BattlePanel::showsSide)
    MoveOfferScreen(AppShellHost& host, MoveOfferLink& link, std::function<bool()> battleShows);

    // Emulator thread, every frame after the link's step: a new offer resets the selection; the
    // hint's story variable (playerState = the field's player state, 0 off the map)
    void step(melonDS::NDS* nds, melonDS::u32 playerState);

    // co-op (docs/MOVES_SCREEN.md "Co-op"): a battle's offer waiting for us: its Pokemon's species
    // and name as shown (the partner's battle says "<us> is choosing a move for <name>"); false and
    // species 0 when none. Any thread holding the shell's lock.
    bool coopOffer(int& species, QString& name) const;
    bool cardUp() const;                    // this App screen draws the offer's card now

    // --- the battle's side panel (BattleSide.h: BattlePanel shows it, AppShell hands us to it) ---
    static constexpr int PartBase = 600;   // its tap ids: PartBase + slot (0-3), PartLearn, PartSkip
    static constexpr int PartLearn = PartBase + 10, PartSkip = PartBase + 11;
    bool wantsSide() const override;       // a battle's offer waits for the player (BattlePanel opens its panel for it when it can)
    // what can be tapped, in panel units of the side panel `panel` at scale k (window pixels)
    std::vector<std::pair<QRectF, int>> sideParts(const QRectF& panel, qreal k) const override;
    // the panel's content (its frame, dim and slide are the battle panel's); accent = the player's
    void paintSide(QPainter& p, const QRectF& panel, qreal k, const QColor& accent, const QColor& light, bool rosa) override;
    bool drawsFrame() const override { return art != nullptr; }
    void sideAction(int id) override;      // a tap on a part (sideParts' ids)
    void sidePad(melonDS::u32 pressed) override;   // the DS buttons just pressed (active high)

    // --- AppScreen ---
    const char* name() const override { return "moves"; }
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool visible() const override;
    bool covers() const override { return cardUp(); }
    bool takesEveryTap() const override { return cardUp(); }
    bool hidesControls(const AppView& v) const override { (void)v; return cardUp(); }
    AppArea area() const override { return AppArea::Window; }
    // (both only grow, so their sum changes whenever either does)
    melonDS::u32 version() const override { return ver + link.changes(); }
    bool animating() override;
    void beginPaint(const AppView& v) override;
    void paint(QPainter& p, const AppView& v) override;
    void saveHits() override { savedHits = hits; savedArt = art; }
    void restoreHits() override { hits = savedHits; art = savedArt; }
    bool comesAfterMessages() const override { return cardUp(); }   // (the skipped line takes no taps)
    bool press(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool wheel(int steps) override { (void)steps; return cardUp(); }
    bool key(int qtKey, const QString& text) override;

    // the control port (Moves.h puts the parts' fields together under state.moves_screen)
    void addState(QJsonObject& o) const;    // its own keys: sel, on_learn, say, hint, battle_panel
    QJsonArray hitsJson() const;            // the card's parts as last painted ([x, y, w, h, id] each)
    QString act(const QJsonObject& a) override;   // select, learn, skip, hint_reset, pad; "" done, else why not

private:
    void choose(int choice);                // the answer: 0-3 learn over that slot, 4 skip
    void moveSel(int dx, int dy);           // the 2 x 2 walk
    void onPad(int dx, int dy, bool a, bool b);   // the controller, in the battle's panel and on the card alike
    bool tooSoon() const { return onLearn && learnPress.tooSoon(host.clock().nowMs()); }
    void hintStep(melonDS::NDS* nds, melonDS::u32 playerState);
    void paintCard(QPainter& p, const AppView& v);
    // the new look (MoveOfferLook.h)
    void paintNew(UiPage& page, bool rosa, QPoint at) const;
    void paintNewCard(QPainter& p, const AppView& v, const RomArt& art);
    void paintHint(QPainter& p, const AppView& v);
    QString sayLine() const;                // "X forgets Y and learns Z."
    static constexpr qint64 HintMs = 4500;  // the skip hint's time on screen

    AppShellHost& host;
    MoveOfferLink& link;
    std::function<bool()> battleShows;      // BattlePanel::showsSide
    melonDS::u32 seen = 0;                  // the link's serial() last taken
    int sel = -1;                           // the selected slot (0-3; -1: none picked yet)
    bool onLearn = false;                   // the controller is on Learn: sel is picked, A learns
    DoublePress learnPress;                 // ... and the A that put it there
    bool padUsed = false;                   // the controller moved last (its glow shows on the card it is on)
    qint64 openedAt = 0;   // (overlay clock ms)
    MenuPadRepeat pad;

    // the hint after the first Skip
    int hintVar = -1;                       // story variable 0x4080 as last read (-1 unknown)
    int hintWrite = -1;                     // the value to write into the variable once the field is known (-1 none)
    QString hintText;
    qint64 hintAt = -1;                     // (overlay clock ms: AppShellHost::clock)

    struct Hit { QRectF r; int id; };       // the card's parts (sideParts' ids)
    std::vector<Hit> hits, savedHits;
    UiLook::Sideways sideways{UiLook::Screen::MoveOffer};
    // The look of this paint (null: today's), chosen where it begins: the card, the battle's side panel and what is
    // tapped in them are always the same one. Between paints: the window's
    const RomArt* art = nullptr;
    const RomArt* savedArt = nullptr;
    int pressId = -1;
    melonDS::u32 ver = 1;
};

#endif
