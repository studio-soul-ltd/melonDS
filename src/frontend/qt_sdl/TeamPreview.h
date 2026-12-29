/*
    Duotone: Pick four's team preview screen (GPL-3.0, same as melonDS).

    Gym Leaders, the Elite Four and the Champion bring their whole team on the battle engine;
    both sides see each other's six and pick four, the first picked lead (docs/BATTLE_ENGINE.md
    "Engine 14: Pick four", "The team preview screen"). The engine's host waits at the battle's
    first wait, before command 1 (the game shows a black screen meanwhile), until the player's
    picks are in: IronEngine::TeamPreview gives what to show, IronEngine::SendTeamPreview takes
    the picks. Drawn by the battle panel over the whole window in the Duotone look.

    Screen B (card 2el81a6e, 2026-12-15): the Leader's name small over "Pick 4 to battle", the two
    rows of cards (the picks shown by the cards' badges alone), Auto-pick until four are picked and
    one button that counts down: "Pick N more" (not pressable), then Battle!. The first time a save
    meets it with more than four to choose from, Pick four's question and tutorial (PickLesson.h)
    come first, over it.

    Threads: every call is made with the battle panel's mutex held. update() and pad() run on the
    emulator thread, paint() / press() / lift() / typeKey() on the GUI thread.
*/
#ifndef TEAMPREVIEW_H
#define TEAMPREVIEW_H

#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <array>
#include <map>
#include <string>
#include <vector>

#include "IronEngine.h"
#include "LeaderStage.h"
#include "PickLesson.h"
#include "types.h"

namespace melonDS { class NDS; }
class CartLease;
class IronWorld;
class RomArt;

class TeamPreview
{
public:
    explicit TeamPreview(const OverlayClock& c) : stage(c) {}
    // Once: the game data reader's tables (GameData::Open: names, types, items, trainers, icons).
    void load(const std::string& romDir);
    // Emulator thread, before update(): what the new look reads the Leader's Gym with (LeaderStage.h)
    // (`playerState`: RouteDex::playerState; `world`: the player's world effects)
    void setStage(CartLease* cart, const QString& shaderDir, melonDS::u32 playerState, IronWorld* world) { stageCart = cart; stageShaders = shaderDir; stagePlayer = playerState; stageWorld = world; }
    // The co-op partner's overworld model: who stands there in a VS battle
    void setPartnerModel(int model) { partnerModel = model; }
    // Emulator thread, every frame: reads the engine's preview. true = what shows changed.
    // `taught` = this save has answered Pick four's question (NewGameSetup::PickFourTaught): a
    // new screen with more than four to choose from asks it otherwise.
    bool update(melonDS::NDS* nds, bool taught);
    bool shown() const { return info.status == 1; }
    // Emulator thread: the DS buttons (active low, bit 0 A ... 11 Y) while it's shown.
    // D-pad walks the cards, A picks / unpicks (theirs: their types), B takes the last pick out,
    // Y = Auto-pick, START = Battle!, L / R = their row / ours. The question / tutorial's while up.
    void pad(melonDS::u32 mask);
    // keepRects false: a picture of another size (a screenshot, the recorder): the tap areas stay
    // the window's
    void paint(QPainter& p, int winW, int winH, bool keepRects = true, bool rosa = false);
    // The new look's stage moves for as long as the page is up
    bool moving() const { return shown() && stage.moving(); }
    // A touch / click (window coordinates): decided when lifted on the same thing it went down on.
    void press(int x, int y);
    void lift(int x, int y);
    // The PC keyboard: Enter = Battle!; numberKey: 1-6 pick / unpick, 0 (Backspace) = undo. true = taken.
    bool typeKey(const QString& text, int qtKey);
    bool numberKey(int digit);
    // control port: state.team_preview, and team_preview_pick (hands the picks straight in)
    QJsonObject state() const;
    // (a test's picks close the question / tutorial too, without answering it for the save)
    QString testPick(const std::vector<int>& picks);
    melonDS::u32 version() const { return ver + lesson.version(); }
    // Pick four's question or tutorial is up (co-op: the partner's game says so while it waits)
    bool lessonUp() const { return shown() && lesson.up(); }
    // Emulator thread: true once after the question was answered: the shell asks for the save's
    // play bit (NewGameSetup::PlayBitWrites), which it keeps until it's written
    bool takeLessonAnswered() { return lesson.takeAnswered(); }

private:
    // what the controller is on: row 0 theirs, 1 ours, 2 the buttons (col 0 Auto-pick, 1 Battle!)
    struct Cursor { int row = 1, col = 0; };
    // what a touch is on (hit()); HitLesson / HitLost are a touch's, never a place on the screen:
    // it began on the question / tutorial (it ends there), it was lost (it acts on nothing)
    enum { HitLost = -3, HitLesson = -2, HitNone = -1, HitTheirs = 0, HitOurs = 10, HitAuto = 30, HitConfirm = 31 };

