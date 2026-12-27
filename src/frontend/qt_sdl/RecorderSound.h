/*
    Duotone: the sound of a video recording (GPL-3.0, same as melonDS).

    The recorder (IronControl.cpp, record_start / F9) writes every emulated frame, so its video is
    at the game's speed however fast or slow the emulator runs. Its sound must keep the same clock.
    What the player hears is mixed in the speakers' callback (EmuInstanceAudio.cpp) in wall time:
    the DS's output as it is played, plus IronMusic (the game's music, the app's own music, sound
    effects and cries), which plays at normal speed whatever the game's speed. Wall time is no use
    to a recording made at 0.4x, so while a recording with sound runs this takes the mix over:

    - The clock: one emulated frame = 1/60 s of sound, the video's own clock (a picture a frame at
      fps 60, one every 2 frames at 30). The SPU's resampler is pinned to that rate (skew 60 / the
      DS's frame rate: what the callback sets at normal speed), and IronMusic is rendered for
      exactly as many samples each frame. IronMusic's "normal speed" is then the game's time,
      which at normal speed is what a player hears.
    - Each frame (emulator thread, IronControl::Frame, before the next frame runs): the SPU's new
      samples go through a small queue that gives out exactly one frame's worth (a frame that didn't
      run, e.g. a shader compile, is padded with its last sample; drift past the queue's slack is
      trimmed: both counted), IronMusic is mixed on top, and the block goes to the recording. So the
      sound is exactly as long as the frames recorded and can't drift from the pictures.
    - The recording's levels are full: the DS's sound, our music and our effects at the levels the
      game was mixed at. A recording started without music (record_start music=false: a trailer
      that brings its own) leaves IronMusic's songs out; its effects and cries and the DS's own
      sound (jingles included) stay. The Settings page's volumes, mute and the multi-window mute
      are the listener's and don't change a video (a muted test window records its sound too).
    - The speakers: the callback stops reading the SPU and IronMusic (one reader each) and plays the
      same blocks from a short queue (monitor) at the window's master and DS volume, so a player
      pressing F9 still hears the game; the emulator's audio sync paces on that queue as it did on
      the SPU's. When the emulator runs slower than real time the speakers have gaps (the monitor
      runs dry); the recording never does. Faster (fast forward while recording), old blocks are
      dropped from the monitor. Off a recording nothing here runs: the callback's paths are the
      same.

    Threads: start / stop / frame on the emulator thread; monitor / monitorQueued on the audio
    callback's; active() on both. start / stop are called through EmuInstance::audioRecordStart /
    audioRecordStop, which lock the sound device: no callback runs across the switch, so the SPU
    and IronMusic have exactly one reader at any moment. frame() does nothing unless active.
*/

#ifndef RECORDERSOUND_H
#define RECORDERSOUND_H

#include <atomic>
#include <mutex>
#include <vector>

#include "TimeStretch.h"
#include "types.h"

namespace melonDS { class NDS; }
class IronMusic;

class RecorderSound
{
public:
    // emulator thread: a recording with sound starts. Pins the SPU's output to the video's clock
    // and drops what it had queued: the next frame's samples are the recording's first.
    // music = false: IronMusic's songs left out of the recording (its effects stay)
    void start(melonDS::NDS* nds, bool music = true);
    // emulator thread: the recording ended; the SPU's skew as it was, the speakers' callback reads
    // the SPU and IronMusic again
    void stop(melonDS::NDS* nds);
    bool active() const { return on.load(std::memory_order_acquire); }
    // samples per second of the blocks (the SPU's output rate, 48000)
    int rate() const { return outRate; }

    // emulator thread, once per emulated frame while active: the frame's whole mix (stereo s16,
    // interleaved; rate() / 60 frames, the fraction carried) into `out`, which is replaced. The
    // same block is queued for the speakers. Not active: `out` emptied, nothing read.
    // speed: how many of the game's frames go by in one of the video's (as_seen: 4 = a player at
    // 4x). The block is that much shorter: the DS's sound faster at its own pitch, as the speakers
    // play it in fast forward (TimeStretch.h), our music and effects at their normal speed.
    void frame(melonDS::NDS* nds, IronMusic& music, std::vector<melonDS::s16>& out, double speed = 1);

    // audio callback: `frames` stereo frames of the queued blocks into `out` (silence where the
    // queue ran dry); how many were real
    int monitor(melonDS::s16* out, int frames);
    // audio callback / emulator thread: stereo frames waiting for the speakers
    int monitorQueued();

    // samples (stereo frames) of the recording so far: written, padded (the SPU gave too few),
    // trimmed (too many: beyond the queue's slack)
    struct Stats { long written = 0, padded = 0, trimmed = 0; };
    Stats stats() const { return st; }

    // the DS's frame rate (EmuInstanceAudio.cpp's INTERNAL_FRAME_RATE) and the video's clock
    static constexpr double DsFrameRate = 59.8260982880808;
    static constexpr double ClockRate = 60.0;

private:
    void takeQueued(int n, std::vector<melonDS::s16>& out);   // n frames of the SPU's queue

    std::atomic<bool> on{false};
    int outRate = 48000;
    double perFrame = 800.0;     // stereo frames of sound per emulated frame (rate / 60)
    double carry = 0;            // the fraction of a sample carried to the next frame
    TimeStretch faster;          // the DS's sound while the speed is more than 1
    bool fast = false;           // ... as the last frame was
    double oldSkew = 1.0;        // the SPU's skew before start (stop puts it back)
    bool withMusic = true;       // start's music: IronMusic's songs in the mix
    // the SPU's samples not yet given out. It starts with Reserve frames of silence (1.3 ms), so a
    // frame whose resampler gives one sample less than the last (it rounds) isn't padded
    std::vector<melonDS::s16> spu;
    static constexpr int Reserve = 64;
    std::vector<melonDS::s16> read;   // (reused: one frame's read from the SPU)
    Stats st;

    // the speakers' queue: stereo s16, at most monitorMax() frames (older ones dropped)
    std::mutex monitorLock;
    std::vector<melonDS::s16> monitorQueue;
    int monitorMax() const { return outRate / 4; }   // 0.25 s
};

#endif
