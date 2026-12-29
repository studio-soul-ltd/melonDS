/*
    Duotone remote control for tests (docs/DEBUGGING.md "Scripted tests").

    With IRON_CONTROL=1 in the environment, each player window listens on 127.0.0.1, port 7790 +
    its instance number (7790 player 1, 7791 player 2; IRON_CONTROL_PORT changes the 7790, as test
    sessions do so they don't meet the player's own windows), for one JSON object per line and answers
    each with one. Only this machine can connect, and without the variable nothing listens.
    tools/debug/control.py is the client; tools/debug/scenarios/ are tests written with it.

    Commands ("cmd"; addresses may be numbers or "0x..." strings):
      state                          frame, battle / map, zone and tile, the battle panel, co-op
      press   buttons [frames=6]     hold DS buttons (a b x y l r start select up down left right),
                                     answers when released
      hold    buttons / release      hold until "release"
      walk    dir tiles [run]        hold a direction ~16 frames a tile (8 running, B held)
      tap     x y [frames=6]         touch the DS bottom screen (DS pixels)
      panel   key                    the battle panel's key n (1-4 the n-th button, 5 back)
      read    addr len               main RAM as hex
      wait    frames                 answers after that many frames
      until   what [timeout=3600]    answers once "battle" / "map" / "not battle" holds
      record_start path [both]       a real video (H.264, 30 fps = game speed) of every frame from now:
                                     the top screen as the window shows it (1024 x 576, overlays
                                     included), both = the bottom screen beside it; needs ffmpeg;
                                     fps 60 = every frame, crf 0-51 / preset = quality (24 / veryfast);
                                     sound = the sound track too, in the game's time (RecorderSound.h;
                                     default off, F9 always on); music = the songs in it (default
                                     on; false = effects, cries and jingles only);
                                     overlays false = the game's own picture alone, both screens
                                     (no panel, no HP boxes; the phone's buttons only with controls)
      record_stop                    finish the video; answers frames / seconds (and sound {seconds,
                                     joined, padded, trimmed} with sound)
      screenshot path                the top and bottom screens (path.top.png / .bottom.png) and
                                     the overlay as the window draws it (path.panel.png)
      reset                          tests: as System → Reset (the emulator's reset; the game boots again)
      coop    action [code] [wild_together roller trainers_together]
                                     create / join / leave a room, or change its settings (host);
                                     trainer_battle trainer: that trainer battles us as if it had
                                     spotted us (tests the battle together without a trainer nearby)
      boost_party [level=10] [lead]  tests: every party Pokemon to that level, EVs in HP / Def / SpD,
                                     full HP; lead = a party member to put first (in RAM only)
      fastforward on                 this window's fast forward
      reload_data                    tests: the game data reader reads battle_data.tsv and the icon
                                     folders again now (GameData.h); answers result swapped /
                                     nothing / refused, generation, error
      report  [reason]               write a debug report (IronDebug.h); answers with its folder
    Every answer has "ok" (and "error" when not).

    GPL-3.0, like melonDS.
*/
#ifndef IRON_CONTROL_H
#define IRON_CONTROL_H

#include "types.h"

namespace melonDS { class NDS; }
class EmuInstance;

#ifdef IRON_RELEASE
// The player build (make release, docs/RELEASE.md): no control port, frame capture or recording;
// IronControl.cpp isn't compiled (CMakeLists.txt) and these do nothing.
namespace IronControl
{
inline void Frame(int, EmuInstance*, melonDS::NDS*, melonDS::u32&) {}
inline void Paused(int, EmuInstance*, melonDS::NDS*) {}
inline void Capture(int) {}
inline void ToggleRecording() {}
inline bool IsRecording(int) { return false; }
}
#else
namespace IronControl
{
// The emulator thread, every frame, before the key mask goes to the DS: starts the listener the
// first time (if IRON_CONTROL is set), runs the commands that arrived, and applies held buttons /
// touches to `inputMask` (active low, DS key bits).
void Frame(int instance, EmuInstance* inst, melonDS::NDS* nds, melonDS::u32& inputMask);
// The emulator thread, each pass while the game is paused: answers window_state, window_key,
// virtual_pad, stick_state, report_page and ui_look, so a test can see the pause and end it. The others wait.
void Paused(int instance, EmuInstance* inst, melonDS::NDS* nds);

// Any thread: save the next `frames` frames of the top screen (as the 3D renderer drew them, full
// resolution) as PNGs in a new folder next to the debug reports, plus sheet.png with all of them
// small (F10 / the feature menu's "Capture frames", for showing glitches that last a moment).
// Runs whether or not the control port is on.
void Capture(int frames);

// Any thread: start / stop a video of player 1's window (F9, the feature menu's "Record video"):
// build/debug/<date>-<time>-video/video.mp4, every frame at the game's speed, with its sound
// (record_start above).
void ToggleRecording();
// Emulator thread: is this window recording?
bool IsRecording(int instance);
}
#endif   // IRON_RELEASE

#endif
