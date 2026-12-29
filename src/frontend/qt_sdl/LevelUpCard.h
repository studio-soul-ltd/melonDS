/*
    Duotone: the level-up card (GPL-3.0, same as melonDS). docs/EMULATOR_BATTLE_UI.md (the
    level-up card), docs/MENUS.md "App screens in the shell".

    2026-12-02, the lead: our own panel instead of the game's stats box. Our party's levels and
    stats are read every battle frame (each party Pokemon's 220-byte record: the stats part,
    PID-keyed); a level that went up queues one card (from, to, the six stats before / after). The
    game's own box (a BG window at the top right of the top screen) is hidden there (HideRects) and
    followed by the step its level-up is at, in the battle client: the gains, the totals, closed = the
    card slides away and the next one comes. (Until 2026-12-28 the page was guessed from the box's
    picture, and a quick tap lost the totals.) No page goes before it has been seen: PageHold.h.
    Exp. Share's and a double's second Pokemon queue cards of their own.

    An App screen (Refactor 6, branch 3): its own file and state on the App screen interface,
    owned by the battle panel (BattlePanel; the shell's until Refactor 6b, F1). Gaps the interface doesn't cover: it reads the battle's
    party from the shell's mailbox address (frame(): not an MenuReader), and it is painted inside
    the battle screen at a place the shell works out (setPlace() before paint(): the text box's top
    edge, the scale, the player's theme), so the shell keeps its part list (drawn()) and keeps
    redrawing while it slides (sliding()). The names come from the shell (name / nickname).

    Threads: frame() on the emulator thread, paint() / state() on the GUI thread, all with the
    shell's mutex held.
*/
#ifndef LEVELUPCARD_H
#define LEVELUPCARD_H

#include <deque>
#include <functional>
#include <map>

#include <QRectF>
#include <QString>

#include "BattleDraw.h"
#include "MenuScreens.h"
#include "OverlayClock.h"
#include "PageHold.h"
#include "UiLook.h"
#include "types.h"

namespace melonDS { class NDS; }
class RomArt;

class LevelUpCard : public Menu
{
public:
    // a battle Pokemon's nickname (the shell's readNickname: from its BattleMon) and its name as
    // shown (the shell's displayName: the nickname, else the species')
    std::function<void(melonDS::NDS* nds, melonDS::u32 battleMon, melonDS::u16 out[11])> nickname;
    std::function<QString(melonDS::u16 species, const melonDS::u16* nick)> name;

    // Emulator thread, every frame: `open` = the game's box is up (BattleLayers::OnFoeLayer), `pokeCon` =
    // the clients' Pokemon (0: not known yet), `me` = the player's client; outside a battle everything
    // is forgotten. true = something changed (the shell redraws)
    bool frame(melonDS::NDS* nds, bool battle, bool open, melonDS::u32 pokeCon, int me, bool affixesOn, int instance);
    // Emulator thread: the buttons (active low) and the finger as the game is about to get them, the
    // ones that would turn a page nobody has seen yet taken out
    void keepFromGame(melonDS::u32& mask, bool& touching);
    int page() const { return pageNow; }   // 0 none, 1 gains, 2 new totals

    // where and how it is painted next (the shell, before each paint()): `above` = its bottom
    // left and width (the text box's top edge), k = the battle screen's scale; animate = the
    // window's own paint (not a recording's or a test picture's), shot = a test picture (the
    // card at rest)
    struct Place
    {
        QRectF above;
        qreal k = 1;
        const PanelStyle::PlayerTheme* theme = nullptr;
        bool animate = true, shot = false;
        qint64 nowMs = 0;   // the paint's time (the battle's overlay clock: AppShellHost::clock)
    };
    void setPlace(const Place& pl) { place = pl; }
    // after paint(): where the card was drawn (empty: not drawn), and whether it is still sliding
    const QRectF& drawn() const { return drawnRect; }
    bool sliding() const { return isSliding; }

    bool read(const MenuReader&) override { return pageNow != 0; }
    void pad(MenuHost&, const MenuPad&) override {}   // (the game's A turns the box's pages)
    void paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool keep) override;
    void lift(MenuHost&, QPointF, QPointF) override {}
    // control port state.levelup: page, queued, box_open, species, from, to, before, after, shown
    QJsonObject state() const override;
    QString act(MenuHost& host, const QJsonObject& args) override;

private:
    struct LvUp { melonDS::u16 species = 0; melonDS::u16 nick[11] = {}; int from = 0, to = 0; int before[6] = {}, after[6] = {}; };
    void paintNew(QPainter& p, const RomArt& art, qreal e);
    struct LvSeen { int level = 0; int st[6] = {}; };
    std::map<melonDS::u32, LvSeen> seen;   // party record address -> the level / stats last read
    std::map<melonDS::u32, LvSeen> lastRead;   // (the previous frame's reading: two must agree)
    std::deque<LvUp> queue;
    LvUp card;                         // the card shown (or sliding away)
    int pageNow = 0;                   // 0 none, 1 gains, 2 new totals
    int gamePage = 0;                  // the game's own box's (a card may be missing: pageNow 0)
    bool boxOpen = false;
    PageHold hold;
    Place place;
    UiLook::Sideways sideways{UiLook::Screen::LevelUp};
    OverlayClock::Ramp slide;          // the card's slide 0 .. 1 (GUI thread; on the overlay clock: Place::nowMs)
    qreal shownT = 0;                  // where the last paint had it (state: shown)
    QRectF drawnRect;
    bool isSliding = false;
};

#endif
