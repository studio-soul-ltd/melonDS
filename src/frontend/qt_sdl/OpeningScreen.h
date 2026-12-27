/*
    Duotone: the opening, an App screen (GPL-3.0, same as melonDS).
    Duotone docs/EMULATOR_OPENING.md; the plan: docs/OPENING_SCENE_PLAN.md branch 4.

    Plays an opening timeline (Duotone's src/opening/ files; the bundle's opening/) as a cover
    over the game: the town drawn in 3D (OpeningView.h), the title cards in our font with our
    logo, the timeline's music (IronMusic::playBgm / stopBgm), Start = skip (to the choice; an
    opener to its end; on a phone, whose Start button the cover hides, a Skip button), and the
    prologue's choice: "Pick your character" with both characters framed, the one the cursor is
    on with the selection (DuoHighlight), Left / Right + A or a tap on one picks; then its short
    tail, and the cover fades into the game.

    The new game plays the prologue after its settings page and the flight to Mom after Juniper
    (NewGameSetup.cpp, Duotone docs/EMULATOR_OPENING.md "The prologue in the new game"); not yet
    the loading cover (branch 9). On request:
      - IRON_OPENING_FILE=<file>: once the game runs (after the loading cover), at the start.
      - the control port's "opening" command: {"act": "play", "file": ...} / "skip" / "pick"
        {"who": "boy" | "girl"} / "hold" {"t": seconds} / "stop"; its state is control
        state.opening.
      - a developer's Settings -> More row, "Play the prologue (developer)".
    A file is a path, or a name ("prologue") looked up as opening/<name>.json beside shaders/
    (the bundle's), then src/opening/<name>.json there (a developer's checkout).

    Threads: frame() / buttons() on the emulator thread, paint() / press() on the GUI thread
    (paint() on the GL view's thread on a phone), all with the shell's lock held; the view runs
    on the GUI thread and meets this screen only through its Link (OpeningView.h).
*/
#ifndef OPENINGSCREEN_H
#define OPENINGSCREEN_H

#include <memory>

#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>

#include "AppScreen.h"
#include "OpeningView.h"
#include "UiPage.h"

class LoadingScreen;

class OpeningScreen : public AppScreen
{
public:
    OpeningScreen(AppShellHost& host, const LoadingScreen& loading);
    ~OpeningScreen() override;
    const char* name() const override { return "opening"; }

    // How an opening hands over to the game at its end: its last picture fading off the game
    // (the prologue, the opener), or through white into the game's own flash (the flight to
    // Mom: the game jumps into Mom's scene with a fade in from white)
    enum class Handover { Fade, ThroughWhite };

    // Play a timeline (a path or a name, see above) from the next frame; an error, or empty.
    // `you`: who "you" are (Boy / Girl: cast in your look; None: the file's cast as it is).
    // `handover`: how it ends (above). A skip ends it the same way (the game's flash still
    // comes); one that never showed a picture (a failed load) has nothing to fade or whiten
    QString play(const QString& file, Opening::Role you = Opening::Role::None, Handover handover = Handover::Fade);
    void stop();   // end it now (its music fades)
    // Asked for, loading or playing (its last picture's fade into the game doesn't count)
    bool busy() const { return link || !wantFile.isEmpty(); }
    // Who was picked in the last opening that ran to its end (None: no choice, not picked, failed,
    // stopped, or one is still busy). The new game reads it once busy() is over.
    Opening::Role lastPick() const { return busy() ? Opening::Role::None : endedPick; }
    // How the last opening ended, set on every way it can end: Done (ran to its end or was
    // skipped), Failed (no file it could read, a load or GL failure), Stopped (stop(), an act, the
    // ROM changed). None while one is busy or none has run. FieldCutscene tells the game: only
    // Done means it was seen; the others let the script show the moment its own way.
    enum class Ended { None, Done, Failed, Stopped };
    Ended lastEnded() const { return busy() ? Ended::None : ended; }
    // The town as the last opening showed it, for Juniper's dream (IntroDream.h): its picture at
    // TownAt seconds (the prologue's view over Aspertia), else its last one (skipped past it).
    // At most 360 rows high once taken (the dream blurs it at 180). Null until an opening has
    // drawn one; a new opening forgets it.
    QImage townPicture() const { return town; }

