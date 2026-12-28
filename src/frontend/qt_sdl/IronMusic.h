/*
    Duotone: the game's music played by the emulator (GPL-3.0, same as melonDS).

    The DS plays music with Nintendo's sound driver on the ARM7: the game loads a sequence
    (SSEQ) into main RAM and a player record steps through it. Fast forward speeds that up,
    music included. Here the emulator watches the driver's player records instead, plays the
    same sequence itself with SSEQPlayer (sseq/, WTFPL) at normal speed whatever the game's
    speed, and mutes the game's own music channels. Sound effects, cries and jingles stay
    the game's.

    ARM7 sound driver (Black 2, found 2026-11-19 from save states 1-2 and RAM snapshots):
      SNDPlayer[16]    at 0x380A4FC, 0x24 bytes: +0 flags (1 active, 2 prepared, 4 paused),
                       +1 number, +4 priority, +5 volume (0-127), +6 s16 fader (0.1 dB),
                       +8 u8 tracks[16] (0xFF = none), +0x18 tempo, +0x1A tempo ratio (0x100 = 1x)
      SNDTrack[32]     at 0x380A73C, 0x40 bytes: +0 flags (1 active, 4 muted), +0x24 sequence
                       data start (main RAM), +0x28 current position, +0x3C channel list
      SNDExChannel[16] at 0x3809FBC, 0x54 bytes: +0 hardware channel, +0x4C owner track
    The sequence is identified by its data: the bytes at a track's start pointer are matched
    against the sequences in the ROM's sound archive. Only SEQ_BGM_* sequences are taken over.
*/

#ifndef IRONMUSIC_H
#define IRONMUSIC_H

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "types.h"

namespace melonDS { class NDS; }
struct SDAT;
struct Player;

class IronMusic
{
public:
    IronMusic();
    ~IronMusic();

    // emulator thread, once per frame: follow the game's music players
    void frame(melonDS::NDS* nds);
    // emulator thread, when a hardware sound channel starts: true = it's the game's music,
    // which this plays instead (the channel is muted until it restarts)
    bool muteChannel(melonDS::NDS* nds, melonDS::u32 ch);
    // emulator thread, before the cart goes (EmuInstance::cartGoes): forget the sound archive, which
    // lies in its ROM, and the game's music made from it; the next frame reads the new cart's.
    // What the app itself plays (playSe, playCry, playBgm) has its own copy and plays on
    void cartGoes();
    // audio thread: add the music to `out` (stereo s16, `frames` frames at `rate` Hz) at
    // `volume256`, and the cries (playCry) at `fxVolume256`
    void mix(melonDS::s16* out, int frames, int rate, int volume256, bool muted, int fxVolume256 = 256);
    // emulator thread: play a Pokemon's cry once (the summary card's flip). The game keeps each
    // cry as one wave in the sound archive's wave archive number = species (1-649: WAVE_ARC_PV001
    // .. PV493, then Gen 5's under their development names); played at its own sample rate, as
    // the game's SEQ_PV001 does. Species without one (past 649) stay silent. false = none.
    // overMusic: the music steps back while it sounds and the cry is a little softer, so that the two
    // together never go over full scale (a battle's music is loud: the affixes' cut-ins)
    // loudness: how loud it is, 0 to 1 (its loudest), LoudnessSteps a second
    static constexpr int LoudnessSteps = 200;
    bool playCry(melonDS::NDS* nds, int species, bool overMusic = false, std::vector<float>* loudness = nullptr);
    // emulator thread: play one of the game's own sound effects once (a sequence of the sound
    // archive by its name, e.g. "SEQ_SE_W248_TIKIRIN"), with SSEQPlayer, mixed at the effects
    // volume like the cries (the entrances of Pokemon with a rarity). Several may play together; at most 4
    // s each. false = no such sequence / it couldn't be loaded.
    bool playSe(melonDS::NDS* nds, const std::string& name, float gain = 1.0f);
    // emulator thread: play one of the game's music sequences on the app's own account (the
    // opening, OpeningScreen.h): a SEQ_BGM_* by name, looping as the sequence itself loops,
    // fading in over fadeIn seconds, mixed at the music volume. The game's own music fades out
    // over the same time and stays silent meanwhile (its players go on underneath, so it comes
    // back where the game is). A second call replaces the first. false = no such music / it
    // couldn't be loaded.
    bool playBgm(melonDS::NDS* nds, const std::string& name, float fadeIn);
    // emulator thread: fade the app's music out over `secs` (0 = at once) while the game's
    // music fades back in over the same time (a cross-fade: the prologue hands over to the game)
    void stopBgm(float secs);
    // emulator thread: forget every sound effect and cry still queued (playSe / playCry). Only
    // mix() plays them out, so a window with no sound device (a muted fast test window) drops them
    // every frame (EmuInstance::audioWithoutDevice), unless a recording is playing them.
    void dropEffects();
    int effectsWaiting();   // how many are queued or playing (tests)

