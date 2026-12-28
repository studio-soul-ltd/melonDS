/*
    Duotone: talking to the follower Pokemon (GPL-3.0, same as melonDS). Duotone's
    docs/FOLLOWERS_PLAN.md "Built: talking".

    The party's first Pokemon walks behind the player (the game's side: src/code/follower, build
    switch `followers`), and in co-op the friend's behind them ("Built: co-op": FollowerCoop.h carries it).
    The game says through the IRONFOLW mailbox where each stands and, while the player talks to one, what it feels. The line itself stands in the game's own message box, which
    TextUI draws. Here:
      - the portrait: its face with that feeling, on a card of the Duotone look at the end of the
        message box, on the map's side of it. The pictures are the ROM's duo/portraits.bin (Duotone's
        tools/followers/portraits.py says what is in it). A Pokemon without a picture for the feeling
        has no card at all;
      - the tap: a tap on either Pokemon while it is next to the player (it runs off now and then) and they
        are free, no touch screen over it, asks the game for the talk (tapAsked, tapWho), which starts it as A would. Where the two overlap it is
        the one whose middle is nearer.

    A game without followers has no such mailbox: then nothing of this shows, nor its row in the
    Options (known()).

    An App screen at place 8a of the shell's list, just in front of the text box.
    Threads: frame() on the emulator thread, the rest on the GUI thread, all with the shell's
    mutex held.
*/
#ifndef FOLLOWERCARD_H
#define FOLLOWERCARD_H

#include <array>
#include <optional>

#include <QImage>
#include <QRectF>

#include "AppScreen.h"
#include "DsRam.h"
#include "IRONFOLW_reader.h"

class TextUI;

class FollowerCard : public AppScreen
{
public:
    FollowerCard(AppShellHost& host, TextUI& text) : host(host), text(text) {}
    const char* name() const override { return "follower"; }

    void frame(const AppFrame& f) override;
    // Its name, or its nickname. `party`: the party's address in main RAM. Emulator thread
    QString called(melonDS::NDS* nds, melonDS::u32 party) const;
    bool known() const { return mailbox.box != 0; }   // this game has followers
    // The game's IRONFOLW mailbox as of the last frame() (FollowerCoop reads and writes it too)
    const MovingMailbox& gameSide() const { return mailbox; }

    bool visible() const override { return with != WhoNobody || tappable(own) || tappable(friends); }
    melonDS::u32 version() const override { return ver; }
    void beginPaint(const AppView& v) override { if (v.keeps()) topScreen = v.topScreenShown ? std::optional<QTransform>(v.topScreen) : std::nullopt; }
    void paint(QPainter& p, const AppView& v) override;
    void dsLayout(const AppDsLayout& l) override { topAlone = l.topAlone(); }
    bool wantsPoint(QPoint at) const override { return tapped(at) != WhoNobody; }
    bool press(QPoint at) override;

    // control port: state.follower {known, state (FollowerState), talking, species, form, feeling,
    // personality, situation, line, talks, portrait (its card shows), card, tap (where a tap on it counts), both
    // [x, y, w, h] in the window, or [] for none, doing (FollowerDoing: what it does by itself), place [east, south] (tiles
    // from the player), search_time (its last look for a way: 64 cycles of the DS a count), with (FollowerWho: whose line is
    // up), talk_species (its own), answers (FollowerWho: whose talk A would start), theirs {state (TheirsState), place, tap}: the
    // co-op friend's}. feeling to line are of the talk with either
    QJsonObject state() const override;

private:
    // One of the two there can be, as the game says it.
    struct OnMap { bool out = false; float east = 0, up = 0, south = 0; };   // from the player, in tiles
    enum Who : int { WhoNobody = IronMailbox::Folw::WhoNobody, WhoMine = IronMailbox::Folw::WhoMine, WhoTheirs = IronMailbox::Folw::WhoTheirs };

    bool tappable(const OnMap& one) const;   // it is there, in plain sight, next to the player, and they are free to talk to it
    QRectF tapArea(const OnMap& one) const;  // window pixels; empty = none
    Who tapped(QPoint at) const;             // whom a tap there means

    AppShellHost& host;
    TextUI& text;

    MovingMailbox mailbox {30, 10};      // IRONFOLW: a look every half second, every 10th over all of RAM

    // what it says (IRONFOLW.json)
    int status = 0, species = 0, form = 0, slot = 0, feeling = 0, personality = 0, situation = 0, line = 0, talks = 0;
    int doing = 0, searchTime = 0, answers = 0, theirsStatus = IronMailbox::Folw::TheirsNobody;
    int talkSpecies = 0;                 // the one talked to
    int with = WhoNobody;                // whose line is up
    OnMap own, friends;
    int asked = WhoNobody;               // tapped: asked of the game at the next frame

    QImage face;                         // its portrait now; null = none
    melonDS::u32 ver = 0;
    std::optional<QTransform> topScreen; // the last window paint's: DS top-screen pixels -> window
    bool topAlone = false;               // nothing of the DS lies over the top screen: with the touch screen up a tap is that screen's
    QRectF card;                         // the card as last painted in the window
};

#endif
