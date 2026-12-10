/*
    Duotone: how sharp an off-screen 3D view draws (GPL-3.0, same as melonDS). Used by the save
    screen's Kyurem (KyuremView.cpp) and the opening (OpeningView.cpp), which draw into their own
    framebuffer and read it back each frame.

    The rule: a phone starts at about a million pixels (a desktop at the window's full size), or
    at a fixed scale a test asks for (no steps then). After the first 30 frames (shaders compile,
    textures load), frames slower than ~45 fps (22 ms, smoothed) for about half a second (30
    frames in a row) are a step: the caller lowers the sharpness (x 0.8, while above ~300,000
    pixels) or, Kyurem, its effects. Never back up. A gap over 250 ms is a pause (the app in the
    background), not a slow frame.

    Pure: no Qt, no GL; the caller times its frames and logs.
*/
#ifndef SHARPNESS_H
#define SHARPNESS_H

#include <algorithm>
#include <cmath>

struct Sharpness
{
    float scale = 1.f;        // the render size = the window's pixels x this
    bool fixed = false;       // a test's scale: never stepped
    double frameAvg = 16.7;   // ms between frames, smoothed

    // the first frame: `fixedScale` > 0 is a test's; else a phone starts at about a million pixels
    void begin(double pixels, float fixedScale, bool phone)
    {
        if (fixedScale > 0.f) { scale = std::clamp(fixedScale, 0.1f, 1.f); fixed = true; }
        else if (phone) scale = float(std::min(1.0, std::sqrt(1.0e6 / std::max(1.0, pixels))));
    }

    // one frame took `ms`: true when the view should draw less (then call lower() or drop effects)
    bool slow(double ms)
    {
        if (ms > 250.0) return false;
        frameAvg += (ms - frameAvg) * 0.1;
        if (++framesSeen < 30 || fixed) return false;
        slowFrames = frameAvg > 22.0 ? slowFrames + 1 : 0;
        if (slowFrames < 30) return false;
        slowFrames = 0;
        framesSeen = 10;   // let the new setting settle before judging it
        return true;
    }

    // still room to draw fewer pixels (above ~300,000 at this scale)
    bool canLower(double pixels) const { return pixels * scale * scale > 3.0e5 * 1.2; }
    void lower() { scale *= 0.8f; }

private:
    int framesSeen = 0, slowFrames = 0;
};

#endif