    bool enabled = true;

private:
    struct SeqInfo { std::string name; melonDS::u32 dataOffset = 0, dataSize = 0; int volume = 127; };
    struct Instance
    {
        int seq = -1;
        std::unique_ptr<SDAT> sdat;
        std::unique_ptr<Player> player;
        bool paused = false;
        float gain = 1.0f, shownGain = 0.0f;   // shownGain follows gain smoothly
        melonDS::u16 tempoRatio = 0x100;
    };

    bool loadArchive(melonDS::NDS* nds);
    int identify(melonDS::NDS* nds, melonDS::u32 base);

    // the sound archive inside the loaded ROM (not copied)
    const melonDS::u8* rom = nullptr;
    melonDS::u32 romLength = 0;
    const melonDS::u8* sdatData = nullptr;
    melonDS::u32 sdatSize = 0;
    bool archiveTried = false;
    std::vector<SeqInfo> seqs;                    // by sequence number
    std::map<melonDS::u32, std::vector<int>> bySignature;   // first data bytes -> sequences
    std::map<melonDS::u32, int> knownBase;        // sequence data address in RAM -> sequence
    std::set<int> failed;                         // sequences SSEQPlayer couldn't load (left to the game)

    // emulator thread: which game players are music, and which tracks they own
    std::set<melonDS::u32> musicTracks;           // ARM7 addresses of SNDTrack records

    std::mutex lock;                              // instances: emulator thread vs audio thread
    std::map<int, std::unique_ptr<Instance>> instances;   // by game player number
    std::atomic<int> rate{0};                     // the output's rate (mix writes it, the loaders read it)
    struct Cry { std::vector<float> pcm; int rate = 0; double pos = 0; bool overMusic = false; bool leaving = false; float gain = 1; };
    std::vector<Cry> cries;                       // playing (under `lock`)
    float underCry = 1;                           // the music's gain under them (`overMusic`), eased (under `lock`)
    struct Se { std::unique_ptr<SDAT> sdat; std::unique_ptr<Player> player; float gain = 1; double secs = 0; };
    std::vector<std::unique_ptr<Se>> ses;         // sound effects playing (playSe; under `lock`)
    // a gain eased toward its target, one output sample at a time (the app's music and the game's
    // under it: playBgm / stopBgm move both, so one rises as the other falls)
    struct Ramp
    {
        float gain = 1, target = 1, perSecond = 0;   // perSecond 0 = at once
        void to(float t, float secs);                // reach t in secs
        float next(int outRate);                     // one sample on: the gain to use
        bool silent() const { return gain <= 0.f && target <= 0.f; }
    };
    // the app's own music (playBgm; under `lock`); gone once faded out
    struct Bgm { std::unique_ptr<SDAT> sdat; std::unique_ptr<Player> player; Ramp ramp; };
    std::unique_ptr<Bgm> bgm;
    Ramp gameRamp;                                // the game's music (instances) under it (under `lock`)
    // load a sequence by its name into an SDAT + Player (playSe, playBgm); false = no such name / it failed
    bool loadSeq(melonDS::NDS* nds, const std::string& name, std::unique_ptr<SDAT>& sdat, std::unique_ptr<Player>& player);
};

#endif
