/*
    Duotone: the opening, an App screen. OpeningScreen.h says what and why.
*/
#include "OpeningScreen.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>

#include "EmuInstance.h"
#include "IronControl.h"
#include "IronDebug.h"
#include "LoadingScreen.h"
#include "NDS.h"
#include "NDSCart.h"
#include "OpeningLook.h"
#include "Platform.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;

namespace
{
// DS buttons (AppButtons: active high)
const u32 BtnA = 1 << 0, BtnB = 1 << 1, BtnStart = 1 << 3, BtnRight = 1 << 4, BtnLeft = 1 << 5, BtnUp = 1 << 6, BtnDown = 1 << 7;
const qint64 HoldWhiteMs = 4000;   // a hand-over through white waits at most this long for the game
const float CryLate = 0.25f;       // a cry handed over later than this after its moment (a skip, a hitch) stays unheard

// Where the game's top screen is in the jump into Mom's scene. Measured after the flight to Mom
// (2026-12-10): the top stays darkened (BLDCNT effect 3, bits 6-7, at EVY 16) while the game sets
// her scene up, then the scene comes in with the game's own flash: a quick fade from white
// (MASTER_BRIGHT mode 1, bits 14-15, factor 16 → 0). A display blanked (DISPCNT bit 7) counts as
// waiting too
enum class GameJump { Waiting, Flashing, Shown };
GameJump JumpOf(melonDS::NDS* nds)
{
    const auto& a = nds->GPU.GPU2D_A;
    const u16 mb = a.MasterBrightness;
    if ((mb >> 14) == 1 && (mb & 0x1F) != 0) return GameJump::Flashing;
    const bool blank = (a.DispCnt >> 7 & 1) != 0;
    const bool dark = (a.BlendCnt >> 6 & 3) == 3 && a.EVY >= 16;
    const bool black = (mb >> 14) == 2 && (mb & 0x1F) != 0;
    return blank || dark || black ? GameJump::Waiting : GameJump::Shown;
}

// IRON_OPENING_SIZE=<w>x<h>: always drawn at this size, whatever paints it (tests: a headless
// window paints itself at its own small size between the test's shots); empty = follow the paints
QSize FixedSize()
{
    const QStringList sz = qEnvironmentVariable("IRON_OPENING_SIZE").split('x');
    if (sz.size() == 2 && sz[0].toInt() > 0 && sz[1].toInt() > 0) return QSize(sz[0].toInt(), sz[1].toInt());
    return QSize();
}

float EnvFloat(const char* name, float fallback)
{
    bool ok = false;
    const float v = qEnvironmentVariable(name).toFloat(&ok);
    return ok ? v : fallback;
}
}

OpeningScreen::OpeningScreen(AppShellHost& host, const LoadingScreen& loading) : host(host), loading(loading) {}

OpeningScreen::~OpeningScreen()
{
    // (the shell is going: only tell the view to end, nothing asked of the host)
    if (link)
    {
        QMutexLocker g(&link->lock);
        link->ask.stop = true;
    }
}

QString OpeningScreen::play(const QString& name, Opening::Role you, Handover how)
{
    if (name.isEmpty()) return "no file given";
    QString path = name;
    if (!QFileInfo(name).isAbsolute())
    {
        // the bundle's opening/ (beside shaders/), then a developer's checkout's src/opening/
        const QString base = QString::fromStdString(host.dataDir()) + "/..";
        const QString file = name.endsWith(".json") ? name : name + ".json";
        path.clear();
        for (const QString& dir : {base + "/opening/", base + "/src/opening/"})
            if (QFileInfo::exists(dir + file)) { path = QDir::cleanPath(dir + file); break; }
        if (path.isEmpty()) return QString("no opening/%1 or src/opening/%1 beside the ROM's folder").arg(file);
    }
    if (!QFileInfo::exists(path)) return "no such file: " + path;
    wantFile = std::move(path);
    wantYou = you;
    wantHandover = how;
    endedPick = Opening::Role::None;
    ended = Ended::None;
    heard = QJsonArray();
    return QString();
}

