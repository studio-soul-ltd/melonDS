/*
    Duotone: the run card and its badge (GPL-3.0, same as melonDS). Duotone's
    docs/DUNGEON_REVAMP.md D11, D16, Q9, Q12 and "Built: run-roll"; GLOSSARY.md Run, Roll.

    While a dungeon run is on (RunLink.h reads it from the game's record 4), a small badge sits in
    a corner of the window, in battle and on the map while the player stands free (not over the
    game's own field menus, its Bag, a talk): the word "Effects" and a dot per effect of the run's
    roll in its colour (Green a buff, Pink a debuff, Dim a neutral one: Q9). Tapping it, or Select
    pressed and let go with no other button while it shows (Select + L / R stay the route
    Pokedex's and stat training's; in the game's Bag Select moves an item), opens the card:
      - the dungeon's name;
      - a line on what follows: a dungeon with a fixed effect (Dialga's, Palkia's: D16) says it
        has one of its own and that dungeons ahead have more; a rolled run "This run's effects:";
        before the roll point "No effects yet.";
      - each effect: its name in its colour and its card line (the engine's lists);
      - "Held until you win:" and the run loot held so far, or "Nothing yet." (Q12).
    The card also opens by itself once when a roll arrives (the run reached its roll point while
    this app watched: RunLink::freshRoll), at the first free moment on the map (no event running,
    no season card, stat training or name screen). It closes by itself when the scene it opened
    in changes (a battle starts, or a script starts on the map). OK closes it (a tap on OK; A, B, X or Start;
    Enter, Space or Escape); while it is up it takes every DS button and tap.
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
#include "RunLink.h"

class RunCard : public AppScreen
{
public:
    RunCard(AppShellHost& host, RunLink& link) : host(host), link(link) {}
    const char* name() const override { return "run_card"; }

    void frame(const AppFrame& f) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;

    bool visible() const override { return cardUp() || badgeUp(); }
    bool takesEveryTap() const override { return cardUp(); }
    melonDS::u32 version() const override { return ver; }

    void beginPaint(const AppView&) override { hits = {}; }
    void saveHits() override { savedHits = hits; }
    void restoreHits() override { hits = savedHits; }
    void paint(QPainter& p, const AppView& v) override;
    bool wantsPoint(QPoint at) const override { return cardUp() || hits.badge.contains(at); }
    bool press(QPoint at) override;   // the badge opens the card; on the card OK closes it, any other tap is taken
    bool key(int qtKey, const QString& text) override;

    // control port: state.run_card {badge, card, title, note, effects [{list, name, text, text_lines,
    // name_lines}], held [lines], badge_rect, card_rect, ok}; act {"act": "open" | "close"}, and in a
    // developer build {"act": "preview", "dungeon": id, "codes": [...]} (the card for any roll: the
    // width check of every effect)
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    // One effect as the card shows it.
    struct Effect
    {
        QString list;   // "buff", "debuff", "neutral"
        QString name, text;
    };
    bool cardUp() const { return open; }
    bool badgeUp() const;
    bool freeOnMap() const;   // the player stands free on the map (a card may open by itself)
    void show(bool on);
    void words(melonDS::u16 dungeon, const melonDS::u16 codes[4], const std::vector<RunLink::Loot>& held, melonDS::u32 money);
    QSizeF paintCard(QPainter& p, const AppView& v);
    void paintBadge(QPainter& p, const AppView& v);

    AppShellHost& host;
    RunLink& link;
    bool open = false;
    GameScene openIn = GameScene::Other;   // the scene the card opened in (it closes when that changes)
    bool openInEvent = false;              // a field event ran when it opened (else one starting closes it)
    bool preview = false;               // a developer's preview is shown (not the run's)
    bool rebuild = false;               // the run's words are to be made again (a preview closed)
    melonDS::u32 seen = 0;              // the RunLink version the words were made for
    melonDS::u32 ver = 0;
    // Select pressed alone opens the card: held since, and whether another button came meanwhile
    bool selectDown = false, selectSpoilt = false;
    // the words (made on the emulator thread when the run changes)
    QString title, note, heldTitle, badgeWord, okWord;
    std::vector<Effect> effects;
    QStringList held;
    // what the last window paint laid out (tests: the card's real width)
    std::vector<int> textLines, nameLines;
    struct Hits { QRect badge, card, ok; } hits, savedHits;
    bool badgeShown = false;   // badgeUp() as last painted for (frame(): a change repaints)
};

#endif