    void reset();
    int leads() const { return info.style == 0 ? 1 : 2; }
    int need() const { return int(std::min<unsigned>(info.pick, info.ourCount)); }
    bool complete() const { return int(picks.size()) == need(); }
    bool able(int i) const;   // our place i can be picked: neither fainted nor an Egg
    std::vector<int> firstAble(int n) const;   // our first n of those
    // the picks the cards show: the tutorial's example while it shows one, else the player's
    std::vector<int> shownPicks() const;
    PickLesson::Spots spots() const;   // where the tutorial's spotlights go
    void toggle(int i);       // pick / unpick our place i
    void undo();
    void autoFill();
    void confirm();
    void move(int dx, int dy);
    void activate();
    int hit(int x, int y) const;
    void act(int target);
    void keepCursorOnAButton();   // (Auto-pick goes once four are picked: the cursor moves to Battle!)
    QString title() const;     // the Leader's (or the VS partner's) name, small over the headline
    QString headline() const;  // "Pick 4 to battle"
    QString buttonText() const;   // "Pick N more" / "Battle!" / "Starting…"
    QString ourName(int i) const;
    QString speciesName(unsigned sp) const;
    static QImage icon(unsigned species);   // GameData's icons (one cache for every screen)
    static QImage itemIcon(unsigned item);
    static QImage typeIcon(int type);
    static bool typesOf(unsigned species, int& t1, int& t2);   // false = the tables don't know it
    static QString typeName(int t);
    void paintTheirCard(QPainter& p, int i, const QRectF& r);
    void paintOurCard(QPainter& p, int i, const QRectF& r, const std::vector<int>& shown);
    void paintTypesPopup(QPainter& p);
    void paintScreen(QPainter& p, int winW, int winH, bool keepRects, bool rosa);
    void paintLook(QPainter& p, int winW, int winH, const RomArt& art, bool keepRects, bool rosa);

    bool loaded = false;

    // ---- the battle's preview and the player's picks ----
    melonDS::NDS* nds = nullptr;
    IronEngine::Preview info;
    std::vector<int> picks;   // our party places in pick order
    bool sent = false;        // Confirm pressed: the picks are on their way to the host
    int popup = -1;           // their card whose types are shown (-1 none)
    Cursor cur;
    bool padShown = false;    // the highlight shows after the first D-pad / A press
    PickLesson lesson;        // Pick four's question and tutorial, over this screen
    melonDS::u32 prevPressed = 0;
    int repeatDir = 0, repeatFrames = 0;
    int pressTarget = HitNone;
    melonDS::u32 ver = 1;

    // ---- the new look's: the Leader in their Gym behind the window ----
    CartLease* stageCart = nullptr;
    IronWorld* stageWorld = nullptr;
    QString stageShaders;
    melonDS::u32 stagePlayer = 0;
    int partnerModel = 0;
    LeaderStage stage;

    // ---- the layout, in window pixels (set by paint) ----
    qreal scale = 1;
    QRectF theirRects[6], ourRects[6], autoRect, confirmRect, cardRect;   // (autoRect empty once four are picked)
    bool upright = false;
};

#endif
