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
#include <QFontMetricsF>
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
const u32 BtnA = 1 << 0, BtnStart = 1 << 3, BtnRight = 1 << 4, BtnLeft = 1 << 5;
// the cards' sizes, as Map Studio's preview draws them (mapstudio/studio/src/cardpaint.rs), by
// the picture's shorter side: the main line, the small line, the logo's width, the veil behind
const qreal CardLine = 0.055, CardSmall = 0.022, CardLogo = 0.62, CardVeil = 0.38;
const qint64 FadeMs = 700;   // the cover fading into the game at the end (as the loading cover's)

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

QString OpeningScreen::play(const QString& name)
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
    endedPick = Opening::Role::None;
    return QString();
}

void OpeningScreen::stop()
{
    wantFile.clear();
    close(false);
}

void OpeningScreen::close(bool fade)
{
    if (!link) return;
    {
        QMutexLocker g(&link->lock);
        link->ask.stop = true;
    }
    link.reset();
    const QImage last = shown.image;
    shown = Opening::Answer();
    if (fade && !last.isNull())
    {
        shown.image = last;   // (only the picture, fading)
        fadeClock.start();
    }
    cursor = Opening::Role::None;
    host.redraw();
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
    auto* cart = f.nds ? f.nds->NDSCartSlot.GetCart() : nullptr;
    const u8* romNow = cart ? cart->GetROM() : nullptr;
    // asked for: started once the game runs (not under the loading cover, which is in front)
    if (!wantFile.isEmpty() && romNow && !loading.up())
    {
        close(false);
        QFile in(wantFile);
        if (!in.open(QIODevice::ReadOnly))
            Platform::Log(Platform::LogLevel::Error, "Opening: can't read %s\n", wantFile.toUtf8().constData());
        else
        {
            link = std::make_shared<Opening::Link>();
            link->rom = romNow;
            link->romLen = cart->GetROMLength();
            link->json = in.readAll();
            link->name = wantFile;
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
    // the timeline's music, on the app's own account (the game's fades under it). Only a frame's
    // last cue counts (a skip hands over every cue it jumped past; each play would load a
    // sequence only for the next to replace it)
    if (f.inst && !cues.empty())
    {
        const Opening::Cue& c = cues.back();
        if (c.play)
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
        if ((b.pressed & BtnA) && cursor != Opening::Role::None) choose(cursor);
    }
    return true;   // every button is the opening's (the game gets none)
}

void OpeningScreen::skip()
{
    if (!link) return;
    QMutexLocker g(&link->lock);
    link->ask.skip = true;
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
        if (const Opening::Role who = actorAt(at); who != Opening::Role::None) choose(who);
    return true;
}

void OpeningScreen::paint(QPainter& p, const AppView& v)
{
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const QSize px(std::max(1, int(v.winW * dpr)), std::max(1, int(v.winH * dpr)));
    if (fading())
    {
        const qreal k = fadeClock.elapsed() / double(FadeMs);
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
        PanelStyle::Spinner(p, QPointF(v.winW / 2.0, v.winH / 2.0), m * 0.035);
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

// The choice: both characters lit, the one the cursor is on with the selection (DuoHighlight),
// the other with the panel's line; once picked, only the picked one
void OpeningScreen::paintChoice(QPainter& p, const AppView& v)
{
    const bool picked = shown.pick != Opening::Role::None;
    if (shown.phase != Opening::Phase::Choosing && !picked) return;
    const qreal m = std::min(v.area.width(), v.area.height());
    for (const Opening::Actor& a : shown.actors)
    {
        if (a.role != Opening::Role::Boy && a.role != Opening::Role::Girl) continue;
        const bool on = a.role == (picked ? shown.pick : cursor);
        if (picked && !on) continue;
        const qreal pad = std::max<qreal>(6, m * 0.012);
        const QRectF r = QRectF(paintOffset + a.rect.topLeft() * paintScale, a.rect.size() * paintScale).adjusted(-pad, -pad, pad, pad);
        if (on)
            PanelStyle::DuoHighlight(p, r, pad * 1.5, std::max<qreal>(3, m * 0.006));
        else
        {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(PanelStyle::Duo::Line, std::max<qreal>(2, m * 0.004)));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r, pad * 1.5, pad * 1.5);
            p.restore();
        }
    }
    if (picked) return;
    // the question, on a card at the bottom of the area (Juniper no longer asks it)
    QFont font = p.font();
    const int px = std::max(PanelStyle::MinTextPx(12), int(m * 0.045));
    PanelStyle::SetGameFont(font, px);
    p.setFont(font);
    const QString ask = "Pick your character";
    const qreal w = std::min(v.area.width() * 0.9, QFontMetricsF(font).horizontalAdvance(ask) + px * 2.0), h = px * 2.0;
    const QRectF card(v.area.center().x() - w / 2, v.area.bottom() - h - m * 0.04, w, h);
    PanelStyle::DuoCard(p, card, h * 0.3);
    PanelStyle::OutlinedText(p, card.toRect(), Qt::AlignCenter, ask, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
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
    o["skip_button"] = skipRect.isEmpty() ? QJsonValue() : QJsonValue(QJsonArray{skipRect.x(), skipRect.y(), skipRect.width(), skipRect.height()});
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
