#ifndef STATTRAINING_H
#define STATTRAINING_H
// Duotone: EV training mini-games, one per stat, drawn over the game (outside battle).
// Open with T or Select + R. Pick a party Pokemon, pick a stat's mini-game, play; a good
// score adds EVs to that Pokemon in the game's RAM (decrypt, edit, recalculate its stats,
// re-encrypt every copy of the party).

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
    // the player's party in RAM: addresses of each copy (u32 capacity 6, u32 count, 220-byte
    // Pokemon), every Pokemon checked to decrypt; also used by co-op to send the party
    static std::vector<melonDS::u32> FindPartiesInRAM(melonDS::NDS* nds);
    std::map<int, std::array<int, 6>> baseStats;   // species -> HP, Atk, Def, Spe, SpA, SpD
    std::string iconDir;   // <ROM dir>/icons: <species>.png PC icons (make build)

    bool active() const { return phase != Off; }
    // Nickname of a party Pokemon (220-byte encrypted form in RAM): fills `out` (up to 10
    // characters + 0) and returns true only if it was given a nickname (IV word bit 31).
    static bool Nickname(const melonDS::u8* pk, melonDS::u16 out[11]);
    // what a party Pokemon looks like: species (block A +0), form (block B +0x18 >> 3), shiny
    // (Gen 5's rule from the PID and trainer IDs); false when it doesn't decode (sprite credits)
    static bool Looks(const melonDS::u8* pk, int& species, int& form, bool& shiny);
    // a party Pokemon's held item (block A +2), or -1 when it doesn't decode
    static int HeldItem(const melonDS::u8* pk);
    // tests only: see StatTraining.cpp (expFor(species, level) = that level's EXP: written too)
    int boostParty(melonDS::NDS* nds, int level, int lead = 0, const std::function<melonDS::u32(int, int)>& expFor = nullptr);
    void requestToggle() { toggleReq = true; }
    // Emulator thread, once per frame. Opens on request / Select+R (not in battle); while
    // active it uses the DS buttons in `mask` and returns true (the game gets no input).
    bool update(melonDS::NDS* nds, melonDS::u32 mask, bool inBattle);
    void paint(QPainter& p, int w, int h, const std::map<int, std::string>& speciesNames);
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

    struct Mon
    {
        melonDS::u32 pid = 0;
        int species = 0, level = 0, nature = 0, item = 0;
        int evs[6] = {}, ivs[6] = {};
        std::u16string nickname;
    };
    // One 220-byte party Pokemon (as in RAM or a save file) decoded; false if it doesn't
    // decrypt. `nicknamed` / `egg`: the IV word's bits 31 / 30.
    static bool ReadPartyMon(const melonDS::u8* pk, Mon& out, bool& nicknamed, bool& egg);

private:
    enum Phase { Off, PickMon, PickStat, Intro, Play, Result };

    void open(melonDS::NDS* nds);
    void startGame();
    void tune();                // difficulty from the Pokemon's stat and held item
    void tickGame(melonDS::u32 pressed, melonDS::u32 held);
    void finishGame(melonDS::NDS* nds);
    void paintGame(QPainter& p, const QRect& area);
    // The playing Pokemon's PC icon centred on `c`, about `size` pixels (whole-pixel scale),
    // animated like the game's icons. False if there is no icon (then draw something else).
    bool drawIcon(QPainter& p, QPointF c, qreal size, float bounce = 0);
    std::map<int, QImage> icons;   // painting thread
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
    int pct = 0, gained = 0;
    // difficulty: 0 (a low stat) .. 1 (a very high stat and a Power item / Macho Brace)
    float diff = 0;
    int statValue = 0;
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
