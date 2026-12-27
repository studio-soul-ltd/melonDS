#ifndef STATTRAINING_H
#define STATTRAINING_H
// Duotone: EV training mini-games, one per stat, drawn over the game (outside battle).
// Open with T or Select + R. Pick a party Pokemon, pick a stat's mini-game, play; a good
// score adds EVs to that Pokemon in the game's RAM (every copy of the party, through the game
// data reader's record edits: GameData.h, duo_record_set_evs).
//
// The map goes on under it, and the game decrypts a record where it lies to read a value of it (the
// follower's code reads the lead's on every frame): now and then a frame shows it half open. So the
// party is read and written only on a frame that shows the one in play whole (InPlay, wholeParty).

#include <array>
#include <functional>
#include <atomic>
#include <set>
#include <utility>
#include <map>
#include <string>
#include <vector>
#include <QImage>
#include <QPainter>
#include "types.h"

class QJsonObject;

namespace melonDS { class NDS; }

class StatTraining
{
public:
    // The party the game plays with: its field's player state, the game's own stamp of the whole party
    // (CoopSession::partyStamp), and whether affixes count in this game.
    struct InPlay { melonDS::u32 playerState = 0, stamp = 0; bool affixesOn = true; };

    bool active() const { return phase != Off; }
    // tests only: see StatTraining.cpp
    int boostParty(melonDS::NDS* nds, int level, int lead = 0);
    void requestToggle() { toggleReq = true; }
    // Emulator thread, once per frame. Opens on request / Select+R (not in battle), on the next frame
    // that shows the party whole; while active it uses the DS buttons in `mask` and returns true (the
    // game gets no input).
    bool update(melonDS::NDS* nds, melonDS::u32 mask, bool inBattle, const InPlay& inPlay);
    void paint(QPainter& p, int w, int h);
    // Touch / mouse (GUI thread): every finger that is down, (id, window position). Each
    // screen's targets turn them into DS buttons: tap a Pokemon or a stat to pick it, Start,
    // the X to go back, and in the games left/right halves, a direction from the centre or
    // anywhere. New touches last at least 3 frames, so quick taps count.
    void touch(const std::vector<std::pair<int, QPointF>>& points);
    // tests (the control port's stat_training; tools/debug/stat_training.py): DS buttons held for
    // the overlay as a controller holds them (the control port's own presses reach the DS after the
    // overlay has read the buttons), for `frames` frames (0 = until changed); and what the game shows
    void testHold(melonDS::u32 buttons, int frames) { testHeld = buttons; testFrames = frames; }
    QJsonObject controlState() const;
    void testHalfOpen(bool on) { testOpen = on; }   // tests: every frame shows the party half open

    // a party Pokemon as the mini-games use it (from the game data reader's DuoMon)
    struct Mon
    {
        melonDS::u32 pid = 0;
        int species = 0, level = 0, nature = 0, item = 0;
        int evs[6] = {}, ivs[6] = {}, stats[6] = {};   // HP, Atk, Def, Spe, SpA, SpD
        int shown[6] = {};                             // the stats as the battle has them, the affixes in
        QString nickname;                              // empty: not nicknamed
    };

private:
    enum Phase { Off, PickMon, PickStat, Intro, Play, Giving, Result };   // Giving: the EVs wait for a whole party

    // The records of the party in play, one after another; empty = this frame doesn't show it whole.
    std::vector<melonDS::u8> wholeParty(melonDS::NDS* nds, const InPlay& inPlay) const;
    void open(melonDS::NDS* nds, const InPlay& inPlay);
    void startGame();
    void tune();                // difficulty from the Pokemon's stat and held item
    void tickGame(melonDS::u32 pressed, melonDS::u32 held);
    void finishGame();          // the score's EVs: how many this Pokemon can take
    void give(melonDS::NDS* nds, const InPlay& inPlay);
    bool addEvs(melonDS::NDS* nds, melonDS::u32 played);
    void paintGame(QPainter& p, const QRect& area);
    // The playing Pokemon's PC icon centred on `c`, about `size` pixels (whole-pixel scale),
    // animated like the game's icons. False if there is no icon (then draw something else).
    bool drawIcon(QPainter& p, QPointF c, qreal size, float bounce = 0);
    float rnd();

    Phase phase = Off;
    // touch (written on the GUI thread, read in update())
    std::atomic<melonDS::u32> touchHeld {0}, touchLatch {0};
    std::atomic<int> pickReq {-1};          // row / tile tapped (with A)
    std::set<int> touchIds;                 // fingers seen (GUI thread)
    melonDS::u32 latchHeld = 0;
    std::atomic<melonDS::u32> testHeld {0};   // tests: testHold
    std::atomic<int> testFrames {0};
    int latchFrames = 0;
    // tap targets of the last paint (GUI thread)
    QRect closeRect, startRect, playRect;
    std::vector<QRect> pickRects;
    melonDS::u32 touchButtons(QPointF pt, bool fresh, int* pick) const;
    bool toggleReq = false;
    bool opening = false;       // asked for, waiting for a whole party
    int waited = 0;             // frames without one (opening, Giving)
    std::atomic<bool> testOpen {false};
    melonDS::u32 lastMask = 0xFFF;
    melonDS::u32 frameCount = 0;
    std::vector<Mon> party;
    int monCursor = 0, statCursor = 0;
    int stat = 0;               // EV index: 0 HP, 1 Atk, 2 Def, 3 Spe, 4 SpA, 5 SpD
    melonDS::u32 seed = 1;

    // game state
    int t = 0, round = 0, flash = 0;
    float pos = 0.5f, vel = 0, wind = 0, score = 0, scoreMax = 1;
    int hits = 0, count = 0, lastSide = -1, feedback = 0, feedbackTimer = 0;
    std::vector<int> seq;       // Focus: the sequence; Guard: attack directions
    int seqShown = 0, seqInput = 0;
    bool showing = false, waiting = false;
    std::vector<int> beatJudged;
    int pct = 0, toGive = 0, gained = 0;
    // difficulty: 0 (a low stat) .. 1 (a very high stat and a Power item / Macho Brace)
    float diff = 0;
    int statValue = 0, shownValue = 0;   // what sets the difficulty (an affix never makes it harder); what it says
    bool itemHarder = false;
    float windAccel = 0, windMax = 0, zoneStart = 0, zoneEnd = 0;   // Endurance
    float powerSpeed = 1, powerTol = 0.22f;                          // Power Strike
    int guardStart = 56, guardMin = 22;                              // Guard (frames to react)
    int sprintTarget = 60;                                           // Sprint (presses for 100%)
    int focusShow = 34, focusExtra = 0;                              // Focus (frames per step)
    int calmGap = 54;                                                // Calm Mind (frames per ring)
    float calmTol = 1;                                               // timing windows x this
    std::string resultNote;
};

#endif
