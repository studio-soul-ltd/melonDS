/*
    Duotone: the dressing room (GPL-3.0, same as melonDS). A page of our own over the party screen
    (MenuParty.cpp "Dress up"); Duotone's docs/DRESS_UP.md "The room's screen", docs/MENUS.md "The
    dressing room".

    What it is made of, each behind its own header:
      DressingRoom.h       the rules: what is owned, what may be done, Undo, the save
      RoomPicture.h        the room itself, drawn off-screen by the engine library
      DressedFigure.h      the Pokemon in its outfit, its reflection, which prop is at a point
      DressingInterface.h  where the buttons are and how they look
    This file is the page: it turns touches, keys and the controller into changes, asks the rules for
    them, and says what they answered.

    One way in for every change (`wants`): the GUI thread's touches and the emulator thread's buttons
    only add to it; read() carries them out, on the emulator thread, in order. While the game is at its
    save (Answer::Busy) they wait there and are tried again the next frame.
*/
#include "MenuDressing.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <optional>

#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QPaintDevice>

#include "AppScreen.h"
#include "DressedFigure.h"
#include "DressingInterface.h"
#include "DressingRoom.h"
#include "DsRam.h"
#include "GameData.h"
#include "MenuGadgets.h"
#include "MenuScreens.h"
#include "MenuScroll.h"
#include "NDS.h"
#include "NDSCart.h"
#include "OverlayClock.h"
#include "RoomPicture.h"

using namespace melonDS;
using namespace MenuStyle;
using namespace DressingInterface;
using Answer = DressingRoom::Answer;

namespace
{
const int DegreesPerStep = 15, MostSteps = 3;     // the tilt (DressingRoom::tilt)
const int MostMoved = 31;                         // the furthest a prop goes from its point, along each of its axes
const int TurnMs = 420;                           // turning round
const int ResizeMs = 200;                         // so long after its last change the window's size may still be changing
const int FadeMs = 300;                           // the room coming up, once it is built
const int MessageMs = 3500;                       // how long something said stays
const int LookAgain = 30;                         // frames between two looks at the collection when nothing was done
const qreal StickSpeed = 42, StickRest = 0.2;     // pixels of the sprite a second at the rim; closer in than this it rests
const qreal FigurePixels = 8;                     // window pixels a sprite's pixel, in the design's
const qreal HeadRoom = 24;                        // pixels of the sprite left free over it, for a hat
const qreal NearFinger = 5, NearMouse = 1.5;      // how far beside a prop still takes hold of it, in the sprite's pixels

// The slots of each tab, and the prop whose picture stands for it (the engine's numbers: src/dressup/props.json)
struct TabFacts { int places[2]; int picture; };
const TabFacts Tabs[TabCount] = {
    {{DUO_OUTFIT_HEAD, -1}, 59},                             // Top Hat
    {{DUO_OUTFIT_FACE, -1}, 8},
    {{DUO_OUTFIT_EAR_LEFT, DUO_OUTFIT_EAR_RIGHT}, 5},
    {{DUO_OUTFIT_BODY, -1}, 37},
    {{DUO_OUTFIT_WAIST, -1}, 82},
    {{DUO_OUTFIT_HAND_LEFT, DUO_OUTFIT_HAND_RIGHT}, 12},
};

int TabOf(int slot)
{
    for (int i = 0; i < TabCount; i++) if (Tabs[i].places[0] == slot || Tabs[i].places[1] == slot) return i;
    return TabHead;
}
int OtherSlot(int slot)   // the other ear or hand (-1: there is one place only)
{
    const TabFacts& t = Tabs[TabOf(slot)];
    return t.places[1] < 0 ? -1 : t.places[0] == slot ? t.places[1] : t.places[0];
}

// What Open() was asked, taken by the page's opened(), which openOver calls at once (each window has its
// own emulator thread: they never see each other's)
struct Asked { u32 party = 0; int slot = -1; u32 playerState = 0; };
thread_local Asked asking;
}  // namespace

namespace Dressing
{
QString Open(MenuHost& host, u32 party, int slot, bool egg, u32 playerState)
{
    if (egg) return "An Egg can't be dressed.";
    asking = {party, slot, playerState};
    return host.openOver(ScreenId) ? QString() : QString("The dressing room can't open just now.");
}
}

class MenuDressing : public Menu
{
public:
    // ---- the emulator thread -------------------------------------------------------------------
    bool read(const MenuReader& r) override
    {
        auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr;
        if (!cart) return true;
        figure.setRom(cart->GetROM(), cart->GetROMLength());
        shelfPictures.setRom(cart->GetROM(), cart->GetROMLength());
        if (cart->GetROM() != picturesOf) { pictures.clear(); picturesOf = cart->GetROM(); }
        nds = r.nds;
        return true;
    }

    void opened() override
    {
        // (a screen under this one that asks again brings it back up as it was)
        asked = asking;
        room.close();
        stopPicture();
        state_ = Opening;
        wants.clear();
        grip = {};
        view = {};
        awaited = false;
        wentTo = -1;
        back = broken = false;
        turnedAt = roomSince = resizedAt = -1;
        askedSize = QSize();
        chosen = -1;
        tab = TabHead;
        focus = Target{Control::Tab, TabHead};
        padShown = nudging = false;
        said.clear();
        scroll.reset();
        clock.reset();   // (tick starts it: the shell's clock comes with the host)
        hand.start();
    }