// A hand-over through white: the last picture fades to white (paint), the white stays until the
// game flashes into Mom's scene (its own white fade-in carries on from ours: off at once), or
// fades off if the game shows its picture without a flash or never comes (HoldWhiteMs). Then
// the next opening fades as usual.
void OpeningScreen::stepThroughWhite(melonDS::NDS* nds)
{
    const GameJump jump = nds ? JumpOf(nds) : GameJump::Shown;
    if (fadeClock.elapsed() >= FadeMs && !revealClock.isValid())
    {
        if (jump == GameJump::Flashing) fadeClock.invalidate();
        else if (jump == GameJump::Shown || fadeClock.elapsed() >= FadeMs + HoldWhiteMs) revealClock.start();
        shown.image = QImage();
    }
    if (revealClock.isValid() && revealClock.elapsed() >= RevealMs)
    {
        fadeClock.invalidate();
        revealClock.invalidate();
    }
    if (!fading()) handover = Handover::Fade;
    host.redraw();
}

void OpeningScreen::stop()
{
    if (busy()) ended = Ended::Stopped;
    wantFile.clear();
    close(false);
}

// The dream blurs the town at 180 rows, so it's kept at 360 (~0.5 MB, not a window-sized picture
// for the session): made small once, when it's taken or the opening closes; until then it's
// shown.image, shared
namespace { const int TownRows = 360; }

static QImage SmallTown(const QImage& img)
{
    return img.height() > TownRows ? img.scaledToHeight(TownRows, Qt::SmoothTransformation) : img;
}

void OpeningScreen::close(bool fade)
{
    if (!link) return;
    {
        QMutexLocker g(&link->lock);
        link->ask.stop = true;
    }
    link.reset();
    if (!townKept && !town.isNull()) { town = SmallTown(town); townKept = true; }
    const QImage last = shown.image;
    shown = Opening::Answer();
    if (fade && !last.isNull())
    {
        shown.image = last;   // (only the picture, fading)
        fadeClock.start();
    }
    cursor = asking = Opening::Role::None;
    targets = UiTargets();
    host.redraw();
}

// Juniper's dream (IntroDream.h, Duotone card ub0etf90) shows the town out of focus: the picture
// at 6 s of the prologue (over Aspertia's streets, its lamps lit; Playwright's mockup), or the
// latest one until then (an opening skipped to its choice ends on the overlook)
void OpeningScreen::keepTown()
{
    const float TownAt = 6;
    if (shown.image.isNull() || townKept) return;
    townKept = shown.t >= TownAt;
    town = townKept ? SmallTown(shown.image) : shown.image;
}

