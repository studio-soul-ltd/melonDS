/*
    Duotone: the run card and its badge (GPL-3.0, same as melonDS). Duotone's
    docs/DUNGEON_REVAMP.md D11, D16, Q9, Q12 and "Built: run-roll"; GLOSSARY.md Run, Roll.

    While a dungeon run is on (RunLink.h reads it from the game's record 4), a small badge sits in
    a corner of the window, in battle and on the map while the player stands free (not over the
    game's own field menus, its Bag, a talk): the word "Effects" and a dot per effect of the run's
    Rolls in its colour (Green a buff, Pink a debuff, Dim a neutral one: Q9). Tapping it, or Select
    pressed and let go with no other button while it shows (Select + L / R stay the route
    Pokedex's and stat training's; in the game's Bag Select moves an item), opens the card:
      - the dungeon's name;
      - a line on what follows: a dungeon with a fixed effect (Dialga's, Palkia's: D16) says it
        has one of its own and that dungeons ahead have more; a rolled run "This run's effects:";
        before the first Roll point "No effects yet.";
      - each effect: its name in its colour and its card line (the engine's lists). With two or
        three Rolls ("Built: roll-milestones") each has a column of its own under its head ("First
        roll", ...; the dungeon's own effect "This place's own"), one that has just come marked new;
      - that more effects lie ahead, while the run has Rolls to come;
      - "Held until you win:" and the run loot held so far, or "Nothing yet." (Q12).
    A card too high for the window is drawn smaller, so it always fits whole.
    In the new look (RunLook.h; UiLook) the columns have only the effects' names; the text of the picked one is in
    a box under them: a tap on a name, or the D-pad, picks another.
    The card also opens by itself once when a Roll arrives (the run reached a Roll point while
    this app watched: RunLink::freshRolls), at the first free moment on the map (no event running,
    no season card, stat training or name screen). It closes by itself when the scene it opened
    in changes (a battle starts, or a script starts on the map). OK closes it (a tap on OK; A, B, X or Start;
    Enter, Space or Escape); while it is up it takes every DS button and tap.

    What the run brings ("Built: run-loot", "Built: run-share"; Q7, Q12) is a toast on the left, under the
    badge (RunToast.h), once the player stands free on the map: a line for each find and prize, "+1 Potion"
    for what is the player's at once, "+1 Potion (held)" for what waits for the boss. It takes no taps.
    When a run is won the card opens once more by itself, at the first quiet moment on the map, as
    the payout card: what the clear paid, by where it went (the money, the Bag, the Materials, the
    Crates) and what of it waits for room (its items for the Bag's, its Materials for the
    island's: RunLink::payout), and the outfit props in it; the same OK closes it, and it doesn't open again
    (a script that closes it first, as the nurse's after a blackout, only puts it off).
    A run that ends without its boss beaten and had something held opens it the same way as the lost card:
    what went (RunLink::lost). Either card comes before the toast of the same moment.
    Every word comes from the data (the engine's duo_run_view: the effect lists and Duotone's
    src/dungeons.json "lines"); the colours are the Duotone look's (PanelStyle::Duo).

    An App screen (AppScreen.h) at place 11a of the shell's list, in front of the battle panel, the
    text box and the place banner, behind the round menu and the pages. It reads the RunLink in
    frame() (AppShell::frameAtEnd).

    Threads: frame() / buttons() on the emulator thread, the rest on the GUI thread, all with the
    shell's mutex held.
*/
#ifndef RUNCARD_H
#define RUNCARD_H

#include <QRect>
#include <QStringList>
#include <vector>

#include "AppScreen.h"
#include "MenuPad.h"
#include "RunLink.h"
#include "RunLook.h"
#include "RunToast.h"
#include "UiLook.h"
#include "UiPage.h"

class BattlePanel;

class RunCard : public AppScreen
{
public:
    RunCard(AppShellHost& host, RunLink& link, const BattlePanel& battle) : host(host), link(link), battle(battle) {}
    const char* name() const override { return "run_card"; }

    void frame(const AppFrame& f) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;

    bool visible() const override { return cardUp() || badgeUp() || toastShows(); }
    bool takesEveryTap() const override { return cardUp(); }
    // the badge's lower edge in the window (the battle's bug button stands under it). density: the painter's
    // (PanelStyle::DeviceScale)
    qreal badgeFoot(const AppView& v, qreal density) const;
    melonDS::u32 version() const override { return ver; }

    void beginPaint(const AppView&) override { hits = {}; }
    void saveHits() override { savedHits = hits; }
    void restoreHits() override { hits = savedHits; }
    void paint(QPainter& p, const AppView& v) override;
    bool wantsPoint(QPoint at) const override { return cardUp() || hits.badge.contains(at); }
    bool press(QPoint at) override;   // the badge opens the card; on the card OK closes it, any other tap is taken
    void drag(QPoint at) override;                 // (the new look's card: a tap counts when it is let go)
    void release(QPoint at, bool lost) override;
    bool key(int qtKey, const QString& text) override;