    // (the rest of a frame, with the host at hand)
    void tick(MenuHost& h) override
    {
        startClock(h);
        if (state_ == Gone) { h.close(); return; }
        if (!nds) return;
        if (state_ == Opening && !open(h)) return;
        const QString saidBefore = said;
        if (carryOut() || ++sinceLook >= LookAgain) look(h);
        if (said != saidBefore) h.redraw();
        if (saidUntil && elapsed() > saidUntil) { saidUntil = 0; said.clear(); h.redraw(); }
    }

    void forgetGame() override
    {
        room.close();   // its Undo and its Pokemon are the game's before
        wants.clear();
        grip = {};
        state_ = Gone;
    }

    void cartGoes() override
    {
        forgetGame();
        figure.setRom(nullptr, 0);
        shelfPictures.setRom(nullptr, 0);
        pictures.clear();
        picturesOf = nullptr;
    }

    void hidden() override
    {
        room.close();
        stopPicture();
        state_ = Gone;
    }

    void pad(MenuHost& h, const MenuPad& p) override
    {
        if (!p.any()) return;
        padShown = true;
        h.redraw();
        if (nudging)
        {
            if (p.a || p.b) { nudging = false; letGo(); return; }
            if (p.dx || p.dy) { if (grab(chosen, Grip::Buttons)) moveBy(QPointF(p.dx, p.dy)); return; }
        }
        if (p.b) { h.close(); return; }
        if (p.l || p.r) { press(h, {Control::Turn}); return; }
        if (p.x) { press(h, {Control::Undo}); return; }
        if (p.y) { press(h, {Control::Hide}); return; }
        if (p.select) { press(h, {Control::Form}); return; }
        if (p.a) { press(h, focus); return; }
        if (p.dx || p.dy) step(p.dx, p.dy);
    }

    // The left stick moves the chosen prop (docs/CONTROLLER.md): this page takes it, so it isn't the D-pad's
    bool stick(MenuHost& h, float x, float y) override
    {
        moveWithStick(h, x, y);
        return true;
    }

    void moveWithStick(MenuHost& h, float x, float y)
    {
        const qint64 now = hand.nsecsElapsed();
        const qreal seconds = std::clamp((now - stickAt) / 1.0e9, 0.0, 0.05);
        stickAt = now;
        const qreal out = std::hypot(x, y);
        if (out < StickRest)
        {
            if (grip.by == Grip::Stick) letGo();
            return;
        }
        if (grip.by == Grip::Finger) return;
        padShown = true;
        if (chosen < 0) { if (grip.by != Grip::Stick) say(h, "Choose a prop first, then move it."); grip.by = Grip::Stick; return; }
        if (!grab(chosen, Grip::Stick)) { grip.by = Grip::Stick; return; }
        // (gently near the middle: a pixel at a time)
        const qreal push = std::min(1.0, (out - StickRest) / (1 - StickRest));
        moveBy(QPointF(x, y) / out * push * push * StickSpeed * seconds);
        h.redraw();
    }