void OpeningScreen::frame(const AppFrame& f)
{
    if (!envTried && !host.dataDir().empty())
    {
        envTried = true;
        const QString env = qEnvironmentVariable("IRON_OPENING_FILE");
        if (!env.isEmpty())
        {
            const QString err = play(env);
            if (!err.isEmpty()) Platform::Log(Platform::LogLevel::Error, "Opening: IRON_OPENING_FILE: %s\n", err.toUtf8().constData());
        }
    }
    if (fading() && handover == Handover::ThroughWhite) stepThroughWhite(f.nds);
    auto* cart = f.nds ? f.nds->NDSCartSlot.GetCart() : nullptr;
    const u8* romNow = cart ? cart->GetROM() : nullptr;
    // asked for: started once the game runs (not under the loading cover, which is in front)
    if (!wantFile.isEmpty() && romNow && !loading.up())
    {
        close(false);
        QFile in(wantFile);
        if (!in.open(QIODevice::ReadOnly))
        {
            Platform::Log(Platform::LogLevel::Error, "Opening: can't read %s\n", wantFile.toUtf8().constData());
            ended = Ended::Failed;
        }
        else
        {
            link = std::make_shared<Opening::Link>();
            link->rom = romNow;
            link->romLen = cart->GetROMLength();
            link->json = in.readAll();
            // the season and the part of the day as the game picks them, from the DS clock it
            // reads (the engine library decides: a file that names its own season or light keeps it)
            int year = 0, day = 0, minute = 0, second = 0;
            f.nds->RTC.GetDateTime(year, link->month, day, link->hour, minute, second);
            link->name = wantFile;
            link->you = wantYou;
            handover = wantHandover;
            link->shaderDir = QDir::cleanPath(QString::fromStdString(host.dataDir()) + "/../shaders");
            link->ask.holdAt = EnvFloat("IRON_OPENING_AT", -1);
            link->fixedScale = EnvFloat("IRON_OPENING_SCALE", 0);
            fixedSize = FixedSize();
            link->ask.pixels = fixedSize.isEmpty() ? QSize(1280, 720) : fixedSize;   // (until the first paint)
            gameClockAsked = qEnvironmentVariableIntValue("IRON_OPENING_GAMECLOCK") != 0;
            file = wantFile;
            rom = romNow;
            fadeClock.invalidate();
            shown = Opening::Answer();
            town = QImage();
            townKept = false;
            Opening::Start(link);
            IronDebug::Event(f.instance, "panel", "opening: %s", file.toUtf8().constData());
        }
        wantFile.clear();
        host.redraw();
    }
    if (!link)
    {
        if (musicOn && f.inst) f.inst->ironMusic.stopBgm(0.5f);   // (stopped by an act, a new ROM: its music fades)
        musicOn = false;
        return;
    }
    if (romNow != rom)   // the cart went away (a new ROM, a reset): its bytes may be gone
    {
        Platform::Log(Platform::LogLevel::Warn, "Opening: the ROM changed; stopped\n");
        ended = Ended::Stopped;
        close(false);
        return;
    }
    art = UiLook::For(UiLook::Screen::Opening, TouchControls::PhoneLayout());
    std::vector<Opening::Cue> cues;
    {
        QMutexLocker g(&link->lock);
        link->ask.gameSeconds += 1.0 / 60.0;
        link->ask.gameClock = IronControl::IsRecording(f.instance) || gameClockAsked;
        cues.swap(link->cues);
        shown = link->answer;
        link->ask.ring = art ? lit() : Opening::Role::None;
    }
    keepTown();
    // the timeline's music, on the app's own account (the game's fades under it). Only a frame's
    // last music cue counts (a skip hands over every cue it jumped past; each play would load a
    // sequence only for the next to replace it). A cry plays only at its moment: one a skip
    // jumped past stays unheard
    const Opening::Cue* last = nullptr;
    for (const Opening::Cue& c : cues)
    {
        if (c.music()) { last = &c; continue; }
        if (!f.inst || shown.t - c.t >= CryLate) continue;
        if (f.inst->ironMusic.playCry(f.nds, c.species)) heard.append(QJsonObject{{"cue", Opening::Name(c.kind)}, {"t", c.t}, {"species", c.species}});
        else Platform::Log(Platform::LogLevel::Warn, "Opening: no cry for species %d\n", c.species);
    }
    if (f.inst && last)
    {
        const Opening::Cue& c = *last;
        heard.append(QJsonObject{{"cue", Opening::Name(c.kind)}, {"t", c.t}});
        if (c.kind == Opening::Cue::Kind::Play)
        {
            musicOn = f.inst->ironMusic.playBgm(f.nds, c.seq.toStdString(), c.secs);
            if (!musicOn) Platform::Log(Platform::LogLevel::Warn, "Opening: no music %s\n", c.seq.toUtf8().constData());
        }
        else if (musicOn)
        {
            f.inst->ironMusic.stopBgm(c.secs);
            musicOn = false;
        }
    }
    const bool failed = shown.status == Opening::Status::Failed || shown.gone;
    if (failed || shown.phase == Opening::Phase::Done)
    {
        if (failed) IronDebug::Event(f.instance, "panel", "opening failed: %s", shown.error.toUtf8().constData());
        endedPick = failed ? Opening::Role::None : shown.pick;
        ended = failed ? Ended::Failed : Ended::Done;
        if (musicOn && f.inst) f.inst->ironMusic.stopBgm(1.0f);
        musicOn = false;
        close(!failed);
        return;
    }
    if (choosing() && cursor == Opening::Role::None) cursor = Opening::Role::Boy;   // (the boy first: Left / Right move)
}

bool OpeningScreen::choosing() const
{
    return shown.phase == Opening::Phase::Choosing && shown.pick == Opening::Role::None;
}

Opening::Role OpeningScreen::lit() const
{
    return shown.pick != Opening::Role::None ? shown.pick : choosing() ? cursor : Opening::Role::None;
}