    void frame(const AppFrame& f) override;   // starts what was asked, the clock, music, the end
    // While up every DS button is its own: Start skips, Left / Right + A pick at the choice, then
    // "Play as <name>?": Left / Right (the new look: Up / Down too) between Yes and No, A answers, B = No
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool visible() const override;
    bool covers() const override { return link && !fading(); }   // (fading: the game shows through)
    bool takesEveryTap() const override { return covers(); }
    // the cards', prompt's and Skip button's area: the window less a phone's cutout (the picture
    // fills the whole window; the on-screen buttons the safe area keeps clear of are hidden)
    AppArea area() const override { return AppArea::Full; }
    // a phone's on-screen buttons hidden under the cover (the picture would hide them anyway):
    // its own Skip button stands in for Start there
    bool hidesControls(const AppView&) const override { return covers(); }
    bool animating() override { return visible(); }
    bool press(QPoint at) override;   // a tap on a character at the choice picks it
    void paint(QPainter& p, const AppView& v) override;
    // control state.opening: up, file, status (loading / playing / failed), progress, error, t,
    // phase, pick, choice (the character the cursor is on), skip, end, duration, cards, actors
    // (rects in window pixels), draw_ms, every_ms, size, scale, frames, draw_errors, gl, music,
    // cues (the sound cues acted on in this opening: {cue play / fade_out / cry, t}),
    // skip_button (a phone's, window pixels, or null), look (today / new)
    QJsonObject state() const override;
    // play {file} / skip / pick {who: boy | girl} / hold {t} (tests: one moment; -1 plays on) / stop
    QString act(const QJsonObject& args) override;

private:
    static constexpr qint64 FadeMs = 700;     // the cover fading into the game at the end (as the loading cover's)
    static constexpr qint64 RevealMs = 400;   // a hand-over through white, if the game never flashed: the white fades off it
    bool fading() const { return fadeClock.isValid(); }
    void close(bool fade);                            // ends the view; fade = the last picture fades out
    void paintPicture(QPainter& p, const AppView& v, const QImage& img, qreal opacity);
    void paintCards(QPainter& p, const AppView& v);
    void paintChoice(QPainter& p, const AppView& v);
    void paintSkip(QPainter& p, const AppView& v);    // a phone's Skip button (no Start key there)
    void paintLook(QPainter& p, const AppView& v);    // all of these in the new look (OpeningLook.h)
    void loadLogo();
    QString hit(QPoint at) const;                     // what a tap is on (OpeningNames); empty: nothing
    Opening::Role lit() const;                        // at the choice whom the cursor is on, then who was picked
    void skip();                                      // Start / the Skip button: on to the timeline's skip
    void fit(const AppView& v);                       // where the picture goes in this paint
    QRectF toWindow(const QRectF& r) const;           // a rect in the picture -> window pixels (the last window paint's fit)
    Opening::Role actorAt(QPoint at) const;           // the boy / girl whose box holds `at`, else None
    void ask(Opening::Role who);                      // a character picked: "Play as <name>?" (Yes / No)
    void answer(bool yes);                            // ... answered: Yes = choose it, No = back to the choice
    void choose(Opening::Role who);                   // pick the boy or the girl (the library plays its tail)
    bool choosing() const;                            // at the choice, nothing picked yet
    void stepThroughWhite(melonDS::NDS* nds);         // a hand-over through white, a frame on

    AppShellHost& host;
    const LoadingScreen& loading;
    std::shared_ptr<Opening::Link> link;   // the opening playing (null: none)
    QString wantFile;                      // asked for, started by the next frame
    Opening::Role wantYou = Opening::Role::None;   // ... and who "you" are in it
    Handover wantHandover = Handover::Fade;   // ... and how it hands over
    Handover handover = Handover::Fade;       // the one playing (or ending) hands over so
    QString file;                          // what is playing
    const melonDS::u8* rom = nullptr;      // the cart it reads (a different one ends it)
    bool musicOn = false;                  // our music is playing (faded out when it ends)
    QJsonArray heard;                      // the sound cues acted on in this opening ({cue, t}: control state.opening.cues)
    bool gameClockAsked = false;           // IRON_OPENING_GAMECLOCK (read when it starts)
    Opening::Role cursor = Opening::Role::None;   // at the choice: the boy or the girl
    Opening::Role asking = Opening::Role::None;   // "Play as <name>?" is up for this one (None: not asking)
    bool askYes = true;                           // ... the answer the highlight is on
    const RomArt* art = nullptr;                  // the new look's parts; null: today's look (set once a frame)
    UiTargets targets;                            // ... what is tapped in it
    QRect yesRect, noRect;                        // ... its Yes / No buttons as last painted (window px; empty = none)
    Opening::Role endedPick = Opening::Role::None;   // the last opening's pick, kept when it ended (lastPick)
    Ended ended = Ended::None;                       // ... and how it ended (lastEnded)
    // the view's answer as this frame took it (once a frame, under the shell's lock: paint,
    // buttons, press, state and act all read this one); kept after the end for the fade
    Opening::Answer shown;
    // the picture's fit: window = offset + picture px x scale, in the last window paint (taps,
    // the state's rects) and in this paint (a recording's or a shot's may differ)
    QPointF fitOffset, paintOffset;
    qreal fitScale = 1, paintScale = 1;
    QSize fixedSize;                       // IRON_OPENING_SIZE (empty: the paints say)
    QSize recordSize;                      // a recording's size (it wins over the window's while it runs)
    QElapsedTimer recordSeen;              // (real time: when the recorder last painted, not an animation)
    OverlayClock::Timer fadeClock{host.clock()};     // the last picture fading out (invalid = not fading)
    OverlayClock::Timer revealClock{host.clock()};   // a hand-over through white: the white fading off the game
    QRect skipRect;                        // the Skip button as last painted (a phone; empty = none)
    QImage logo;                           // assets/logos/duotone.png (ours)
    QImage spot;                           // the choice's spotlight, drawn at a quarter size and stretched (smooth: it can't show)
    QString spotKey;                       // what `spot` was drawn for (window, spot, colour): redrawn only when it changes
    bool logoTried = false;
    bool envTried = false;                 // IRON_OPENING_FILE was looked at
    QImage town;                           // townPicture()
    bool townKept = false;                 // ...taken at TownAt (later pictures don't replace it)
    void keepTown();                       // frame(): takes the picture for townPicture()
};

#endif
