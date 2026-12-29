/*
    Duotone's App shell for melonDS (GPL-3.0, same as melonDS): the App screens over objects that
    are not App screens themselves.

    Refactor 6b branch 2 (card bw2l5rzc; design docs/handover/2026-12-08-refactor-6b-design.md
    sections 3 and 4): the text box, the place banner, the affix screens, Bianca's demo, stat
    training, the catch card, Pick four, the new-game page and the Menus keep their classes and
    files; each list place they take in the shell's list (AppShell::screens) is one small adapter
    here, holding a reference to the object and to what else it asks. A screen drawn at two depths
    gets two adapters over the same object (the Menus and their X menu's ghost, the affix screens'
    three places, Bianca's demo's two). The shell's own places (the touch screen's frame and band,
    the co-op line, the route Pokedex's toast, the editor's banner) are AppShell's (AppShell.h).

    Threads and the lock: as every App screen (AppScreen.h).
*/
#ifndef SHELLSCREENS_H
#define SHELLSCREENS_H

#include "AppScreen.h"
#include "NamingScreen.h"

class CoopSession;
class TextUI;
class PlaceBanner;
class RouteDex;
class AffixScreens;
class ChampionDemo;
class StatTraining;
class CaughtScreen;
class TeamPreview;
class NewGameSetup;
class MenuScreens;
class BattlePanel;

// 8: the game's text windows outside battle (TextUI.h): asked for taps, keys and buttons whenever
// not in a battle, drawn only over the field (not over the battle's intro message or Bianca's
// starter scene). In front of the BattlePanel: its queued presses come first in the button walk.
class TextBoxScreen : public AppScreen
{
public:
    TextBoxScreen(AppShellHost& host, TextUI& text, const BattlePanel& battle) : host(host), text(text), battle(battle), naming(host, text) {}
    const char* name() const override { return "text_box"; }
    void frame(const AppFrame& f) override { naming.frame(f); }
    QJsonObject namingState() const { return naming.state(); }
    bool visible() const override { return !host.game().inBattle; }
    bool hidesControls(const AppView& v) const override;   // a choice screen (the starter, the name screen ...)
    void paint(QPainter& p, const AppView& v) override;
    bool wantsPoint(QPoint at) const override;   // a menu row is there
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool wheel(int steps) override;
    bool typing() const override;
    bool key(int qtKey, const QString& typed) override;
    bool numberKey(int digit) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;   // its queued presses (never takes)
    melonDS::u32 keepsButtons() const override;
    // A when a message waits, unless the battle's taps come first (its closing, its messages)
    bool tapAnywhere() override;

private:
    AppShellHost& host;
    TextUI& text;
    const BattlePanel& battle;
    NamingScreen naming;   // a name screen in the new look: while it is on, taps, keys and buttons are its
};

// 11: the place banners and the season card (PlaceBanner.h), over the field. The season card takes
// every DS button it gets (A moves on) and a tap anywhere; the NEW tier opens the route Pokedex.
class PlaceBannerScreen : public AppScreen
{
public:
    PlaceBannerScreen(AppShellHost& host, PlaceBanner& banner, RouteDex& routeDex) : host(host), banner(banner), routeDex(routeDex) {}
    const char* name() const override { return "place_banner"; }
    bool visible() const override;
    void paint(QPainter& p, const AppView& v) override;
    bool wantsPoint(QPoint at) const override;
    bool press(QPoint at) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;

private:
    AppShellHost& host;
    PlaceBanner& banner;
    RouteDex& routeDex;
};

// 4, 5, 22: Engine 9's affixes on the game's party plates (draw only), the PC box's tier (draw
// only) and the summary / party card (a cover: its tabs and the Pokemon take taps, the rest goes to
// the game, D9). One shared reader (AffixScreens::update, the shell's frame()).
class AffixPlatesScreen : public AppScreen
{
public:
    AffixPlatesScreen(AppShellHost& host, AffixScreens& affix) : host(host), affix(affix) {}
    const char* name() const override { return "affix_plates"; }
    bool visible() const override { return !host.game().inBattle; }
    void paint(QPainter& p, const AppView& v) override;   // (not in a Recording: its touch screen picture has them, paintTouchPicture)
    void paintTouchPicture(QPainter& p, const QRectF& touch) override;

private:
    AppShellHost& host;
    AffixScreens& affix;
};