bool OpeningScreen::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    if (!covers()) return false;
    if (b.pressed & BtnStart) skip();
    if (choosing())
    {
        if (asking != Opening::Role::None)   // "Play as Rosa?": Left / Right between Yes and No, A answers, B = No
        {
            const u32 yes = BtnLeft | (art ? BtnUp : 0), no = BtnRight | (art ? BtnDown : 0);   // (one over the other there)
            if (b.pressed & (yes | no)) { askYes = (b.pressed & yes) != 0; host.redraw(); }
            if (b.pressed & BtnA) answer(askYes);
            else if (b.pressed & BtnB) answer(false);
            return true;
        }
        if (b.pressed & (BtnLeft | BtnRight))
        {
            // the one to that side on screen (the boy and the girl stand where the timeline put them)
            const Opening::Actor* boy = nullptr;
            const Opening::Actor* girl = nullptr;
            for (const Opening::Actor& a : shown.actors)
            {
                if (a.role == Opening::Role::Boy) boy = &a;
                if (a.role == Opening::Role::Girl) girl = &a;
            }
            const bool boyLeft = !boy || !girl || boy->rect.center().x() <= girl->rect.center().x();
            cursor = ((b.pressed & BtnLeft) != 0) == boyLeft ? Opening::Role::Boy : Opening::Role::Girl;
            host.redraw();
        }
        if ((b.pressed & BtnA) && cursor != Opening::Role::None) ask(cursor);
    }
    return true;   // every button is the opening's (the game gets none)
}

void OpeningScreen::skip()
{
    if (!link) return;
    QMutexLocker g(&link->lock);
    link->ask.skip = true;
}

// A character picked at the choice: first "Play as <name>?" (Playwright 2026-12-20: picking one
// went straight on to Juniper), Yes the first answer
void OpeningScreen::ask(Opening::Role who)
{
    cursor = asking = who;
    askYes = true;
    host.redraw();
}

void OpeningScreen::answer(bool yes)
{
    const Opening::Role who = asking;
    asking = Opening::Role::None;
    if (yes) choose(who);
    host.redraw();
}

void OpeningScreen::choose(Opening::Role who)
{
    if (!link) return;
    cursor = who;
    QMutexLocker g(&link->lock);
    link->ask.pick = who;
}

bool OpeningScreen::visible() const
{
    return link || fading();
}

QRectF OpeningScreen::toWindow(const QRectF& r) const
{
    return QRectF(fitOffset + r.topLeft() * fitScale, r.size() * fitScale);
}

// The picture's fit in this paint (as paintPicture places it); a window paint keeps it for taps
// and the state's rects
void OpeningScreen::fit(const AppView& v)
{
    const QSize pic = shown.image.size();
    if (pic.isEmpty()) return;
    const qreal k = std::max(v.winW / qreal(pic.width()), v.winH / qreal(pic.height()));
    paintScale = k;
    paintOffset = QPointF((v.winW - pic.width() * k) / 2, (v.winH - pic.height() * k) / 2);
    if (v.keeps()) { fitScale = paintScale; fitOffset = paintOffset; }
}

Opening::Role OpeningScreen::actorAt(QPoint at) const
{
    for (const Opening::Actor& a : shown.actors)
    {
        if (a.role != Opening::Role::Boy && a.role != Opening::Role::Girl) continue;
        const QRectF r = toWindow(a.rect);
        const qreal grow = std::max<qreal>(12, r.width() * 0.25);   // (a finger is wider than a sprite)
        if (r.adjusted(-grow, -grow, grow, grow).contains(at)) return a.role;
    }
    return Opening::Role::None;
}

bool OpeningScreen::press(QPoint at)
{
    if (!covers()) return false;
    const QString on = hit(at);
    if (on == OpeningNames::Skip) skip();
    else if (choosing())
    {
        if (on == OpeningNames::Yes || on == OpeningNames::No)
        {
            if (asking != Opening::Role::None) answer(on == OpeningNames::Yes);
        }
        else if (!on.isEmpty()) ask(on == OpeningNames::Girl ? Opening::Role::Girl : Opening::Role::Boy);   // (the other one while asked: it is asked instead)
    }
    return true;
}

QString OpeningScreen::hit(QPoint at) const
{
    if (art) return targets.at(at);
    if (skipRect.contains(at)) return OpeningNames::Skip;
    if (asking != Opening::Role::None && yesRect.contains(at)) return OpeningNames::Yes;
    if (asking != Opening::Role::None && noRect.contains(at)) return OpeningNames::No;
    const Opening::Role who = actorAt(at);
    return who == Opening::Role::Boy ? OpeningNames::Boy : who == Opening::Role::Girl ? OpeningNames::Girl : QString();
}

