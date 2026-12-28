/*
    Duotone: sound played faster at its own pitch: fast forward's (GPL-3.0, same as melonDS).

    give() takes all the sound the game made, take() hands out what is heard of it: however much was given
    since the last one, squeezed into the frames asked for. Pieces of it are laid over each other where they
    fit best, so voices and notes keep their pitch. It follows the speed by itself, from how much comes in
    and goes out over half a second.

    One for the speakers (EmuInstance: the emulator thread gives, the audio callback takes) and one for a
    recording as a player hears it (RecorderSound). Any thread: a lock.
*/
#ifndef TIMESTRETCH_H
#define TIMESTRETCH_H

#include <cstddef>
#include <mutex>
#include <vector>

#include "types.h"

class TimeStretch
{
public:
    void reset();
    void give(const melonDS::s16* sound, int frames);               // stereo, interleaved
    void take(melonDS::s16* out, int frames, long rate);            // rate: samples a second; too little sound yet: the last sample held
    size_t kept();                                                  // samples waiting (tests)

private:
    std::mutex lock;
    std::vector<float> in;                      // stereo, interleaved, not yet played
    std::vector<float> tail;                    // overlap carried to the next piece
    std::vector<melonDS::s16> ready;            // stretched, waiting to be taken
    double base = 0;                            // where the next piece should start in `in`
    long prev = -1;                             // where the previous piece started
    double pace = 1.0;                          // frames in per frame out (smoothed)
    long given = 0, taken = 0;                  // frames since the last estimate of the pace
};

#endif
