/*
    Duotone: Pick four's question and tutorial (GPL-3.0, same as melonDS). Card 2el81a6e,
    docs/EMULATOR_BATTLE_UI.md "Pick four team preview".

    The first time a save's player meets the team preview with more than four Pokemon to choose
    from (any battle: a Leader, the Elite Four, a VS battle), a card over the pick screen asks
    "Played VGC-style battles before?". Yes: the pick screen. No: a tutorial of four steps over
    the pick screen (a spotlight on what each step is about, a caption bar with Next and Skip),
    then the pick screen. Either answer is kept for the save (NewGameSetup::PickFourTaught, a play
    bit of the new-game settings: see takeAnswered); Settings > Game "Show the pick-four tutorial
    again" clears it (MenuOptions.cpp / SettingsPage, AppShell::applySetting).

    The team preview owns it (TeamPreview.h) and draws it over itself; while it is up every input
    is its own and the pick screen under it takes none. It knows nothing of the game: the team
    preview tells it when the screen opens and where the screen's parts are (Spots).

    Threads: as the team preview's (its owner's mutex held for every call): pad() on the emulator
    thread, paint() / press() / lift() / typeKey() on the GUI thread.
*/
#ifndef PICKLESSON_H
#define PICKLESSON_H

#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>

#include "types.h"

class PickLesson
{
public:
    // What the pick screen shows where, in window pixels (TeamPreview::spots), for the tutorial's
    // spotlights and the cards' places
    struct Spots
    {
        QRectF screen;      // the pick screen's card (the question and the caption bar sit in it)
        QRectF theirs;      // their team's cards (step 1)
        QRectF ours;        // our team's cards (step 2)
        QRectF leads;       // the example's leads (step 3: our first `leads` cards)
        QRectF bench;       // the example's bench (step 4: our next cards up to four)
        qreal scale = 1;    // the pick screen's canvas units -> window pixels
    };
    // What the words count (the team preview's numbers): leads 1 (a single) or 2, how many we
    // bring and how many each side has
    struct Counts
    {
        int leads = 2, bring = 4, ours = 6, theirs = 6;
    };

    // The pick screen just opened. `ask` = put the question up (the owner decides: more than
    // four to choose from and this save hasn't answered it).
    void open(bool ask, const Counts& counts);
    // The screen went, or a test's picks went in: down, nothing kept
    void close();
    bool up() const { return phase != Phase::Off; }
    bool tutorial() const { return phase == Phase::Tutorial; }
    // How many example picks the pick screen shows under the tutorial now: step 3 the leads,
    // step 4 four (the first places, in order), else none (the player's own picks show)
    int examplePicks() const;
    // Emulator thread: true once after the question was answered (either way): the app shell asks
    // for the save's play bit (NewGameSetup::PlayBitWrites, PickFourTaught), kept until written
    bool takeAnswered();

    // The controller (emulator thread): `edge` = buttons pressed since the last frame (bit 0 A,
    // 3 START, 4 Right, 5 Left: the DS's numbering, pressed = 1), when up
    void pad(melonDS::u32 edge);
    // A touch / click (window pixels), decided when lifted on the same button it went down on;
    // lift(-1, -1) = a lost touch
    void press(int x, int y);
    void lift(int x, int y);
    // The PC keyboard: Left / Right choose, Enter = the chosen button, Escape = Skip (tutorial).
    // true = taken (every key while up).
    bool typeKey(int qtKey);

    // What it says and where its cursor is, for the new look (TeamPreviewLook::PaintLesson draws it)...
    struct Says
    {
        int step, steps;    // 0: the question
        QString title, body, left, right, small;
        int focus;          // 0 the left button, 1 the right; -1: none shows
    };
    Says says() const;
    // ... and where that put its buttons (in the window, for taps)
    void placed(const QRectF& left, const QRectF& right, const Spots& spots);

    // Today's look, over the pick screen (the owner painted it first). keepRects false: a picture of another
    // size (a screenshot, the recorder): the tap areas stay the window's.
    void paint(QPainter& p, const Spots& spots, int winW, int winH, bool keepRects = true);
    // control port state.team_preview.lesson: phase, step, the words, the buttons' rects
    QJsonObject state() const;
    melonDS::u32 version() const { return ver; }

private:
    enum class Phase { Off, Question, Tutorial };
    static constexpr int Steps = 4;
    // the two buttons of the question (No, show me / Yes, I know it) and of the caption bar (Skip / Next)
    enum Button { Left = 0, Right = 1, None = -1 };

    void answer(bool knowsIt);
    void next();
    void skip();
    void activate(int button);
    int hit(int x, int y) const;
    QString title() const;   // the question's, or the step's
    QString body() const;
    QString leftLabel() const;
    QString rightLabel() const;
    QRectF spot(const Spots& sp) const;   // the step's spotlight
    void paintQuestion(QPainter& p, const Spots& sp, int winW, int winH);
    void paintStep(QPainter& p, const Spots& sp, int winW, int winH);

    Phase phase = Phase::Off;
    int stepNow = 0;           // the tutorial's step, 0-3
    Counts counts;
    bool answered = false;     // the question was answered, the owner not told yet (takeAnswered)
    int focus = Left;          // the controller's button (shown once the D-pad is used)
    bool padShown = false;
    int pressTarget = None;
    melonDS::u32 ver = 1;

    // the layout, in window pixels (set by paint)
    QRectF leftRect, rightRect, spotRect;
};

#endif