// A rect for the control state (window px), or null when there is none
static QJsonValue RectJson(const QRect& r)
{
    return r.isEmpty() ? QJsonValue() : QJsonValue(QJsonArray{r.x(), r.y(), r.width(), r.height()});
}

QJsonObject OpeningScreen::state() const
{
    QJsonObject o{{"up", link != nullptr}, {"fading", fading()}, {"file", file}};
    if (!link) return o;
    const Opening::Answer& a = shown;
    const bool picked = a.pick != Opening::Role::None;
    o["status"] = Opening::Name(a.status);
    o["progress"] = a.progress;
    o["error"] = a.error;
    o["t"] = a.t;
    // (a pick's tail is "after_" + the pick, as the library names it)
    o["phase"] = a.phase == Opening::Phase::After ? QString("after_") + Opening::Name(a.pick) : QString(Opening::Name(a.phase));
    o["pick"] = picked ? QJsonValue(Opening::Name(a.pick)) : QJsonValue();
    o["choice"] = cursor != Opening::Role::None ? QJsonValue(Opening::Name(cursor)) : QJsonValue();
    // "Play as <name>?": who is asked about (null: not asking), the answer the highlight is on, Yes / No (window px)
    o["asking"] = asking != Opening::Role::None ? QJsonValue(Opening::Name(asking)) : QJsonValue();
    o["ask_yes"] = askYes;
    auto place = [&](const char* name, const QRect& today) { return RectJson(art ? targets.rect(name).toRect() : today); };
    o["yes_button"] = place(OpeningNames::Yes, yesRect);
    o["no_button"] = place(OpeningNames::No, noRect);
    o["skip"] = a.skip;
    o["end"] = a.end < 0 ? QJsonValue() : QJsonValue(a.end);
    o["duration"] = a.duration;
    QJsonArray cs, as;
    for (const Opening::Card& c : a.cards)
        cs.append(QJsonObject{{"kind", Opening::Name(c.kind)}, {"opacity", c.opacity}, {"line", c.line}, {"small", c.small}});
    for (const Opening::Actor& ac : a.actors)
    {
        const QRectF r = toWindow(ac.rect);
        as.append(QJsonObject{{"id", ac.id}, {"role", Opening::Name(ac.role)}, {"who", ac.who},
                              {"rect", QJsonArray{r.x(), r.y(), r.width(), r.height()}}});
    }
    o["cards"] = cs;
    o["actors"] = as;
    o["draw_ms"] = a.drawMs;
    o["every_ms"] = a.everyMs;
    o["size"] = QJsonArray{a.image.width(), a.image.height()};
    o["scale"] = a.scale;
    o["frames"] = a.frames;
    o["draw_errors"] = a.drawErrors;
    o["gl"] = a.gl;
    o["music"] = musicOn;
    o["cues"] = heard;
    o["skip_button"] = place(OpeningNames::Skip, skipRect);
    o["look"] = art ? "new" : "today";
    return o;
}

QString OpeningScreen::act(const QJsonObject& args)
{
    const QString a = args["act"].toString();
    if (a == "play") return play(args["file"].toString("prologue"));
    if (a == "stop") { stop(); return QString(); }
    if (!link) return "no opening is playing";
    if (a == "skip") { skip(); return QString(); }
    if (a == "hold")   // tests: hold the moment t (seconds; -1 = play on from there), as IRON_OPENING_AT
    {
        QMutexLocker g(&link->lock);
        link->ask.holdAt = float(args["t"].toDouble(-1));
        return QString();
    }
    if (a == "pick")
    {
        const QString who = args["who"].toString();
        if (who != "boy" && who != "girl") return "pick: who = boy or girl";
        if (shown.phase != Opening::Phase::Choosing)
            return QString("pick: not at the choice (phase %1)").arg(Opening::Name(shown.phase));
        choose(who == "boy" ? Opening::Role::Boy : Opening::Role::Girl);
        return QString();
    }
    return QString("the opening has no act '%1' (play, skip, pick, hold, stop)").arg(a);
}