class AffixBoxScreen : public AppScreen
{
public:
    AffixBoxScreen(AppShellHost& host, AffixScreens& affix) : host(host), affix(affix) {}
    const char* name() const override { return "affix_box"; }
    bool visible() const override { return !host.game().inBattle; }
    void paint(QPainter& p, const AppView& v) override;

private:
    AppShellHost& host;
    AffixScreens& affix;
};

class AffixSummaryScreen : public AppScreen
{
public:
    AffixSummaryScreen(AppShellHost& host, AffixScreens& affix) : host(host), affix(affix) {}
    const char* name() const override { return "affix_summary"; }
    bool visible() const override;
    bool covers() const override { return true; }
    bool hidesControls(const AppView& v) const override;   // the phone summary has its own buttons
    melonDS::u32 version() const override;
    void paint(QPainter& p, const AppView& v) override;
    bool wantsPoint(QPoint at) const override;   // inside the card
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;   // L / R / Y on the summary (never takes all)
    bool scrollStick(float y) override;          // the new look's page on a phone
    melonDS::u32 keepsButtons() const override;  // all, on the way to the Stats page and back
    // where the DS screens are (the three adapters share one AffixScreens: this one tells it)
    void dsLayout(const AppDsLayout& l) override;

private:
    AppShellHost& host;
    AffixScreens& affix;
};

// 6, 19: Bianca's demo (BiancaLesson.h): the Champion's spotlight under the battle's text, its
// ribbon and her card over everything but the covers. Draw only. The demo is the BattlePanel's.
class ChampionScreen : public AppScreen
{
public:
    ChampionScreen(const ChampionDemo& demo, bool front) : demo(demo), front(front) {}
    const char* name() const override { return front ? "champion_front" : "champion_back"; }
    bool visible() const override;
    void paint(QPainter& p, const AppView& v) override;

private:
    const ChampionDemo& demo;
    const bool front;
};

// 21: stat training (StatTraining.h): a cover with its own targets (every finger), every DS button
// its own while open.
class TrainingScreen : public AppScreen
{
public:
    TrainingScreen(AppShellHost& host, StatTraining& training, RouteDex& routeDex, CoopSession& coop)
        : host(host), training(training), routeDex(routeDex), coop(coop) {}
    const char* name() const override { return "training"; }
    bool visible() const override;
    bool covers() const override { return true; }
    bool takesEveryFinger() const override { return true; }
    void paint(QPainter& p, const AppView& v) override;
    void fingers(const std::vector<std::pair<int, QPointF>>& down) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;   // (opens on its request too)

private:
    AppShellHost& host;
    StatTraining& training;
    RouteDex& routeDex;   // (where the field's player state is)
    CoopSession& coop;    // (the game's stamp of the party is in its mailbox)
};

// 23: the catch card (CaughtScreen.h): a cover over the game's Pokedex page and name screen,
// played with the text box's name keyboard. Its buttons go on to the game's name screen.
class CatchCardScreen : public AppScreen
{
public:
    CatchCardScreen(CaughtScreen& caught, TextUI& text) : caught(caught), text(text) {}
    const char* name() const override { return "catch_card"; }
    bool visible() const override;
    bool comesAfterMessages() const override { return true; }
    bool covers() const override { return true; }
    bool takesEveryTap() const override { return true; }
    bool hidesControls(const AppView&) const override { return true; }   // touch / the controller
    bool wantsTurbo() const override;
    melonDS::u32 version() const override;
    bool animating() override;
    void paint(QPainter& p, const AppView& v) override;
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool scrollStick(float y) override;
    bool typing() const override;
    bool key(int qtKey, const QString& typed) override;
    // its own presses and the name keyboard's; never takes all (the mask goes on to the game)
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    void paintTouchPicture(QPainter& p, const QRectF& touch) override;   // its backdrop (the game's name screen is under it)
    void saveHits() override;
    void restoreHits() override;

private:
    CaughtScreen& caught;
    TextUI& text;
};

