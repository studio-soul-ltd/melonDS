/*
    Duotone: the opening's picture, drawn off-screen. OpeningView.h says what and why.

    Qt's OpenGL headers stay in OffscreenGl.cpp (they can't meet the emulator's glad, which the
    App screens' includes bring in: KyuremView.h says the same).
*/
#include "OpeningView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <utility>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "DuoStrings.h"
#include "OffscreenView.h"
#include "Platform.h"

namespace
{
using melonDS::Platform::Log;
using melonDS::Platform::LogLevel;

Opening::Phase PhaseOf(const QString& s)
{
    if (s == "playing") return Opening::Phase::Playing;
    if (s == "choosing") return Opening::Phase::Choosing;
    if (s.startsWith("after_")) return Opening::Phase::After;
    if (s == "done") return Opening::Phase::Done;
    return Opening::Phase::Loading;
}

Opening::Role RoleOf(const QString& s)
{
    if (s == "boy") return Opening::Role::Boy;
    if (s == "girl") return Opening::Role::Girl;
    if (s == "pokemon") return Opening::Role::Pokemon;
    if (s == "extra") return Opening::Role::Extra;
    return Opening::Role::None;
}

Opening::CardKind KindOf(const QString& s)
{
    if (s == "based_on") return Opening::CardKind::BasedOn;
    if (s == "logo") return Opening::CardKind::Logo;
    return Opening::CardKind::Presents;
}

// The opening's renderer (OffscreenView.h: its own context, the timer, the end). Lives until the
// screen asks it to stop (or it fails).
class OpeningView : public OffscreenView
{
public:
    explicit OpeningView(std::shared_ptr<Opening::Link> link);
    ~OpeningView() override { releaseQuietly(); }

private:
    void tick() override;
    bool holds() const override { return opening != nullptr; }
    void freeGpu() override { duo_opening_gl_free(opening); }
    void loseGpu() override { duo_opening_gl_lost(opening); }
    void freeHandles() override;
    bool upload();               // the context, and the town's GPU side in it (false: failed, or lost: next tick)
    void fail(const QString& why);
    void readState(float t, QSize size, bool playing);
    void publish();              // `answer` into the link, whole

