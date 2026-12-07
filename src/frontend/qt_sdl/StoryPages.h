/*
    Duotone: the story's once-per-save pages (GPL-3.0, same as melonDS). docs/MENUS.md "App screens
    in the shell"; the pages themselves are menu screens: MenuBeaten.cpp (95), MenuTierDeck.cpp (96).

    "You've beaten Duotone - for now!" once Cheren is beaten, and Bianca's tier deck once her
    lesson is over: each opens once per save (a story variable records it, saved with the game) as
    soon as the field has been free for a moment. tools/debug/beaten_for_now.py, one_bianca.py.

    Moved out of the App shell (Refactor 6, branch 3): the triggers only (the pages are menu
    screens already, opened with MenuScreens::openLocal). What they read of the field comes from
    the shell (Field: the player's state, whether the field is free, the zone, the new game's
    "Affixes off"); her demo's Champion Purrloin is ChampionDemo's (BiancaLesson.h), still driven
    by the shell. Threads: frame() on the emulator thread, the controls and states on the GUI
    thread, all with the shell's mutex held.
*/
#ifndef STORYPAGES_H
#define STORYPAGES_H

#include <QJsonObject>
#include <QString>

#include "MenuScreens.h"
#include "types.h"

namespace melonDS { class NDS; }

class StoryPages
{
public:
    struct Field
    {
        melonDS::u32 playerState = 0;   // RouteDex::playerState on the map outside a battle, else 0
        bool free = false;              // no event, menu, panel or loading screen up
        int zone = -1;
        bool devRoom = false;           // a dev room (never there)
        bool affixes = true;            // the new game's "Affixes off" not set (the deck needs affixes)
    };
    // Emulator thread, every frame: true = a page opened (the shell redraws)
    bool frame(melonDS::NDS* nds, const Field& f, MenuScreens& menus);

    // the control port's `beaten`: {"show": true} opens it now, {"cheren": true} marks Cheren
    // beaten (his trainer flag), {"reset": true} clears variable 0x407A so the real trigger runs,
    // {"auto": false} stops it
    QString beatenControl(const QJsonObject& c);
    // the control port's `bianca` (but champion_any: the shell's ChampionDemo): {"deck": true}
    // opens the tier deck now, {"reset": true} clears variable 0x407B, {"arm": true} arms the real
    // trigger as if the lesson had started in this run, {"auto": false} stops it
    QString deckControl(const QJsonObject& c);
    // control port state.beaten: auto, cheren, var, idle, opened, last
    QJsonObject beatenState() const;
    // control port state.bianca (the shell adds champion and ask): auto, armed, lesson, var, idle, opened, last
    QJsonObject deckState() const;

private:
    bool beatenFrame(melonDS::NDS* nds, const Field& f, MenuScreens& menus);
    bool deckFrame(melonDS::NDS* nds, const Field& f, MenuScreens& menus);

    struct Beaten
    {
        bool autoOn = true;              // the real trigger (off: tests / IRON_NO_BEATEN=1)
        bool wantShow = false, wantCheren = false, wantReset = false;   // control requests (emulator thread does them)
        int idle = 0;                    // frames the field has been free with the screen due
        bool cheren = false;             // his trainer flag (0x5F0 + 156 / + 764) is set
        int var = -1;                    // story variable 0x407A as last read (-1: not read)
        int opened = 0;                  // times it opened in this run
        QString last = "none";
    } beaten;
    struct BiancaDeck
    {
        bool autoOn = true, armed = false;
        bool wantShow = false, wantReset = false;
        int idle = 0, lesson = -1, var = -1, opened = 0;   // story vars 16547 (her lesson: 1 = done) and 0x407B (shown)
        QString last = "none";
    } deck;
};

#endif
