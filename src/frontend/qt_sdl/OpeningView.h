/*
    Duotone: the opening's picture, drawn off-screen (GPL-3.0, same as melonDS).
    Duotone docs/EMULATOR_OPENING.md; the plan: docs/OPENING_SCENE_PLAN.md branch 4.

    An opening timeline (Duotone's src/opening/ files: the prologue, the opener) is flown over
    the town read from the ROM the emulator holds, by Map Studio's own renderer inside the
    engine library (duo_opening_*, engine/capi/include/duo_engine.h). This file is the GL side:
    its own OpenGL context on an off-screen surface, a framebuffer object it draws into, and each
    frame read back into an image that the App screen (OpeningScreen.h) paints, as the save
    screen's Kyurem does (KyuremView.h: never a QOpenGLWidget in the main window).

    The context: macOS gives GLSL 3.30 (the renderer's desktop shaders) only in a 4.1 core
    profile; Windows asks for desktop OpenGL 3.3 compatibility (main.cpp sets
    Qt::AA_UseDesktopOpenGL); Linux 3.3 core (Mesa's compatibility profile stops at 3.0); Android
    takes the default format main.cpp sets (GLES 3), whose shaders the renderer has too. A lost
    context (Android drops it with its surface, a Windows driver reset) is made again.

    One opening = one Link, shared by the screen (any thread, under the shell's lock) and the view
    (a QObject on the GUI thread, made by Start()). Each side touches only the Link, under its own
    mutex, so neither ever holds a pointer to the other. The screen writes the Ask (the size to
    draw at, skip, pick, hold, stop, the game's clock); the view publishes its whole Answer each
    tick (the picture, the moment's phase / cards / actors, how fast) and queues the music cues.
    The JSON's names become enums once, in the view (Phase, Role, CardKind); Name() turns them
    back for the control port's state. The view deletes itself once stop is asked (or it fails),
    and frees everything when the app quits.

    The ROM's bytes (rom / romLen) are the emulator's own cart (not copied); the library reads
    them on its loading thread for ~0.1 s (Mac). The screen stops an opening whose cart went away
    (OpeningScreen::frame), but a cart swapped during that first moment of loading is not caught:
    the app only swaps carts on a ROM load or a reset, never while an opening is asked for.

    Tests' switches (read by the screen): IRON_OPENING_AT (hold one moment), IRON_OPENING_SCALE
    (render size = window pixels x this), IRON_OPENING_GAMECLOCK=1 (the game's clock, as while
    recording). The view logs "Opening:" lines (load, context, sharpness, frame times, errors).
*/
#ifndef OPENINGVIEW_H
#define OPENINGVIEW_H

#include <memory>
#include <vector>

#include <QByteArray>
#include <QImage>
#include <QMutex>
#include <QRectF>
#include <QSize>
#include <QString>

#include "types.h"

namespace Opening
{
// duo_engine.h's phases: the flight, the choice, a pick's tail (after_boy / after_girl / ...), the end
enum class Phase { Loading, Playing, Choosing, After, Done };   // After: of the pick (Answer::pick)
// an actor's role; also the pick (Boy / Girl, None before it)
enum class Role { None, Boy, Girl, Pokemon, Extra };
// a title card (presents / based_on / logo)
enum class CardKind { Presents, BasedOn, Logo };
enum class Status { Loading, Playing, Failed };
const char* Name(Phase p);
const char* Name(Role r);
const char* Name(CardKind k);
const char* Name(Status s);

// A sound cue from the timeline (duo_engine.h's "music": {"cue":"play", seq, fade_in},
// {"cue":"fade_out", secs} or {"cue":"cry", species})
struct Cue
{
    enum class Kind { Play, FadeOut, Cry };
    Kind kind = Kind::Play;
    float t = 0;       // when, in the timeline (seconds)
    QString seq;       // play: the SEQ_BGM_* name
    float secs = 0;    // play: its fade-in, fade_out: how long
    int species = 0;   // cry: whose
    bool music() const { return kind != Kind::Cry; }
};
// A cue kind's name in the timeline's JSON and the control port's state ("play", "fade_out",
// "cry"), and back (false: a name this app doesn't know)
const char* Name(Cue::Kind k);
bool KindOf(const QString& name, Cue::Kind& k);

// A title card showing (the words come only from the library: flyview's cards)
struct Card
{
    CardKind kind = CardKind::Presents;
    float opacity = 0;
    QString line, small;   // small: the not-affiliated line under "Based on the work of Game Freak"
};

// An actor on the picture
struct Actor
{
    QString id;
    Role role = Role::None;
    QString who;             // you / partner / ""
    QRectF rect;             // in the picture's pixels, from its top-left
};

// The screen's requests (the screen writes, the view reads; skip and pick are taken once)
struct Ask
{
    float holdAt = -1;        // >= 0: hold this moment (IRON_OPENING_AT, the act "hold")
    QSize pixels;             // the size to draw at (device pixels of the window or the recording)
    bool stop = false;        // end it: the view frees everything and deletes itself
    bool skip = false;        // Start: jump to the timeline's skip
    Role pick = Role::None;   // the boy or the girl
    Role ring = Role::None;   // whom the ring on the floor is round, in the scene (the new look)
    bool gameClock = false;   // time from the game's frames (recording), else the wall clock
    double gameSeconds = 0;   // emulated frames / 60 since the screen started it
};

// What the view shows (published whole by the view each tick; the screen copies it once a frame)
struct Answer
{
    Status status = Status::Loading;
    int progress = 0;         // 0-100 while loading
    QString error, gl;        // why it failed; the context's renderer and version
    QImage image;             // the latest picture (empty until the first frame)
    float t = 0, skip = 0, duration = 0, end = -1;   // end -1 = waiting for the pick
    Phase phase = Phase::Loading;
    Role pick = Role::None;
    std::vector<Card> cards;
    std::vector<Actor> actors;
    double drawMs = 0, everyMs = 0;   // draw + read-back, time between frames (ms, smoothed)
    float scale = 1;          // the sharpness drawn at
    int frames = 0, drawErrors = 0;
    bool gone = false;        // the view has freed everything (after stop or a failure)
};

struct Link
{
    // --- set once by the screen, before Start() ---
    const melonDS::u8* rom = nullptr;
    melonDS::u32 romLen = 0;
    QByteArray json;          // the timeline file's text
    int month = 0;            // the DS clock's month (1-12): the season unless the file names one
    int hour = -1;            // the DS clock's hour (0-23): a "clock" light's part of the day
    QString name;             // its file (logs, state)
    Role you = Role::None;    // who "you" are (the boy / girl actor; None = the file's cast as it is)
    QString shaderDir;        // the app's shaders/ (flyover_sky.glsl)
    float fixedScale = 0;     // > 0: render size = pixels x this (IRON_OPENING_SCALE); 0 = adapt

    QMutex lock;              // everything below
    Ask ask;
    Answer answer;
    std::vector<Cue> cues;    // a queue (not a snapshot): the screen takes them each frame
};

// Make the view for `link` on the GUI thread (from any thread: queued there).
void Start(const std::shared_ptr<Link>& link);
}

#endif