// 24, 25: Pick four's team preview (TeamPreview.h) and the new-game page (NewGameSetup.h): covers
// over the whole window, every tap and DS button theirs, decided when lifted.
template <class Page>
class WholePageScreen : public AppScreen
{
public:
    // afterMessages: it comes up by itself after a message (AppScreen::comesAfterMessages)
    WholePageScreen(Page& page, const char* id, bool afterMessages) : page(page), id(id), afterMessages(afterMessages) {}
    const char* name() const override { return id; }
    bool visible() const override { return page.shown(); }
    bool covers() const override { return true; }
    bool takesEveryTap() const override { return true; }
    bool hidesControls(const AppView&) const override { return true; }   // touch / the controller
    bool comesAfterMessages() const override { return afterMessages; }
    melonDS::u32 version() const override { return page.version(); }
    void paint(QPainter& p, const AppView& v) override { page.paint(p, v.winW, v.winH, v.asWindow()); }
    bool press(QPoint at) override { page.press(at.x(), at.y()); return true; }
    void release(QPoint at, bool) override { page.lift(at.x(), at.y()); }
    bool key(int qtKey, const QString& typed) override { return page.typeKey(typed, qtKey); }
    bool numberKey(int digit) override { return page.numberKey(digit); }
    // (also while hidden: it notes what's held, so a held A doesn't pick)
    bool buttons(const AppFrame&, melonDS::u32& mask, const AppButtons&) override { page.pad(mask); return page.shown(); }

protected:
    Page& page;

private:
    const char* id;
    const bool afterMessages;
};
class TeamPreviewScreen : public WholePageScreen<TeamPreview>
{
public:
    using WholePageScreen::WholePageScreen;
    void paint(QPainter& p, const AppView& v) override;
    bool animating() override;
};
// (its two columns scroll on a phone)
class NewGameScreen : public WholePageScreen<NewGameSetup>
{
public:
    using WholePageScreen::WholePageScreen;
    void drag(QPoint at) override;
    bool scrollStick(float y) override;
    bool animating() override;
};

// 26: Duotone's menu screens (MenuScreens.h): a cover while a Menu shows, every tap, key, wheel
// step and DS button its own. 3: the X menu's list sliding out after it closed (draw only, D11).
class MenusScreen : public AppScreen
{
public:
    explicit MenusScreen(MenuScreens& menus) : menus(menus) {}
    const char* name() const override { return "menus"; }
    bool visible() const override;
    bool covers() const override { return true; }
    bool showsUnderCovers() const override;   // the Menu up is a place (Menu::isPlace: the PC's island)
    bool takesEveryTap() const override { return true; }
    bool hidesControls(const AppView& v) const override { return v.phone; }   // touch-sized, no DS buttons
    melonDS::u32 version() const override;
    bool animating() override;   // (the ghost's slide too)
    void paint(QPainter& p, const AppView& v) override;   // (with the ghost under a Save bubble)
    bool press(QPoint at) override;
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool wheel(int steps) override;
    bool typing() const override;
    bool key(int qtKey, const QString& typed) override;
    const void* keyPage() const override { return menus.page(); }   // (each of its pages by itself)
    bool numberKey(int digit) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool stick(float x, float y) override;
    bool scrollStick(float y) override;

private:
    MenuScreens& menus;
};

class MenusGhostScreen : public AppScreen
{
public:
    explicit MenusGhostScreen(MenuScreens& menus) : menus(menus) {}
    const char* name() const override { return "menus_ghost"; }
    bool visible() const override;   // sliding out with no Menu up (under one, the Menus draw it)
    void paint(QPainter& p, const AppView& v) override;

private:
    MenuScreens& menus;
};

#endif