    // control port: state.run_card {badge, card, mode ("run" | "payout" | "lost" | "preview"), preview, title, note, effects [{list,
    // name, text, roll (its column), text_lines, name_lines}], heads [the columns' heads; none with one Roll],
    // more (more lie ahead: the line, or ""), fit (1, or how much smaller the card is drawn), held_title, held [lines] (the first section's),
    // sections [{head, lines}], notes (the last lines the toast said), toast {up, lines, rect}, badge_rect, card_rect, ok,
    // look (drawn in the new look), picked (its picked effect), rows [the effects' rects, when they can be picked]}; act {"act": "open" | "close"}, and in a
    // developer build {"act": "preview", "dungeon": id, "codes": [...] (four a Roll), "rolls": how many in all, "new": the
    // new ones' bits} (the card for any Rolls: the width check of every effect)
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    qreal badgeTop(const AppView& v, qreal density) const;   // today's look's
    using Effect = RunLook::Effect;     // (column: its Roll's place among those that brought effects)
    using Section = RunLook::Section;
    bool cardUp() const { return open; }
    bool badgeUp() const;     // there is a badge now: Select opens the card
    bool badgeShows() const;  // ... and it is drawn: not while something of the battle's lies where it stands
    bool toastShows() const { return toastAlpha > 0 && !cardUp(); }
    bool freeOnMap() const;   // the player stands free on the map (a card may open by itself)
    void show(bool on);
    void words(melonDS::NDS* nds, const RunLink::Run& r);
    void rollHeads(const std::vector<int>& rolls, bool fixed);
    void payoutWords(melonDS::NDS* nds, const RunLink::Payout& p);
    void lostWords(melonDS::NDS* nds, const RunLink::Lost& l);
    void noteEvents(melonDS::NDS* nds, const std::vector<RunEvent>& events);
    QString lootName(melonDS::NDS* nds, melonDS::u16 id, melonDS::u8 kind) const;   // an item's name, a Material's, an outfit prop's ("#id" if unknown)
    QString lootLine(melonDS::NDS* nds, melonDS::u16 id, melonDS::u8 kind, melonDS::u32 count) const;   // "Potion ×2"
    QString word(const char* key) const { return lines[key].toString(); }
    QSizeF paintCard(QPainter& p, const AppView& v);
    void paintBadge(QPainter& p, const AppView& v);
    void paintToast(QPainter& p, const AppView& v);
    void paintLook(QPainter& p, const AppView& v, const RomArt& art);   // RunCardLook.cpp
    void pick(int effect);

    AppShellHost& host;
    RunLink& link;
    const BattlePanel& battle;
    bool open = false;
    GameScene openIn = GameScene::Other;   // the scene the card opened in (it closes when that changes)
    bool openInEvent = false;              // a field event ran when it opened (else one starting closes it)
    // what the card's words are of: the run on (made again whenever it changes), a run won's
    // payout, what a run not won lost, or a developer's preview of any roll; closing the card goes back to the run's
    enum class Content { Run, Payout, Lost, Preview };
    Content content = Content::Run;
    bool rebuild = false;               // the run's words are to be made again (another content closed)
    melonDS::u32 seen = 0;              // the RunLink version the words were made for
    melonDS::u32 ver = 0;
    // Select pressed alone opens the card: held since, and whether another button came meanwhile
    bool selectDown = false, selectSpoilt = false;
    // the words (made on the emulator thread when the run changes)
    QString title, note, badgeWord, okWord;
    std::vector<Effect> effects;
    QStringList heads;                  // a head a column of effects, with two Rolls or more
    QString more;                       // that Rolls are still ahead, or nothing
    melonDS::u8 newRolls = 0;           // the Rolls marked new while the card is up: bit i = Roll i
    qreal fit = 1;                      // how much smaller than its full size the card was last drawn
    // the card's lower part: the run loot held (one section), or the payout's (by where it went)
    std::vector<Section> sections;
    QJsonObject lines;                  // the run's words (src/dungeons.json "lines"), the last run's
    QJsonObject materialNames;          // the Pocket's materials by id (the run view's)
    bool payoutDue = false;             // a payout arrived: shown at the first quiet moment on the map (QuietFrames)
    melonDS::u32 payoutSeen = 0;        // the RunLink payoutVersion taken
    bool lostDue = false;               // ... and the same for a run's lost loot (lostVersion)
    melonDS::u32 lostSeen = 0;
    int quiet = 0;                      // frames in a row the player has stood free on the map
    RunToast toast;
    qreal toastAlpha = 0;               // how much of it is to be seen on the map now (frame(): a change repaints)
    QStringList notesShown;             // the toast's last lines (tests)
    // what the last window paint laid out (tests: the card's real width)
    std::vector<int> textLines, nameLines;
    struct Hits { QRect badge, card, ok, toast; } hits, savedHits;
    UiLook::Sideways sideways{UiLook::Screen::Run};
    bool looks = false;        // the card was last drawn in the new look, and its targets
    UiTargets targets;
    int picked = 0;            // the effect whose text the new look shows
    MenuPadRepeat pad;
    bool badgeShown = false;   // badgeShows() as last painted for (frame(): a change repaints)
};

#endif
