/*
    Duotone: the opening, an App screen. OpeningScreen.h says what and why.
*/
#include "OpeningScreen.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QRadialGradient>
#include <QJsonArray>

#include "EmuInstance.h"
#include "IronControl.h"
#include "IronDebug.h"
#include "LoadingScreen.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "Platform.h"
#include "TouchControls.h"

using namespace melonDS;

namespace
{
// DS buttons (AppButtons: active high)
const u32 BtnA = 1 << 0, BtnB = 1 << 1, BtnStart = 1 << 3, BtnRight = 1 << 4, BtnLeft = 1 << 5;
// the cards' sizes, as Map Studio's preview draws them (mapstudio/studio/src/cardpaint.rs), by
// the picture's shorter side: the main line, the small line, the logo's width, the veil behind
const qreal CardLine = 0.055, CardSmall = 0.022, CardLogo = 0.62, CardVeil = 0.38;
const qint64 FadeMs = 700;   // the cover fading into the game at the end (as the loading cover's)
const qint64 HoldWhiteMs = 4000;   // a hand-over through white waits at most this long for the game
const qint64 RevealMs = 400;       // ... then, if the game never flashed, the white fades off it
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
    std::vector<Opening::Cue> cues;
    {
        QMutexLocker g(&link->lock);
        link->ask.gameSeconds += 1.0 / 60.0;
        link->ask.gameClock = IronControl::IsRecording(f.instance) || gameClockAsked;
        cues.swap(link->cues);
        shown = link->answer;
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

bool OpeningScreen::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    if (!covers()) return false;
    if (b.pressed & BtnStart) skip();
    if (choosing())
    {
        if (asking != Opening::Role::None)   // "Play as Rosa?": Left / Right between Yes and No, A answers, B = No
        {
            if (b.pressed & (BtnLeft | BtnRight)) { askYes = (b.pressed & BtnLeft) != 0; host.redraw(); }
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
    if (skipRect.contains(at)) skip();
    else if (choosing())
    {
        const bool asked = asking != Opening::Role::None;
        if (asked && yesRect.contains(at)) answer(true);
        else if (asked && noRect.contains(at)) answer(false);
        else if (const Opening::Role who = actorAt(at); who != Opening::Role::None) ask(who);   // (the other one while asked: it is asked instead)
    }
    return true;
}

void OpeningScreen::paint(QPainter& p, const AppView& v)
{
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const QSize px(std::max(1, int(v.winW * dpr)), std::max(1, int(v.winH * dpr)));
    if (fading())
    {
        const qreal k = fadeClock.elapsed() / double(FadeMs);
        if (handover == Handover::ThroughWhite)   // (to white, white until stepThroughWhite lets go)
        {
            const qreal white = revealClock.isValid() ? 1 - std::min<qreal>(1, revealClock.elapsed() / double(RevealMs))
                                                      : std::min<qreal>(1, k);
            if (!shown.image.isNull()) paintPicture(p, v, shown.image, 1.0);
            p.fillRect(QRectF(0, 0, v.winW, v.winH), QColor(255, 255, 255, int(255 * white)));
            return;
        }
        if (k >= 1) { fadeClock.invalidate(); shown.image = QImage(); return; }
        paintPicture(p, v, shown.image, 1 - k * k * (3 - 2 * k));
        return;
    }
    if (!link) return;
    {
        // the size to draw at: IRON_OPENING_SIZE's; else a recording's while it runs (its paints
        // come every other frame), else the window's. A test's shot (another size) asks nothing:
        // it shows the picture drawn for the window, fitted
        QMutexLocker g(&link->lock);
        if (v.picture == AppPicture::Recording) { recordSize = px; recordSeen.start(); }
        if (!fixedSize.isEmpty()) link->ask.pixels = fixedSize;
        else if (v.picture == AppPicture::Recording || (recordSeen.isValid() && recordSeen.elapsed() < 500)) link->ask.pixels = recordSize;
        else if (v.keeps()) link->ask.pixels = px;
    }
    if (shown.image.isNull())
    {
        // loading (~0.1 s on a Mac): the Duotone dark with the spinner, as the loading cover
        p.fillRect(QRect(0, 0, v.winW, v.winH), PanelStyle::Duo::Bg);
        const int m = std::min(v.winW, v.winH);
        PanelStyle::Spinner(p, QPointF(v.winW / 2.0, v.winH / 2.0), m * 0.035, host.clock().nowMs());
        return;
    }
    fit(v);
    paintPicture(p, v, shown.image, 1.0);
    paintCards(p, v);
    paintChoice(p, v);
    paintSkip(p, v);
}

// The picture fills the window, its shape kept (cut at the sides or the top and bottom if a
// recording's shape differs for a moment)
void OpeningScreen::paintPicture(QPainter& p, const AppView& v, const QImage& img, qreal opacity)
{
    if (img.isNull()) return;
    const qreal k = std::max(v.winW / qreal(img.width()), v.winH / qreal(img.height()));
    const QPointF at((v.winW - img.width() * k) / 2, (v.winH - img.height() * k) / 2);
    p.save();
    p.setOpacity(opacity);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(at, QSizeF(img.width() * k, img.height() * k)), img);
    p.restore();
}

// The title cards (the words from the library: flyview's cards), in our font, over a veil
void OpeningScreen::paintCards(QPainter& p, const AppView& v)
{
    if (shown.cards.empty()) return;
    const QRectF a = v.area;
    const qreal m = std::min(a.width(), a.height());
    for (const Opening::Card& c : shown.cards)
    {
        if (c.opacity <= 0.f) continue;
        p.save();
        p.setOpacity(c.opacity);
        QColor veil = PanelStyle::Duo::Edge;
        veil.setAlphaF(CardVeil);
        p.fillRect(QRect(0, 0, v.winW, v.winH), veil);
        if (c.kind == Opening::CardKind::Logo)
        {
            if (!logoTried)
            {
                logoTried = true;
                const QDir dir(QString::fromStdString(host.dataDir() + "/../assets/logos"));
                for (const QString& f : PanelStyle::LogoFiles(dir))
                    if (logo.load(dir.filePath(f))) break;
            }
            if (!logo.isNull())
            {
                const qreal w = std::min(m * CardLogo, a.width() * 0.9), h = w * logo.height() / logo.width();
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawImage(QRectF(a.center().x() - w / 2, a.center().y() - h / 2, w, h), logo);
                p.restore();
                continue;
            }
        }
        QFont font = p.font();
        const int linePx = std::max(PanelStyle::MinTextPx(14), int(m * CardLine));
        const int smallPx = std::max(PanelStyle::MinTextPx(9), int(m * CardSmall));
        PanelStyle::SetGameFont(font, linePx);
        p.setFont(font);
        qreal y = a.center().y() - (c.small.isEmpty() ? 0 : smallPx);
        const QRect line(int(a.x()), int(y - linePx), int(a.width()), linePx * 2);
        PanelStyle::OutlinedText(p, line, Qt::AlignCenter, c.line, PanelStyle::Duo::Pastel, PanelStyle::Duo::Edge);
        if (!c.small.isEmpty())
        {
            PanelStyle::SetGameFont(font, smallPx);
            p.setFont(font);
            const QRect small(int(a.x() + a.width() * 0.05), int(y + linePx * 0.95 - smallPx), int(a.width() * 0.9), smallPx * 3);
            PanelStyle::OutlinedText(p, small, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, c.small,
                                     PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
        }
        p.restore();
    }
}

// The chosen character's look (Playwright picked mockup E, 2026-12-10: "the spotlight with the
// marker's small ring"), as fractions of the actor's sprite rectangle (its 32-pixel frame:
// the feet sit about 90 % down it, the figure fills about the middle 60 % of its width)
namespace Spot
{
constexpr qreal FeetDown = 0.90;           // the feet, down the rectangle
constexpr qreal RingWide = 0.40;           // the ring's half-width, of the rectangle's width
constexpr qreal RingHigh = 0.14;           // its half-height, of the rectangle's height (lying on the floor)
constexpr qreal FigureWide = 0.30;         // half the figure's width, of the rectangle's (the ring's back arc hides behind it)
constexpr qreal LightUp = 0.50;            // the light's middle, above the feet, of the rectangle's height
constexpr qreal LightReach = 1.70;         // where the dark is full, of the rectangle's height
constexpr int Dark = 150;                  // the dark's alpha far from the light
constexpr int Warm = 30;                   // the light's tint (the character's colour) at its middle
}

// The spotlight on `r` (an actor's rectangle on screen): the scene darkens away from it, with a
// faint tint of `col` where the light falls. Two window-sized gradient fills are too dear for
// every frame of a phone's software paint, so they go into `cache` at a quarter of the size,
// drawn again only when the window, the spot or the colour changes (`key`), and stretched
static void paintSpotlight(QPainter& p, const QRectF& all, const QRectF& r, const QColor& col, QImage& cache, QString& key)
{
    constexpr qreal Shrink = 0.25;
    const QString want = QString("%1x%2 %3,%4,%5 %6").arg(all.width()).arg(all.height())
        .arg(qRound(r.center().x())).arg(qRound(r.bottom())).arg(qRound(r.height())).arg(col.rgba());
    if (want != key || cache.isNull())
    {
        const QSize small(std::max(1, qRound(all.width() * Shrink)), std::max(1, qRound(all.height() * Shrink)));
        cache = QImage(small, QImage::Format_ARGB32_Premultiplied);
        cache.fill(Qt::transparent);
        QPainter q(&cache);
        q.scale(Shrink, Shrink);
        const QPointF c(r.center().x(), r.top() + r.height() * (Spot::FeetDown - Spot::LightUp));
        const qreal reach = r.height() * Spot::LightReach;
        QRadialGradient dark(c, reach);
        dark.setColorAt(0.0, QColor(0, 0, 0, 0));
        dark.setColorAt(0.35, QColor(0, 0, 0, 0));
        dark.setColorAt(1.0, QColor(0, 0, 0, Spot::Dark));   // (past the radius the gradient pads with this)
        q.fillRect(all, dark);
        QRadialGradient warm(c, reach * 0.6);
        warm.setColorAt(0.0, QColor(col.red(), col.green(), col.blue(), Spot::Warm));
        warm.setColorAt(1.0, QColor(col.red(), col.green(), col.blue(), 0));
        q.fillRect(all, warm);
        key = want;
    }
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(all, cache);
    p.restore();
}

// The small ring on the floor round `r`'s feet: the front half over everything, the back half
// left off where the figure stands (it is behind the legs)
static void paintRing(QPainter& p, const QRectF& all, const QRectF& r, const QColor& col, qreal width)
{
    const QPointF feet(r.center().x(), r.top() + r.height() * Spot::FeetDown);
    const qreal rx = r.width() * Spot::RingWide, ry = r.height() * Spot::RingHigh;
    const QRectF ell(feet.x() - rx, feet.y() - ry, rx * 2, ry * 2);
    QPainterPath open;
    open.addRect(all);
    QPainterPath figure;
    figure.addRect(QRectF(r.center().x() - r.width() * Spot::FigureWide, r.top(), r.width() * Spot::FigureWide * 2, r.height()));
    const QColor glow(col.red(), col.green(), col.blue(), 90);
    for (int half = 0; half < 2; half++)   // 0: the back arc (top half), 1: the front arc
    {
        p.save();
        if (half == 0) p.setClipPath(open.subtracted(figure));
        p.setPen(QPen(glow, width * 3, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(ell, half * 180 * 16, 180 * 16);
        p.setPen(QPen(col, width, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(ell, half * 180 * 16, 180 * 16);
        p.restore();
    }
}

// The name under the chosen one, on a pill in the Duotone look with its colour round it
static void paintNameTag(QPainter& p, const QRectF& r, const QString& name, const QColor& col, qreal m)
{
    QFont font = p.font();
    const int px = std::max(PanelStyle::MinTextPx(12), int(m * 0.035));
    PanelStyle::SetGameFont(font, px);
    p.setFont(font);
    const qreal w = QFontMetricsF(font).horizontalAdvance(name) + px * 1.6, h = px * 1.7;
    const qreal top = r.top() + r.height() * (Spot::FeetDown + Spot::RingHigh) + px * 0.4;
    const QRectF tag(r.center().x() - w / 2, top, w, h);
    PanelStyle::DuoCard(p, tag, h / 2);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(col, std::max<qreal>(2, px * 0.12)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(tag, h / 2, h / 2);
    p.restore();
    PanelStyle::OutlinedText(p, tag.toRect(), Qt::AlignCenter, name, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
}

// The name the choice shows for a character (its tag, "Play as <name>?")
static const char* RoleName(Opening::Role who)
{
    return who == Opening::Role::Girl ? "Rosa" : "Nate";
}

// The choice: a spotlight on the one the cursor is on (once picked, the picked one), a small
// ring at its feet and its name below, in its colour (pink for Rosa, blue for Nate: the lead,
// 2026-12-03); the other stands in the dimmed scene
void OpeningScreen::paintChoice(QPainter& p, const AppView& v)
{
    const bool picked = shown.pick != Opening::Role::None;
    if (shown.phase != Opening::Phase::Choosing && !picked) return;
    const qreal m = std::min(v.area.width(), v.area.height());
    const QRectF all(0, 0, v.winW, v.winH);
    for (const Opening::Actor& a : shown.actors)
    {
        if (a.role != Opening::Role::Boy && a.role != Opening::Role::Girl) continue;
        if (a.role != (picked ? shown.pick : cursor)) continue;
        const bool girl = a.role == Opening::Role::Girl;
        const QColor col = girl ? PanelStyle::Duo::Pink : PanelStyle::Duo::Blue;
        const QRectF r(paintOffset + a.rect.topLeft() * paintScale, a.rect.size() * paintScale);
        if (r.isEmpty()) continue;   // (an actor with no picture: its spotlight would cover everything)
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        paintSpotlight(p, all, r, col, spot, spotKey);
        paintRing(p, all, r, col, std::max<qreal>(2, m * 0.005));
        p.restore();
        paintNameTag(p, r, RoleName(a.role), col, m);
    }
    if (v.keeps()) yesRect = noRect = QRect();
    if (picked) return;
    // the question, on a card at the bottom of the area (Juniper no longer asks it); once one is
    // picked, "Play as <name>?" with Yes / No on the card's right (the answer's highlight)
    QFont font = p.font();
    const int px = std::max(PanelStyle::MinTextPx(12), int(m * 0.045));
    PanelStyle::SetGameFont(font, px);
    p.setFont(font);
    const bool asked = asking != Opening::Role::None;
    const QString line = !asked ? QString("Pick your character")
                                : QString("Play as %1?").arg(RoleName(asking));
    const qreal h = px * (asked ? 2.6 : 2.0), bw = px * 3.6, bh = px * 1.8, gap = px * 0.6;
    const qreal textW = QFontMetricsF(font).horizontalAdvance(line) + px * 2.0;
    const qreal w = std::min(v.area.width() * 0.9, textW + (asked ? 2 * bw + gap * 2 : 0));
    const QRectF card(v.area.center().x() - w / 2, v.area.bottom() - h - m * 0.04, w, h);
    PanelStyle::DuoCard(p, card, h * 0.25);
    const QRectF text = asked ? QRectF(card.x(), card.y(), textW, h) : card;
    PanelStyle::OutlinedText(p, text.toRect(), Qt::AlignCenter, line, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
    if (!asked) return;
    const QColor col = asking == Opening::Role::Girl ? PanelStyle::Duo::Pink : PanelStyle::Duo::Blue;
    const qreal by = card.center().y() - bh / 2;
    const QRect yes(int(card.right() - gap - 2 * bw - gap), int(by), int(bw), int(bh));
    const QRect no(int(card.right() - gap - bw), int(by), int(bw), int(bh));
    for (const auto& [r, word, isYes] : {std::tuple{yes, "Yes", true}, std::tuple{no, "No", false}})
    {
        PanelStyle::GameButton(p, r, isYes ? col : PanelStyle::Duo::Line, bh * 0.3);   // (No neutral: Nate's Yes is blue too)
        PanelStyle::OutlinedText(p, r, Qt::AlignCenter, word, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
        if (isYes == askYes) PanelStyle::DuoHighlight(p, QRectF(r).adjusted(-3, -3, 3, 3), bh * 0.35);
    }
    if (v.keeps()) { yesRect = yes; noRect = no; }
}

// A phone has no Start key under the cover (its on-screen buttons are hidden): a Skip button in the
// area's corner while the flight plays
void OpeningScreen::paintSkip(QPainter& p, const AppView& v)
{
    if (v.keeps()) skipRect = QRect();
    if (!v.phone || shown.phase != Opening::Phase::Playing) return;
    const qreal m = std::min(v.area.width(), v.area.height());
    QFont font = p.font();
    const int px = std::max(PanelStyle::MinTextPx(12), int(m * 0.04));
    PanelStyle::SetGameFont(font, px);
    p.setFont(font);
    const QString word = "Skip";
    const int w = int(QFontMetricsF(font).horizontalAdvance(word) + px * 2.2), h = int(px * 2.0);
    const QRect r(int(v.area.right() - w - m * 0.03), int(v.area.bottom() - h - m * 0.03), w, h);
    PanelStyle::GameButton(p, r, PanelStyle::Duo::Blue, h * 0.3);
    PanelStyle::OutlinedText(p, r, Qt::AlignCenter, word, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
    if (v.keeps()) skipRect = r;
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
    o["yes_button"] = RectJson(yesRect);
    o["no_button"] = RectJson(noRect);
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
    o["skip_button"] = RectJson(skipRect);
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
