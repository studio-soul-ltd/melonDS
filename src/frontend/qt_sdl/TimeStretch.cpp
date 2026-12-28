/*
    Duotone: sound played faster at its own pitch (GPL-3.0, same as melonDS). TimeStretch.h.
*/
#include "TimeStretch.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace melonDS;

namespace
{
const int Window = 2048, Hop = Window / 2, Search = 512;   // stereo frames: a piece, how far apart they go down, how far it looks for the best join
}

void TimeStretch::reset()
{
    std::lock_guard<std::mutex> g(lock);
    in.clear(); tail.clear(); ready.clear();
    base = 0; prev = -1; pace = 1.0; given = taken = 0;
}

void TimeStretch::give(const s16* sound, int frames)
{
    std::lock_guard<std::mutex> g(lock);
    in.insert(in.end(), sound, sound + size_t(frames) * 2);
    given += frames;
}

size_t TimeStretch::kept()
{
    std::lock_guard<std::mutex> g(lock);
    return in.size();
}

// WSOLA time stretching.
// The DS makes sound N times faster than it's played. Pieces of Window frames (about 42 ms) are
// taken from the collected sound every Hop output frames, but Hop x rate input frames apart, each
// moved up to +-Search frames so its waveform lines up with the previous piece, Hann-windowed and
// overlap-added: tempo goes up, pitch stays. The rate follows how fast sound arrives, and the
// backlog is kept to about 0.15 s (older sound is dropped) so it stays with the picture.
void TimeStretch::take(s16* out, int frames, long rate)
{
    std::lock_guard<std::mutex> g(lock);
    static float hann[Window];
    static bool hannReady = false;
    if (!hannReady)
    {
        for (int i = 0; i < Window; i++) hann[i] = 0.5f - 0.5f * std::cos(2.0 * M_PI * i / Window);   // periodic: 50% overlaps sum to 1
        hannReady = true;
    }
    auto avail = [&]() { return long(in.size() / 2); };

    // rate: input frames per output frame, measured over about half a second, nudged by the backlog
    taken += frames;
    if (taken >= rate / 2)
    {
        double measured = double(given) / taken;
        if (measured > 0.2) pace += (std::clamp(measured, 1.0, 16.0) - pace) * 0.5;
        given = taken = 0;
    }
    double backlog = avail() - base;
    double target = rate * 0.15;
    double speed = std::clamp(pace * (1.0 + 0.5 * (backlog - target) / target), 0.8, 16.0);
    if (backlog > rate * 0.6) base = avail() - target;   // too far behind the picture: drop old sound

    if (tail.empty()) tail.assign(Hop * 2, 0.0f);
    while ((long)ready.size() < frames * 2)
    {
        long ideal = long(base);
        if (ideal < 0) ideal = 0;
        if (ideal + Window + Search > avail()) break;   // not enough sound yet
        long best = ideal;
        if (prev >= 0 && prev + Hop + Hop <= avail())
        {
            // line up with the natural continuation of the previous piece
            long nat = prev + Hop;
            double bestScore = -1e300;
            for (long d = -Search; d <= Search; d += 2)
            {
                long c = ideal + d;
                if (c < 0 || c + Window > avail()) continue;
                double dot = 0, energy = 1e-9;
                for (int k = 0; k < Hop; k += 4)
                {
                    float a = in[(c + k) * 2] + in[(c + k) * 2 + 1];
                    float b = in[(nat + k) * 2] + in[(nat + k) * 2 + 1];
                    dot += a * b; energy += a * a;
                }
                double score = dot / std::sqrt(energy);
                if (score > bestScore) { bestScore = score; best = c; }
            }
        }
        // overlap-add: the first half joins the previous piece's second half
        for (int k = 0; k < Hop; k++)
            for (int ch = 0; ch < 2; ch++)
            {
                float v = tail[k * 2 + ch] + in[(best + k) * 2 + ch] * hann[k];
                ready.push_back(s16(std::clamp(v, -32768.0f, 32767.0f)));
            }
        for (int k = 0; k < Hop; k++)
            for (int ch = 0; ch < 2; ch++)
                tail[k * 2 + ch] = in[(best + Hop + k) * 2 + ch] * hann[Hop + k];
        prev = best;
        base += Hop * speed;
    }

    int n = std::min<int>(frames, ready.size() / 2);
    memcpy(out, ready.data(), n * 4);
    for (int i = n; i < frames; i++) { out[i * 2] = n ? out[(n - 1) * 2] : 0; out[i * 2 + 1] = n ? out[(n - 1) * 2 + 1] : 0; }
    ready.erase(ready.begin(), ready.begin() + n * 2);

    // forget sound that can't be used any more
    long drop = std::min<long>(long(base), prev < 0 ? long(base) : prev) - Search - 16;
    if (drop > rate / 4)
    {
        in.erase(in.begin(), in.begin() + drop * 2);
        base -= drop;
        if (prev >= 0) prev -= drop;
    }
}