    // ---- the GUI thread ------------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        startClock(h);
        const Layout l = MakeLayout(c, view.ownLook);
        const Shown s = shown();
        const int rows = (int(s.shelf.size()) + Layout::Columns - 1) / Layout::Columns;
        scroll.layout(l.row, Layout::Rows, rows);
        scroll.step();
        const RoomPicture::Answer a = pictureNow();
        if (roomSince < 0 && !a.image.isNull()) roomSince = elapsed();
        if (keep)
        {
            layout = l;
            targets = Targets(l, s, scroll);
            scaleShown = scaleFor(l);
            askPicture(p, c, l);
            painted = {a.pictures, a.status, moving(), figure.ok() ? figure.frameAt(false, step60()) : 0, figure.ok() ? figure.frameAt(true, step60()) : 0};
        }
        paintStage(p, c, h.theme(), l, a);
        Paint(p, c, h.theme(), l, s, scroll, padShown && !nudging ? std::optional<Target>(focus) : std::nullopt);
    }

    bool animating() override
    {
        // (after a turn or a new size once more, so that the room's picture is asked for at rest)
        if (turning() || painted.moving || scroll.moving() || (roomSince >= 0 && roomThere() < 1)) return true;
        if (const RoomPicture::Answer a = pictureNow(); a.pictures != painted.picture || a.status != painted.room) return true;
        return figure.ok() && (figure.frameAt(false, step60()) != painted.front || figure.frameAt(true, step60()) != painted.back);
    }

    void press(MenuHost& h, QPointF at) override
    {
        padShown = nudging = false;
        letGo();   // (whatever the D-pad or the stick held: a drag starts from where the prop is now)
        pressed = targetAt(at);
        if (pressed.is == Control::Figure || pressed.is == Control::None)
        {
            const int slot = slotAt(at, h.phone());
            if (slot < 0) return;
            choose(slot);
            awaited = false;
            if (grab(slot, Grip::Finger)) grip.from = at;
        }
        else if (layout.shelf.contains(at)) scroll.press(at, layout.shelf);
        h.redraw();
    }
    void drag(MenuHost& h, QPointF, QPointF to) override
    {
        if (grip.by == Grip::Finger) moveTo(grip.start + OutfitDraw::alongAxes(grip.at, (to - grip.from) / scaleShown));
        else if (!scroll.drag(to)) return;
        h.redraw();
    }
    void wheel(MenuHost& h, int steps) override { scroll.wheel(steps); h.redraw(); }
    void lift(MenuHost& h, QPointF, QPointF to) override
    {
        h.redraw();
        if (grip.by == Grip::Finger) { letGo(); return; }
        if (scroll.lift(to)) return;
        const Target up = targetAt(to);
        if (up == pressed && up.is != Control::Figure && up.is != Control::None)
        {
            focus = up;
            press(h, up);
        }
    }
    // (the prop stays where the finger had it: one Undo takes the drag back)
    void lost(MenuHost& h) override
    {
        if (grip.by == Grip::Finger) letGo();
        scroll.letGo();
        h.redraw();
    }
    bool key(MenuHost& h, int qtKey, const QString&) override
    {
        if (qtKey != Qt::Key_Escape) return false;
        if (nudging) { nudging = false; letGo(); h.redraw(); }
        else h.close();
        return true;
    }
    // 1 to 6: the tabs; Backspace: Undo
    bool numberKey(MenuHost& h, int digit) override
    {
        if (digit > TabCount) return false;
        const Target t = digit == 0 ? Target{Control::Undo} : Target{Control::Tab, digit - 1};
        if (digit) focus = t;
        press(h, t);
        return true;
    }

    // ---- control port --------------------------------------------------------------------------
    QJsonObject state() const override
    {
        QJsonArray where, props;
        for (const auto& [t, r] : targets) where.append(QJsonObject{{"is", Name(t.is)}, {"n", t.n}, {"rect", MenuGadgets::RectJson(r)}});
        const Shown s = shown();
        for (const Item& i : s.shelf) props.append(QJsonObject{{"prop", i.prop}, {"line", i.line}, {"on", i.on}, {"open", i.open}});
        const RoomPicture::Answer a = pictureNow();
        QJsonObject at;
        for (int slot = 0; slot < DUO_OUTFIT_SLOTS; slot++)
            if (const auto [ok, middle] = middleOf(slot); ok) at[QString::number(slot)] = QJsonArray{middle.x(), middle.y()};
        return QJsonObject{
            {"open", state_ == Open}, {"name", s.name}, {"side", back ? "back" : "front"}, {"turning", turning()}, {"step", double(step60())}, {"scrolling", scroll.moving()}, {"form", view.form},
            {"forms", int(room.forms().size())}, {"own_look", view.ownLook}, {"tab", TabNames[tab]}, {"chosen", chosen}, {"shelf", props},
            {"nothing", s.nothing}, {"title", s.title}, {"line", s.line}, {"count", s.count}, {"tilt", s.tilt}, {"can_undo", view.canUndo}, {"can_other", s.canOther},
            {"worn", Wardrobe::ToJson(view.outfit)}, {"waiting", int(wants.size())}, {"nudging", nudging}, {"pad", padShown},
            {"focus", QJsonObject{{"is", Name(focus.is)}, {"n", focus.n}}}, {"targets", where}, {"props_at", at}, {"pixel", scaleShown},
            {"room", QJsonObject{{"status", RoomPicture::Name(a.status)}, {"error", a.error}, {"gl", a.gl}, {"pictures", a.pictures}, {"there", roomThere()},
                                 {"draw_ms", a.drawMs}, {"turned", a.turned}, {"width", a.image.width()}, {"height", a.image.height()},
                                 {"drawn", QJsonArray{a.drawn.width(), a.drawn.height()}}, {"finest", a.finest}, {"built", roomsBuilt}}}};
    }
    QString act(MenuHost& h, const QJsonObject& command) override
    {
#ifndef IRON_RELEASE
        // (tests: the next picture can't be drawn, as after a driver's reset)
        if (command["act"].toString() == "break_picture") { broken = true; h.redraw(); return ""; }
#endif
        return "the dressing room is worked by taps, keys and buttons";
    }