    std::shared_ptr<Opening::Link> link;
    Opening::Answer answer;      // what this view shows (published each tick)
    DuoOpening* opening = nullptr;
    bool loaded = false;
    QElapsedTimer wall, loadClock;
    double lastGame = 0;        // the game's clock at the last tick
    float t = 0;                // the timeline's moment
    float skipTo = 0;
    bool picked = false;
    // a held moment's music: the library hands each cue over once; while held the latest is
    // kept and played on release (so `hold t` then `hold -1` hears what t had)
    std::optional<Opening::Cue> heldCue;
    double drawAvg = 0;
    QString lastDrawError;
};

// The heroes' overworld models (their walking sprites, numbered as the timelines' `model` and
// src/overworld_sprites.json): "you" wear your own look in an opening
const uint16_t NateModel = 231, RosaModel = 240;

OpeningView::OpeningView(std::shared_ptr<Opening::Link> l) : OffscreenView("Opening"), link(std::move(l))
{
    // a solo timeline (the flight to Mom: one character) casts you as its character (duo_engine.h)
    const bool girl = link->you == Opening::Role::Girl;
    const DuoOpeningWho who{girl ? 2 : 1, girl ? RosaModel : NateModel, 0};
    const bool cast = link->you == Opening::Role::Boy || girl;
    opening = duo_opening_load_at(link->rom, link->romLen, link->json.constData(), link->shaderDir.toUtf8().constData(), cast ? &who : nullptr, link->month, link->hour);
    if (!opening)
        fail("the timeline: " + DuoLastError());
    else
        Log(LogLevel::Info, "Opening: loading %s\n", link->name.toUtf8().constData());
    loadClock.start();
}

void OpeningView::freeHandles()
{
    // N3 of the capi review: the free waits for a loading thread (at most the stage it is in)
    QElapsedTimer freeing;
    freeing.start();
    duo_opening_free(opening);
    opening = nullptr;
    Log(LogLevel::Info, "Opening: %s freed (%lld ms)\n", link->name.toUtf8().constData(), (long long)freeing.elapsed());
    answer.gone = true;
    publish();
}

void OpeningView::publish()
{
    QMutexLocker g(&link->lock);
    link->answer = answer;
}

void OpeningView::fail(const QString& why)
{
    Log(LogLevel::Error, "Opening: %s: %s\n", link->name.toUtf8().constData(), why.toUtf8().constData());
    answer.status = Opening::Status::Failed;
    answer.error = why;
    publish();
}

bool OpeningView::upload()
{
    bool noGl = false;
    if (!contextReady(answer.gl, noGl))
    {
        if (noGl && answer.status != Opening::Status::Failed) fail("no OpenGL context for the opening");
        return false;
    }
    QElapsedTimer took;
    took.start();
    const bool ok = duo_opening_gl_init(opening, OffscreenGl::Loader, gl.context()) == 0;
    const QString why = ok ? QString() : DuoLastError();
    gl.done();
    Log(LogLevel::Info, "Opening: OpenGL %s, %s (upload %lld ms)\n", answer.gl.toUtf8().constData(), ok ? "ready" : why.toUtf8().constData(),
        (long long)took.elapsed());
    if (!ok)
    {
        gl.drop();
        fail("the town's upload: " + why);
        return false;
    }
    gpuReady = true;
    return true;
}

void OpeningView::tick()
{
    Opening::Ask ask;
    {
        QMutexLocker g(&link->lock);
        ask = link->ask;
        link->ask.skip = false;
        link->ask.pick = Opening::Role::None;
    }
    if (ask.stop || answer.status == Opening::Status::Failed) { finish(); return; }
    if (!loaded)
    {
        const int status = duo_opening_status(opening);
        if (status == 0)
        {
            answer.progress = duo_opening_progress(opening);
            publish();
            return;
        }
        if (status < 0) { fail("loading: " + QString::fromUtf8(DuoTake(duo_opening_error(opening)))); return; }
        loaded = true;
        const QByteArray info = DuoTake(duo_opening_info(opening));
        skipTo = float(QJsonDocument::fromJson(info).object()["skip"].toDouble());
        Log(LogLevel::Info, "Opening: %s loaded in %lld ms: %s\n", link->name.toUtf8().constData(),
            (long long)loadClock.elapsed(), info.constData());
        answer.progress = 100;
    }
    if (ask.pixels.isEmpty()) { publish(); return; }   // nothing painted yet: no size to draw at
    if (!gpuReady && !upload()) return;

    // the moment: the wall clock, or the game's frames (a recording plays at the game's speed)
    if (!wall.isValid()) { wall.start(); lastGame = ask.gameSeconds; }
    const double dt = ask.gameClock ? ask.gameSeconds - lastGame : wall.restart() / 1000.0;
    if (ask.gameClock) wall.restart();
    lastGame = ask.gameSeconds;
    const bool held = ask.holdAt >= 0;
    t = held ? ask.holdAt : t + float(std::clamp(dt, 0.0, 0.25));
    if (ask.skip && t < skipTo && !held) t = skipTo;   // Start: to the choice (the opener: its end)
    if (ask.pick != Opening::Role::None && !picked)
    {
        const int who = ask.pick == Opening::Role::Boy ? 1 : 2;
        picked = duo_opening_pick(opening, who, t) == 0;
        if (!picked) Log(LogLevel::Warn, "Opening: pick %d refused: %s\n", who, DuoLastError().toUtf8().constData());
    }

    duo_opening_ring(opening, ask.ring == Opening::Role::Boy ? 1 : ask.ring == Opening::Role::Girl ? 2 : 0);

    // (a lost context: the GPU side forgotten, a new one next tick)
    bool noGl = false;
    if (!contextReady(answer.gl, noGl)) return;
    QElapsedTimer draw;
    draw.start();
    const QSize want = drawSize(ask.pixels, link->fixedScale);
    gl.bind(want);
    // N2 of the capi review: -1 is this call's errors (a custom shader that fell back to the
    // built-in one reports on every call), the frame may still be drawn: log it, keep drawing
    if (duo_opening_draw(opening, t, want.width(), want.height()) != 0)
    {
        answer.drawErrors++;
        const QString e = DuoLastError();
        if (e != lastDrawError || answer.drawErrors % 600 == 1)
            Log(LogLevel::Warn, "Opening: draw at %.2f s (%d so far): %s\n", t, answer.drawErrors, e.toUtf8().constData());
        lastDrawError = e;
    }
    answer.image = gl.readBack();
    gl.done();
    const double ms = draw.nsecsElapsed() / 1.0e6;
    drawAvg = answer.frames ? drawAvg + (ms - drawAvg) * 0.1 : ms;
    answer.frames++;
    answer.status = Opening::Status::Playing;
    answer.drawMs = drawAvg;
    answer.everyMs = sharp.frameAvg;
    answer.scale = sharp.scale;
    readState(t, want, !held);
    if (answer.frames % 600 == 1)
        Log(LogLevel::Info, "Opening: frame %d at %dx%d, t %.2f, draw + read %.2f ms, every %.1f ms\n", answer.frames,
            want.width(), want.height(), t, drawAvg, sharp.frameAvg);
}

// The moment's cards, actors, phase and music cues (duo_engine.h's state JSON): parsed into
// enums here, once; then the whole answer published, the cues queued
void OpeningView::readState(float at, QSize size, bool playing)
{
    const QByteArray s = DuoTake(duo_opening_state(opening, at, size.width(), size.height()));
    if (s.isEmpty()) { publish(); return; }
    const QJsonObject o = QJsonDocument::fromJson(s).object();
    answer.cards.clear();
    for (const auto& v : o["cards"].toArray())
    {
        const QJsonObject c = v.toObject();
        answer.cards.push_back({KindOf(c["kind"].toString()), float(c["opacity"].toDouble()), c["line"].toString(), c["small"].toString()});
    }
    answer.actors.clear();
    for (const auto& v : o["actors"].toArray())
    {
        const QJsonObject a = v.toObject();
        const QJsonArray r = a["rect"].toArray();
        answer.actors.push_back({a["id"].toString(), RoleOf(a["role"].toString()), a["who"].toString(),
                                 QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble())});
    }
    std::vector<Opening::Cue> cues;
    for (const auto& v : o["music"].toArray())
    {
        const QJsonObject c = v.toObject();
        Opening::Cue cue;
        if (!Opening::KindOf(c["cue"].toString(), cue.kind)) continue;   // (a cue this app doesn't know: a newer library's)
        cue.t = float(c["t"].toDouble());
        if (cue.kind == Opening::Cue::Kind::Play) { cue.seq = c["seq"].toString(); cue.secs = float(c["fade_in"].toDouble()); }
        else if (cue.kind == Opening::Cue::Kind::FadeOut) cue.secs = float(c["secs"].toDouble());
        else cue.species = c["species"].toInt();
        cues.push_back(cue);
    }
    if (!playing)
    {
        // (a held moment plays no sound: its latest music cue waits for the release; a cry is
        // only ever heard at its moment)
        for (auto it = cues.rbegin(); it != cues.rend(); ++it)
            if (it->music()) { heldCue = *it; break; }
        cues.clear();
    }
    else if (heldCue)
    {
        cues.insert(cues.begin(), *heldCue);
        heldCue.reset();
    }
    answer.t = at;
    answer.phase = PhaseOf(o["phase"].toString());
    answer.pick = RoleOf(o["pick"].toString());
    answer.skip = float(o["skip"].toDouble());
    answer.duration = float(o["duration"].toDouble());
    answer.end = o["end"].isNull() ? -1.f : float(o["end"].toDouble());
    QMutexLocker g(&link->lock);
    link->answer = answer;
    link->cues.insert(link->cues.end(), cues.begin(), cues.end());
}
}

