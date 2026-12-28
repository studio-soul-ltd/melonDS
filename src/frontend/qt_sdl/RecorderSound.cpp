/*
    Duotone: the sound of a video recording. See RecorderSound.h.
*/

#include "RecorderSound.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "NDS.h"
#include "SPU.h"
#include "IronMusic.h"

using namespace melonDS;

void RecorderSound::start(NDS* nds, bool music)
{
    withMusic = music;
    outRate = std::max(8000, int(std::lround(nds->SPU.GetOutputSampleRate())));
    perFrame = outRate / ClockRate;
    carry = 0;
    fast = false;
    oldSkew = nds->SPU.GetOutputSkew();
    nds->SPU.SetOutputSkew(ClockRate / DsFrameRate);
    nds->SPU.DrainOutput();   // (what the speakers hadn't played yet: from before the recording)
    spu.assign(Reserve * 2, 0);
    st = Stats();
    {
        std::lock_guard<std::mutex> g(monitorLock);
        monitorQueue.clear();
    }
    on.store(true, std::memory_order_release);
}

void RecorderSound::stop(NDS* nds)
{
    if (!on.load(std::memory_order_acquire)) return;
    on.store(false, std::memory_order_release);
    if (nds) nds->SPU.SetOutputSkew(oldSkew);   // (a sound device's callback sets its own again)
    std::lock_guard<std::mutex> g(monitorLock);
    monitorQueue.clear();
}

void RecorderSound::frame(NDS* nds, IronMusic& music, std::vector<s16>& out, double speed)
{
    // not started (or stopped): the speakers' callback reads the SPU and IronMusic, not this
    if (!active()) { out.clear(); return; }
    // the skew stays pinned on whatever DS this is (a reset or a new ROM swaps it; the callback
    // can't set its own while this is active: start / stop switch with the device locked)
    const double skew = ClockRate / DsFrameRate;
    if (nds->SPU.GetOutputSkew() != skew) nds->SPU.SetOutputSkew(skew);

    // this frame's length: rate / 60, the fraction carried (48000 Hz: 800 exactly)
    carry += perFrame / speed;
    const int n = int(carry);
    carry -= n;

    // everything the SPU made since the last frame, onto the queue
    const int avail = nds->SPU.GetOutputSize();
    if (avail > 0)
    {
        read.resize(size_t(avail) * 2);
        const int got = nds->SPU.ReadOutput(read.data(), avail);
        spu.insert(spu.end(), read.begin(), read.begin() + std::max(0, got) * 2);
    }
    if ((speed > 1) != fast)
    {
        fast = speed > 1;
        faster.reset();
        if (!fast) spu.insert(spu.begin(), Reserve * 2, 0);
    }
    if (fast)
    {
        faster.give(spu.data(), int(spu.size() / 2));
        spu.clear();
        out.resize(size_t(n) * 2);
        faster.take(out.data(), n, outRate);
    }
    else takeQueued(n, out);

    // our music, effects and cries on top, in the game's time: n samples a frame, full volume
    // (the songs left out of a recording started without music)
    music.mix(out.data(), n, outRate, withMusic ? 256 : 0, false, 256);
    st.written += n;

    // the same block for the speakers
    std::lock_guard<std::mutex> g(monitorLock);
    monitorQueue.insert(monitorQueue.end(), out.begin(), out.end());
    const int over = int(monitorQueue.size() / 2) - monitorMax();
    if (over > 0) monitorQueue.erase(monitorQueue.begin(), monitorQueue.begin() + over * 2);
}

void RecorderSound::takeQueued(int n, std::vector<s16>& out)
{
    // exactly n frames off the queue: short = padded with its last sample (no click), held back
    // beyond the slack (half a frame past the reserve) = trimmed back to the reserve
    const int have = int(spu.size() / 2);
    if (have < n)
    {
        const s16 l = have ? spu[(have - 1) * 2] : 0, r = have ? spu[(have - 1) * 2 + 1] : 0;
        for (int i = have; i < n; i++) { spu.push_back(l); spu.push_back(r); }
        st.padded += n - have;
    }
    out.assign(spu.begin(), spu.begin() + n * 2);
    spu.erase(spu.begin(), spu.begin() + n * 2);
    const int left = int(spu.size() / 2);
    if (left > Reserve + n / 2)
    {
        spu.erase(spu.begin(), spu.begin() + (left - Reserve) * 2);
        st.trimmed += left - Reserve;
    }
}

int RecorderSound::monitor(s16* out, int frames)
{
    std::lock_guard<std::mutex> g(monitorLock);
    const int n = std::min(frames, int(monitorQueue.size() / 2));
    if (n > 0) memcpy(out, monitorQueue.data(), size_t(n) * 4);
    if (n < frames) memset(out + n * 2, 0, size_t(frames - n) * 4);
    monitorQueue.erase(monitorQueue.begin(), monitorQueue.begin() + n * 2);
    return n;
}

int RecorderSound::monitorQueued()
{
    std::lock_guard<std::mutex> g(monitorLock);
    return int(monitorQueue.size() / 2);
}
