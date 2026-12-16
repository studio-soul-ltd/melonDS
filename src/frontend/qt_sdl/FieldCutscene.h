/*
    Duotone: a cutscene a game script asks for (GPL-3.0, same as melonDS). Duotone's
    src/cutscenes.json, tools/data/cutscenes.py ask_cutscene; docs/EMULATOR_OPENING.md "Cutscenes a
    script asks for"; card rrzf4n77 (Playwright, 2026-12-15: Dialga's reveal plays in game).

    The game's side: a script (a boss's reveal) writes a cutscene's number into story variable
    0x4081 and waits, reading 0x4082, which only this side writes:
      1 Playing  the timeline is playing over the game (the script waits as long as it takes)
      2 Done     it has ended (or was skipped): the script goes on, then sets both back to 0
      3 Cant     it can't be played (no such number, no timeline, the opening busy with another) or
                 didn't play to its end (a failed load, stopped): the script shows the moment its
                 own way (the game's rumble, shake and cry)
    No answer at all within 90 field frames (no app, an older app) = the script's own way too.

    This side: each frame on the map, frame() reads the two variables. A new ask (0x4081 set, 0x4082
    still 0) plays `opening/<name>.json` through the opening (OpeningScreen::play), cast as you
    (the player's sex from the game's player info: Nate or Rosa), fading into the game at its end.
    The numbers' names are the ROM's own table (duo/cutscenes.json, written by the build), so the
    number a script was built with and the name read here come from the same build.

    The answer is how the opening ended (OpeningScreen::lastEnded), whatever ended it: an opening
    started over ours from the control port (`opening play`, tests) answers for it.

    It draws nothing itself (the opening is the cover); it is an App screen only to run each frame
    and report control state.cutscene.

    Threads: frame() on the emulator thread with the shell's mutex held (AppScreen.h).
*/
#ifndef FIELDCUTSCENE_H
#define FIELDCUTSCENE_H

#include <QJsonObject>
#include <QString>
#include <map>

#include "AppScreen.h"
#include "types.h"

class OpeningScreen;
class RouteDex;

class FieldCutscene : public AppScreen
{
public:
    // 0x4082's values (tools/data/cutscenes.py CUTSCENE_PLAYING, _DONE, _CANT; 0 = not answered yet)
    enum Answer { None = 0, Playing = 1, Done = 2, Cant = 3 };

    FieldCutscene(RouteDex& routeDex, OpeningScreen& opening) : routeDex(routeDex), opening(opening) {}

    // --- AppScreen ---
    const char* name() const override { return "cutscene"; }
    void frame(const AppFrame& f) override;
    bool visible() const override { return false; }
    void paint(QPainter& p, const AppView& v) override { (void)p; (void)v; }
    QJsonObject state() const override;   // control state.cutscene: asked, answer, name, playing, error

private:
    void readTable(melonDS::NDS* nds);   // duo/cutscenes.json from the ROM (again only for another ROM)
    void answer(melonDS::NDS* nds, melonDS::u32 eventWork, Answer a);
    bool writePending(const AppFrame& f);   // the end's answer, once the event work can be read

    RouteDex& routeDex;
    OpeningScreen& opening;
    const melonDS::u8* tableRom = nullptr;   // the ROM `names` was read from
    std::map<int, QString> names;            // by number
    int asked = 0;                           // 0x4081 as last read
    int answered = None;                     // 0x4082 as last read or written
    QString playingName;                     // what we play (empty: nothing)
    Answer pending = None;                   // the end's answer, not written yet (no event work that frame)
    const melonDS::u8* frameRom = nullptr;   // the ROM of the last frame (another one drops `pending`)
    QString error;                           // why the last ask couldn't play
};

#endif