namespace Opening
{
const char* Name(Phase p)
{
    // (After's own name is "after_" + the pick's: OpeningScreen::state writes it)
    return p == Phase::Playing ? "playing" : p == Phase::Choosing ? "choosing" : p == Phase::After ? "after"
         : p == Phase::Done ? "done" : "loading";
}

const char* Name(Role r)
{
    return r == Role::Boy ? "boy" : r == Role::Girl ? "girl" : r == Role::Pokemon ? "pokemon" : r == Role::Extra ? "extra" : "";
}

const char* Name(CardKind k)
{
    return k == CardKind::BasedOn ? "based_on" : k == CardKind::Logo ? "logo" : "presents";
}

const char* Name(Status s)
{
    return s == Status::Playing ? "playing" : s == Status::Failed ? "failed" : "loading";
}

const char* Name(Cue::Kind k)
{
    return k == Cue::Kind::Play ? "play" : k == Cue::Kind::FadeOut ? "fade_out" : "cry";
}

bool KindOf(const QString& name, Cue::Kind& k)
{
    for (Cue::Kind each : {Cue::Kind::Play, Cue::Kind::FadeOut, Cue::Kind::Cry})
        if (name == Name(each)) { k = each; return true; }
    return false;
}

void Start(const std::shared_ptr<Link>& link)
{
    // made on the GUI thread (a context belongs to the thread that made it; on a phone the
    // screen's paint() runs on the GL view's thread, the emulator's frame() on its own)
    QMetaObject::invokeMethod(qApp, [link]() { new OpeningView(link); }, Qt::QueuedConnection);
}
}