private:
    // A slot not known yet: where the prop pressed before goes, which is still waiting
    static const int OnItsWay = -2;
    // One thing the player asked for, as it was pressed: what it changes is worked out when its turn comes
    // (carryOut), after those before it, so presses made while the game saves add up
    struct Want
    {
        enum What { Prop, TakeOff, Other, Move, LetGo, Tilt, Hide, Form, Everyday, Undo } what;
        int slot = -1;           // the chosen one then (-1: none), or OnItsWay
        int prop = -1;
        bool back = false;
        int x = 0, y = 0;        // Move: to; Tilt: x steps on; Prop: x the tab it was pressed on
    };
    // A prop held, by a finger, the stick or the D-pad: from where it lay then
    struct Grip
    {
        enum By { Nothing, Finger, Stick, Buttons } by = Nothing;
        int slot = -1;
        bool back = false, held = false;
        OutfitDraw::Placed at;
        QPointF start, now;      // its place then, and where it has been moved to (its point's own axes)
        QPointF from;            // the finger's first point
    };
    enum State { Opening, Open, Gone };

    // ---- opening and changing (emulator thread) -------------------------------------------------
    bool open(MenuHost& h)
    {
        const std::vector<DuoMon> mons = GameData::Party(nds, asked.party);
        if (asked.slot < 0 || asked.slot >= int(mons.size()) || !mons[size_t(asked.slot)].species) { state_ = Gone; return false; }
        mon = mons[size_t(asked.slot)];
        DressingRoom::Whereabouts where;
        where.playerState = asked.playerState;
        where.pocket = h.pocket();
        // (with a partner about, some of the player's Pokemon may be on their way: nobody is counted as gone)
        where.settled = MenuGadgets::Coop().phase == 0;
        const Answer answer = room.open(nds, mon, where);
        if (answer == Answer::Busy) { say(h, "The game is saving. One moment…"); return false; }
        if (answer != Answer::Done) { say(h, words(answer, {})); return false; }
        said.clear();
        saidUntil = 0;
        state_ = Open;
        shownForm = -1;
        startPicture(h);
        look(h);
        // the tab of something it wears, so there is something to see
        for (int slot = 0; slot < DUO_OUTFIT_SLOTS && chosen < 0; slot++) if (view.outfit.worn[slot].on) choose(slot);
        focus = Target{Control::Tab, tab};
        return true;
    }

    // What there is to show, after a change or a while
    void look(MenuHost& h)
    {
        sinceLook = 0;
        view = room.view(nds);
        if (view.form != shownForm) { shownForm = view.form; figure.set(mon, view.form); }
        figure.wear(view.outfit);
        if (chosen >= 0 && !view.outfit.worn[chosen].on) chosen = -1;
        if (grip.held && !view.outfit.worn[grip.slot].on) grip = {};
        h.redraw();
    }

    // The changes asked for, the oldest first, as far as the save takes them. True: something was done.
    bool carryOut()
    {
        bool any = false;
        while (!wants.empty())
        {
            Want w = wants.front();
            // (what the one before did: a move doesn't look at it)
            if (any && w.what != Want::Move && w.what != Want::LetGo) view = room.view(nds);
            const Answer answer = ask(w);
            if (answer != Answer::Done) tell(words(answer, w));
            if (answer == Answer::Busy) return any;
            wants.pop_front();
            any = true;
        }
        return any;
    }

    // (Done too when there was nothing to ask for, and the page said why itself)
    Answer ask(Want& w)
    {
        if (w.slot == OnItsWay) w.slot = wentTo;
        if (w.what == Want::Prop || w.what == Want::Other) wentTo = w.slot;   // (unless it goes elsewhere)
        switch (w.what)
        {
        case Want::Prop: return askProp(w);
        case Want::TakeOff: return room.takeOff(nds, w.slot);
        case Want::Other: return askOther(w);
        case Want::Move: return room.move(nds, w.slot, w.back, w.x, w.y);
        case Want::LetGo: room.letGo(); return Answer::Done;
        case Want::Tilt: return askTilt(w);
        case Want::Hide:
            if (w.slot >= 0) return room.hide(nds, w.slot, w.back, !place(w.slot, w.back).hidden);
            tell("Choose a prop first, then hide it.");
            return Answer::Done;
        case Want::Form: return askForm();
        case Want::Everyday: return room.likeEveryday(nds);
        case Want::Undo: return room.undo(nds);
        }
        return Answer::Refused;
    }

    // A prop pressed: on, and off again
    Answer askProp(const Want& w)
    {
        const auto wears = [&](int slot) { return slot >= 0 && view.outfit.worn[slot].on && view.outfit.worn[slot].prop == w.prop; };
        if (wears(w.slot)) return room.takeOff(nds, w.slot);
        for (int slot : Tabs[w.x].places) if (wears(slot)) return room.takeOff(nds, slot);
        return putOn(w.prop, -1);
    }

    // The chosen prop on the other ear or hand: a second one if the player has it, else this one moves over
    // and what is there comes here
    Answer askOther(Want& w)
    {
        const int to = w.slot >= 0 ? OtherSlot(w.slot) : -1;
        if (to < 0 || !view.outfit.worn[w.slot].on) return Answer::NothingThere;
        w.prop = view.outfit.worn[w.slot].prop;
        if (onBoth(w.slot))
        {
            tell(QString("%1: one is on each already.").arg(propName(w.prop)));
            return Answer::Done;
        }
        if (spare(w.prop)) return putOn(w.prop, to);
        const Answer answer = room.moveOver(nds, w.slot, to);
        if (answer == Answer::Done) arrived(to);
        return answer;
    }

    // Puts it on, and finds where: the slot that changed
    Answer putOn(int prop, int to)
    {
        const DuoOutfit before = view.outfit;
        const Answer answer = room.putOn(nds, prop, to);
        if (answer != Answer::Done) return answer;
        view = room.view(nds);
        for (int slot = 0; slot < DUO_OUTFIT_SLOTS; slot++)
        {
            const DuoWorn &now = view.outfit.worn[slot], &was = before.worn[slot];
            if (now.on && now.prop == prop && (!was.on || was.prop != now.prop)) arrived(slot);
        }
        return answer;
    }

    // The prop just put on or moved over is the one chosen, unless the player has chosen another since
    void arrived(int slot)
    {
        wentTo = slot;
        if (awaited) choose(slot);
    }

    Answer askTilt(const Want& w)
    {
        if (w.slot < 0)
        {
            tell("Choose a prop first, then tilt it.");
            return Answer::Done;
        }
        const int steps = place(w.slot, w.back).tilt + w.x;
        if (std::abs(steps) <= MostSteps) return room.tilt(nds, w.slot, w.back, steps);
        tell(QString::fromUtf8("%1° is as far as it tilts.").arg(MostSteps * DegreesPerStep));
        return Answer::Done;
    }

    // Its next form
    Answer askForm()
    {
        const std::vector<int>& all = room.forms();
        if (all.size() < 2)
        {
            tell(QString("%1 has one form to dress.").arg(name()));
            return Answer::Done;
        }
        const size_t at = size_t(std::find(all.begin(), all.end(), view.form) - all.begin());
        return room.choose(all[(at + 1) % all.size()]);
    }

    // ---- what is said ---------------------------------------------------------------------------
    QString words(Answer answer, const Want& w) const
    {
        const QString prop = w.prop >= 0 ? propName(w.prop) : QString("It");
        switch (answer)
        {
        case Answer::Busy: return "The game is saving. One moment…";
        case Answer::NoWardrobe: return "There is no saved game to keep outfits in yet.";
        case Answer::Egg: return "An Egg can't be dressed.";
        case Answer::NoPlace: return QString("%1 has no place on %2.").arg(prop, name());
        case Answer::NotOwned: return QString("%1 isn't yours any more.").arg(prop);
        case Answer::AllWorn: return QString("%1: all worn. Take one off first.").arg(prop);
        case Answer::NothingThere: return w.what == Want::Undo ? QString("Nothing to undo.") : QString("There is nothing on there.");
        case Answer::Full: return "64 Pokémon are dressed, the most there can be. Undress one first.";
        case Answer::Done:
        case Answer::Refused: break;
        }
        return "That can't be done.";
    }
    void tell(const QString& line)
    {
        said = line;
        saidUntil = elapsed() + MessageMs;
    }
    void say(MenuHost& h, const QString& line)
    {
        tell(line);
        h.redraw();
    }

    // ---- what the player does (both threads) ------------------------------------------------------
    void press(MenuHost& h, const Target& t)
    {
        if (t.is == Control::Back) { h.close(); return; }
        if (state_ != Open) return;
        letGo();
        h.redraw();
        said.clear();
        saidUntil = 0;
        switch (t.is)
        {
        case Control::Tab: showTab(t.n); break;
        case Control::Prop:
            if (const auto all = shelf(); t.n >= 0 && t.n < int(all.size())) want(Want::Prop, all[size_t(t.n)]->id, tab);
            break;
        case Control::TakeOff: want(Want::TakeOff); break;
        case Control::Other: want(Want::Other); break;
        case Control::TiltLeft:
        case Control::TiltRight: want(Want::Tilt, -1, t.is == Control::TiltRight ? 1 : -1); break;
        case Control::Hide: want(Want::Hide); break;
        case Control::Undo: want(Want::Undo); break;
        case Control::Turn: turn(); break;
        case Control::Form: want(Want::Form); break;
        case Control::Everyday: want(Want::Everyday); break;
        case Control::Figure:
            if (chosen < 0) say(h, "Choose a prop first, then move it.");
            else if (place(chosen, back).hidden) say(h, "It is hidden from here. Show it first.");
            else nudging = true;
            break;
        case Control::Back:
        case Control::None: break;
        }
    }

    void want(Want::What what, int prop = -1, int x = 0)
    {
        const auto brings = [](Want::What w) { return w == Want::Prop || w == Want::Other; };
        const bool onItsWay = awaited && std::any_of(wants.begin(), wants.end(), [&](const Want& w) { return brings(w.what); });
        wants.push_back({what, onItsWay ? OnItsWay : chosen, prop, back, x});
        if (brings(what)) awaited = true;
    }

    void showTab(int n)
    {
        if (n == tab) return;
        tab = n;
        scroll.reset();
        awaited = false;
        chosen = -1;
        for (int slot : Tabs[tab].places) if (slot >= 0 && chosen < 0 && view.outfit.worn[slot].on) chosen = slot;
    }
    void choose(int slot)
    {
        if (TabOf(slot) != tab) { tab = TabOf(slot); scroll.reset(); }
        chosen = slot;
    }

    void turn()
    {
        nudging = false;
        back = !back;
        turnedAt = elapsed();
    }

    // The focus one step on: inside the shelf from tile to tile, else to the nearest thing that way
    void step(int dx, int dy)
    {
        if (focus.is == Control::Prop)
        {
            const int n = focus.n + dx + dy * Layout::Columns, size = int(shelf().size());
            const bool sameRow = dx == 0 || (n >= 0 && n / Layout::Columns == focus.n / Layout::Columns);
            if (sameRow && n >= 0 && n < size) { focus.n = n; scroll.show(n / Layout::Columns); return; }
        }
        std::vector<QRectF> rects;
        int from = -1;
        for (const auto& [t, r] : targets) { if (t == focus) from = int(rects.size()); rects.push_back(r); }
        const int to = MenuGadgets::Navigate(rects, from, dx, dy);
        if (to < 0 || to >= int(targets.size())) return;
        focus = targets[size_t(to)].first;
        if (focus.is == Control::Tab) showTab(focus.n);
    }

    // ---- moving a prop ----------------------------------------------------------------------------
    const DuoOutfitPlace& place(int slot, bool onBack) const { return onBack ? view.outfit.worn[slot].back : view.outfit.worn[slot].front; }

    // Takes hold of the prop in `slot` (kept hold of, if it is already held by the same). False: it isn't to be
    // seen here.
    bool grab(int slot, Grip::By by)
    {
        if (grip.held && grip.by == by && grip.slot == slot && grip.back == back) return true;
        letGo();
        const auto at = slot >= 0 && !turning() ? figure.placed(slot, back, step60()) : std::nullopt;
        if (!at) return false;
        const DuoOutfitPlace& lies = place(slot, back);
        QPointF now(lies.x, lies.y);
        for (const Want& w : wants) if (w.what == Want::Move && w.slot == slot && w.back == back) now = QPointF(w.x, w.y);   // (on its way there)
        grip = {by, slot, back, true, *at, now, now, {}};
        return true;
    }
    // The prop held moves on by so many of the sprite's pixels. (Kept inside its bounds as it goes: a stick
    // held against the edge comes back at once.)
    void moveBy(const QPointF& more) { if (grip.held) moveTo(grip.now + OutfitDraw::alongAxes(grip.at, more)); }
    // ... to this place from its point, as far as it goes
    void moveTo(const QPointF& to)
    {
        if (!grip.held) return;
        const qreal most = MostMoved;
        grip.now = QPointF(std::clamp(to.x(), -most, most), std::clamp(to.y(), -most, most));
        const int x = int(std::lround(grip.now.x())), y = int(std::lround(grip.now.y()));
        // (one move waiting is enough: the newest)
        if (!wants.empty() && wants.back().what == Want::Move && wants.back().slot == grip.slot) wants.pop_back();
        wants.push_back({Want::Move, grip.slot, -1, grip.back, x, y});
    }
    void letGo()
    {
        if (grip.held) wants.push_back({Want::LetGo});
        grip = {};
    }

    // ---- what is shown ------------------------------------------------------------------------------
    QString name() const { return mon.nicknamed ? GameData::Name(mon.nickname, 12) : GameData::SpeciesName(mon.species); }
    QString propName(int id) const
    {
        for (const DressingRoom::Prop& p : view.props) if (p.id == id) return p.name;
        return "It";
    }
    int spare(int id) const
    {
        for (const DressingRoom::Prop& p : view.props) if (p.id == id) return p.spare;
        return 0;
    }
    // The other ear or hand has the same prop
    bool onBoth(int slot) const
    {
        const int other = OtherSlot(slot);
        return other >= 0 && view.outfit.worn[other].on && view.outfit.worn[other].prop == view.outfit.worn[slot].prop;
    }
    // The props of this tab, those that can be worn first
    std::vector<const DressingRoom::Prop*> shelf() const
    {
        std::vector<const DressingRoom::Prop*> out;
        for (const DressingRoom::Prop& p : view.props)
            for (int slot : Tabs[tab].places) if (slot >= 0 && shelfPictures.fits(p.id, slot)) { out.push_back(&p); break; }
        std::stable_partition(out.begin(), out.end(), [](const DressingRoom::Prop* p) { return p->places != 0; });
        return out;
    }

    Shown shown() const
    {
        Shown s;
        s.name = name();
        s.side = back ? "Seen from the back" : "Seen from the front";
        const std::vector<int>& forms = room.forms();
        if (forms.size() > 1) s.form = view.form == forms.front() ? (padShown ? "Select: its Mega form" : "Tap for its Mega form") : forms.size() > 2 ? QString("Mega form %1").arg(std::find(forms.begin(), forms.end(), view.form) - forms.begin()) : QString("Its Mega form");
        s.everyday = view.ownLook;
        int on = 0;
        for (int slot = 0; slot < DUO_OUTFIT_SLOTS; slot++)
            if (view.outfit.worn[slot].on) { on++; s.tabOn[size_t(TabOf(slot))] = true; }
        s.count = on == 0 ? QString("Nothing on") : on == 1 ? QString("1 prop on") : QString("%1 props on").arg(on);
        s.tab = tab;
        for (int i = 0; i < TabCount; i++) s.tabPictures[size_t(i)] = pictureOf(Tabs[i].picture);
        for (const DressingRoom::Prop* p : shelf())
        {
            bool worn = false;
            for (int slot : Tabs[tab].places) worn = worn || (slot >= 0 && view.outfit.worn[slot].on && view.outfit.worn[slot].prop == p->id);
            s.shelf.push_back({p->id, pictureOf(p->id), worn ? QString("Worn") : p->places == 0 ? QString("No place") : QString("%1 free").arg(p->spare), worn, p->putOn == Answer::Done});
        }
        s.nothing = state_ != Open ? QString() : view.ownsNothing ? QString("You have no props yet. You find them as you play.") : QString("You have nothing for here yet.");
        s.canUndo = view.canUndo;
        if (chosen >= 0 && view.outfit.worn[chosen].on)
        {
            const DuoWorn& worn = view.outfit.worn[chosen];
            const DuoOutfitPlace& at = place(chosen, back);
            const bool unseen = view.unseen & (1 << chosen);
            s.chosen = pictureOf(worn.prop);
            s.title = propName(worn.prop);
            s.line = unseen ? "No place on this form" : at.hidden ? "Hidden from here" : nudging ? "D-pad moves it, A when done" : padShown ? "The stick moves it" : "Drag it to move it";
            s.takeOff = true;
            const bool second = spare(worn.prop) || onBoth(chosen);   // (one for each)
            if (OtherSlot(chosen) >= 0 && (view.places & (1 << OtherSlot(chosen))))
                s.other = TabOf(chosen) == TabEars ? (second ? "Both ears" : "Other ear") : (second ? "Both hands" : "Other hand");
            s.canOther = !onBoth(chosen);
            s.canChange = !at.hidden && !unseen;
            s.canHide = !unseen;
            s.hidden = at.hidden;
            s.tilt = at.tilt * DegreesPerStep;
        }
        else s.line = view.open == Answer::Full ? QString("64 Pokémon are dressed, the most there can be. Undress one first.") : QString("Tap a prop to put it on.");
        if (!said.isEmpty()) { s.title.clear(); s.line = said; s.other.clear(); s.takeOff = false; s.chosen = QImage(); }
        return s;
    }

    // ---- the picture ----------------------------------------------------------------------------------
    // What moves here goes by the shell's clock (OverlayClock.h): right in a video however slowly the game runs
    void startClock(MenuHost& h)
    {
        if (clock || !h.shell()) return;
        clock.emplace(h.shell()->clock());
        clock->start();
    }
    qint64 elapsed() const { return clock ? clock->elapsed() : 0; }
    long long step60() const { return elapsed() * 60 / 1000; }
    bool turning() const { return turnedAt >= 0 && elapsed() - turnedAt < TurnMs; }
    // The room's picture changes from paint to paint
    bool moving() const { return turning() || (resizedAt >= 0 && elapsed() - resizedAt < ResizeMs); }
    // How far the room has come up: 0 not built yet .. 1 there
    qreal roomThere() const { return roomSince < 0 ? 0 : std::min(1.0, qreal(elapsed() - roomSince) / FadeMs); }
    // How far round it is seen, eased: 0 the front .. 1 the back
    qreal turned() const
    {
        const qreal to = back ? 1 : 0;
        if (!turning()) return to;
        const qreal t = qreal(elapsed() - turnedAt) / TurnMs, eased = t * t * (3 - 2 * t);
        return back ? eased : 1 - eased;
    }
    // Window pixels a sprite's pixel, the same whatever it wears
    qreal scaleFor(const Layout& l) const
    {
        const QRect box = figure.box();
        const qreal most = FigurePixels * l.s;
        if (!figure.ok() || box.isEmpty()) return most;
        const qreal tall = (l.feet.y() - l.window.top() - 16 * l.s) / (std::max(1, -box.top()) + HeadRoom);
        const qreal wide = l.stage.width() * 0.96 / box.width();
        return std::max<qreal>(0.5, std::min({most, tall, wide}));
    }

    void startPicture(MenuHost& h)
    {
        if (link) return;
        DuoRomLease* rom = h.cartLease();
        if (!rom) return;
        if (built && duo_rom_lease_same(built->rom, rom)) duo_rom_lease_drop(rom);   // (the last visit's, of this cart)
        else
        {
            built = std::make_shared<RoomPicture::Built>(rom);
            roomsBuilt++;
        }
        link = std::make_shared<RoomPicture::Link>(built, QDir::cleanPath(QString::fromStdString(h.dataDir()) + "/../shaders"));
        RoomPicture::Start(link);
    }
    void stopPicture()
    {
        if (!link) return;
        {
            QMutexLocker g(&link->lock);
            link->ask.stop = true;
            if (link->answer.status == RoomPicture::Status::Failed) built.reset();   // (the next visit tries afresh)
        }
        link.reset();   // (the view frees itself; it holds its own share of the link)
    }
    RoomPicture::Answer pictureNow() const
    {
        if (!link) return {};
        QMutexLocker g(&link->lock);
        return link->answer;
    }
    void askPicture(const QPainter& p, const Canvas& c, const Layout& l)
    {
        if (!link) return;
        const qreal ratio = p.device() ? p.device()->devicePixelRatioF() : 1.0;
        RoomPicture::Ask ask;
        ask.pixels = (c.screen.size() * ratio).toSize();
        ask.feet = QPointF((l.feet.x() - c.screen.left()) / c.screen.width(), (l.feet.y() - c.screen.top()) / c.screen.height());
        ask.zoom = broken ? std::numeric_limits<float>::quiet_NaN() : float(l.zoom);
        ask.turned = float(turned());
        if (!askedSize.isEmpty() && ask.pixels != askedSize) resizedAt = elapsed();
        askedSize = ask.pixels;
        ask.moving = moving();
        QMutexLocker g(&link->lock);
        link->ask = ask;
    }

    // The room, and the Pokemon in it
    void paintStage(QPainter& p, const Canvas& c, const Theme& t, const Layout& l, const RoomPicture::Answer& a)
    {
        const auto inWindow = [&](const QPointF& share) { return QPointF(c.screen.left() + share.x() * c.screen.width(), c.screen.top() + share.y() * c.screen.height()); };
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(c.screen, t.edge);
        QPointF feet = l.feet;
        const long long at = step60();
        const qreal round = a.image.isNull() ? turned() : qreal(a.turned);   // (as the room's picture has it: they turn together)
        const bool seenBack = round > 0.5;
        const qreal width = turning() || std::abs(round - (back ? 1 : 0)) > 0.001 ? std::max(0.06, std::abs(std::cos(round * M_PI))) : 1;
        const qreal there = roomThere();
        if (there < 1 || a.image.isNull()) paintBare(p, t, l);
        if (!a.image.isNull())
        {
            p.setOpacity(there);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawImage(c.screen, a.image);
            feet = inWindow(a.feet);
            QPolygonF glass;
            for (const QPointF& corner : a.glass) glass << inWindow(corner);
            figure.paintReflection(p, glass, inWindow(a.mirroredFeet), scaleFor(l) * a.mirroredSize, !seenBack, at, width);
            PaintGlass(p, t, glass);
            p.setOpacity(1);
        }
        const qreal k = scaleFor(l);
        p.translate(feet);
        p.scale(k, k);
        figure.paintShadow(p, seenBack, width);
        figure.paint(p, seenBack, at, width);
        if (chosen >= 0 && width == 1) figure.paintOutline(p, chosen, seenBack, at, t.youLight, 0.5);
        p.restore();
    }

    // Without its picture (still being built, or no OpenGL here): a floor to stand on
    void paintBare(QPainter& p, const Theme& t, const Layout& l)
    {
        p.fillRect(l.window, t.surface);
        p.setPen(QPen(t.frame, 3 * l.s));
        p.setBrush(t.surfaceBand);
        p.drawEllipse(l.feet, 370 * l.s, 72 * l.s);
    }

    Target targetAt(const QPointF& at) const
    {
        for (const auto& [t, r] : targets) if (r.contains(at)) return t;
        return {};
    }
    int slotAt(const QPointF& at, bool finger)
    {
        if (turning() || layout.panel.contains(at)) return -1;
        return figure.slotAt((at - layout.feet) / scaleShown, back, step60(), finger ? NearFinger : NearMouse);
    }
    // The middle of the prop in `slot` in the window (tests take hold of it there)
    std::pair<bool, QPointF> middleOf(int slot) const
    {
        const auto at = figure.placed(slot, back, step60());
        if (!at) return {false, {}};
        return {true, layout.feet + at->at.map(QRectF(at->picture.rect()).center()) * scaleShown};
    }
    const QImage& pictureOf(int prop) const
    {
        static const QImage none;
        if (!picturesOf) return none;   // (painted before the first read())
        auto [kept, fresh] = pictures.try_emplace(prop);
        if (fresh) kept->second = shelfPictures.picture(prop);
        return kept->second;
    }

    NDS* nds = nullptr;
    Asked asked;
    State state_ = Gone;
    DressingRoom room;
    DressingRoom::View view;
    DuoMon mon{};
    std::deque<Want> wants;
    int sinceLook = 0, shownForm = -1;
    bool awaited = false;            // the prop pressed last is to be the chosen one, once it is on
    int wentTo = -1;                 // the slot it went to

    int tab = TabHead, chosen = -1;  // chosen: a slot (-1: none)
    bool back = false;               // the side seen
    qint64 turnedAt = -1;
    qint64 roomSince = -1;           // when the room's first picture was there
    qint64 resizedAt = -1;           // when the window's size last changed
    QSize askedSize;                 // the size the picture was last asked for in
    Grip grip;
    bool nudging = false;            // the D-pad moves the prop
    qint64 stickAt = 0;
    Target focus, pressed;
    bool padShown = false;           // the controller or the keys were used last
    QString said;
    qint64 saidUntil = 0;

    mutable DressedFigure figure;    // (it keeps the frames it has dressed)
    mutable OutfitDraw shelfPictures;
    mutable std::map<int, QImage> pictures;   // by prop id, of this ROM
    const u8* picturesOf = nullptr;
    std::shared_ptr<RoomPicture::Built> built;   // kept from visit to visit, until another cart is in
    int roomsBuilt = 0;
    bool broken = false;             // a test's (act)
    std::shared_ptr<RoomPicture::Link> link;
    MenuScroll scroll;
    std::optional<OverlayClock::Timer> clock;   // since it opened, once the shell is known (startClock)
    QElapsedTimer hand;              // real time: how long the stick was held out, not an animation
    // the window's last paint
    Layout layout;
    std::vector<std::pair<Target, QRectF>> targets;
    qreal scaleShown = 1;
    struct { int picture = 0; RoomPicture::Status room{}; bool moving = false; int front = 0, back = 0; } painted;
};

DUO_MENU_SCREEN(Dressing::ScreenId, "dressing", MenuDressing);
