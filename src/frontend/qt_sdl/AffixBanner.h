/*
    Duotone: a legendary's affix acts in battle: its banner over the game (GPL-3.0, same as melonDS;
    Duotone's docs/BATTLE_ENGINE.md "Affix effects"). The first time on a side in a battle it is the
    cut-in: a band across the window with the legendary, what it did, and its cry. After that a small
    tab from that side's edge, no cry. Playwright's picks (Kanban ch49nyxu).

    It also keeps the AffixStage, which says what shows when, up to date with the battle panel's reading
    of the game; BattlePicture draws the rest of it, the auras and entrances, in the game's own picture.

    An App screen just in front of the battle panel (draw only).
    Threads: frame() on the emulator thread, the rest on the GUI thread, all with the shell's mutex
    held. (BattlePicture reads the stage on the emulator thread, where alone it changes.)
*/
#ifndef AFFIXBANNER_H
#define AFFIXBANNER_H

#include <map>
#include <optional>

#include "AffixLooks.h"
#include "AffixStage.h"
#include "AppScreen.h"
#include "PokeSprite.h"

class BattlePanel;

class AffixBanner : public AppScreen
{
public:
    AffixBanner(AppShellHost& host, BattlePanel& battle) : host(host), battle(battle) {}
    const char* name() const override { return "affix_banner"; }
    const AffixStage& stage() const { return shows; }

    void frame(const AppFrame& f) override;
    bool visible() const override { return now().has_value(); }
    bool animating() override;
    // (the small tab comes out of the window's edge; a phone's on-screen controls are hidden in battle)
    AppArea area() const override { return AppArea::Full; }
    void paint(QPainter& p, const AppView& v) override;

    // control port: state.affix_fx: AffixStage::state(), "picture": is the legendary's sprite there,
    // "tab_from_edge": how far from the window's edge the small tab comes out (window pixels; none: no tab drawn)
    QJsonObject state() const override;

private:
    std::optional<AffixStage::Banner> now() const { return shows.banner(host.clock().nowMs() / 1000.0); }
    const PokeSprite::Anim* pictureOf(melonDS::NDS* nds, int species);
    void paintCutIn(QPainter& p, const AffixStage::Banner& b, const AffixLook& look, qreal halfWide) const;
    void paintTab(QPainter& p, const AffixStage::Banner& b, const AffixLook& look) const;

    AppShellHost& host;
    BattlePanel& battle;
    AffixStage shows;
    bool drawn = false;                     // the last paint had one: one more clears it away
    std::optional<qreal> tabFromEdge;       // (tests: see state)

    // The battle's legendaries so far by species, from the ROM (their idle loops), and the banner's now.
    PokeSprite sprites;
    std::map<int, PokeSprite::Anim> pictures;
    const PokeSprite::Anim* front = nullptr;
};

#endif
